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
