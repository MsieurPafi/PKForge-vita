/*
 * Eboot « vide » de la phase 1 : il lie Mono (libs statiques Vita) en entier
 * et vérifie ce qui peut l'être sans CoreLib ni assemblies :
 *
 *   1. le lien lui-même (aucun symbole manquant, voir vita-shim/) ;
 *   2. mono_get_runtime_build_info () : le code de Mono s'exécute ;
 *   3. l'arène de code VM (option A) : écrire une fonction Thumb dans une page
 *      MONO_MMAP_EXEC, la synchroniser, l'appeler et lire 42.
 *
 * Le test 3b (appeler le code PENDANT que le domaine VM est ouvert) ne tourne
 * que si ux0:data/pkprobe/vm-open-test existe : s'il plante, on sait que le
 * mode MONO_VITA_JIT_DOMAIN=open est impossible. Il passe en dernier.
 *
 * Phase 2 : p2_native.c appelle System.Native directement (fichiers, horloges,
 * aléa, verrous), avec la table P/Invoke complète liée dans l'eboot.
 *
 * Log : ux0:data/pkprobe/empty.log, et sceClibPrintf (visible dans Vita3K).
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>

#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>

#include <mono/jit/jit.h>

/* API interne de Mono (mono/utils), liée statiquement. */
#define MONO_MMAP_READ    (1 << 0)
#define MONO_MMAP_WRITE   (1 << 1)
#define MONO_MMAP_EXEC    (1 << 2)
#define MONO_MEM_ACCOUNT_CODE 0
void *mono_valloc (void *addr, size_t length, int flags, int type);
int mono_vfree (void *addr, size_t length, int type);
void mono_vita_jit_write_begin (void);
void mono_vita_jit_write_end (void);
void mono_vita_jit_flush (void *addr, size_t size);
void mono_vita_jit_stats (size_t *size, size_t *used, size_t *peak);

/* Tas newlib : comme l'hôte final (PLAN §phase 3). */
int _newlib_heap_size_user = 192 * 1024 * 1024;

#define DATA_DIR "ux0:data/pkprobe"
static FILE *logf;

void
plog (const char *fmt, ...)
{
	char buf [512];
	va_list ap;
	va_start (ap, fmt);
	vsnprintf (buf, sizeof (buf), fmt, ap);
	va_end (ap);
	sceClibPrintf ("[pkprobe-empty] %s\n", buf);
	if (logf) {
		fprintf (logf, "%s\n", buf);
		fflush (logf);
	}
}

static int
file_exists (const char *path)
{
	struct stat st;
	return stat (path, &st) == 0;
}

typedef int (*int_fn) (void);

int p2_run (void);

int
main (int argc, char **argv)
{
	size_t size, used, peak;
	uint16_t *code;
	int_fn fn;
	int r;

	mkdir (DATA_DIR, 0777);
	logf = fopen (DATA_DIR "/empty.log", "w");
	plog ("P1: eboot vide démarré");

	char *info = mono_get_runtime_build_info ();
	plog ("P1: Mono %s", info ? info : "(null)");

	/* Formats de printf de newlib : %zu a fait planter le premier run
	 * console (argument non consommé). Un seul argument par appel, et aucun
	 * %s derrière, pour que ce test ne plante pas lui-même. */
	{
		char b1 [32], b2 [32], b3 [32], b4 [32];
		snprintf (b1, sizeof (b1), "%zu", (size_t)123);
		snprintf (b2, sizeof (b2), "%llu", 12345678901ULL);
		snprintf (b3, sizeof (b3), "%lld", -12345678901LL);
		snprintf (b4, sizeof (b4), "%jd", (intmax_t)-42);
		plog ("P1: printf %%zu=[%s] %%llu=[%s] %%lld=[%s] %%jd=[%s] (attendu 123, 12345678901, -12345678901, -42)", b1, b2, b3, b4);
	}

	/* 3. Fonction Thumb : movs r0, #42 ; bx lr */
	code = (uint16_t *)mono_valloc (NULL, 4096, MONO_MMAP_READ | MONO_MMAP_WRITE | MONO_MMAP_EXEC, MONO_MEM_ACCOUNT_CODE);
	if (!code) {
		plog ("P1: ECHEC mono_valloc(EXEC)");
		goto out;
	}
	mono_vita_jit_write_begin ();
	code [0] = 0x202A;
	code [1] = 0x4770;
	mono_vita_jit_write_end ();
	mono_vita_jit_flush (code, 4);
	fn = (int_fn)((uintptr_t)code | 1);
	r = fn ();
	plog ("P1: code VM (domaine fermé) -> %d %s", r, r == 42 ? "OK" : "ECHEC");

	/* Réécriture au même endroit : la synchro d'I-cache doit voir 7. */
	mono_vita_jit_write_begin ();
	code [0] = 0x2007; /* movs r0, #7 */
	mono_vita_jit_write_end ();
	mono_vita_jit_flush (code, 4);
	r = fn ();
	plog ("P1: code VM réécrit -> %d %s", r, r == 7 ? "OK" : "ECHEC (I-cache non synchronisée)");

	mono_vita_jit_stats (&size, &used, &peak);
	plog ("P1: arène %u Ko, occupée %u Ko, pic %u Ko", (unsigned)(size / 1024), (unsigned)(used / 1024), (unsigned)(peak / 1024));

	if (file_exists (DATA_DIR "/vm-open-test")) {
		plog ("P1: test 3b, appel avec le domaine VM ouvert (peut planter)...");
		mono_vita_jit_write_begin ();
		r = fn ();
		mono_vita_jit_write_end ();
		plog ("P1: appel domaine ouvert -> %d : MONO_VITA_JIT_DOMAIN=open est possible", r);
	}
	mono_vfree (code, 4096, MONO_MEM_ACCOUNT_CODE);
	plog ("P1: OK");

	p2_run ();

out:
	if (logf)
		fclose (logf);
	sceKernelDelayThread (3 * 1000 * 1000);
	sceKernelExitProcess (0);
	return 0;
}
