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

void probe_log (const char *fmt, ...);

void probe_mem_log (const char *step); // main.c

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
	unsigned rv = PVRSRVCreateVirtualAppHint (&hint);
	probe_log ("gpu : reglages du pilote, memoire %u Ko, parametres %u Ko, textures %u Ko en RAM et %u Ko en CDRAM (extension auto %d et %d)",
		hint.ui32DriverMemorySize / 1024, hint.ui32ParamBufferSize / 1024, hint.ui32UNCTexHeapSize / 1024,
		hint.ui32CDRAMTexHeapSize / 1024, hint.bEnableUNCAutoExtend, hint.bEnableCDRAMAutoExtend);
	probe_mem_log ("apres les modules du pilote");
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
	probe_log ("gpu : copies de textures (PKPROBE_GL_SHADOW) %s", shadow_on () ? "actives" : "inactives");
	probe_mem_log ("apres le contexte GLES2");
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
static int g_shadow = -1; // -1 : pas encore lu dans l'environnement
static int g_sub_logged;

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
	__real_glPixelStorei (a, b);
}

void
__wrap_glDeleteTextures (GLsizei n, const GLuint *t)
{
	for (GLsizei i = 0; i < n; i++)
		tex_remove (t[i]);
	__real_glDeleteTextures (n, t);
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
	int src_stride = (row + g_unpack_align - 1) / g_unpack_align * g_unpack_align;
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
	TexInfo *ti = a == GL_TEXTURE_2D && b == 0 ? tex_find (id, 1) : NULL;
	if (!ti)
		return;
	free (ti->shadow);
	memset (ti, 0, sizeof (*ti));
	ti->id = id;
	ti->w = d;
	ti->h = e;
	ti->fmt0 = g;
	ti->t_upload = stat_now ();
	ti->uploads = 1;
	int bpp = bytes_per_pixel (g, h);
	if (!bpp || !shadow_on ())
		return;
	ti->bpp = bpp;
	ti->ifmt = (GLenum) c;
	ti->fmt = g;
	ti->type = h;
	ti->shadow = calloc ((size_t) d * e, bpp);
	if (ti->shadow && i)
		copy_rows (ti->shadow, d * bpp, i, d, e, bpp);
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
		GLint align = g_unpack_align;
		__real_glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
		__real_glTexImage2D (GL_TEXTURE_2D, 0, (GLint) ti->ifmt, ti->w, ti->h, 0, ti->fmt, ti->type, ti->shadow);
		__real_glPixelStorei (GL_UNPACK_ALIGNMENT, align);
		g_tex_bytes += (unsigned long long) ti->w * ti->h * ti->bpp;
	} else {
		__real_glTexSubImage2D (a, b, c, d, e, f, g, h, i);
		g_tex_bytes += (unsigned long long) e * f * 4;
	}
	if (ti) {
		ti->t_upload = stat_now ();
		ti->uploads++;
	}
	double dt = stat_now () - t;
	g_ms[STAT_glTexSubImage2D] += dt;
	g_calls[STAT_glTexSubImage2D]++;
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
	if (name != GL_EXTENSIONS || !r || !shadow_on ())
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
	__real_glBindTexture (a, b);
	g_ms[STAT_glBindTexture] += stat_now () - t;
	g_calls[STAT_glBindTexture]++;
}

WRAP_SIMPLE (glCompileShader, (GLuint a), (a))
WRAP_SIMPLE (glLinkProgram, (GLuint a), (a))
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

// glDrawArrays : 4,4 ms par appel dans la vue C# (run 18) contre 0,025 ms
// dans le banc C. Les appels de plus de 2 ms sont décrits, 30 au plus.
void
__wrap_glDrawArrays (GLenum a, GLint b, GLsizei c)
{
	static int logged;
	double t = stat_now ();
	__real_glDrawArrays (a, b, c);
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
WRAP_SIMPLE (glDrawElements, (GLenum a, GLsizei b, GLenum c, const void *d), (a, b, c, d))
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
	snprintf (line + n, sizeof (line) - n, " ; textures %.1f Ko", (double) g_tex_bytes / 1024.0 / frames);
	probe_log ("%s", line);
	memset (g_calls, 0, sizeof (g_calls));
	memset (g_ms, 0, sizeof (g_ms));
	g_tex_bytes = 0;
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
			glGenTextures (1, &tex);
			__real_glBindTexture (GL_TEXTURE_2D, tex);
			glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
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
			glDeleteTextures (1, &tex);
			probe_log ("gl banc %-9s %4d : alloc %.2f, partiel 64 %.2f puis %.2f, partiel 16 %.2f, complet %.2f, apres flush %.2f ms",
				fmts[f].name, size, alloc, sub1, sub, row, full, used);
		}
	__real_glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
	free (data);
}
