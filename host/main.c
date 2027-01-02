// pkprobe : hôte d'embedding Mono pour le probe PKForge → PS Vita.
//
// Le même fichier sert à G0 (machine de dev) et à la Vita (#ifdef __vita__,
// phase 3). Séquence d'init reprise de
// src/tasks/AndroidAppBuilder/Templates/monodroid.c au commit épinglé,
// noms d'API vérifiés dans src/native/public/mono/.
//
// Usage (dev) : pkprobe <dossier_app> <assembly.dll> [args managés...]
//   <dossier_app> contient lib/ (BCL + CoreLib) et l'assembly à lancer.
//   Le log est écrit sur stdout et dans <dossier_app>/log.txt.
//
// Sur la Vita : dossier d'app ux0:data/pkprobe (D8), assembly et arguments
// lus dans ux0:data/pkprobe/app.txt (une ligne, « Hello.dll » par défaut).
// Mono tourne dans un pthread à pile de 8 Mo. Le log va dans log.txt et
// sur sceClibPrintf.

#include <mono/jit/jit.h>
#include <mono/jit/mono-private-unstable.h>
#include <mono/metadata/appdomain.h>
#include <mono/metadata/assembly.h>
#include <mono/metadata/class.h>
#include <mono/metadata/exception.h>
#include <mono/metadata/loader.h>
#include <mono/metadata/object.h>
#include <mono/utils/mono-logger.h>

#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "pinvoke.h"
#include "dllpack.h"
#include "entrees.h"
#include "veille.h"
#include "chauffe.h"
#include "jitnote.h"
#include "dllpreload.h"
#include "son.h"
#include "complet.h"
#include "echantillons.h"
#include <fcntl.h>
#include <pthread.h>
#ifdef PKPROBE_HAVE_AOT
extern const char probe_aot_cle[]; // idem
int probe_aot_register (void); // aot_modules.c, généré par tools/build-aot.sh
#endif
#ifdef PKPROBE_HAVE_SKIA
#include "skia_bench.h"
#endif
#ifdef __GLIBC__
#include <malloc.h>
#endif
#ifdef __vita__
static void tls_probe (void);
size_t mono_vita_gros_octets (void); // patches/runtime/0035
#endif
#ifdef PKPROBE_HAVE_SKIA_GPU
#include "gpu.h"
#endif

#ifdef __vita__
#include <malloc.h>
#include <sys/stat.h>
#include <psp2/appmgr.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <vita2d.h>
#include "vita_shim.h"

#ifdef PKPROBE_HAVE_SKIA_GPU
// U2 : le pilote GLES2 (PVR_PSP2) prend environ 76 Mo à la création de la
// fenêtre, plus le tas de la libc de Sony, qu'il utilise. Mêmes valeurs que
// love-vita (K9 : 38 Mo libres ensuite). G4 tenait en 80 Mo de processus.
#ifdef PKPROBE_HAVE_AOT
// AOT et GPU ensemble (budget de 365 Mo, D29) : l'écran de PKForge demande
// environ 130 Mo une fois ses écrans ouverts, dont 48 de .dll décompressées
// (run 47, D33). À 144 Mo, sgen ne trouvait plus de bloc de 1 Mo aligné et une
// modification a échoué, avec 42 Mo libres hors du tas. À 168 Mo, la mémoire
// a encore manqué une fois au run 61 : les 32 Mo de plus viennent du tas de la
// libc de Sony, qui n'est plus réservé d'avance (D49). Puis 184 au lieu de 200 : les gros
// objets du GC vont dans des blocs du noyau, hors de ce tas (D61).
int _newlib_heap_size_user = 184 * 1024 * 1024;
#else
int _newlib_heap_size_user = 128 * 1024 * 1024;
#endif
// Tas de la libc de Sony, dont se sert le pilote (D49) : 64 Mo au plus, pris au
// fur et à mesure. Lus par le système au chargement de l'eboot (run 62).
unsigned int sceLibcHeapSize = 64 * 1024 * 1024;
unsigned int sceLibcHeapInitialSize = 8 * 1024 * 1024;
unsigned int sceLibcHeapExtendedAlloc = 1;
#elif defined(PKPROBE_HAVE_AOT)
// Le code AOT prend 45 Mo dans l'eboot, sur 256 Mo en tout (365 avec le
// budget étendu, D29). PkProbe tient en
// 75 Mo de processus (run 35b), le tas peut donc baisser (D26).
int _newlib_heap_size_user = 128 * 1024 * 1024;
#else
// Tas newlib (PLAN.md, phase 3) : 192 Mo pour commencer, ajusté avec G1b.
int _newlib_heap_size_user = 192 * 1024 * 1024;
#endif

#define VITA_APP_DIR "ux0:data/pkprobe"
#define VITA_MONO_STACK (8 * 1024 * 1024)
#endif

// ---------------------------------------------------------------------------
// Logs (D6). Sur Vita : sceClibPrintf + UDP + fichier. En G0 : stdout + fichier.

static FILE *g_log_file;

double
now_ms (void)
{
	struct timespec ts;
	clock_gettime (CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static double g_t0;

// Écriture de log.txt par un fil à part (D44) : sur la Vita, une ligne coûte
// environ 5 ms (écriture et fflush), et chaque ouverture de fenêtre en logue
// plusieurs. Le fil écrit dès qu'une ligne arrive : un crash n'emporte que ce
// qui était en cours d'écriture, et cela reste lisible dans le dump (g_log).
static struct {
	pthread_mutex_t lock;
	pthread_cond_t more, done;
	char text[32 * 1024];
	size_t start, len;
	int started, writing;
} g_log = { PTHREAD_MUTEX_INITIALIZER, PTHREAD_COND_INITIALIZER, PTHREAD_COND_INITIALIZER, { 0 }, 0, 0, 0, 0 };

static void *
log_thread (void *arg)
{
	(void) arg;
	static char out[4096];
	pthread_mutex_lock (&g_log.lock);
	for (;;) {
		while (!g_log.len)
			pthread_cond_wait (&g_log.more, &g_log.lock);
		size_t n = sizeof (g_log.text) - g_log.start;
		if (n > g_log.len)
			n = g_log.len;
		if (n > sizeof (out))
			n = sizeof (out);
		memcpy (out, g_log.text + g_log.start, n);
		g_log.start = (g_log.start + n) % sizeof (g_log.text);
		g_log.len -= n;
		g_log.writing = 1;
		pthread_mutex_unlock (&g_log.lock);
		fwrite (out, 1, n, g_log_file);
		fflush (g_log_file);
		pthread_mutex_lock (&g_log.lock);
		g_log.writing = 0;
		pthread_cond_broadcast (&g_log.done);
	}
	return NULL;
}

static void
log_queue (const char *line, size_t n)
{
	pthread_mutex_lock (&g_log.lock);
	if (!g_log.started) {
		pthread_t t;
		g_log.started = pthread_create (&t, NULL, log_thread, NULL) == 0 ? 1 : -1;
		if (g_log.started == 1)
			pthread_detach (t);
	}
	if (g_log.started < 0) { // pas de fil : comme avant
		fwrite (line, 1, n, g_log_file);
		fflush (g_log_file);
	} else {
		// File pleine : on attend, aucune ligne n'est perdue.
		while (sizeof (g_log.text) - g_log.len < n)
			pthread_cond_wait (&g_log.done, &g_log.lock);
		for (size_t i = 0; i < n; i++)
			g_log.text[(g_log.start + g_log.len + i) % sizeof (g_log.text)] = line[i];
		g_log.len += n;
		pthread_cond_signal (&g_log.more);
	}
	pthread_mutex_unlock (&g_log.lock);
}

// Attend que tout soit dans log.txt : avant une sortie, et après une erreur.
static void
probe_log_flush (void)
{
	pthread_mutex_lock (&g_log.lock);
	while (g_log.started == 1 && (g_log.len || g_log.writing))
		pthread_cond_wait (&g_log.done, &g_log.lock);
	pthread_mutex_unlock (&g_log.lock);
}

void
probe_log (const char *fmt, ...)
{
	char buf[2048];
	va_list ap;
	va_start (ap, fmt);
	vsnprintf (buf, sizeof (buf), fmt, ap);
	va_end (ap);
	double t = now_ms () - g_t0;
#ifdef __vita__
	// %f passe bien dans le printf de newlib, contrairement à %zu (PROGRESS.md).
	sceClibPrintf ("[pkprobe %9.1f] %s\n", t, buf);
#else
	printf ("[%9.1f] %s\n", t, buf);
	fflush (stdout);
#endif
	if (g_log_file) {
		char line[sizeof (buf) + 32];
		int n = snprintf (line, sizeof (line), "[%9.1f] %s\n", t, buf);
		log_queue (line, n);
		// Une erreur peut précéder un crash : elle va dans le fichier tout de suite.
		if (strstr (buf, "ERREUR") || !strncmp (buf, "EXCEPTION", 9))
			probe_log_flush ();
	}
}

// Mémoire libre à une étape du démarrage (D29). La Vita compte à part la
// mémoire principale (code, tas, piles), la CDRAM et le PHYCONT, et le budget
// d'une app dépend de l'ATTRIBUTE2 de son param.sfo. En G0 : rien.
void
probe_mem_log (const char *step)
{
#ifdef __vita__
	static int budget_logged;
	if (!budget_logged) {
		budget_logged = 1;
		SceAppMgrBudgetInfo b;
		memset (&b, 0, sizeof (b));
		b.size = sizeof (b);
		int rv = sceAppMgrGetBudgetInfo (&b);
		probe_log ("memoire : budget (0x%x) principale %u Mo, supplement %s %u Mo, CDRAM %u Mo, PHYCONT %u Mo", (unsigned) rv,
			b.total_user_rw_mem >> 20, b.extra_mem_allowed ? "oui" : "non", b.total_extra_mem >> 20,
			b.total_cdram_mem >> 20, b.total_phycont_mem >> 20);
	}
	SceKernelFreeMemorySizeInfo info;
	memset (&info, 0, sizeof (info));
	info.size = sizeof (info);
	int rv = sceKernelGetFreeMemorySize (&info);
	if (rv != 0)
		probe_log ("memoire : ERREUR, sceKernelGetFreeMemorySize -> 0x%x (%s)", (unsigned) rv, step);
	else
		probe_log ("memoire : libre principale %.1f Mo, CDRAM %.1f Mo, PHYCONT %.1f Mo (%s)", info.size_user / 1048576.0,
			info.size_cdram / 1048576.0, info.size_phycont / 1048576.0, step);
	// Un tas morcelé refuse un gros bloc alors qu'il reste de la place (run 69) : le plus
	// grand bloc qu'on y trouve, à 64 Ko près. malloc ne touche pas aux pages, c'est rapide.
	size_t tient = 0;
	for (size_t pas = 128u << 20; pas >= 64u << 10; pas >>= 1) {
		void *volatile bloc = malloc (tient + pas); // volatile : sinon GCC retire malloc et free (run 71)
		if (bloc) {
			tient += pas;
			free (bloc);
		}
	}
	struct mallinfo mi = mallinfo ();
	probe_log ("memoire : tas de l'app %u Mo utilises, %u Mo libres en morceaux, plus grand bloc %u Ko ; gros objets hors du tas %u Ko", (unsigned) mi.uordblks >> 20,
		(unsigned) mi.fordblks >> 20, (unsigned) (tient >> 10), (unsigned) (mono_vita_gros_octets () >> 10));
#ifdef PKPROBE_HAVE_SKIA_GPU
	gpu_libc_log ();
#endif
#else
	(void) step;
#endif
}

static void
mono_log_cb (const char *domain, const char *level, const char *message, mono_bool fatal, void *user_data)
{
	probe_log ("mono[%s:%s] %s", domain ? domain : "-", level ? level : "-", message);
	if (fatal || (level && (!strcmp (level, "error") || !strcmp (level, "critical"))))
		probe_log_flush ();
	if (fatal)
		abort ();
}

// ---------------------------------------------------------------------------
// Lance Main. Sur ARM, d8 à d15 doivent survivre à un appel (AAPCS) : le code C
// compilé en -O2 y garde des valeurs, et le run 38 a montré un « temps total »
// faux après des exceptions managées. On vérifie donc, à chaque lancement.
static int
exec_checked (MonoDomain *domain, MonoAssembly *assembly, int argc, char **argv)
{
#ifdef __arm__
	uint64_t want[8], got[8];
	int bad = 0;
	for (int i = 0; i < 8; i++)
		want[i] = 0x4000000000000000ull + 0x0101010101ull * (i + 1);
	__asm__ volatile ("vldmia %0, {d8-d15}" : : "r" (want) : "d8", "d9", "d10", "d11", "d12", "d13", "d14", "d15", "memory");
	int rv = mono_jit_exec (domain, assembly, argc, argv);
	__asm__ volatile ("vstmia %0, {d8-d15}" : : "r" (got) : "d8", "d9", "d10", "d11", "d12", "d13", "d14", "d15", "memory");
	for (int i = 0; i < 8; i++)
		if (want[i] != got[i])
			bad |= 1 << i;
	if (bad)
		probe_log ("ERREUR : registres d8-d15 non preserves par le code manage (masque 0x%02x)", bad);
	return rv;
#else
	return mono_jit_exec (domain, assembly, argc, argv);
#endif
}

// ---------------------------------------------------------------------------
// .dll compressées (D28).

static struct { int files, preloaded; size_t packed, raw; double ms; } g_unpacked;

// Signature de mono_file_map_set_unpacker (patch 0024).
static void *
unpack_dll (const char *name, int fd, size_t file_length, size_t *length)
{
	double t = now_ms ();
	dllpack_error = NULL;
	// PKPROBE_PRELOAD_OUT=<fichier> (tools/g0-arm.sh profile) : note les .dll
	// ouvertes, dans l'ordre, pour <App>.preload.
	const char *record = getenv ("PKPROBE_PRELOAD_OUT");
	FILE *f = record ? fopen (record, "a") : NULL;
	if (f) {
		const char *base = strrchr (name, '/');
		int lib = base && base - name >= 3 && strncmp (base - 3, "lib", 3) == 0;
		fprintf (f, "%s%s\n", lib ? "lib/" : "", base ? base + 1 : name);
		fclose (f);
	}
	void *data = dllpreload_take (name, length);
	if (data)
		g_unpacked.preloaded++;
	else
		data = dllpack_read (fd, file_length, length);
	if (dllpack_error)
		probe_log ("ERREUR : .dll compressee illisible (%s, %u octets)", dllpack_error, (unsigned) file_length);
	if (data) {
		g_unpacked.files++;
		g_unpacked.packed += file_length;
		g_unpacked.raw += *length;
		g_unpacked.ms += now_ms () - t;
	}
	return data;
}

static void
log_unpacked (void)
{
	// ms : temps passé par Mono à lire ou à attendre une .dll.
	probe_log (".dll compressees : %d lues, dont %d prechargees (%d en trop), %u Ko -> %u Ko (%u Ko hors du tas), en %.0f ms", g_unpacked.files,
		g_unpacked.preloaded, dllpreload_unused (), (unsigned) (g_unpacked.packed / 1024), (unsigned) (g_unpacked.raw / 1024), (unsigned) (dllpreload_arena_used () / 1024), g_unpacked.ms);
}

// PKPROBE_IO_BENCH=<.dll compressée> : débit de lecture brut selon le tampon,
// puis lecture et décompression. Deux passes, pour voir un éventuel cache.
static void
io_bench (const char *path)
{
	static const struct { const char *name; size_t align, chunk; } modes[] = {
		{ "d'un bloc, malloc", 0, 0 }, { "d'un bloc, aligne 64", 64, 0 },
		{ "par 64 Ko, aligne 64", 64, 64 * 1024 }, { "par 1 Mo, aligne 64", 64, 1024 * 1024 } };
	int fd = open (path, O_RDONLY);
	if (fd < 0) {
		probe_log ("io : %s illisible", path);
		return;
	}
	size_t size = (size_t) lseek (fd, 0, SEEK_END), length = 0;
	for (int pass = 1; pass <= 2; pass++) {
		for (size_t m = 0; m < sizeof (modes) / sizeof (modes[0]); m++) {
			char *mem = malloc (size + 64);
			if (!mem)
				break;
			// Sans alignement : décalé exprès de 8 octets.
			char *buf = (char *) (((uintptr_t) mem + 63) & ~(uintptr_t) 63) + (modes[m].align ? 0 : -8);
			if (buf < mem)
				buf += 64;
			size_t chunk = modes[m].chunk ? modes[m].chunk : size, done = 0;
			lseek (fd, 0, SEEK_SET);
			double t = now_ms ();
			while (done < size) {
				ssize_t r = read (fd, buf + done, size - done < chunk ? size - done : chunk);
				if (r <= 0)
					break;
				done += (size_t) r;
			}
			double ms = now_ms () - t;
			probe_log ("io %d : %s : %u Ko en %.0f ms, %.1f Mo/s", pass, modes[m].name, (unsigned) (done / 1024), ms, done / ms / 1000);
			free (mem);
		}
		lseek (fd, 0, SEEK_SET);
		double t = now_ms ();
		void *data = dllpack_read (fd, size, &length);
		probe_log ("io %d : lecture et LZ4 : %u Ko en %.0f ms", pass, (unsigned) ((data ? length : 0) / 1024), now_ms () - t);
		free (data);
	}
	close (fd);
}

// ---------------------------------------------------------------------------
// Internal calls exposés au code managé (classe PkProbe.Native).

static void
icall_log (MonoString *msg)
{
	char *s = mono_string_to_utf8 (msg);
	probe_log ("%s", s);
	mono_free (s);
}

// Essai de fiabilité : morcelle le tas exprès, comme une longue partie (run 72). Remplit la
// place libre de blocs de <ko> Ko puis en rend un sur deux ; 0 rend le reste. Renvoie les blocs gardés.
static int32_t
icall_morceler (int32_t ko)
{
	static void *blocs[256];
	static int n;
	if (ko <= 0) {
		for (int i = 0; i < n; i++)
			free (blocs[i]);
		n = 0;
		return 0;
	}
#ifdef __vita__
	while (n < 256 && (blocs[n] = malloc ((size_t) ko << 10)))
		n++;
	for (int i = 0; i < n; i += 2) {
		free (blocs[i]);
		blocs[i] = NULL;
	}
	probe_mem_log ("tas morcele expres");
#endif
	return n / 2;
}

// Mémoire utilisée par le processus, en octets. En G0, RSS, ou avec
// PKPROBE_MALLOC_STATS=1 ce que la Vita compterait : malloc et tas managé.
static int64_t
icall_system_memory_used (void)
{
#ifdef __vita__
	// Octets alloués dans le tas newlib (tout passe par malloc sur la Vita,
	// sauf l'arène de code VM de 8 Mo, D17).
	struct mallinfo mi = mallinfo ();
	return (int64_t) mi.uordblks + (int64_t) mono_vita_gros_octets ();
#else
#ifdef __GLIBC__
	if (getenv ("PKPROBE_MALLOC_STATS")) {
		struct mallinfo2 mi = mallinfo2 ();
		extern int64_t mono_gc_get_heap_size (void);
		return (int64_t) (mi.uordblks + mi.hblkhd) + mono_gc_get_heap_size ();
	}
#endif
	long pages = 0, resident = 0;
	FILE *f = fopen ("/proc/self/statm", "r");
	if (!f)
		return -1; // macOS : pas de /proc, TODO task_info
	if (fscanf (f, "%ld %ld", &pages, &resident) != 2)
		resident = -1;
	fclose (f);
	return resident < 0 ? -1 : (int64_t) resident * sysconf (_SC_PAGESIZE);
#endif
}

static double
icall_uptime_ms (void)
{
	return now_ms () - g_t0;
}

// U1 (SkiaProbe) : une image RGBA 8888 peinte par Skia, affichée telle quelle.
// Vita : copiée dans une texture vita2d (ABGR dans la nomenclature GXM, soit
// R, G, B, A en mémoire), dessinée plein écran, sans attente de vsync pour
// mesurer le vrai débit. vita2d est initialisé à la première image seulement :
// les autres apps n'ouvrent pas l'affichage. G0 : rien.
// U2 : GLES2 pour SkiaSharp (GRContext.CreateGl). 0 si le contexte est
// courant dans ce thread ; -1 sans build GPU, sans PKPROBE_GPU=1, ou en échec.
static int32_t
icall_gpu_init (void)
{
#ifdef PKPROBE_HAVE_SKIA_GPU
	if (getenv ("PKPROBE_GPU"))
		return gpu_init ();
#endif
	return -1;
}

// Logue les compteurs GL pour <frames> images et les remet à zéro (run 18).
static void
icall_gpu_stats (int32_t frames)
{
#ifdef PKPROBE_HAVE_SKIA_GPU
	gpu_stats_log ("managé", frames);
#else
	(void) frames;
#endif
	probe_mem_log ("mesure");
}

// Toiles sans texture (host/enregistre.c) : canvas NULL termine et rend le nombre de calques.
static int32_t
icall_record (void *surface, void *canvas)
{
#ifdef PKPROBE_HAVE_SKIA
	if (!canvas)
		return record_end ();
	record_begin (surface, canvas);
#endif
	return 0;
}

// MonoJitStats (mini-runtime.h) : methods_compiled, puis methods_aot, deux gint32 en tête.
extern int mono_jit_stats [];

static int
icall_jit_count (void)
{
	return mono_jit_stats [0];
}

// 1 : prépare les méthodes de la liste ; 0 : range ce que ce lancement a appris, 2 : et attend (D47).
static void
icall_chauffer (int32_t quoi)
{
#ifdef PKPROBE_HAVE_AOT
	if (!getenv ("PKPROBE_AOT"))
		return;
	if (quoi == 1)
		chauffe_start ();
	else
		chauffe_save (quoi == 2);
	if (quoi == 2)
		jitnote_save (); // en jeu, le fil de chauffe_save s'en charge
#else
	(void) quoi;
#endif
}

static uint32_t
icall_gpu_copy_screen (int32_t w, int32_t h)
{
#ifdef PKPROBE_HAVE_SKIA_GPU
	return gpu_copy_screen (w, h);
#else
	(void) w; (void) h;
	return 0;
#endif
}

// Affiche l'image GPU et rend le temps du swap en ms.
static double
icall_gpu_swap (void)
{
	double t = now_ms ();
#ifdef PKPROBE_HAVE_SKIA_GPU
	gpu_swap ();
#endif
	return now_ms () - t;
}

static double
icall_present (void *pixels, int32_t width, int32_t height, int32_t row_bytes)
{
	double t = now_ms ();
#ifdef __vita__
	static vita2d_texture *tex;
	static int tw, th;
	if (!pixels || width <= 0 || height <= 0)
		return 0;
	if (!tex) {
		vita2d_init ();
		vita2d_set_clear_color (RGBA8 (0, 0, 0, 255));
		vita2d_set_vblank_wait (0);
		tex = vita2d_create_empty_texture_format (width, height, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
		if (!tex) {
			probe_log ("ERREUR : vita2d_create_empty_texture_format a echoue (%dx%d)", width, height);
			return -1;
		}
		tw = width;
		th = height;
		probe_log ("affichage : vita2d, texture %dx%d", tw, th);
	}
	if (width != tw || height != th)
		return -1;
	uint8_t *dst = vita2d_texture_get_datap (tex);
	unsigned stride = vita2d_texture_get_stride (tex);
	for (int y = 0; y < height; y++)
		memcpy (dst + (size_t) y * stride, (const uint8_t *) pixels + (size_t) y * row_bytes, (size_t) width * 4);
	vita2d_start_drawing ();
	vita2d_clear_screen ();
	vita2d_draw_texture (tex, 0, 0);
	vita2d_end_drawing ();
	vita2d_swap_buffers ();
#else
	(void) pixels; (void) width; (void) height; (void) row_bytes;
#endif
	return now_ms () - t;
}

// ---------------------------------------------------------------------------
// liblog : System.Private.CoreLib du pack android appelle __android_log_print
// (PHASE0.md, étape 2). On le redirige vers le log de l'hôte.

int
probe_android_log_print (int prio, const char *tag, const char *fmt, ...)
{
	char buf[1024];
	va_list ap;
	va_start (ap, fmt);
	vsnprintf (buf, sizeof (buf), fmt ? fmt : "", ap);
	va_end (ap);
	probe_log ("logcat[%d/%s] %s", prio, tag ? tag : "-", buf);
	return 1;
}

// ---------------------------------------------------------------------------
// G0 : la Vita n'a pas de signaux POSIX asynchrones. Après l'init de Mono, on
// remplace ses handlers par un handler qui signale bruyamment toute
// dépendance à un signal, puis quitte. Si la batterie passe avec ce garde,
// le runtime ne compte pas sur les signaux dans cette config.

#ifndef __vita__
static void
signal_guard (int sig)
{
	char msg[96];
	int n = snprintf (msg, sizeof (msg), "FATAL signal %d recu : la Vita n'a pas de signaux\n", sig);
	write (2, msg, n);
	if (g_log_file) {
		fputs (msg, g_log_file);
		fflush (g_log_file);
	}
	_exit (128 + sig);
}

static void
install_signal_guard (void)
{
	const int sigs[] = { SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGXCPU, SIGUSR1, SIGUSR2,
#ifdef SIGPWR
		SIGPWR,
#endif
	};
	for (size_t i = 0; i < sizeof (sigs) / sizeof (sigs[0]); i++) {
		// JIT en G0 (x64) : idiv lève SIGFPE sur une division par zéro, que
		// Mono traduit en DivideByZeroException. Sur ARM32 (Vita), le JIT fait
		// ce test lui-même (MONO_ARCH_NEED_DIV_CHECK, pas de division
		// matérielle) : laisser SIGFPE à Mono ne masque donc rien (D25).
		if (sigs[i] == SIGFPE && (getenv ("PKPROBE_JIT") || getenv ("PKPROBE_AOT")))
			continue;
		struct sigaction sa;
		memset (&sa, 0, sizeof (sa));
		sa.sa_handler = signal_guard;
		sigaction (sigs[i], &sa, NULL);
	}
}
#endif

// ---------------------------------------------------------------------------
// TRUSTED_PLATFORM_ASSEMBLIES : chemins relatifs (D8), car ':' est le
// séparateur de la liste et les chemins Vita contiennent « ux0: ».

static size_t
tpa_add (char **tpa, size_t *cap, size_t len, const char *libdir, const char *name)
{
	size_t need = strlen (libdir) + strlen (name) + 3;
	if (len + need >= *cap)
		*tpa = realloc (*tpa, *cap *= 2);
	return len + (size_t) sprintf (*tpa + len, "%s%s/%s", len ? ":" : "", libdir, name);
}

static char *
build_tpa (const char *libdir, const char *app_dll)
{
	size_t cap = 1 << 16, len = 0;
	char *tpa = malloc (cap);
	tpa[0] = 0;
	int count = 0;
	// lib.txt : noms des .dll de lib/, écrit par tools/build-host.sh. Lister
	// le dossier prend 1,2 s sur la console (run 40).
	const char *from = "lib.txt";
	FILE *list = fopen (from, "r");
	if (list) {
		char name[256];
		while (fgets (name, sizeof (name), list)) {
			name[strcspn (name, "\r\n")] = 0;
			if (!name[0])
				continue;
			len = tpa_add (&tpa, &cap, len, libdir, name);
			count++;
		}
		fclose (list);
	}
	if (count == 0) {
		from = "listage du dossier";
		DIR *d = opendir (libdir);
		if (!d) {
			probe_log ("ERREUR : impossible d'ouvrir %s (%s)", libdir, strerror (errno));
			exit (1);
		}
		struct dirent *e;
		while ((e = readdir (d))) {
			size_t n = strlen (e->d_name);
			if (n < 5 || strcmp (e->d_name + n - 4, ".dll"))
				continue;
			len = tpa_add (&tpa, &cap, len, libdir, e->d_name);
			count++;
		}
		closedir (d);
	}
	if (len + strlen (app_dll) + 2 >= cap)
		tpa = realloc (tpa, cap + strlen (app_dll) + 2);
	sprintf (tpa + len, ":%s", app_dll);
	probe_log ("TPA : %d assemblies dans %s/ (%s) + %s", count, libdir, from, app_dll);
	return tpa;
}

static void
unhandled_exception (MonoObject *exc, void *user_data)
{
	MonoClass *klass = mono_object_get_class (exc);
	MonoString *str = mono_object_to_string (exc, NULL);
	char *s = str ? mono_string_to_utf8 (str) : NULL;
	probe_log ("EXCEPTION NON GEREE %s.%s : %s", mono_class_get_namespace (klass), mono_class_get_name (klass), s ? s : "?");
	exit (2);
}

// Fréquence du CPU (U1). La Vita lance les homebrews à 333 MHz par défaut ;
// PKPROBE_CPU_MHZ=444 dans app.txt la monte (bus et GPU à 222 MHz). En G0 :
// rien. Retourne 1 si la fréquence vient de changer.
static int
cpu_apply (void)
{
#ifdef __vita__
	static int done;
	const char *mhz = getenv ("PKPROBE_CPU_MHZ");
	if (!mhz || done)
		return 0;
	done = 1;
	int before = scePowerGetArmClockFrequency ();
	int rv = scePowerSetArmClockFrequency (atoi (mhz));
	scePowerSetBusClockFrequency (222);
	scePowerSetGpuClockFrequency (222);
	probe_log ("cpu : %d MHz -> %d MHz (demande %s, retour 0x%x)", before, scePowerGetArmClockFrequency (), mhz, rv);
	return 1;
#else
	return 0;
#endif
}

static const char *
cpu_tag (void)
{
	static char tag[32];
#ifdef __vita__
	snprintf (tag, sizeof (tag), "%d MHz", scePowerGetArmClockFrequency ());
#else
	snprintf (tag, sizeof (tag), "G0");
#endif
	return tag;
}

// Tout le probe : init de Mono, puis Main de l'assembly. argv[1] = dossier
// d'app, argv[2] = assembly, la suite = arguments managés.
static int
probe_run (int argc, char **argv)
{
	if (chdir (argv[1]) != 0) {
		fprintf (stderr, "chdir %s : %s\n", argv[1], strerror (errno));
		return 1;
	}
	g_log_file = fopen ("log.txt", "w");
	const char *app_dll = argv[2];
	probe_log ("pkprobe : demarrage, app %s/%s", argv[1], app_dll);
#ifdef PKPROBE_HAVE_SKIA_GPU
	// Le pilote met plus de 2 s à s'ouvrir (run 54) : il commence tout de suite (D46).
	if (getenv ("PKPROBE_GPU"))
		gpu_prepare ();
#endif
	// <App>.preload : .dll à charger d'avance. PKPROBE_NO_PRELOAD=1 pour comparer.
	if (!getenv ("PKPROBE_NO_PRELOAD")) {
		char list[256];
		snprintf (list, sizeof (list), "%.*s.preload", (int) strcspn (app_dll, "."), app_dll);
		int n = dllpreload_start (list);
		if (n > 0)
			probe_log ("prechargement : %d .dll (%s)", n, list);
	}
	probe_mem_log ("demarrage");
#ifdef __vita__
	{
		char cwd[256];
		probe_log ("getcwd = %s", getcwd (cwd, sizeof (cwd)) ? cwd : "(erreur)");
	}
#endif

#ifdef PKPROBE_HAVE_SKIA
	// U1 : PKPROBE_SKIA_BENCH=1 mesure Skia en C pur avant Mono, à la
	// fréquence courante puis, si PKPROBE_CPU_MHZ est donné, à celle-là.
	// U2 : PKPROBE_GPU=1 ouvre le contexte GLES2 (host/gpu.c), et le banc
	// tourne aussi au GPU.
	if (getenv ("PKPROBE_SKIA_BENCH")) {
		int gpu = 0;
#ifdef PKPROBE_HAVE_SKIA_GPU
		gpu = getenv ("PKPROBE_GPU") && gpu_init () == 0;
#endif
		for (int pass = 0; pass < 2; pass++) {
			if (pass == 1 && !cpu_apply ())
				break;
			// PKPROBE_GPU_ONLY=1 : sans le banc CPU, déjà mesuré (runs 13 à 18).
			if (!(gpu && getenv ("PKPROBE_GPU_ONLY")))
				skia_native_bench (now_ms, cpu_tag ());
#ifdef PKPROBE_HAVE_SKIA_GPU
			if (gpu)
				skia_gpu_bench (now_ms, cpu_tag ());
#endif
		}
#ifdef PKPROBE_HAVE_SKIA_GPU
		// Run 19 : coût des envois de texture du pilote, à la dernière fréquence.
		if (gpu) {
			gpu_texbench ();
			gpu_stats_log ("banc textures", 0);
		}
#endif
	}
#endif
	cpu_apply ();
#ifdef PKPROBE_HAVE_SKIA_GPU
	// PKPROBE_GL_DRAWBENCH=1 : coût du premier dessin d'une texture, avant Mono (D32).
	if (getenv ("PKPROBE_GL_DRAWBENCH")) {
		if (gpu_init () != 0)
			return 1;
		gpu_drawbench ();
	}
	// PKPROBE_GL_FBOTEST=1 : combien de textures de rendu le pilote accepte, puis on s'arrête (run 46).
	if (getenv ("PKPROBE_GL_FBOTEST")) {
		if (gpu_init () != 0)
			return 1;
		gpu_fbotest ();
		return 0;
	}
	// PKPROBE_GPU_EARLY=1 : charge le pilote avant Mono, pour une app qui ne
	// dessine pas (PkProbe) : le code de PKForge et le pilote ensemble (D29).
	if (getenv ("PKPROBE_GPU_EARLY") && gpu_init () != 0)
		return 1;
#endif

	// D5 : pas d'ICU, heure en UTC côté natif. L'app, elle, vit à l'heure de la
	// console (D51) : on lui passe l'écart en minutes, été compris.
	setenv ("TZ", "UTC", 1);
#ifdef __vita__
	{
		SceRtcTick utc, local;
		int rv = sceRtcGetCurrentTickUtc (&utc);
		if (rv >= 0)
			rv = sceRtcConvertUtcToLocalTime (&utc, &local);
		if (rv >= 0) {
			long long minutes = ((long long) local.tick - (long long) utc.tick) / 60000000;
			char texte[16];
			snprintf (texte, sizeof (texte), "%d", (int) minutes);
			setenv ("PKPROBE_DECALAGE_MIN", texte, 0);
			probe_log ("heure : locale = UTC %+d minutes", (int) minutes);
		} else
			probe_log ("heure : ERREUR, decalage illisible (0x%x), l'app reste en UTC", (unsigned) rv);
	}
#endif
	// D10 : le GC concurrent est retiré au build, il faut donc choisir le
	// collecteur major non concurrent, sinon sgen s'arrête à l'init (G0).
	// Pas de sweep concurrent non plus (bug n°10 de vita-mono-port).
	setenv ("MONO_GC_PARAMS", "major=marksweep,no-concurrent-sweep", 0);
	// D9 : pas de backtrace gdb ni de rapport de crash détaillé.
	setenv ("MONO_DEBUG", "no-gdb-backtrace", 0);
	// D63 : un fil de travail au repos peut garder sur sa pile d'anciennes copies
	// de la save, que le GC croit utiles. Il s'arrête après 1 s au lieu de 20.
	setenv ("DOTNET_ThreadPool_ThreadTimeoutMs", "1000", 0);

	char *tpa = build_tpa ("lib", app_dll);
	char pinvoke_ptr[32];
	snprintf (pinvoke_ptr, sizeof (pinvoke_ptr), "%p", (void *) probe_pinvoke_override);

	const char *keys[] = {
		"TRUSTED_PLATFORM_ASSEMBLIES",
		"APP_PATHS",
		"APP_CONTEXT_BASE_DIRECTORY",
		"RUNTIME_IDENTIFIER",
		"System.Globalization.Invariant",
		"System.Diagnostics.Tracing.EventSource.IsSupported",
		"System.Runtime.CompilerServices.RuntimeFeature.IsDynamicCodeSupported",
		"PINVOKE_OVERRIDE",
		"PKPROBE_PLATFORM",
		"PKPROBE_EXEC",
	};
	const char *values[] = {
		tpa,
		".",
		"./",
		"vita-arm", // purement informatif pour le code managé
		"true",
		// D11 : pas d'EventPipe dans cette config. Sans ce switch, le premier
		// ArrayPool.Rent lève une NullReferenceException (G0, voir PHASE0.md).
		"false",
		// D43 : pas de code fabriqué à l'exécution. System.Text.Json et l'injection
		// de dépendances en écrivaient, et le JIT compilait chaque morceau.
		getenv ("PKPROBE_DYNAMIC_CODE") ? "true" : "false",
		pinvoke_ptr,
		// Lu par le code managé (AppContext.GetData) pour les tests qui
		// dépendent de la plateforme, ex. les verrous simulés sur la Vita.
#ifdef __vita__
		"vita",
#else
		"dev",
#endif
		// Mode d'exécution (G4 : interpréteur, ou JIT complet avec PKPROBE_JIT=1).
		getenv ("PKPROBE_AOT") ? "aot" : getenv ("PKPROBE_JIT") ? "jit" : "interp",
	};
	// D28 : .dll compressées par tools/pack-dll.sh, si l'app en a.
	extern void mono_file_map_set_unpacker (void *(*unpack) (const char *name, int fd, size_t file_length, size_t *length));
	mono_file_map_set_unpacker (unpack_dll);
	extern void mono_file_map_set_allocator (void *(*alloc) (size_t), void (*release) (void *));
	mono_file_map_set_allocator (malloc, dllpreload_release);
	if (getenv ("PKPROBE_IO_BENCH"))
		io_bench (getenv ("PKPROBE_IO_BENCH"));
	int rv = monovm_initialize ((int) (sizeof (keys) / sizeof (keys[0])), keys, values);
	probe_log ("monovm_initialize -> %d", rv);
	if (rv != 0)
		return 1;

	mono_trace_set_log_handler (mono_log_cb, NULL);
	mono_install_unhandled_exception_hook (unhandled_exception, NULL);
	// D9 : pas de chaînage ni de crash reporter.
	mono_set_signal_chaining (0);
	mono_set_crash_chaining (0);

	// D3, option A : le JIT est compilé (pour les trampolines), mais tout le
	// code managé passe par l'interpréteur.
	// PKPROBE_JIT=1 : JIT complet, deuxième point de mesure de G4.
#ifdef __vita__
	tls_probe ();
	probe_log ("semaphores (1 = ok, 0 = signal en trop) : shim %d, VitaSDK %d", vita_sem_check (0), vita_sem_check (1));
#endif
	// PKPROBE_AOT=1 : code compilé d'avance et lié dans l'hôte
	// (tools/build-aot.sh), le JIT prend le reste. PKPROBE_AOT_LOG=1 logue
	// chaque méthode absente de l'image AOT, donc compilée sur place.
	int aot = 0;
	if (getenv ("PKPROBE_AOT")) {
#ifdef PKPROBE_HAVE_AOT
		aot = 1;
#else
		probe_log ("ERREUR : PKPROBE_AOT=1, mais cet hote est construit sans AOT");
		return 1;
#endif
	}
	if (getenv ("PKPROBE_JIT") || aot) {
#ifdef PKPROBE_HAVE_AOT
		if (aot) {
			int n = probe_aot_register ();
			// PKPROBE_CHAUFFE=0 : sans la préparation des méthodes (D47).
			const char *chauffe = getenv ("PKPROBE_CHAUFFE");
			if (!chauffe || strcmp (chauffe, "0"))
				chauffe_open (probe_aot_cle);
			jitnote_start ();
			probe_log ("mode d'execution : AOT (%d modules) et JIT", n);
			// Un seul wrapper pour lancer une méthode depuis le runtime, au lieu d'un par
			// signature et par assembly, tous compilés par le JIT (patch 0029, D46).
			extern int32_t mini_parse_debug_option (const char *option);
			if (!mini_parse_debug_option ("dyn-runtime-invoke"))
				probe_log ("ERREUR : option dyn-runtime-invoke inconnue de Mono");
			if (getenv ("PKPROBE_AOT_LOG")) {
				mono_trace_set_level_string ("debug");
				mono_trace_set_mask_string ("aot");
			}
		} else
#endif
		probe_log ("mode d'execution : JIT");
		// La Vita n'a pas de signaux : le code JIT ne peut pas compter sur un
		// SIGSEGV pour lever NullReferenceException (D25).
		// Sans la seconde option, un module AOT ouvre toutes les .dll qu'il cite :
		// l'app attendait ses 72 .dll (20 Mo) avant Main (D46). PKPROBE_DLL_TOUT=1 : comme avant.
		mono_jit_parse_options (getenv ("PKPROBE_DLL_TOUT") ? 1 : 2, (char *[]) { "--explicit-null-checks", "--aot-lazy-assembly-load" });
	} else {
		probe_log ("mode d'execution : interpreteur");
		mono_jit_set_aot_mode (MONO_AOT_MODE_INTERP_ONLY);
		// PKPROBE_INTERP_OPTS : options de l'interpréteur (ex. « -all », « -inline »),
		// pour isoler un bug d'optimisation.
		const char *iopts = getenv ("PKPROBE_INTERP_OPTS");
		// mono_jit_parse_options ne connaît pas --interp= : on passe par la
		// variable interne de mini-runtime.c (diagnostic seulement).
		if (iopts) {
			extern const char *mono_interp_opts_string;
			mono_interp_opts_string = iopts;
			probe_log ("options interpreteur : %s", iopts);
		}
	}

#ifdef PKPROBE_HAVE_AOT_PROFILER
	// G0-ARM : note chaque méthode compilée par le JIT, pour que l'AOT reprenne
	// ces instances génériques (tools/g0-arm.sh profile).
	const char *profile = getenv ("PKPROBE_AOT_PROFILE");
	if (profile) {
		char desc[512];
		extern void mono_profiler_init_aot (const char *desc);
		snprintf (desc, sizeof (desc), "aot:output=%s,write-at-method=System.Version:get_MajorRevision", profile);
		mono_profiler_init_aot (desc);
	}
#endif

	double t_init = now_ms ();
	MonoDomain *domain = mono_jit_init_version ("pkprobe", "v4.0.30319");
	if (!domain) {
		probe_log ("ERREUR : mono_jit_init_version a echoue");
		return 1;
	}
	probe_log ("G1a: mono_jit_init_version ok en %.1f ms", now_ms () - t_init);
	log_unpacked ();
	probe_mem_log ("apres l'init de Mono");

#ifndef __vita__
	if (!getenv ("PKPROBE_ALLOW_SIGNALS"))
		install_signal_guard ();
#endif

	mono_add_internal_call ("PkProbe.Native::Log", (const void *) icall_log);
	probe_son_register ();
	mono_add_internal_call ("PkProbe.Native::SystemMemoryUsed", (const void *) icall_system_memory_used);
	mono_add_internal_call ("PkProbe.Native::Morceler", (const void *) icall_morceler);
	mono_add_internal_call ("PkProbe.Native::UptimeMs", (const void *) icall_uptime_ms);
	mono_add_internal_call ("PkProbe.Native::Present", (const void *) icall_present);
	mono_add_internal_call ("PkProbe.Native::GpuInit", (const void *) icall_gpu_init);
	mono_add_internal_call ("PkProbe.Native::JitCount", (const void *) icall_jit_count);
	mono_add_internal_call ("PkProbe.Native::GpuCopyScreen", (const void *) icall_gpu_copy_screen);
	mono_add_internal_call ("PkProbe.Native::GpuSwap", (const void *) icall_gpu_swap);
	mono_add_internal_call ("PkProbe.Native::GpuStats", (const void *) icall_gpu_stats);
	mono_add_internal_call ("PkProbe.Native::Chauffer", (const void *) icall_chauffer);
	mono_add_internal_call ("PkProbe.Native::Record", (const void *) icall_record);
	mono_add_internal_call ("PkProbe.Native::Pouls", (const void *) veille_pouls);
	probe_input_register ();

	veille_demarrer ();
	MonoAssembly *assembly = mono_assembly_open (app_dll, NULL);
	if (!assembly) {
		probe_log ("ERREUR : impossible d'ouvrir %s", app_dll);
		return 1;
	}

	// argv managé : argv[0] = l'assembly, puis les arguments restants.
	int margc = argc - 2;
	char **margv = argv + 2;
	if (getenv ("PKPROBE_SAMPLE"))
		echantillons_start (getenv ("PKPROBE_SAMPLE"), g_t0);
	rv = exec_checked (domain, assembly, margc, margv);
	veille_arreter ();
	icall_chauffer (2);
	log_unpacked ();
	probe_log ("Main a retourne %d (temps total %.1f ms)", rv, now_ms () - g_t0);
	probe_mem_log ("fin de Main");
	{
		// En AOT, zéro méthode AOT voudrait dire que les
		// modules sont refusés et que tout est passé par le JIT.
		probe_log ("methodes : %d prises dans l'AOT, %d compilees par le JIT", mono_jit_stats [1], mono_jit_stats [0]);
	}
#ifdef __vita__
	{
		// Arène de code (D17) : en JIT complet, tout le code généré y va.
		extern void mono_vita_jit_stats (size_t *size, size_t *used, size_t *peak);
		size_t size, used, peak;
		mono_vita_jit_stats (&size, &used, &peak);
		probe_log ("arene de code : %u Ko occupes, pic %u Ko, sur %u Ko", (unsigned) (used / 1024), (unsigned) (peak / 1024),
			(unsigned) (size / 1024));
	}
#endif
#ifndef __vita__
	pinvoke_report ();
#endif
#ifdef PKPROBE_HAVE_AOT_PROFILER
	// Le profileur n'écrit son fichier qu'à la compilation d'une méthode
	// convenue : on en prend une que rien n'utilise.
	if (profile) {
		MonoClass *version = mono_class_from_name (mono_get_corlib (), "System", "Version");
		mono_compile_method (mono_class_get_method_from_name (version, "get_MajorRevision", 0));
	}
#endif

	// Sur Vita, mono_jit_cleanup n'est pas fiable (vita-mono-port) : on sort
	// directement après avoir vidé les logs.
	return rv;
}

#ifdef __vita__
typedef struct {
	int argc;
	char **argv;
	int rv;
} VitaRun;

static void *
vita_mono_thread (void *arg)
{
	VitaRun *run = arg;
	run->rv = probe_run (run->argc, run->argv);
	return NULL;
}

// app.txt : « [NOM=valeur…] Assembly.dll arg1 arg2… » sur une ligne. Défaut : Hello.dll.
static int
vita_read_app (char *line, size_t size, char **argv, int max)
{
	int argc = 0;
	FILE *f = fopen (VITA_APP_DIR "/app.txt", "r");
	if (!f || !fgets (line, (int) size, f))
		snprintf (line, size, "Hello.dll");
	if (f)
		fclose (f);
	argv[argc++] = "pkprobe";
	argv[argc++] = VITA_APP_DIR;
	for (char *tok = strtok (line, " \t\r\n"); tok && argc < max - 1; tok = strtok (NULL, " \t\r\n")) {
		// « NOM=valeur » avant l'assembly : variable d'environnement (la Vita
		// n'en a pas), ex. « PKPROBE_JIT=1 PkProbe.dll … » pour G4 en JIT.
		char *eq = strchr (tok, '=');
		if (argc == 2 && eq && eq != tok) {
			*eq = '\0';
			setenv (tok, eq + 1, 1);
			*eq = '=';
			continue;
		}
		argv[argc++] = tok;
	}
	argv[argc] = NULL;
	return argc;
}

#ifdef __vita__
// Run 34 : au run 33, une variable __thread du runtime (emutls) s'est révélée
// partagée entre deux threads. Ce test vérifie emutls entre deux pthreads.
static __thread int tls_probe_var;

static void *
tls_probe_thread (void *arg)
{
	int *out = (int *) arg;
	out[0] = tls_probe_var;                 // attendu : 0 (copie neuve)
	tls_probe_var = 222;
	out[1] = (int) (intptr_t) &tls_probe_var;
	return NULL;
}

static void
tls_probe (void)
{
	int out[2] = { -1, 0 };
	pthread_t t;
	tls_probe_var = 111;
	if (pthread_create (&t, NULL, tls_probe_thread, out) != 0) {
		probe_log ("tls : pthread_create a echoue");
		return;
	}
	pthread_join (t, NULL);
	probe_log ("tls : %s (thread 2 a vu %d au depart, ici %d apres ; adresses %p / 0x%08x)",
		(out[0] == 0 && tls_probe_var == 111) ? "PASS, __thread local" : "FAIL, __thread partage",
		out[0], tls_probe_var, (void *) &tls_probe_var, (unsigned) out[1]);
}
#endif

// Un accès aux fichiers de plus de 100 ms (vita/shim/fs.c). 300 lignes au plus.
static void
acces_lent (const char *quoi, const char *chemin, unsigned ms)
{
	static int n;
	if (__atomic_fetch_add (&n, 1, __ATOMIC_RELAXED) < 300)
		probe_log ("  acces lent%s : %s %u ms, %s", veille_est_ecran () ? " sur le fil de l'ecran" : "", quoi, ms, chemin);
}

// Run 20 : la Vita s'est verrouillée pendant un long run, écran noir et app
// figée. Ce thread empêche la mise en veille et l'extinction de l'écran.
static void *
vita_keep_awake (void *arg)
{
	(void) arg;
	for (;;) {
		sceKernelPowerTick (SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
		sceKernelPowerTick (SCE_KERNEL_POWER_TICK_DISABLE_OLED_OFF);
		sceKernelDelayThread (5 * 1000 * 1000);
	}
	return NULL;
}

int
main (void)
{
	static char line[512];
	static char *argv[32];
	VitaRun run;
	pthread_attr_t attr;
	pthread_t thread;
	SceCtrlData pad;

	g_t0 = now_ms ();
	vita_fs_lent = acces_lent;
	mkdir (VITA_APP_DIR, 0777);
	char message[2048];
	if (!complet_verifier ("app0:fichiers.txt", VITA_APP_DIR, message, sizeof (message))) {
		sceClibPrintf ("[pkprobe] installation incomplete : %s\n", message);
		FILE *f = fopen (VITA_APP_DIR "/log.txt", "w");
		if (f) {
			fprintf (f, "ERREUR : installation incomplete\n%s\n", message);
			fclose (f);
		}
		complet_montrer (message);
		sceKernelExitProcess (3);
	}
	run.argc = vita_read_app (line, sizeof (line), argv, 32);
	run.argv = argv;
	run.rv = -1;
	if (run.argc < 3) {
		sceClibPrintf ("[pkprobe] app.txt vide\n");
		sceKernelExitProcess (1);
	}

	// Pile de 8 Mo : celle du thread principal de la Vita est trop petite
	// pour l'interpréteur (PLAN.md, phase 3).
	pthread_attr_init (&attr);
	pthread_attr_setstacksize (&attr, VITA_MONO_STACK);
	if (pthread_create (&thread, &attr, vita_mono_thread, &run) != 0) {
		sceClibPrintf ("[pkprobe] pthread_create a echoue\n");
		sceKernelExitProcess (1);
	}
	pthread_t awake;
	if (pthread_create (&awake, NULL, vita_keep_awake, NULL) != 0)
		sceClibPrintf ("[pkprobe] thread de veille non cree\n");
	pthread_join (thread, NULL);
	probe_log ("fin : code %d. Appuie sur une touche pour quitter (sortie seule dans 30 s).", run.rv);
	pinvoke_report ();
	probe_log_flush ();
	if (g_log_file)
		fclose (g_log_file);
	g_log_file = NULL;

	// Attendre une touche, pour que Côme lise l'écran, sans bloquer un run
	// lancé à distance par vitacompanion.
	sceCtrlSetSamplingMode (SCE_CTRL_MODE_DIGITAL);
	for (int i = 0; i < 300; i++) {
		memset (&pad, 0, sizeof (pad));
		sceCtrlPeekBufferPositive (0, &pad, 1);
		if (pad.buttons)
			break;
		sceKernelDelayThread (100 * 1000);
	}
	sceKernelExitProcess (run.rv);
	return 0;
}
#else
int
main (int argc, char **argv)
{
	g_t0 = now_ms ();
	if (argc < 3) {
		fprintf (stderr, "usage : %s <dossier_app> <assembly.dll> [args...]\n", argv[0]);
		return 1;
	}
	int rv = probe_run (argc, argv);
	probe_log_flush ();
	if (g_log_file)
		fclose (g_log_file);
	fflush (stdout);
	_exit (rv);
}
#endif
