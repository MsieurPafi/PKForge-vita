// U1 : banc d'essai de Skia en C, par l'API C de SkiaSharp, sans Mono ni code
// managé. Sert à séparer le coût du raster natif de celui de l'interpréteur
// (run 11 : 326 ms par image pour un dégradé et une image plein écran).
// Lancé par l'hôte avant Mono quand app.txt contient PKPROBE_SKIA_BENCH=1.
// U2 : avec un build GPU (PKPROBE_HAVE_SKIA_GPU) et PKPROBE_GPU=1, le même
// banc tourne aussi au GPU (Ganesh, OpenGL ES 2), image par image jusqu'au
// swap EGL, pour comparer.
// Fichiers lus dans le dossier d'app : ui/wallpaper.png, ui/icons.png, fonts/…
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "include/c/sk_canvas.h"
#include "include/c/sk_data.h"
#include "include/c/sk_font.h"
#include "include/c/sk_image.h"
#include "include/c/sk_paint.h"
#include "include/c/sk_path.h"
#include "include/c/sk_patheffect.h"
#include "include/c/sk_rrect.h"
#include "include/c/sk_shader.h"
#include "include/c/sk_surface.h"
#include "include/c/sk_typeface.h"

#include "skia_bench.h"
#include "include/c/gr_context.h"
#ifdef PKPROBE_HAVE_SKIA_GPU
#include "gpu.h"
#endif

#define W 960
#define H 544
#define FRAMES 30

typedef void (*BenchFn) (sk_canvas_t *canvas, int frame);

static sk_paint_t *g_grad, *g_veil, *g_plain, *g_text;
// Primitives des peintres de PKForge.Chrome (run 17).
static sk_paint_t *g_fill, *g_rgrad, *g_dash, *g_stroke;
static sk_path_t *g_banner;
static sk_image_t *g_wall, *g_sheet;
// GPU : la planche (480×4110) dépasse la texture maximale du SGX (4096, run
// 15) ; elle est coupée en deux textures à la ligne d'icônes 68 (y = 2040).
#define SHEET_SPLIT 2040
static sk_image_t *g_sheet_lo;
// Icônes séparées, une image chacune, comme les reçoit PKForge.Chrome.
#define ICONS 360
static sk_image_t *g_icon[ICONS];
// Les jeux d'images par backend : g_wall, g_sheet, g_sheet_lo et g_icon
// pointent sur l'un ou l'autre pendant une mesure.
typedef struct {
	sk_image_t *wall, *sheet, *sheet_lo, *icon[ICONS];
	int ready;
} ImageSet;
static ImageSet g_raster, g_tex;

static void
use_set (const ImageSet *set)
{
	g_wall = set->wall;
	g_sheet = set->sheet;
	g_sheet_lo = set->sheet_lo;
	memcpy (g_icon, set->icon, sizeof (g_icon));
}
static sk_font_t *g_font;
static int g_failed;

// Pas sk_data_new_from_file : SkData::MakeFromFILE passe par mmap, qui est un
// stub ENOSYS sur la Vita, et rend nullptr sans relire le fichier (run 12).
static sk_image_t *
load_image (const char *path)
{
	FILE *f = fopen (path, "rb");
	if (!f)
		return NULL;
	fseek (f, 0, SEEK_END);
	long size = ftell (f);
	fseek (f, 0, SEEK_SET);
	sk_image_t *img = NULL;
	void *buf = size > 0 ? malloc ((size_t) size) : NULL;
	if (buf && fread (buf, 1, (size_t) size, f) == (size_t) size) {
		sk_data_t *d = sk_data_new_with_copy (buf, (size_t) size);
		img = sk_image_new_from_encoded (d);
		sk_data_unref (d);
	}
	free (buf);
	fclose (f);
	if (!img)
		probe_log ("skia natif : ERREUR, %s illisible", path);
	return img;
}

static void
bench_clear (sk_canvas_t *c, int f)
{
	sk_canvas_clear (c, 0xFF000000u | (unsigned) f);
}

static void
bench_gradient (sk_canvas_t *c, int f)
{
	(void) f;
	sk_rect_t r = { 0, 0, W, H };
	sk_canvas_draw_rect (c, &r, g_grad);
}

static void
bench_image (sk_canvas_t *c, int f)
{
	sk_rect_t src = { 0, 0, 256, 256 };
	sk_rect_t dst = { (float) (f % 40), 0, (float) (W - 40 + f % 40), H };
	sk_sampling_options_t s;
	memset (&s, 0, sizeof (s));
	s.fFilter = LINEAR_SK_FILTER_MODE;
	sk_canvas_draw_image_rect (c, g_wall, &src, &dst, &s, g_plain);
}

static void
bench_image_nearest (sk_canvas_t *c, int f)
{
	sk_rect_t src = { 0, 0, 256, 256 };
	sk_rect_t dst = { (float) (f % 40), 0, (float) (W - 40 + f % 40), H };
	sk_sampling_options_t s;
	memset (&s, 0, sizeof (s));
	s.fFilter = NEAREST_SK_FILTER_MODE;
	sk_canvas_draw_image_rect (c, g_wall, &src, &dst, &s, g_plain);
}

// Le voile dégradé semi-transparent de PKForge, sur toute l'image.
static void
bench_gradient_veil (sk_canvas_t *c, int f)
{
	(void) f;
	sk_rect_t r = { 0, 0, W, H };
	sk_canvas_draw_rect (c, &r, g_veil);
}

// La charge de la vue des boîtes : 360 icônes 40×30 tirées de la planche,
// agrandies ×1,2 en plus proche voisin.
static void
bench_icons (sk_canvas_t *c, int f)
{
	sk_sampling_options_t s;
	memset (&s, 0, sizeof (s));
	s.fFilter = NEAREST_SK_FILTER_MODE;
	for (int i = 0; i < ICONS; i++) {
		int n = 1 + (i * 7 + f) % 1500;
		float sy = (float) (n / 12 * 30);
		sk_image_t *sheet = g_sheet;
		if (g_sheet_lo && sy >= SHEET_SPLIT) {
			sheet = g_sheet_lo;
			sy -= SHEET_SPLIT;
		}
		sk_rect_t src = { (float) (n % 12 * 40), sy, (float) (n % 12 * 40 + 40), sy + 30 };
		float x = (float) (i % 20 * 48), y = (float) (i / 20 * 30);
		sk_rect_t dst = { x, y, x + 48, y + 36 };
		sk_canvas_draw_image_rect (c, sheet, &src, &dst, &s, g_plain);
	}
}

// Les mêmes 360 icônes, mais chacune dans sa propre image (au GPU : sa propre
// texture). C'est ce que fait PKForge.Chrome ; love-vita a mesuré un stock de
// 31 synchros partagé par les textures (K1).
static void
bench_icons_separate (sk_canvas_t *c, int f)
{
	sk_sampling_options_t s;
	memset (&s, 0, sizeof (s));
	s.fFilter = NEAREST_SK_FILTER_MODE;
	for (int i = 0; i < ICONS; i++) {
		sk_image_t *img = g_icon[(i + f) % ICONS];
		if (!img)
			continue;
		float x = (float) (i % 20 * 48), y = (float) (i / 20 * 30);
		sk_rect_t dst = { x, y, x + 48, y + 36 };
		sk_canvas_draw_image_rect (c, img, NULL, &dst, &s, g_plain);
	}
}

// Découpe les 360 icônes de la planche raster, en images raster (ctx NULL)
// ou en textures.
static int
make_icons (sk_image_t *icon[ICONS], gr_direct_context_t *ctx)
{
	int made = 0;
	for (int i = 0; i < ICONS; i++) {
		int n = 1 + (i * 7) % 1500;
		sk_irect_t r = { n % 12 * 40, n / 12 * 30, n % 12 * 40 + 40, n / 12 * 30 + 30 };
		sk_image_t *img = sk_image_make_subset_raster (g_raster.sheet, &r);
#ifdef PKPROBE_HAVE_SKIA_GPU
		if (img && ctx) {
			sk_image_t *tex = sk_image_make_texture_image (img, ctx, false, true);
			sk_image_unref (img);
			img = tex;
		}
#else
		(void) ctx;
#endif
		icon[i] = img;
		made += img != NULL;
	}
	return made;
}

static void
bench_text (sk_canvas_t *c, int f)
{
	static const char *line = "Boite 12  29/30  ALL BOXES  Open Move Back";
	for (int i = 0; i < 30; i++)
		sk_canvas_draw_simple_text (c, line, strlen (line), UTF8_SK_TEXT_ENCODING, 10.0f + (float) (f % 7), 18.0f * (float) (i + 1), g_font, g_text);
}

// La vue des boîtes en une image : fond, dégradé, icônes, texte. C'est le
// repère d'U2 (20 i/s, soit 50 ms).
static void
bench_scene (sk_canvas_t *c, int f)
{
	bench_image (c, f);
	bench_gradient_veil (c, f);
	bench_icons (c, f);
	bench_text (c, f);
}

// Les primitives que BankOverviewPaint et StoragePaint emploient, pour 12
// cartes de boîte (run 16 : au GPU, la vue en C# passe 3,6 s par image dans
// le flush, alors que les mesures ci-dessus tiennent en 19 ms).
static void
card_rect (int i, sk_rect_t *r)
{
	float x = 12.0f + (float) (i % 4) * 236.0f, y = 96.0f + (float) (i / 4) * 150.0f;
	r->left = x;
	r->top = y;
	r->right = x + 224.0f;
	r->bottom = y + 140.0f;
}

static void
rrect_of (sk_rrect_t *rr, const sk_rect_t *r, float rad)
{
	sk_rrect_set_rect_xy (rr, r, rad, rad);
}

// 5 rectangles arrondis antialiasés par carte (cadre, puits, teinte, plaque, puce).
static void
bench_rrect (sk_canvas_t *c, int f)
{
	static const float rad[5] = { 18, 12, 10, 8, 3 };
	sk_rrect_t *rr = sk_rrect_new ();
	for (int i = 0; i < 12; i++) {
		sk_rect_t r;
		card_rect (i, &r);
		for (int k = 0; k < 5; k++) {
			sk_rect_t q = { r.left + k * 6 + (f & 1), r.top + k * 6, r.right - k * 6, r.bottom - k * 6 };
			rrect_of (rr, &q, rad[k]);
			sk_paint_set_color (g_fill, 0xC0204060u + (unsigned) (k * 0x101010));
			sk_canvas_draw_rrect (c, rr, g_fill);
		}
	}
	sk_rrect_delete (rr);
}

// Un rectangle arrondi rempli d'un dégradé à 3 arrêts par carte (StoragePaint).
static void
bench_rrect_gradient (sk_canvas_t *c, int f)
{
	sk_rrect_t *rr = sk_rrect_new ();
	for (int i = 0; i < 12; i++) {
		sk_rect_t r;
		card_rect (i, &r);
		r.left += (float) (f & 1);
		rrect_of (rr, &r, 18);
		sk_canvas_draw_rrect (c, rr, g_rgrad);
	}
	sk_rrect_delete (rr);
}

// Clip arrondi antialiasé puis le fond de la carte dedans (StoragePaint l. 73).
static void
bench_clip (sk_canvas_t *c, int f)
{
	sk_rrect_t *rr = sk_rrect_new ();
	sk_sampling_options_t s;
	memset (&s, 0, sizeof (s));
	s.fFilter = LINEAR_SK_FILTER_MODE;
	sk_rect_t src = { 0, 0, 256, 256 };
	for (int i = 0; i < 12; i++) {
		sk_rect_t r;
		card_rect (i, &r);
		r.left += (float) (f & 1);
		rrect_of (rr, &r, 25);
		sk_canvas_save (c);
		sk_canvas_clip_rrect_with_operation (c, rr, INTERSECT_SK_CLIPOP, true);
		sk_canvas_draw_image_rect (c, g_wall, &src, &r, &s, g_plain);
		sk_canvas_restore (c);
	}
	sk_rrect_delete (rr);
}

// Un chemin courbe antialiasé rempli par carte (bannière, l. 244 et 280).
static void
bench_path (sk_canvas_t *c, int f)
{
	for (int i = 0; i < 12; i++) {
		sk_rect_t r;
		card_rect (i, &r);
		sk_canvas_save (c);
		sk_canvas_translate (c, r.left + (float) (f & 1), r.top);
		sk_canvas_draw_path (c, g_banner, g_fill);
		sk_canvas_restore (c);
	}
}

// Un contour pointillé arrondi par carte (l. 187), et un contour plein.
static void
bench_dash (sk_canvas_t *c, int f)
{
	sk_rrect_t *rr = sk_rrect_new ();
	for (int i = 0; i < 12; i++) {
		sk_rect_t r;
		card_rect (i, &r);
		r.left += (float) (f & 1);
		rrect_of (rr, &r, 18);
		sk_canvas_draw_rrect (c, rr, g_dash);
	}
	sk_rrect_delete (rr);
}

static void
bench_stroke (sk_canvas_t *c, int f)
{
	sk_rrect_t *rr = sk_rrect_new ();
	for (int i = 0; i < 12; i++) {
		sk_rect_t r;
		card_rect (i, &r);
		r.left += (float) (f & 1);
		rrect_of (rr, &r, 18);
		sk_canvas_draw_rrect (c, rr, g_stroke);
	}
	sk_rrect_delete (rr);
}

// Fin d'image : rien en raster ; au GPU, envoi des commandes et swap EGL.
typedef void (*EndFn) (void);
static EndFn g_end;
#ifdef PKPROBE_HAVE_SKIA_GPU
static void gpu_wait (void) { gpu_finish (); }
#else
static void gpu_wait (void) {}
#endif

static void
run (const char *name, sk_surface_t *surface, BenchFn fn, double (*now) (void), const char *tag)
{
	sk_canvas_t *c = sk_surface_get_canvas (surface);
	// Premier passage, mesuré à part : caches de glyphes, pipelines, textures,
	// et au GPU la compilation des shaders (150 à 200 ms chacun, love-vita K13).
	double t = now ();
	fn (c, 0);
	if (g_end)
		g_end ();
	if (g_end)
		gpu_wait ();
	double first = now () - t;
#ifdef PKPROBE_HAVE_SKIA_GPU
	if (g_end)
		gpu_stats_log ("premiere", 1); // remise à zéro, la première image à part
#endif
	t = now ();
	for (int f = 0; f < FRAMES; f++) {
		fn (c, f);
		if (g_end)
			g_end ();
	}
	if (g_end)
		gpu_wait (); // le GPU a fini les images comptées
	double ms = (now () - t) / FRAMES;
	probe_log ("skia natif [%s] %-10s : %7.2f ms par image (premiere %.1f ms)", tag, name, ms, first);
#ifdef PKPROBE_HAVE_SKIA_GPU
	if (g_end)
		gpu_stats_log (name, FRAMES);
#endif
}

// sk_image_new_from_encoded décode à la demande : sans copie décodée, chaque
// sous-image redécode toute la planche (run 16 : 388 s pour 360 icônes).
static sk_image_t *
decoded (sk_image_t *img)
{
	if (!img)
		return NULL;
	sk_image_t *r = sk_image_make_raster_image (img);
	sk_image_unref (img);
	return r;
}

// Charge les données une fois. 0 si tout est là.
static int
load_data (void)
{
	if (!g_grad) {
		sk_point_t pts[2] = { { 0, 0 }, { W, H } };
		sk_color_t colors[2] = { 0xFF191970u, 0xFF008080u };
		sk_shader_t *shader = sk_shader_new_linear_gradient (pts, colors, NULL, 2, CLAMP_SK_SHADER_TILEMODE, NULL);
		g_grad = sk_paint_new ();
		sk_paint_set_shader (g_grad, shader);
		sk_shader_unref (shader);
		g_veil = sk_paint_new ();
		sk_color_t veil[2] = { 0x60000000u, 0xC0000000u };
		shader = sk_shader_new_linear_gradient (pts, veil, NULL, 2, CLAMP_SK_SHADER_TILEMODE, NULL);
		sk_paint_set_shader (g_veil, shader);
		sk_shader_unref (shader);
		g_plain = sk_paint_new ();
		g_fill = sk_paint_new ();
		sk_paint_set_antialias (g_fill, true);
		sk_paint_set_color (g_fill, 0xC0306090u);
		g_rgrad = sk_paint_new ();
		sk_paint_set_antialias (g_rgrad, true);
		sk_point_t gp[2] = { { 0, 0 }, { 0, 140 } };
		sk_color_t gc[3] = { 0xFF203040u, 0xEB203040u, 0x78203040u };
		float gpos[3] = { 0, 0.55f, 1 };
		shader = sk_shader_new_linear_gradient (gp, gc, gpos, 3, CLAMP_SK_SHADER_TILEMODE, NULL);
		sk_paint_set_shader (g_rgrad, shader);
		sk_shader_unref (shader);
		g_dash = sk_paint_new ();
		sk_paint_set_antialias (g_dash, true);
		sk_paint_set_style (g_dash, STROKE_SK_PAINT_STYLE);
		sk_paint_set_stroke_width (g_dash, 2.5f);
		sk_paint_set_color (g_dash, 0xFFF0C040u);
		float iv[2] = { 18, 12 };
		sk_path_effect_t *pe = sk_path_effect_create_dash (iv, 2, 0);
		sk_paint_set_path_effect (g_dash, pe);
		sk_path_effect_unref (pe);
		g_stroke = sk_paint_new ();
		sk_paint_set_antialias (g_stroke, true);
		sk_paint_set_style (g_stroke, STROKE_SK_PAINT_STYLE);
		sk_paint_set_stroke_width (g_stroke, 1.5f);
		sk_paint_set_color (g_stroke, 0xFF80C0FFu);
		g_banner = sk_path_new ();
		sk_path_move_to (g_banner, 0, 0);
		sk_path_line_to (g_banner, 180, 0);
		sk_path_cubic_to (g_banner, 200, 0, 210, 12, 224, 24);
		sk_path_line_to (g_banner, 224, 30);
		sk_path_cubic_to (g_banner, 160, 34, 60, 34, 0, 30);
		sk_path_close (g_banner);
		g_text = sk_paint_new ();
		sk_paint_set_antialias (g_text, true);
		sk_paint_set_color (g_text, 0xFFFFFFFFu);
		g_raster.wall = decoded (load_image ("ui/wallpaper.png"));
		g_raster.sheet = decoded (load_image ("ui/icons.png"));
		sk_typeface_t *face = sk_typeface_create_from_file ("fonts/MPLUSRounded1c-Bold.ttf", 0);
		g_font = sk_font_new_with_values (face, 26.0f, 1.0f, 0.0f);
		if (!face)
			probe_log ("skia natif : ERREUR, fonts/MPLUSRounded1c-Bold.ttf illisible");
		g_failed = !g_raster.wall || !g_raster.sheet || !face;
		if (!g_failed) {
			make_icons (g_raster.icon, NULL);
			g_raster.ready = 1;
		}
	}
	return g_failed ? -1 : 0;
}

static void
run_all (sk_surface_t *surface, double (*now) (void), const char *tag)
{
	run ("clear", surface, bench_clear, now, tag);
	run ("degrade", surface, bench_gradient, now, tag);
	run ("image", surface, bench_image, now, tag);
	run ("image-nn", surface, bench_image_nearest, now, tag);
	run ("icones", surface, bench_icons, now, tag);
	if (g_icon[0])
		run ("icones-sep", surface, bench_icons_separate, now, tag);
	run ("texte", surface, bench_text, now, tag);
	run ("scene", surface, bench_scene, now, tag);
	run ("rrect", surface, bench_rrect, now, tag);
	run ("rrect-grad", surface, bench_rrect_gradient, now, tag);
	run ("clip", surface, bench_clip, now, tag);
	run ("chemin", surface, bench_path, now, tag);
	run ("pointilles", surface, bench_dash, now, tag);
	run ("contour", surface, bench_stroke, now, tag);
}

int
skia_native_bench (double (*now) (void), const char *tag)
{
	// Vérifié à chaque appel : sans données, drawImageRect ne fait rien et
	// les chiffres ne mesureraient rien (run 12).
	if (load_data () != 0) {
		probe_log ("skia natif [%s] : pas de mesure, donnees manquantes", tag);
		return -1;
	}
	sk_imageinfo_t info = { NULL, W, H, RGBA_8888_SK_COLORTYPE, PREMUL_SK_ALPHATYPE };
	sk_surface_t *surface = sk_surface_new_raster (&info, 0, NULL);
	if (!surface) {
		probe_log ("skia natif : ERREUR, sk_surface_new_raster a echoue");
		return -1;
	}
	g_end = NULL;
	use_set (&g_raster);
	run_all (surface, now, tag);
	sk_surface_unref (surface);
	return 0;
}

#ifdef PKPROBE_HAVE_SKIA_GPU
static gr_direct_context_t *g_ctx;

static void
gpu_end (void)
{
	gr_direct_context_flush_and_submit (g_ctx, false);
	gpu_swap ();
}

static void
gpu_warmup (double (*now) (void))
{
	double t = now ();
	gr_gl_framebufferinfo_t fb = { 0, 0x8058 /* GL_RGBA8_OES */, false };
	gr_backendrendertarget_t *rt = gr_backendrendertarget_new_gl (W, H, 0, 8, &fb);
	sk_surface_t *surface = sk_surface_new_backend_render_target ((gr_recording_context_t *) g_ctx, rt,
		BOTTOM_LEFT_GR_SURFACE_ORIGIN, RGBA_8888_SK_COLORTYPE, NULL, NULL);
	if (!surface) {
		probe_log ("skia GPU : ERREUR, surface de prechauffage");
		gr_backendrendertarget_delete (rt);
		return;
	}
	sk_canvas_t *c = sk_surface_get_canvas (surface);
	bench_text (c, 0);
	bench_rrect (c, 0);
	bench_path (c, 0);
	bench_dash (c, 0);
	gr_direct_context_flush_and_submit (g_ctx, true);
	sk_surface_unref (surface);
	gr_backendrendertarget_delete (rt);
	probe_log ("skia GPU : prechauffage (texte et primitives, avant les images) en %.1f ms", now () - t);
}

// Le même banc au GPU : la surface est le framebuffer 0 de la fenêtre EGL
// (gpu_init, host/gpu.c), les images sont envoyées en textures une fois.
int
skia_gpu_bench (double (*now) (void), const char *tag)
{
	char gtag[48];
	snprintf (gtag, sizeof (gtag), "GPU %s", tag);
	if (load_data () != 0) {
		probe_log ("skia natif [%s] : pas de mesure, donnees manquantes", gtag);
		return -1;
	}
	if (!g_ctx) {
		const gr_glinterface_t *gl = gr_glinterface_create_native_interface ();
		if (!gl) {
			probe_log ("skia GPU : ERREUR, gr_glinterface_create_native_interface a echoue");
			return -1;
		}
		// validate() échoue s'il manque une fonction d'une extension annoncée
		// (run 14) ; s'il passe et que MakeGL échoue, c'est ailleurs (caps, GLSL).
		probe_log ("skia GPU : interface GL %s", gr_glinterface_validate (gl) ? "valide" : "INVALIDE (fonction d'extension manquante)");
		double t = now ();
		// PKPROBE_GLYPH_ATLAS_KB : taille max de l'atlas de glyphes (défaut
		// 256, soit 512x512 : le pilote relit tout l'atlas à chaque ajout, D32).
		gr_context_options_t opt = { false, 256, 256 * 1024, true, false, -1 };
		const char *kb = getenv ("PKPROBE_GLYPH_ATLAS_KB");
		if (kb)
			opt.fGlyphCacheTextureMaximumBytes = (size_t) atoi (kb) * 1024;
		probe_log ("skia GPU : atlas de glyphes %u Ko max", (unsigned) (opt.fGlyphCacheTextureMaximumBytes / 1024));
		g_ctx = gr_direct_context_make_gl_with_options (gl, &opt);
		gr_glinterface_unref (gl);
		if (!g_ctx) {
			probe_log ("skia GPU : ERREUR, gr_direct_context_make_gl a echoue (extensions GLES2 ?)");
			return -1;
		}
		probe_log ("skia GPU : GrDirectContext en %.1f ms, texture max %d", now () - t,
			gr_recording_context_max_texture_size ((gr_recording_context_t *) g_ctx));
		// Run 20 (K1 de love-vita) : le pilote n'a qu'environ 31 synchros pour
		// les textures, et une texture créée après n'en a pas. Avec
		// PKPROBE_GPU_WARMUP=1, on dessine texte et primitives avant toute
		// image, pour que les atlas de Skia naissent parmi les premières.
		if (getenv ("PKPROBE_GPU_WARMUP"))
			gpu_warmup (now);
		t = now ();
		sk_image_t *src = g_raster.sheet;
		sk_irect_t hi = { 0, 0, sk_image_get_width (src), SHEET_SPLIT };
		sk_irect_t lo = { 0, SHEET_SPLIT, sk_image_get_width (src), sk_image_get_height (src) };
		sk_image_t *hi_r = sk_image_make_subset_raster (src, &hi);
		sk_image_t *lo_r = sk_image_make_subset_raster (src, &lo);
		g_tex.wall = sk_image_make_texture_image (g_raster.wall, g_ctx, false, true);
		g_tex.sheet = hi_r ? sk_image_make_texture_image (hi_r, g_ctx, false, true) : NULL;
		g_tex.sheet_lo = lo_r ? sk_image_make_texture_image (lo_r, g_ctx, false, true) : NULL;
		if (hi_r)
			sk_image_unref (hi_r);
		if (lo_r)
			sk_image_unref (lo_r);
		if (!g_tex.wall || !g_tex.sheet || !g_tex.sheet_lo) {
			probe_log ("skia GPU : ERREUR, sk_image_make_texture_image a echoue (fond %p, planche %p %p)",
				(void *) g_tex.wall, (void *) g_tex.sheet, (void *) g_tex.sheet_lo);
			return -1;
		}
		probe_log ("skia GPU : fond et planche (2 moities) en textures en %.1f ms", now () - t);
		t = now ();
		// Run 21 : PKPROBE_NO_SEP_ICONS=1 garde moins de 20 textures vivantes
		// (K1 : environ 31 synchros), sans les 360 icônes séparées.
		int made = getenv ("PKPROBE_NO_SEP_ICONS") ? 0 : make_icons (g_tex.icon, g_ctx);
		probe_log ("skia GPU : %d icones en textures separees en %.1f ms", made, now () - t);
		g_tex.ready = 1;
	}
	gr_gl_framebufferinfo_t fb = { 0, 0x8058 /* GL_RGBA8_OES */, false };
	gr_backendrendertarget_t *rt = gr_backendrendertarget_new_gl (W, H, 0, 8, &fb);
	sk_surface_t *surface = sk_surface_new_backend_render_target ((gr_recording_context_t *) g_ctx, rt,
		BOTTOM_LEFT_GR_SURFACE_ORIGIN, RGBA_8888_SK_COLORTYPE, NULL, NULL);
	if (!surface) {
		probe_log ("skia GPU : ERREUR, sk_surface_new_backend_render_target a echoue");
		gr_backendrendertarget_delete (rt);
		return -1;
	}
	g_end = gpu_end;
	use_set (&g_tex);
	run_all (surface, now, gtag);
	g_end = NULL;
	gpu_finish ();
	sk_surface_unref (surface);
	gr_backendrendertarget_delete (rt);
	return 0;
}
#endif
