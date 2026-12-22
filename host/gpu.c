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
#include <stdio.h>
#include <string.h>
#include <time.h>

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

void probe_log (const char *fmt, ...);

// Mémoire libre de l'utilisateur, en Mo (Vita) ; -1 en G0. love-vita a vu
// 76 Mo partir à la création de la fenêtre (K9).
static int
free_user_mb (void)
{
#ifdef __vita__
	SceKernelFreeMemorySizeInfo info;
	info.size = sizeof (info);
	if (sceKernelGetFreeMemorySize (&info) == 0)
		return info.size_user / (1024 * 1024);
#endif
	return -1;
}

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
	load_module ("vs0:sys/external/libc.suprx");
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
	unsigned rv = PVRSRVCreateVirtualAppHint (&hint);
	probe_log ("gpu : apphints -> %u", rv);
	return 0;
}
#endif

int
gpu_init (void)
{
	if (g_state)
		return g_state > 0 ? 0 : -1;
	g_state = -1;
	int free_before = free_user_mb ();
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
	EGLint major = 0, minor = 0;
	if (g_dpy == EGL_NO_DISPLAY || !eglInitialize (g_dpy, &major, &minor)) {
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
	EGLContext ctx = eglCreateContext (g_dpy, cfg, EGL_NO_CONTEXT, ctx_attr);
	if (ctx == EGL_NO_CONTEXT || !eglMakeCurrent (g_dpy, g_surf, g_surf, ctx)) {
		probe_log ("gpu : ERREUR, contexte GLES2 (0x%x)", eglGetError ());
		return -1;
	}
	eglSwapInterval (g_dpy, 0);
	probe_log ("gpu : memoire utilisateur libre %d Mo avant le pilote, %d Mo apres le contexte", free_before, free_user_mb ());
	probe_log ("gpu : EGL %d.%d, %s, %s", major, minor, glGetString (GL_VERSION), glGetString (GL_RENDERER));
	const char *ext = (const char *) glGetString (GL_EXTENSIONS);
	probe_log ("gpu : extensions %s", ext ? ext : "(aucune)");
	g_state = 1;
	return 0;
}

void
gpu_swap (void)
{
	if (g_state > 0)
		eglSwapBuffers (g_dpy, g_surf);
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
	X (glFinish, (void), ())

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

void
__wrap_glTexImage2D (GLenum a, GLint b, GLint c, GLsizei d, GLsizei e, GLint f, GLenum g, GLenum h, const void *i)
{
	double t = stat_now ();
	__real_glTexImage2D (a, b, c, d, e, f, g, h, i);
	g_ms[STAT_glTexImage2D] += stat_now () - t;
	g_calls[STAT_glTexImage2D]++;
	if (i)
		g_tex_bytes += (unsigned long long) d * e * 4;
}

void
__wrap_glTexSubImage2D (GLenum a, GLint b, GLint c, GLint d, GLsizei e, GLsizei f, GLenum g, GLenum h, const void *i)
{
	double t = stat_now ();
	__real_glTexSubImage2D (a, b, c, d, e, f, g, h, i);
	g_ms[STAT_glTexSubImage2D] += stat_now () - t;
	g_calls[STAT_glTexSubImage2D]++;
	g_tex_bytes += (unsigned long long) e * f * 4;
}

WRAP_SIMPLE (glCompileShader, (GLuint a), (a))
WRAP_SIMPLE (glLinkProgram, (GLuint a), (a))
WRAP_SIMPLE (glBufferData, (GLenum a, GLsizeiptr b, const void *c, GLenum d), (a, b, c, d))
WRAP_SIMPLE (glBufferSubData, (GLenum a, GLintptr b, GLsizeiptr c, const void *d), (a, b, c, d))
WRAP_SIMPLE (glDrawArrays, (GLenum a, GLint b, GLsizei c), (a, b, c))
WRAP_SIMPLE (glDrawElements, (GLenum a, GLsizei b, GLenum c, const void *d), (a, b, c, d))
WRAP_SIMPLE (glReadPixels, (GLint a, GLint b, GLsizei c, GLsizei d, GLenum e, GLenum f, void *g), (a, b, c, d, e, f, g))
WRAP_SIMPLE (glUseProgram, (GLuint a), (a))
WRAP_SIMPLE (glBindTexture, (GLenum a, GLuint b), (a, b))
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
	snprintf (line + n, sizeof (line) - n, " ; textures %.1f Ko", (double) g_tex_bytes / 1024.0 / frames);
	probe_log ("%s", line);
	memset (g_calls, 0, sizeof (g_calls));
	memset (g_ms, 0, sizeof (g_ms));
	g_tex_bytes = 0;
}
