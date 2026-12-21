// U1 : banc d'essai de Skia en C, par l'API C de SkiaSharp, sans Mono ni code
// managé. Sert à séparer le coût du raster natif de celui de l'interpréteur
// (run 11 : 326 ms par image pour un dégradé et une image plein écran).
// Lancé par l'hôte avant Mono quand app.txt contient PKPROBE_SKIA_BENCH=1.
// Fichiers lus dans le dossier d'app : ui/wallpaper.png, ui/icons.png, fonts/…
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "include/c/sk_canvas.h"
#include "include/c/sk_data.h"
#include "include/c/sk_font.h"
#include "include/c/sk_image.h"
#include "include/c/sk_paint.h"
#include "include/c/sk_shader.h"
#include "include/c/sk_surface.h"
#include "include/c/sk_typeface.h"

#include "skia_bench.h"

#define W 960
#define H 544
#define FRAMES 30

typedef void (*BenchFn) (sk_canvas_t *canvas, int frame);

static sk_paint_t *g_grad, *g_plain, *g_text;
static sk_image_t *g_wall, *g_sheet;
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

// La charge de la vue des boîtes : 360 icônes 40×30 tirées de la planche,
// agrandies ×1,2 en plus proche voisin.
static void
bench_icons (sk_canvas_t *c, int f)
{
	sk_sampling_options_t s;
	memset (&s, 0, sizeof (s));
	s.fFilter = NEAREST_SK_FILTER_MODE;
	for (int i = 0; i < 360; i++) {
		int n = 1 + (i * 7 + f) % 1500;
		sk_rect_t src = { (float) (n % 12 * 40), (float) (n / 12 * 30), (float) (n % 12 * 40 + 40), (float) (n / 12 * 30 + 30) };
		float x = (float) (i % 20 * 48), y = (float) (i / 20 * 30);
		sk_rect_t dst = { x, y, x + 48, y + 36 };
		sk_canvas_draw_image_rect (c, g_sheet, &src, &dst, &s, g_plain);
	}
}

static void
bench_text (sk_canvas_t *c, int f)
{
	static const char *line = "Boite 12  29/30  ALL BOXES  Open Move Back";
	for (int i = 0; i < 30; i++)
		sk_canvas_draw_simple_text (c, line, strlen (line), UTF8_SK_TEXT_ENCODING, 10.0f + (float) (f % 7), 18.0f * (float) (i + 1), g_font, g_text);
}

static void
run (const char *name, sk_surface_t *surface, BenchFn fn, double (*now) (void), const char *tag)
{
	sk_canvas_t *c = sk_surface_get_canvas (surface);
	fn (c, 0); // premier passage : caches de glyphes, pipelines
	double t = now ();
	for (int f = 0; f < FRAMES; f++)
		fn (c, f);
	double ms = (now () - t) / FRAMES;
	probe_log ("skia natif [%s] %-10s : %7.2f ms par image", tag, name, ms);
}

int
skia_native_bench (double (*now) (void), const char *tag)
{
	sk_imageinfo_t info = { NULL, W, H, RGBA_8888_SK_COLORTYPE, PREMUL_SK_ALPHATYPE };
	sk_surface_t *surface = sk_surface_new_raster (&info, 0, NULL);
	if (!surface) {
		probe_log ("skia natif : ERREUR, sk_surface_new_raster a echoue");
		return -1;
	}
	if (!g_grad) {
		sk_point_t pts[2] = { { 0, 0 }, { W, H } };
		sk_color_t colors[2] = { 0xFF191970u, 0xFF008080u };
		sk_shader_t *shader = sk_shader_new_linear_gradient (pts, colors, NULL, 2, CLAMP_SK_SHADER_TILEMODE, NULL);
		g_grad = sk_paint_new ();
		sk_paint_set_shader (g_grad, shader);
		sk_shader_unref (shader);
		g_plain = sk_paint_new ();
		g_text = sk_paint_new ();
		sk_paint_set_antialias (g_text, true);
		sk_paint_set_color (g_text, 0xFFFFFFFFu);
		g_wall = load_image ("ui/wallpaper.png");
		g_sheet = load_image ("ui/icons.png");
		sk_typeface_t *face = sk_typeface_create_from_file ("fonts/MPLUSRounded1c-Bold.ttf", 0);
		g_font = sk_font_new_with_values (face, 26.0f, 1.0f, 0.0f);
		if (!face)
			probe_log ("skia natif : ERREUR, fonts/MPLUSRounded1c-Bold.ttf illisible");
		g_failed = !g_wall || !g_sheet || !face;
	}
	// Vérifié à chaque appel : sans données, drawImageRect ne fait rien et
	// les chiffres ne mesureraient rien (run 12).
	if (g_failed) {
		probe_log ("skia natif [%s] : pas de mesure, donnees manquantes", tag);
		sk_surface_unref (surface);
		return -1;
	}
	run ("clear", surface, bench_clear, now, tag);
	run ("degrade", surface, bench_gradient, now, tag);
	run ("image", surface, bench_image, now, tag);
	run ("image-nn", surface, bench_image_nearest, now, tag);
	run ("icones", surface, bench_icons, now, tag);
	run ("texte", surface, bench_text, now, tag);
	sk_surface_unref (surface);
	return 0;
}
