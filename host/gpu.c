// U2 : contexte OpenGL ES 2 par EGL, pour Skia Ganesh.
//
// Vita : PVR_PSP2 v3.9 (tools/fetch-pvr.sh, D24). Séquence de chargement
// reprise de SDL2 (src/video/vita/SDL_vitagles_pvr.c), comme love-vita, mais
// chaque retour est vérifié et logué : un module absent se voit ici, et pas
// plus loin en erreur EGL. Les modules sont cherchés dans le dossier d'app
// (ux0:data/pkprobe/module, envoyé par tools/deploy.sh), puis dans app0:module.
// La fenêtre est une Psp2NativeWindow 960×544 à deux tampons, comme SDL.
//
// G0 : Mesa, plateforme « surfaceless » et un pbuffer de la même taille.
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>

#ifdef __vita__
#define __psp2__ 1 // eglplatform.h de PVR : types natifs de la Vita
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/sysmem.h>
#include <gpu_es4/psp2_pvr_hint.h>
#endif
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>

#include "gpu.h"
#include "shaders.h"

void probe_log (const char *fmt, ...);

void probe_mem_log (const char *step); // main.c
double now_ms (void);

static int shadow_on (void);

static EGLDisplay g_dpy = EGL_NO_DISPLAY;
static EGLSurface g_surf = EGL_NO_SURFACE;
static int g_state; // 0 rien, 1 prêt, -1 échec

#ifdef __vita__
static Psp2NativeWindow g_win;

// eglGetProcAddress, enveloppé à l'édition de liens (--wrap) : Skia lui
// demande les fonctions des extensions. L'EGL 1.4 d'IMG n'en rend qu'une
// partie, et Ganesh refuse alors tout le contexte (run 14). On prend d'abord
// la table statique du stub, puis le vrai eglGetProcAddress. Chaque nom
// introuvable des deux côtés est logué une fois ; ceux que seule la table
// fournit aussi, pour le diagnostic.
void *__real_eglGetProcAddress (const char *name);

void *
__wrap_eglGetProcAddress (const char *name)
{
	void *real = __real_eglGetProcAddress (name);
	for (const GpuGlEntry *e = probe_gl_table; e->name; e++) {
		if (strcmp (e->name, name) == 0) {
			if (!real)
				probe_log ("gpu : %s absent d'eglGetProcAddress, pris dans la table statique", name);
			return e->fn;
		}
	}
	if (!real)
		probe_log ("gpu : %s introuvable (eglGetProcAddress et table)", name);
	return real;
}

static int
load_module (const char *path)
{
	int status = 0;
	SceUID id = sceKernelLoadStartModule (path, 0, NULL, 0, NULL, &status);
	probe_log ("gpu : module %s -> 0x%08x (status %d)", path, (unsigned) id, status);
	return id < 0 ? -1 : 0;
}

// Tas de la libc de Sony (D49, main.c). Il se règle avant de charger la libc :
// PKPROBE_TAS_SONY=32 revient à un tas fixe de 32 Mo, réservé d'un coup.
extern unsigned int sceLibcHeapSize, sceLibcHeapInitialSize, sceLibcHeapExtendedAlloc;
// Import faible : la libc de Sony n'est pas chargée quand l'eboot démarre.
int malloc_stats_fast (void *stats);
static int g_sony_libc;

static void
load_sony_libc (void)
{
	const char *fixe = getenv ("PKPROBE_TAS_SONY");
	int mo = fixe ? atoi (fixe) : 0;
	if (mo > 0) {
		sceLibcHeapSize = sceLibcHeapInitialSize = (unsigned) mo << 20;
		sceLibcHeapExtendedAlloc = 0;
	}
	probe_log ("gpu : tas de la libc de Sony, %u Mo %s, %u Mo au depart", sceLibcHeapSize >> 20,
		sceLibcHeapExtendedAlloc ? "au plus" : "fixes", sceLibcHeapInitialSize >> 20);
	g_sony_libc = load_module ("vs0:sys/external/libc.suprx") == 0;
}

// Ce que le pilote utilise vraiment de ce tas. La forme de la réponse n'est pas
// documentée par VitaSDK : on logue les mots tels quels. Celle de la PS4 veut sa
// taille et sa version dans le premier mot, d'où le second essai.
void
gpu_libc_log (void)
{
	if (!g_sony_libc)
		return;
	static int essai; // la forme acceptée ; 2 : aucune, on n'insiste pas
	while (essai < 2) {
		unsigned w[16] = { 0 };
		if (essai == 1)
			w[0] = 24 | 1 << 16;
		int rv = malloc_stats_fast (w);
		if (rv == 0 && (w[1] | w[2] | w[3])) {
			probe_log ("memoire : tas de la libc de Sony, forme %d, en Ko : %u %u %u %u %u %u", essai,
				w[0] >> 10, w[1] >> 10, w[2] >> 10, w[3] >> 10, w[4] >> 10, w[5] >> 10);
			return;
		}
		probe_log ("memoire : malloc_stats_fast, forme %d -> 0x%x, refusee", essai, (unsigned) rv);
		essai++;
	}
}

static int
load_driver (void)
{
	static const char *dirs[] = { "ux0:data/pkprobe/module", "app0:module" };
	char path[256];
	const char *dir = NULL;
	for (unsigned i = 0; i < sizeof (dirs) / sizeof (dirs[0]); i++) {
		snprintf (path, sizeof (path), "%s/libgpu_es4_ext.suprx", dirs[i]);
		FILE *f = fopen (path, "rb");
		if (f) {
			fclose (f);
			dir = dirs[i];
			break;
		}
	}
	if (!dir) {
		probe_log ("gpu : ERREUR, modules PVR_PSP2 introuvables (ux0:data/pkprobe/module, app0:module)");
		return -1;
	}
	// libfios2 et libc de Sony viennent du firmware. libc fournit le tas CPU
	// du pilote (sceLibcHeapSize, main.c).
	load_module ("vs0:sys/external/libfios2.suprx");
	load_sony_libc ();
	probe_mem_log ("apres la libc de Sony (tas sceLibcHeapSize)");
	snprintf (path, sizeof (path), "%s/libgpu_es4_ext.suprx", dir);
	if (load_module (path) != 0)
		return -1;
	snprintf (path, sizeof (path), "%s/libIMGEGL.suprx", dir);
	if (load_module (path) != 0)
		return -1;

	PVRSRV_PSP2_APPHINT hint;
	PVRSRVInitializeAppHint (&hint);
	snprintf (hint.szGLES1, sizeof (hint.szGLES1), "%s/libGLESv1_CM.suprx", dir);
	snprintf (hint.szGLES2, sizeof (hint.szGLES2), "%s/libGLESv2.suprx", dir);
	snprintf (hint.szWindowSystem, sizeof (hint.szWindowSystem), "%s/libpvrPSP2_WSEGL.suprx", dir);
	// Run 44 (D33) : plantage dans le thread « OGLES2UltRuntime » du pilote, qui
	// copie les textures en arrière-plan, sur une adresse de CDRAM plus mappée.
	// Skia supprime des textures peu après les avoir envoyées : on demande des
	// copies synchrones. PKPROBE_GL_ASYNC_TEX=1 remet le comportement d'origine.
	const char *async_tex = getenv ("PKPROBE_GL_ASYNC_TEX");
	hint.bDisableAsyncTextureOp = !(async_tex && !strcmp (async_tex, "1"));
	probe_log ("gpu : copies de textures en arriere-plan %s", hint.bDisableAsyncTextureOp ? "coupees" : "actives");
	unsigned rv = PVRSRVCreateVirtualAppHint (&hint);
	probe_log ("gpu : reglages du pilote, memoire %u Ko, parametres %u Ko, textures %u Ko en RAM et %u Ko en CDRAM (extension auto %d et %d)",
		hint.ui32DriverMemorySize / 1024, hint.ui32ParamBufferSize / 1024, hint.ui32UNCTexHeapSize / 1024,
		hint.ui32CDRAMTexHeapSize / 1024, hint.bEnableUNCAutoExtend, hint.bEnableCDRAMAutoExtend);
	probe_mem_log ("apres les modules du pilote");
	probe_log ("gpu : apphints -> %u", rv);
	return 0;
}
#endif

// patches/skia/0002. Weak : absente quand Skia est lié sans le GPU.
extern int pkforge_sans_cible_de_rendu __attribute__ ((weak));

static EGLContext g_ctx = EGL_NO_CONTEXT;
static EGLint g_major, g_minor;

// Tout ce qui ne dépend pas du fil : pilote, affichage, surface, contexte.
static int
open_driver (void)
{
	probe_mem_log ("avant le pilote GPU");
#ifdef __vita__
	if (load_driver () != 0)
		return -1;
	g_dpy = eglGetDisplay (EGL_DEFAULT_DISPLAY);
#else
	PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display =
		(PFNEGLGETPLATFORMDISPLAYEXTPROC) eglGetProcAddress ("eglGetPlatformDisplayEXT");
	g_dpy = get_platform_display ? get_platform_display (EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL)
				     : eglGetDisplay (EGL_DEFAULT_DISPLAY);
#endif
	if (g_dpy == EGL_NO_DISPLAY || !eglInitialize (g_dpy, &g_major, &g_minor)) {
		probe_log ("gpu : ERREUR, eglInitialize (0x%x)", eglGetError ());
		return -1;
	}
	eglBindAPI (EGL_OPENGL_ES_API);
	// Stencil 8 : Ganesh s'en sert pour les chemins (clip, formes complexes).
	const EGLint cfg_attr[] = {
		EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
		EGL_STENCIL_SIZE, 8, EGL_DEPTH_SIZE, 0,
#ifdef __vita__
		EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
#else
		EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
#endif
		EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE
	};
	EGLConfig cfg;
	EGLint n = 0;
	if (!eglChooseConfig (g_dpy, cfg_attr, &cfg, 1, &n) || n < 1) {
		probe_log ("gpu : ERREUR, aucune config EGL RGBA8 + stencil 8 (0x%x)", eglGetError ());
		return -1;
	}
#ifdef __vita__
	memset (&g_win, 0, sizeof (g_win));
	g_win.type = PSP2_DRAWABLE_TYPE_WINDOW;
	g_win.windowSize = PSP2_WINDOW_960X544;
	g_win.numFlipBuffers = 2;
	g_win.flipChainThrdAffinity = 0x20000; // cœur 1, comme SDL
	g_surf = eglCreateWindowSurface (g_dpy, cfg, &g_win, NULL);
#else
	const EGLint pb_attr[] = { EGL_WIDTH, 960, EGL_HEIGHT, 544, EGL_NONE };
	g_surf = eglCreatePbufferSurface (g_dpy, cfg, pb_attr);
#endif
	if (g_surf == EGL_NO_SURFACE) {
		probe_log ("gpu : ERREUR, creation de la surface EGL (0x%x)", eglGetError ());
		return -1;
	}
	const EGLint ctx_attr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
	g_ctx = eglCreateContext (g_dpy, cfg, EGL_NO_CONTEXT, ctx_attr);
	if (g_ctx == EGL_NO_CONTEXT) {
		probe_log ("gpu : ERREUR, contexte GLES2 (0x%x)", eglGetError ());
		return -1;
	}
	return 0;
}

static pthread_t g_opener;
static int g_opening;

static void *
opener_thread (void *arg)
{
	(void) arg;
	double t = now_ms ();
	int rv = open_driver ();
	probe_log ("gpu : pilote ouvert en %.0f ms, a cote", now_ms () - t);
	return (void *) (intptr_t) rv;
}

void
gpu_prepare (void)
{
	const char *fil = getenv ("PKPROBE_GPU_FIL"); // 0 : ouvrir le pilote au moment de s'en servir, comme avant
	if (g_state || g_opening || (fil && !strcmp (fil, "0")))
		return;
	pthread_attr_t attr;
	pthread_attr_init (&attr);
	pthread_attr_setstacksize (&attr, 512 * 1024);
	g_opening = pthread_create (&g_opener, &attr, opener_thread, NULL) == 0;
}

int
gpu_init (void)
{
	// Le pilote refuse les textures de rendu dès 32 textures chargées (run 45) :
	// Skia doit le savoir avant de peindre, pour prendre ses autres chemins.
	if (&pkforge_sans_cible_de_rendu) {
#ifdef __vita__
		const char *fbo = getenv ("PKPROBE_UI_FBO");
		pkforge_sans_cible_de_rendu = !(fbo && fbo[0] == '1');
#else
		pkforge_sans_cible_de_rendu = getenv ("PKPROBE_GL_NO_FBO") != NULL;
#endif
	}
	if (g_state)
		return g_state > 0 ? 0 : -1;
	g_state = -1;
	double t = now_ms ();
	void *opened = NULL;
	if (g_opening)
		pthread_join (g_opener, &opened);
	else
		opened = (void *) (intptr_t) open_driver ();
	if (opened)
		return -1;
	probe_log ("gpu : pilote attendu %.0f ms", now_ms () - t);
	eglBindAPI (EGL_OPENGL_ES_API); // l'API se choisit fil par fil
	if (!eglMakeCurrent (g_dpy, g_surf, g_surf, g_ctx)) {
		probe_log ("gpu : ERREUR, eglMakeCurrent (0x%x)", eglGetError ());
		return -1;
	}
	eglSwapInterval (g_dpy, 0);
	probe_log ("gpu : copies de textures (PKPROBE_GL_SHADOW) %s", shadow_on () ? "actives" : "inactives");
	probe_mem_log ("apres le contexte GLES2");
	probe_log ("gpu : EGL %d.%d, %s, %s", g_major, g_minor, glGetString (GL_VERSION), glGetString (GL_RENDERER));
	const char *ext = (const char *) glGetString (GL_EXTENSIONS);
	probe_log ("gpu : extensions %s", ext ? ext : "(aucune)");
	g_state = 1;
	return 0;
}

static void gpu_frame_end (void);

void
gpu_swap (void)
{
	// Un dessin qui voulait une texture de rendu a pris un autre chemin, ou manque à l'écran.
	static int refused = 1;
	if (&pkforge_sans_cible_de_rendu && pkforge_sans_cible_de_rendu > refused) {
		if (refused < 20)
			probe_log ("gl : %d texture(s) de rendu demandee(s) par Skia et refusee(s)", pkforge_sans_cible_de_rendu - refused);
		refused = pkforge_sans_cible_de_rendu;
	}
	if (g_state > 0) {
		eglSwapBuffers (g_dpy, g_surf);
		gpu_frame_end ();
	}
}

// Copie l'écran en cours de dessin dans une texture neuve, sans FBO : le pilote de la
// Vita refuse les textures de rendu (run 45), et réécrire une texture déjà dessinée
// l'arrête 2,4 s (run 19). 0 en cas d'échec. L'appelant détruit la texture.
unsigned
gpu_copy_screen (int w, int h)
{
	if (g_state <= 0)
		return 0;
	GLint alpha = 0;
	GLuint tex = 0;
	while (glGetError () != GL_NO_ERROR)
		;
	glGetIntegerv (GL_ALPHA_BITS, &alpha);
	if (alpha != 8) {
		probe_log ("ERREUR : copie de l'ecran, %d bits d'alpha au lieu de 8", (int) alpha);
		return 0;
	}
	glActiveTexture (GL_TEXTURE0);
	glGenTextures (1, &tex);
	glBindTexture (GL_TEXTURE_2D, tex);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glCopyTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA, 0, 0, w, h, 0);
	GLenum error = glGetError ();
	if (error != GL_NO_ERROR) {
		probe_log ("ERREUR : glCopyTexImage2D 0x%x", (unsigned) error);
		glDeleteTextures (1, &tex);
		return 0;
	}
	return tex;
}

void
gpu_finish (void)
{
	if (g_state > 0)
		glFinish ();
}

// ---------------------------------------------------------------------------
// Compteurs GL (run 18). Les appels de Skia aux fonctions GL de base sont des
// liens directs : on les enveloppe (--wrap) pour compter les appels et leur
// durée côté CPU. Le run 17 a montré 3,6 s par image dans gr.Flush(), au CPU,
// pour la vue de PKForge en C#, alors que le GPU n'attendait que 1 ms.

#define GL_STATS(X) \
	X (glTexImage2D, (GLenum a, GLint b, GLint c, GLsizei d, GLsizei e, GLint f, GLenum g, GLenum h, const void *i), (a, b, c, d, e, f, g, h, i)) \
	X (glTexSubImage2D, (GLenum a, GLint b, GLint c, GLint d, GLsizei e, GLsizei f, GLenum g, GLenum h, const void *i), (a, b, c, d, e, f, g, h, i)) \
	X (glCompileShader, (GLuint a), (a)) \
	X (glLinkProgram, (GLuint a), (a)) \
	X (glBufferData, (GLenum a, GLsizeiptr b, const void *c, GLenum d), (a, b, c, d)) \
	X (glBufferSubData, (GLenum a, GLintptr b, GLsizeiptr c, const void *d), (a, b, c, d)) \
	X (glDrawArrays, (GLenum a, GLint b, GLsizei c), (a, b, c)) \
	X (glDrawElements, (GLenum a, GLsizei b, GLenum c, const void *d), (a, b, c, d)) \
	X (glReadPixels, (GLint a, GLint b, GLsizei c, GLsizei d, GLenum e, GLenum f, void *g), (a, b, c, d, e, f, g)) \
	X (glUseProgram, (GLuint a), (a)) \
	X (glBindTexture, (GLenum a, GLuint b), (a, b)) \
	X (glFlush, (void), ()) \
	X (glFinish, (void), ()) \
	X (glBindFramebuffer, (GLenum a, GLuint b), (a, b))

enum {
#define X(name, params, args) STAT_##name,
	GL_STATS (X)
#undef X
	STAT_COUNT
};

static const char *stat_names[STAT_COUNT] = {
#define X(name, params, args) #name,
	GL_STATS (X)
#undef X
};

static unsigned g_calls[STAT_COUNT];
static double g_ms[STAT_COUNT];
static unsigned long long g_tex_bytes; // pixels envoyés par TexImage/TexSubImage (4 octets supposés)

static double
stat_now (void)
{
	struct timespec ts;
	clock_gettime (CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

#define X(name, params, args) \
	void __real_##name params;
GL_STATS (X)
#undef X

#define WRAP_SIMPLE(name, params, args) \
	void __wrap_##name params \
	{ \
		double t = stat_now (); \
		__real_##name args; \
		g_ms[STAT_##name] += stat_now () - t; \
		g_calls[STAT_##name]++; \
	}

// ---------------------------------------------------------------------------
// Copies de textures (run 19). Sur le pilote de la Vita, un glTexSubImage2D
// sur une texture que des commandes en cours utilisent coûte environ 600 ms
// (run 18), alors qu'un glTexImage2D complet ne coûte presque rien : le
// pilote alloue un nouveau stockage (love-vita, K8, variante 5). Avec
// PKPROBE_GL_SHADOW=1, l'hôte garde une copie CPU du niveau 0 de chaque
// texture 2D et transforme chaque mise à jour partielle en envoi complet.

// Les noms de texture du pilote de la Vita sont grands (46830669 au run 19) :
// table de hachage à adressage ouvert, et non tableau indexé par le nom.
#define MAX_TEX 4096
typedef struct {
	GLuint id; // 0 : case libre
	int w, h, bpp;
	GLenum ifmt, fmt, type;
	unsigned char *shadow; // w*h*bpp octets, lignes serrées
	GLenum fmt0;           // format du dernier envoi (même sans copie)
	double t_upload;       // heure du dernier envoi (ms), pour les dessins lents
	unsigned uploads;      // nombre d'envois
	// Textures neuves (D31) :
	GLuint real;           // nom chez le pilote ; id est celui que voit Skia
	unsigned draws;        // g_draws à la création de cette texture chez le pilote
	int no_fresh;          // contenu inconnu de l'hôte (rendu au GPU, mipmaps) : jamais remplacée
	GLint param[4];        // min, mag, wrap s, wrap t : à refaire sur une texture neuve
} TexInfo;
static TexInfo g_tex[MAX_TEX];
static int g_live; // textures connues (allouées par glTexImage2D, pas encore libérées)

// create : réserve une case pour id si elle n'existe pas.
static TexInfo *
tex_find (GLuint id, int create)
{
	if (!id)
		return NULL;
	unsigned h = (id * 2654435761u) & (MAX_TEX - 1);
	for (int n = 0; n < MAX_TEX; n++, h = (h + 1) & (MAX_TEX - 1)) {
		if (g_tex[h].id == id)
			return &g_tex[h];
		if (g_tex[h].id == 0) {
			if (!create)
				return NULL;
			g_tex[h].id = id;
			g_live++;
			return &g_tex[h];
		}
	}
	return NULL;
}

// Textures neuves (D31 ; PKPROBE_GL_FRESH=0 les coupe). Au run 39, modifier l'atlas de
// Skia après qu'il a servi à dessiner fige l'écran : 2,4 s dans
// glTexSubImage2D, puis 1,2 s dans le dessin suivant. La même modification
// coûte 0,4 ms dans une texture qui n'a jamais servi. L'hôte garde donc une
// copie des textures à un octet par pixel (l'atlas de texte et de masques) et,
// quand Skia en modifie une déjà utilisée, il envoie tout dans une texture
// neuve. Skia ne le voit pas : il manipule des noms donnés par l'hôte, traduits
// à chaque appel. L'ancienne texture est rendue au pilote quelques images plus tard.
#define FRESH_ID0 0x70000000u // loin des noms du pilote (46830669 au run 19)
#define RETIRE_FRAMES 4
static GLuint g_next_id = FRESH_ID0;
static unsigned g_draws, g_frame, g_swaps_fresh;
static double g_ms_fresh;
static struct { GLuint real; unsigned frame; } g_retired[256];
static unsigned g_nretired;
static const GLenum fresh_params[4] = { GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER, GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T };
static const GLint fresh_defaults[4] = { GL_NEAREST_MIPMAP_LINEAR, GL_LINEAR, GL_REPEAT, GL_REPEAT };

static int
fresh_on (void)
{
	static int on = -1;
	if (on < 0)
		{
			// Actif par défaut depuis le run 43 ; PKPROBE_GL_FRESH=0, ou l'ancien
			// contournement PKPROBE_GL_SHADOW, le coupent.
			const char *v = getenv ("PKPROBE_GL_FRESH");
			on = v ? strcmp (v, "0") != 0 : !shadow_on ();
		}
	return on;
}

static GLuint
tex_real (GLuint id)
{
	if (id < FRESH_ID0)
		return id;
	TexInfo *ti = tex_find (id, 0);
	return ti ? ti->real : 0;
}

void __real_glGenTextures (GLsizei n, GLuint *t);
void __real_glDeleteTextures (GLsizei n, const GLuint *t);

void
__wrap_glGenTextures (GLsizei n, GLuint *t)
{
	__real_glGenTextures (n, t);
	if (!fresh_on ())
		return;
	for (GLsizei i = 0; i < n; i++) {
		if (!t[i])
			continue;
		TexInfo *ti = tex_find (g_next_id, 1);
		if (!ti) {
			// Table pleine : la texture garde son vrai nom et n'est pas suivie.
			static int logged;
			if (!logged++)
				probe_log ("gl : ERREUR, plus de place pour suivre les textures (%d)", MAX_TEX);
			continue;
		}
		ti->real = t[i];
		memcpy (ti->param, fresh_defaults, sizeof (ti->param));
		t[i] = g_next_id++;
	}
}

// Rend au pilote les textures remplacées depuis plus de RETIRE_FRAMES images.
static void
fresh_collect (unsigned keep_frames)
{
	unsigned kept = 0;
	for (unsigned i = 0; i < g_nretired; i++) {
		if (g_frame - g_retired[i].frame >= keep_frames)
			__real_glDeleteTextures (1, &g_retired[i].real);
		else
			g_retired[kept++] = g_retired[i];
	}
	g_nretired = kept;
}

static void
gpu_frame_end (void)
{
	g_frame++;
	fresh_collect (RETIRE_FRAMES);
}

// Suppression avec recollement de la suite (adressage ouvert).
static void
tex_remove (GLuint id)
{
	TexInfo *ti = tex_find (id, 0);
	if (!ti)
		return;
	free (ti->shadow);
	memset (ti, 0, sizeof (*ti));
	g_live--;
	unsigned h = ((unsigned) (ti - g_tex) + 1) & (MAX_TEX - 1);
	while (g_tex[h].id) {
		TexInfo moved = g_tex[h];
		memset (&g_tex[h], 0, sizeof (TexInfo));
		g_live--;
		TexInfo *dst = tex_find (moved.id, 1);
		*dst = moved;
		h = (h + 1) & (MAX_TEX - 1);
	}
}
static GLuint g_bound[16];
static unsigned g_unit;
static GLint g_unpack_align = 4;
static GLint g_unpack_row; // GL_UNPACK_ROW_LENGTH_EXT : absent de la Vita, utilisé par Skia en G0
static int g_shadow = -1; // -1 : pas encore lu dans l'environnement
static int g_sub_logged;
static int g_trace_left;

void __real_glActiveTexture (GLenum a);
void __real_glPixelStorei (GLenum a, GLint b);
void __real_glDeleteTextures (GLsizei n, const GLuint *t);
void __real_glFinish (void);
void __real_glBindTexture (GLenum a, GLuint b);

void
__wrap_glActiveTexture (GLenum a)
{
	g_unit = (a - GL_TEXTURE0) & 15;
	__real_glActiveTexture (a);
}

void
__wrap_glPixelStorei (GLenum a, GLint b)
{
	if (a == GL_UNPACK_ALIGNMENT)
		g_unpack_align = b;
	if (a == 0x0CF2)
		g_unpack_row = b;
	__real_glPixelStorei (a, b);
}

void
__wrap_glDeleteTextures (GLsizei n, const GLuint *t)
{
	double start = stat_now ();
	for (GLsizei i = 0; i < n; i++) {
		GLuint real = tex_real (t[i]);
		tex_remove (t[i]);
		// GL délie une texture supprimée.
		for (int u = 0; u < 16; u++)
			if (g_bound[u] == t[i])
				g_bound[u] = 0;
		// PKPROBE_GL_DEFER_DELETE=1 (run 45) : rendue au pilote quelques images plus tard.
		static int defer = -1;
		if (defer < 0)
			defer = getenv ("PKPROBE_GL_DEFER_DELETE") != NULL;
		if (defer && real && g_nretired < sizeof (g_retired) / sizeof (g_retired[0])) {
			g_retired[g_nretired].real = real;
			g_retired[g_nretired++].frame = g_frame;
		} else
			__real_glDeleteTextures (1, &real);
	}
	double dt = stat_now () - start;
	static int logged;
	if (dt > 20 && logged < 10) {
		logged++;
		probe_log ("gl : DeleteTextures lent, %.1f ms pour %d textures", dt, (int) n);
	}
}

static void
track_param (GLenum target, GLenum pname, GLint v)
{
	TexInfo *ti = fresh_on () && target == GL_TEXTURE_2D ? tex_find (g_bound[g_unit], 0) : NULL;
	for (int i = 0; ti && i < 4; i++)
		if (fresh_params[i] == pname)
			ti->param[i] = v;
}

void __real_glTexParameteri (GLenum a, GLenum b, GLint c);
void __real_glTexParameteriv (GLenum a, GLenum b, const GLint *c);
void __real_glTexParameterf (GLenum a, GLenum b, GLfloat c);
void __real_glGenerateMipmap (GLenum a);
void __real_glCopyTexSubImage2D (GLenum a, GLint b, GLint c, GLint d, GLint e, GLint f, GLsizei g, GLsizei h);
void __real_glFramebufferTexture2D (GLenum a, GLenum b, GLenum c, GLuint d, GLint e);

void
__wrap_glTexParameteri (GLenum a, GLenum b, GLint c)
{
	track_param (a, b, c);
	__real_glTexParameteri (a, b, c);
}

void
__wrap_glTexParameteriv (GLenum a, GLenum b, const GLint *c)
{
	track_param (a, b, c[0]);
	__real_glTexParameteriv (a, b, c);
}

void
__wrap_glTexParameterf (GLenum a, GLenum b, GLfloat c)
{
	track_param (a, b, (GLint) c);
	__real_glTexParameterf (a, b, c);
}

// L'hôte ne connaît plus le contenu de cette texture : elle ne sera pas remplacée.
static void
tex_opaque (GLuint id)
{
	TexInfo *ti = tex_find (id, 0);
	if (!ti)
		return;
	ti->no_fresh = 1;
	if (!shadow_on ()) {
		free (ti->shadow);
		ti->shadow = NULL;
	}
}

void
__wrap_glGenerateMipmap (GLenum a)
{
	if (a == GL_TEXTURE_2D)
		tex_opaque (g_bound[g_unit]);
	__real_glGenerateMipmap (a);
}

void
__wrap_glCopyTexSubImage2D (GLenum a, GLint b, GLint c, GLint d, GLint e, GLint f, GLsizei g, GLsizei h)
{
	if (a == GL_TEXTURE_2D)
		tex_opaque (g_bound[g_unit]);
	__real_glCopyTexSubImage2D (a, b, c, d, e, f, g, h);
}

void
__wrap_glFramebufferTexture2D (GLenum a, GLenum b, GLenum c, GLuint d, GLint e)
{
	tex_opaque (d);
	__real_glFramebufferTexture2D (a, b, c, tex_real (d), e);
}

// Remplace la texture liée ti par une neuve, remplie avec la copie. 0 si c'est fait.
static int
tex_refresh (TexInfo *ti)
{
	if (g_nretired == sizeof (g_retired) / sizeof (g_retired[0]))
		fresh_collect (0);
	double t = stat_now ();
	GLuint real = 0;
	__real_glGenTextures (1, &real);
	if (!real)
		return -1;
	g_retired[g_nretired].real = ti->real;
	g_retired[g_nretired++].frame = g_frame;
	ti->real = real;
	// Toutes les unités où Skia croit cette texture liée, l'unité active en dernier.
	for (unsigned u = 0; u < 16; u++)
		if (g_bound[u] == ti->id && u != g_unit) {
			__real_glActiveTexture (GL_TEXTURE0 + u);
			__real_glBindTexture (GL_TEXTURE_2D, real);
		}
	__real_glActiveTexture (GL_TEXTURE0 + g_unit);
	__real_glBindTexture (GL_TEXTURE_2D, real);
	for (int i = 0; i < 4; i++)
		__real_glTexParameteri (GL_TEXTURE_2D, fresh_params[i], ti->param[i]);
	GLint align = g_unpack_align;
	__real_glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
	if (g_unpack_row)
		__real_glPixelStorei (0x0CF2, 0);
	__real_glTexImage2D (GL_TEXTURE_2D, 0, (GLint) ti->ifmt, ti->w, ti->h, 0, ti->fmt, ti->type, ti->shadow);
	if (g_unpack_row)
		__real_glPixelStorei (0x0CF2, g_unpack_row);
	__real_glPixelStorei (GL_UNPACK_ALIGNMENT, align);
	g_tex_bytes += (unsigned long long) ti->w * ti->h * ti->bpp;
	ti->draws = g_draws;
	double dt = stat_now () - t;
	g_swaps_fresh++;
	g_ms_fresh += dt;
	static int logged;
	if (logged < 5) {
		logged++;
		probe_log ("gl : texture neuve pour %u (%dx%d), %.1f ms", ti->id - FRESH_ID0, ti->w, ti->h, dt);
	}
	return 0;
}

static int
bytes_per_pixel (GLenum fmt, GLenum type)
{
	if (type == GL_UNSIGNED_SHORT_5_6_5 || type == GL_UNSIGNED_SHORT_4_4_4_4 || type == GL_UNSIGNED_SHORT_5_5_5_1)
		return 2;
	if (type != GL_UNSIGNED_BYTE)
		return 0; // flottants et autres : pas de copie
	switch (fmt) {
	case GL_ALPHA:
	case GL_LUMINANCE:
	case 0x1903: // GL_RED_EXT, pris par Skia en G0
		return 1;
	case GL_LUMINANCE_ALPHA:
		return 2;
	case GL_RGB:
		return 3;
	case GL_RGBA:
	case 0x80E1: // GL_BGRA_EXT
		return 4;
	default:
		return 0;
	}
}

static int
shadow_on (void)
{
	if (g_shadow < 0)
		g_shadow = getenv ("PKPROBE_GL_SHADOW") != NULL;
	return g_shadow;
}

// Copie des lignes de src (alignement GL_UNPACK_ALIGNMENT) vers dst serré.
static void
copy_rows (unsigned char *dst, int dst_stride, const unsigned char *src, int w, int h, int bpp)
{
	int row = w * bpp;
	int src_stride = ((g_unpack_row ? g_unpack_row * bpp : row) + g_unpack_align - 1) / g_unpack_align * g_unpack_align;
	for (int y = 0; y < h; y++)
		memcpy (dst + (size_t) y * dst_stride, src + (size_t) y * src_stride, row);
}

void
__wrap_glTexImage2D (GLenum a, GLint b, GLint c, GLsizei d, GLsizei e, GLint f, GLenum g, GLenum h, const void *i)
{
	double t = stat_now ();
	__real_glTexImage2D (a, b, c, d, e, f, g, h, i);
	g_ms[STAT_glTexImage2D] += stat_now () - t;
	g_calls[STAT_glTexImage2D]++;
	if (i)
		g_tex_bytes += (unsigned long long) d * e * 4;
	GLuint id = g_bound[g_unit];
	if (a == GL_TEXTURE_2D && b > 0)
		tex_opaque (id); // la copie ne garde que le niveau 0
	TexInfo *ti = a == GL_TEXTURE_2D && b == 0 ? tex_find (id, 1) : NULL;
	if (!ti)
		return;
	free (ti->shadow);
	TexInfo old = *ti;
	memset (ti, 0, sizeof (*ti));
	ti->id = id;
	ti->real = old.real;
	ti->no_fresh = old.no_fresh;
	memcpy (ti->param, old.param, sizeof (ti->param));
	ti->draws = g_draws;
	ti->w = d;
	ti->h = e;
	ti->fmt0 = g;
	ti->t_upload = stat_now ();
	ti->uploads = 1;
	int bpp = bytes_per_pixel (g, h);
	// Les petites textures (masques recyclés à chaque image) se modifient sans
	// attente sur la Vita (run 39) : seules les grandes, donc l'atlas, sont suivies.
	int want_fresh = fresh_on () && bpp == 1 && d * e >= 256 * 256 && !ti->no_fresh;
	if (!bpp || !(shadow_on () || want_fresh))
		return;
	ti->bpp = bpp;
	ti->ifmt = (GLenum) c;
	ti->fmt = g;
	ti->type = h;
	ti->shadow = calloc ((size_t) d * e, bpp);
	if (ti->shadow && i)
		copy_rows (ti->shadow, d * bpp, i, d, e, bpp);
	if (!ti->shadow)
		probe_log ("gl : ERREUR, pas de memoire pour la copie d'une texture %dx%d", (int) d, (int) e);
}

// Vidage des envois lents (run 24, PKPROBE_ATLAS_DUMP=1). Run 23 : à chaque
// image, Ganesh ajoute un morceau neuf de 68x21 dans l'atlas A8, et c'est lui
// qui déclenche l'attente du pilote. On écrit les pixels envoyés en PGM
// (ux0:data/pkprobe/atlas/NN.pgm, 24 au plus) pour voir ce que c'est :
// glyphe, chiffre qui change, ou masque d'ombre.
static int g_dump = -1;
static int g_dumped = 0;

static void
dump_upload (GLenum fmt, GLenum type, int w, int h, const void *pixels, double dt, int x, int y)
{
	if (g_dump < 0)
		g_dump = getenv ("PKPROBE_ATLAS_DUMP") != NULL;
	if (!g_dump || g_dumped >= 24 || !pixels || type != GL_UNSIGNED_BYTE || w <= 0 || h <= 0)
		return;
	if (fmt != GL_ALPHA && fmt != GL_LUMINANCE)
		return; // seuls les atlas à un octet par pixel nous intéressent
	if (g_dumped == 0)
		mkdir ("ux0:data/pkprobe/atlas", 0777);
	char path[64];
	snprintf (path, sizeof path, "ux0:data/pkprobe/atlas/%02d.pgm", g_dumped);
	FILE *out = fopen (path, "wb");
	if (!out) {
		probe_log ("gl : ERREUR, vidage impossible dans %s", path);
		g_dump = 0;
		return;
	}
	int stride = (w + g_unpack_align - 1) / g_unpack_align * g_unpack_align;
	fprintf (out, "P5\n%d %d\n255\n", w, h);
	for (int r = 0; r < h; r++)
		fwrite ((const unsigned char *) pixels + (size_t) r * stride, 1, (size_t) w, out);
	fclose (out);
	probe_log ("gl : envoi vide dans atlas/%02d.pgm (%dx%d en %d,%d, %.1f ms)", g_dumped, w, h, x, y, dt);
	g_dumped++;
}

void
__wrap_glTexSubImage2D (GLenum a, GLint b, GLint c, GLint d, GLsizei e, GLsizei f, GLenum g, GLenum h, const void *i)
{
	double t = stat_now ();
	GLuint id = g_bound[g_unit];
	TexInfo *ti = tex_find (id, 0);
	if (a == GL_TEXTURE_2D && b == 0 && ti && ti->shadow && g == ti->fmt && h == ti->type && i
	    && c >= 0 && d >= 0 && c + e <= ti->w && d + f <= ti->h) {
		// Mise à jour de la copie, puis envoi complet (nouveau stockage côté pilote).
		copy_rows (ti->shadow + ((size_t) d * ti->w + c) * ti->bpp, ti->w * ti->bpp, i, e, f, ti->bpp);
		if (fresh_on ()) {
			// Jamais dessinée depuis sa création : l'envoi partiel est rapide.
			if (ti->no_fresh || ti->draws == g_draws || tex_refresh (ti) != 0) {
				__real_glTexSubImage2D (a, b, c, d, e, f, g, h, i);
				g_tex_bytes += (unsigned long long) e * f * ti->bpp;
			}
			goto done;
		}
		GLint align = g_unpack_align;
		__real_glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
		__real_glTexImage2D (GL_TEXTURE_2D, 0, (GLint) ti->ifmt, ti->w, ti->h, 0, ti->fmt, ti->type, ti->shadow);
		__real_glPixelStorei (GL_UNPACK_ALIGNMENT, align);
		g_tex_bytes += (unsigned long long) ti->w * ti->h * ti->bpp;
	} else {
		__real_glTexSubImage2D (a, b, c, d, e, f, g, h, i);
		g_tex_bytes += (unsigned long long) e * f * 4;
	}
done:
	if (ti) {
		ti->t_upload = stat_now ();
		ti->uploads++;
	}
	double dt = stat_now () - t;
	g_ms[STAT_glTexSubImage2D] += dt;
	g_calls[STAT_glTexSubImage2D]++;
	// PKPROBE_GL_TRACE=N : décrit les N premiers envois partiels de chaque passe,
	// pour trouver ce que la vue renvoie à chaque image (3 par image au run 39).
	if (g_trace_left > 0) {
		g_trace_left--;
		probe_log ("gl : envoi, image %u, tex %u (%dx%d, envoi n° %u) fmt 0x%x rect %d,%d %dx%d, %.2f ms", g_frame, id,
			ti ? ti->w : -1, ti ? ti->h : -1, ti ? ti->uploads : 0, (unsigned) g, c, d, (int) e, (int) f, dt);
	}
	// Les appels lents (plus de 20 ms) sont décrits, 40 au plus.
	if (dt > 20 && g_sub_logged < 40) {
		g_sub_logged++;
		probe_log ("gl : TexSubImage2D lent, %.1f ms : tex %u (%dx%d, %d vivantes) fmt 0x%x type 0x%x rect %d,%d %dx%d%s", dt, id,
			ti ? ti->w : -1, ti ? ti->h : -1, g_live, (unsigned) g, (unsigned) h, c, d, e, f,
			ti && ti->shadow ? ", envoi complet" : "");
	}
	if (dt > 20)
		dump_upload (g, h, e, f, i, dt, c, d);
}

// Avec les copies, Skia doit allouer ses textures par glTexImage2D (comme sur
// la Vita) et non par glTexStorage2D, qu'on ne voit pas : on retire
// GL_EXT_texture_storage de la liste (la Vita ne l'a pas ; utile pour G0).
const GLubyte *__real_glGetString (GLenum name);

const GLubyte *
__wrap_glGetString (GLenum name)
{
	static char *filtered;
	const GLubyte *r = __real_glGetString (name);
#ifndef __vita__
	// G0 : Mesa annonce ES 3.x, et Skia prend alors d'autres chemins (glTexStorage2D,
	// GL_RED). On se fait passer pour ES 2.0, comme la Vita, pour exercer les mêmes.
	static int es2 = -1;
	if (es2 < 0)
		es2 = fresh_on () || getenv ("PKPROBE_GL_ES2") != NULL;
	if (name == GL_VERSION && es2)
		return (const GLubyte *) "OpenGL ES 2.0 (G0)";
	if (name == GL_SHADING_LANGUAGE_VERSION && es2)
		return (const GLubyte *) "OpenGL ES GLSL ES 1.00";
#endif
	if (name != GL_EXTENSIONS || !r || !(shadow_on () || fresh_on ()))
		return r;
	if (!filtered) {
		const char *drop = "GL_EXT_texture_storage";
		filtered = strdup ((const char *) r);
		char *p = filtered ? strstr (filtered, drop) : NULL;
		if (p && (p[strlen (drop)] == ' ' || p[strlen (drop)] == 0))
			memmove (p, p + strlen (drop), strlen (p + strlen (drop)) + 1);
	}
	return filtered ? (const GLubyte *) filtered : r;
}

// glBindTexture : suivi de la texture liée à chaque unité.
void
__wrap_glBindTexture (GLenum a, GLuint b)
{
	double t = stat_now ();
	if (a == GL_TEXTURE_2D)
		g_bound[g_unit] = b;
	__real_glBindTexture (a, a == GL_TEXTURE_2D ? tex_real (b) : b);
	g_ms[STAT_glBindTexture] += stat_now () - t;
	g_calls[STAT_glBindTexture]++;
}

// Compilation et édition de liens passent par le cache de shaders.c.
#define __real_glCompileShader shaders_compile
#define __real_glLinkProgram shaders_link
WRAP_SIMPLE (glCompileShader, (GLuint a), (a))
WRAP_SIMPLE (glLinkProgram, (GLuint a), (a))
#undef __real_glCompileShader
#undef __real_glLinkProgram
WRAP_SIMPLE (glBufferData, (GLenum a, GLsizeiptr b, const void *c, GLenum d), (a, b, c, d))
WRAP_SIMPLE (glBufferSubData, (GLenum a, GLintptr b, GLsizeiptr c, const void *d), (a, b, c, d))
// ---------------------------------------------------------------------------
// Rendu dans une texture (run 22). Run 21 : chaque glDrawArrays lent (1,2 s)
// dessine une texture que Skia vient de rendre hors écran (masque, calque).
// PKPROBE_FBO_SYNC=flush ou finish synchronise en quittant un FBO hors écran,
// avant que la texture rendue ne soit lue.
static GLuint g_fbo;
static int g_fbo_sync = -1; // 0 rien, 1 glFlush, 2 glFinish
static unsigned g_offscreen; // passes hors écran

void
__wrap_glBindFramebuffer (GLenum a, GLuint b)
{
	if (g_fbo_sync < 0) {
		const char *v = getenv ("PKPROBE_FBO_SYNC");
		g_fbo_sync = !v ? 0 : !strcmp (v, "finish") ? 2 : 1;
		probe_log ("gpu : synchro en sortie de FBO (PKPROBE_FBO_SYNC) : %s", g_fbo_sync == 2 ? "glFinish" : g_fbo_sync ? "glFlush" : "aucune");
	}
	double t = stat_now ();
	if (g_fbo && b != g_fbo) {
		if (g_fbo_sync == 2)
			__real_glFinish ();
		else if (g_fbo_sync == 1)
			__real_glFlush ();
	}
	if (b && b != g_fbo)
		g_offscreen++;
	__real_glBindFramebuffer (a, b);
	g_fbo = b;
	g_ms[STAT_glBindFramebuffer] += stat_now () - t;
	g_calls[STAT_glBindFramebuffer]++;
}

// Run 45 : Skia jette toute l'image si une cible de rendu est refusée, sans le dire.
GLenum __real_glCheckFramebufferStatus (GLenum a);
GLenum
__wrap_glCheckFramebufferStatus (GLenum a)
{
	// PKPROBE_GL_NO_FBO=1 : en G0, refuse toute cible de rendu, comme la Vita au run 45.
	GLenum status = getenv ("PKPROBE_GL_NO_FBO") ? GL_FRAMEBUFFER_UNSUPPORTED : __real_glCheckFramebufferStatus (a);
	static int logged;
	if (status != GL_FRAMEBUFFER_COMPLETE && logged < 10) {
		logged++;
		probe_log ("gl : ERREUR, cible de rendu refusee (etat 0x%x), %d textures vivantes : Skia va jeter l'image", (unsigned) status, g_live);
	}
	return status;
}

// glDrawArrays : 4,4 ms par appel dans la vue C# (run 18) contre 0,025 ms
// dans le banc C. Les appels de plus de 2 ms sont décrits, 30 au plus.
void
__wrap_glDrawArrays (GLenum a, GLint b, GLsizei c)
{
	static int logged;
	double t = stat_now ();
	__real_glDrawArrays (a, b, c);
	g_draws++;
	double dt = stat_now () - t;
	g_ms[STAT_glDrawArrays] += dt;
	g_calls[STAT_glDrawArrays]++;
	if (dt > 2 && logged < 40) {
		logged++;
		TexInfo *ti = tex_find (g_bound[0], 0);
		probe_log ("gl : DrawArrays lent, %.2f ms : mode %u, %d sommets, textures liees %u %u, FBO %u, %d vivantes, %u passes hors ecran",
			dt, (unsigned) a, (int) c, g_bound[0], g_bound[1], g_fbo, g_live, g_offscreen);
		if (ti)
			probe_log ("gl :   texture %u : %dx%d fmt 0x%x, %u envois, dernier il y a %.1f ms%s", ti->id, ti->w, ti->h,
				(unsigned) ti->fmt0, ti->uploads, t - ti->t_upload, ti->shadow ? ", copie" : "");
		else
			probe_log ("gl :   texture %u inconnue (allouee hors glTexImage2D)", g_bound[0]);
	}
}
void
__wrap_glDrawElements (GLenum a, GLsizei b, GLenum c, const void *d)
{
	double t = stat_now ();
	__real_glDrawElements (a, b, c, d);
	g_draws++;
	g_ms[STAT_glDrawElements] += stat_now () - t;
	g_calls[STAT_glDrawElements]++;
}
WRAP_SIMPLE (glReadPixels, (GLint a, GLint b, GLsizei c, GLsizei d, GLenum e, GLenum f, void *g), (a, b, c, d, e, f, g))
WRAP_SIMPLE (glUseProgram, (GLuint a), (a))
WRAP_SIMPLE (glFlush, (void), ())
WRAP_SIMPLE (glFinish, (void), ())

void
gpu_stats_log (const char *label, int frames)
{
	char line[1024];
	int n = snprintf (line, sizeof (line), "gl [%s] par image :", label);
	if (frames < 1)
		frames = 1;
	for (int i = 0; i < STAT_COUNT && n < (int) sizeof (line) - 64; i++) {
		if (!g_calls[i])
			continue;
		n += snprintf (line + n, sizeof (line) - n, " %s %.1f (%.2f ms)", stat_names[i] + 2,
			(double) g_calls[i] / frames, g_ms[i] / frames);
	}
	snprintf (line + n, sizeof (line) - n, " ; textures %.1f Ko, passes hors ecran %.1f", (double) g_tex_bytes / 1024.0 / frames,
		(double) g_offscreen / frames);
	g_offscreen = 0;
	probe_log ("%s", line);
	memset (g_calls, 0, sizeof (g_calls));
	memset (g_ms, 0, sizeof (g_ms));
	g_tex_bytes = 0;
	if (g_swaps_fresh)
		probe_log ("gl [%s] : %u textures neuves, %.1f ms chacune, %u en attente de suppression", label, g_swaps_fresh,
			g_ms_fresh / g_swaps_fresh, g_nretired);
	g_swaps_fresh = 0;
	g_ms_fresh = 0;
	const char *trace = getenv ("PKPROBE_GL_TRACE");
	g_trace_left = trace ? atoi (trace) : 0;
}

// ---------------------------------------------------------------------------
// Banc des envois de texture (run 19). Le run 18 montre qu'un
// glTexSubImage2D de l'atlas de glyphes coûte environ 600 ms, alors qu'un
// envoi d'icône coûte 0,36 ms. On sépare ici le format (alpha seul ou RGBA),
// la taille de la texture visée et le type d'envoi (partiel ou complet),
// sans Skia, avec les fonctions réelles du pilote.

static double
tex_time (int full, GLenum fmt, int size, int sub, const void *data, int repeat)
{
	double t = stat_now ();
	for (int r = 0; r < repeat; r++) {
		if (full)
			__real_glTexImage2D (GL_TEXTURE_2D, 0, (GLint) fmt, size, size, 0, fmt, GL_UNSIGNED_BYTE, data);
		else
			__real_glTexSubImage2D (GL_TEXTURE_2D, 0, (r * sub) % size, 0, sub, sub, fmt, GL_UNSIGNED_BYTE, data);
	}
	return (stat_now () - t) / repeat;
}

void
gpu_texbench (void)
{
	static const struct { GLenum fmt; const char *name; int bpp; } fmts[] = {
		{ GL_ALPHA, "ALPHA", 1 }, { GL_LUMINANCE, "LUMINANCE", 1 }, { GL_RGBA, "RGBA", 4 } };
	static const int sizes[] = { 256, 512, 1024, 2048 };
	unsigned char *data = calloc ((size_t) 2048 * 2048, 1);
	if (!data) {
		probe_log ("gpu : ERREUR, banc des textures sans memoire");
		return;
	}
	__real_glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
	for (unsigned f = 0; f < 3; f++)
		for (unsigned s = 0; s < 4; s++) {
			int size = sizes[s];
			if (fmts[f].bpp == 4 && size > 1024)
				continue; // 16 Mo : trop pour la memoire restante
			GLuint tex;
			__real_glGenTextures (1, &tex);
			__real_glBindTexture (GL_TEXTURE_2D, tex);
			__real_glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			__real_glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			double alloc = tex_time (1, fmts[f].fmt, size, 0, NULL, 1);
			double sub1 = tex_time (0, fmts[f].fmt, size, 64, data, 1);  // premier envoi partiel
			double sub = tex_time (0, fmts[f].fmt, size, 64, data, 3);   // suivants
			double row = tex_time (0, fmts[f].fmt, size, 16, data, 3);   // 16x16
			double full = tex_time (1, fmts[f].fmt, size, 0, data, 2);   // envoi complet
			// Partiel juste après un glFlush (commandes envoyées au GPU).
			glClear (GL_COLOR_BUFFER_BIT);
			glFlush ();
			double used = tex_time (0, fmts[f].fmt, size, 64, data, 1);
			__real_glFinish ();
			__real_glDeleteTextures (1, &tex);
			probe_log ("gl banc %-9s %4d : alloc %.2f, partiel 64 %.2f puis %.2f, partiel 16 %.2f, complet %.2f, apres flush %.2f ms",
				fmts[f].name, size, alloc, sub1, sub, row, full, used);
		}
	__real_glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
	free (data);
}

// ---------------------------------------------------------------------------
// Banc du premier dessin (D32). Au run 41, le premier dessin après l'envoi
// d'une texture neuve coûte 275 ms en 1024x1024 et 1,2 s en 2048x2048 : il
// semble suivre le nombre de texels. On mesure ce coût selon la taille, le
// format et la forme (puissance de 2 ou non), puis une mise à jour partielle
// d'une texture déjà dessinée et le dessin qui la suit.

static GLuint
drawbench_program (void)
{
	static const char *vs = "attribute vec2 p; varying vec2 t; void main () { t = p * 0.5 + 0.5; gl_Position = vec4 (p, 0.0, 1.0); }";
	static const char *fs = "precision mediump float; varying vec2 t; uniform sampler2D s; void main () { gl_FragColor = texture2D (s, t); }";
	GLuint prog = glCreateProgram ();
	const char *src[2] = { vs, fs };
	for (int i = 0; i < 2; i++) {
		GLuint sh = glCreateShader (i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
		glShaderSource (sh, 1, &src[i], NULL);
		glCompileShader (sh);
		glAttachShader (prog, sh);
		glDeleteShader (sh);
	}
	glBindAttribLocation (prog, 0, "p");
	glLinkProgram (prog);
	GLint ok = 0;
	glGetProgramiv (prog, GL_LINK_STATUS, &ok);
	if (!ok) {
		probe_log ("gl banc dessin : ERREUR, programme refuse");
		glDeleteProgram (prog);
		return 0;
	}
	return prog;
}

// Un dessin plein écran ; rend le temps de l'appel, et celui du glFinish.
static double
drawbench_draw (double *finish)
{
	double t0 = stat_now ();
	__real_glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
	double t1 = stat_now ();
	__real_glFinish ();
	*finish = stat_now () - t1;
	return t1 - t0;
}

void
gpu_drawbench (void)
{
	static const struct { GLenum fmt; const char *name; int bpp, w, h; } cases[] = {
		{ GL_ALPHA, "ALPHA", 1, 256, 256 },   { GL_ALPHA, "ALPHA", 1, 512, 512 },
		{ GL_ALPHA, "ALPHA", 1, 1024, 1024 }, { GL_ALPHA, "ALPHA", 1, 2048, 2048 },
		{ GL_ALPHA, "ALPHA", 1, 512, 500 },   { GL_ALPHA, "ALPHA", 1, 1000, 1000 },
		{ GL_ALPHA, "ALPHA", 1, 1024, 1000 }, { GL_LUMINANCE, "LUMINANCE", 1, 1024, 1024 },
		{ GL_RGBA, "RGBA", 4, 512, 512 },     { GL_RGBA, "RGBA", 4, 1024, 1024 },
		{ GL_RGBA, "RGBA", 4, 1000, 1000 } };
	static const GLfloat quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
	unsigned char *data = malloc ((size_t) 2048 * 2048);
	GLuint prog = data ? drawbench_program () : 0;
	if (!prog) {
		probe_log ("gl banc dessin : ERREUR, abandon");
		free (data);
		return;
	}
	for (size_t i = 0; i < (size_t) 2048 * 2048; i++)
		data[i] = (unsigned char) (i * 7);
	glUseProgram (prog);
	glUniform1i (glGetUniformLocation (prog, "s"), 0);
	glBindBuffer (GL_ARRAY_BUFFER, 0);
	glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, quad);
	glEnableVertexAttribArray (0);
	__real_glActiveTexture (GL_TEXTURE0);
	__real_glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
	for (unsigned c = 0; c < sizeof (cases) / sizeof (cases[0]); c++) {
		GLuint tex;
		GLenum fmt = cases[c].fmt;
		double fin1, fin2, fin3, fin4;
		while (glGetError ())
			;
		__real_glGenTextures (1, &tex);
		__real_glBindTexture (GL_TEXTURE_2D, tex);
		__real_glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		__real_glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		// Obligatoire en ES 2 pour une taille qui n'est pas une puissance de 2.
		__real_glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		__real_glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		double t = stat_now ();
		__real_glTexImage2D (GL_TEXTURE_2D, 0, (GLint) fmt, cases[c].w, cases[c].h, 0, fmt, GL_UNSIGNED_BYTE, data);
		double up = stat_now () - t;
		double d1 = drawbench_draw (&fin1);
		double d2 = drawbench_draw (&fin2);
		t = stat_now ();
		__real_glTexSubImage2D (GL_TEXTURE_2D, 0, 32, 32, 64, 64, fmt, GL_UNSIGNED_BYTE, data);
		double sub = stat_now () - t;
		double d3 = drawbench_draw (&fin3);
		double d4 = drawbench_draw (&fin4);
		GLenum err = glGetError ();
		__real_glDeleteTextures (1, &tex);
		probe_log ("gl banc dessin %-9s %4dx%-4d : envoi %.1f, dessin 1 %.1f + %.1f, dessin 2 %.1f + %.1f, partiel 64 %.1f, dessin 3 %.1f + %.1f, dessin 4 %.1f + %.1f ms%s",
			cases[c].name, cases[c].w, cases[c].h, up, d1, fin1, d2, fin2, sub, d3, fin3, d4, fin4, err ? ", ERREUR GL" : "");
	}
	__real_glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
	__real_glBindTexture (GL_TEXTURE_2D, 0);
	glDisableVertexAttribArray (0);
	glUseProgram (0);
	glDeleteProgram (prog);
	free (data);
}

// ---------------------------------------------------------------------------
// Textures de rendu (run 46, PKPROBE_GL_FBOTEST=1). Hypothèse du run 45, lue dans
// la source de PVR_PSP2 : KEGL_SGXCreateRenderSurface échoue quand le stock de
// synchros est vide, et chaque texture chargée en prend une (sans vérifier l'échec).
// On crée des cibles de rendu après 0, 8, 16… textures, puis on rend des textures au
// pilote pour voir si la cible passe. Chaque cible est effacée en vert et relue.

typedef struct { GLuint tex, fbo; } Target;

static GLenum
target_open (Target *t, int w, int h)
{
	__real_glGenTextures (1, &t->tex);
	__real_glBindTexture (GL_TEXTURE_2D, t->tex);
	__real_glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	__real_glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	__real_glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	__real_glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	__real_glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	glGenFramebuffers (1, &t->fbo);
	__real_glBindFramebuffer (GL_FRAMEBUFFER, t->fbo);
	__real_glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->tex, 0);
	return __real_glCheckFramebufferStatus (GL_FRAMEBUFFER);
}

static void
target_close (Target *t)
{
	__real_glBindFramebuffer (GL_FRAMEBUFFER, 0);
	glDeleteFramebuffers (1, &t->fbo);
	__real_glDeleteTextures (1, &t->tex);
}

static void
target_try (const char *what, int loaded, int w, int h)
{
	Target t;
	unsigned char px[4] = { 0 };
	while (glGetError ())
		;
	GLenum status = target_open (&t, w, h);
	if (status == GL_FRAMEBUFFER_COMPLETE) {
		glViewport (0, 0, w, h);
		glClearColor (0, 1, 0, 1);
		glClear (GL_COLOR_BUFFER_BIT);
		__real_glReadPixels (w / 2, h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
	}
	GLenum err = glGetError ();
	probe_log ("gl test cible : %s, %d textures, %dx%d : etat 0x%x%s, pixel relu %d %d %d %d, erreur GL 0x%x", what, loaded, w, h,
		(unsigned) status, status == GL_FRAMEBUFFER_COMPLETE ? " (complete)" : " (REFUSEE)", px[0], px[1], px[2], px[3], (unsigned) err);
	target_close (&t);
	__real_glFinish ();
}

void
gpu_fbotest (void)
{
	enum { MAX = 64, SIDE = 64 };
	static const GLfloat quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
	static GLuint tex[MAX];
	static Target targets[MAX];
	static unsigned char data[SIDE * SIDE * 4];
	GLuint prog = drawbench_program ();
	if (!prog)
		return;
	glUseProgram (prog);
	glUniform1i (glGetUniformLocation (prog, "s"), 0);
	glBindBuffer (GL_ARRAY_BUFFER, 0);
	glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, quad);
	glEnableVertexAttribArray (0);
	__real_glActiveTexture (GL_TEXTURE0);

	target_try ("au depart", 0, 960, 544);
	target_try ("au depart", 0, 64, 64);
	int n = 0;
	for (; n < MAX; n++) {
		if (n && n % 8 == 0)
			target_try ("textures chargees et dessinees", n, 960, 544);
		__real_glGenTextures (1, &tex[n]);
		__real_glBindTexture (GL_TEXTURE_2D, tex[n]);
		__real_glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		__real_glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA, SIDE, SIDE, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
		glViewport (0, 0, SIDE, SIDE);
		__real_glDrawArrays (GL_TRIANGLE_STRIP, 0, 4); // le pilote ne la charge qu'au premier dessin
	}
	__real_glFinish ();
	target_try ("textures chargees et dessinees", n, 960, 544);
	// Les plus anciennes d'abord : ce sont elles qui tiennent les synchros.
	int freed = 0;
	for (int step = 1; step <= 4; step++) {
		int until = 1 << step; // 2, 4, 8, 16
		__real_glDeleteTextures (until - freed, tex + freed);
		freed = until;
		__real_glFinish ();
		target_try ("apres suppression des plus anciennes", n - freed, 960, 544);
	}
	__real_glDeleteTextures (n - freed, tex + freed);
	__real_glFinish ();

	int open = 0;
	while (open < MAX && target_open (&targets[open], 128, 128) == GL_FRAMEBUFFER_COMPLETE)
		open++;
	probe_log ("gl test cible : %d cibles de 128x128 ouvertes en meme temps, sans autre texture%s", open, open == MAX ? " (maximum du test)" : "");
	for (int i = 0; i < open + (open < MAX); i++)
		target_close (&targets[i]);
	glDisableVertexAttribArray (0);
	glUseProgram (0);
	glDeleteProgram (prog);
	probe_log ("gl test cible : OK, fini");
}
