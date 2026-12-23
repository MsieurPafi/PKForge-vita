// Toiles de PkForgeApp sans texture (D33, run 45) : une page de PKForge peint dans
// args.Surface.Canvas. Ici ce canvas devient celui d'un SKPictureRecorder, et la
// peinture est rejouée plus tard droit sur l'écran. Aucune cible de rendu en texture :
// sur PVR_PSP2 leur création échoue, et Skia jette alors toute l'image.
//
// Les points d'entrée de SkiaSharp sont détournés par la table P/Invoke (pinvoke.c),
// PKForge n'est pas modifié. Un seul enregistrement à la fois, dans un seul thread.

#include <stddef.h>
#include <string.h>
#include <stdint.h>

#include "pinvoke.h"

typedef struct { float r, g, b, a; } Color4f; // sk_color4f_t
#define BLEND_SRC_OVER 3                      // SkBlendMode::kSrcOver

extern void *sk_surface_get_canvas (void *surface);
extern void sk_canvas_clear (void *canvas, uint32_t color);
extern void sk_canvas_clear_color4f (void *canvas, Color4f color);
extern void sk_canvas_draw_color (void *canvas, uint32_t color, int mode);
extern void sk_canvas_draw_color4f (void *canvas, Color4f color, int mode);
extern int sk_canvas_save_layer (void *canvas, const void *rect, const void *paint);

static void *g_surface, *g_canvas;
static int g_layers;

// Le canvas de surface sera canvas jusqu'à record_end.
void
record_begin (void *surface, void *canvas)
{
	g_surface = surface;
	g_canvas = canvas;
	g_layers = 0;
}

// Rend le nombre de calques (SaveLayer) demandés : chacun voudrait une texture de rendu.
int
record_end (void)
{
	g_surface = g_canvas = NULL;
	return g_layers;
}

static void *
get_canvas (void *surface)
{
	return surface && surface == g_surface ? g_canvas : sk_surface_get_canvas (surface);
}

// Effacer sa toile ne doit pas effacer l'écran dessous : transparent ne fait rien,
// une couleur se pose par-dessus.
static void
clear (void *canvas, uint32_t color)
{
	if (canvas != g_canvas)
		sk_canvas_clear (canvas, color);
	else if (color >> 24)
		sk_canvas_draw_color (canvas, color, BLEND_SRC_OVER);
}

static void
clear_color4f (void *canvas, Color4f color)
{
	if (canvas != g_canvas)
		sk_canvas_clear_color4f (canvas, color);
	else if (color.a > 0)
		sk_canvas_draw_color4f (canvas, color, BLEND_SRC_OVER);
}

static int
save_layer (void *canvas, const void *rect, const void *paint)
{
	if (canvas == g_canvas)
		g_layers++;
	return sk_canvas_save_layer (canvas, rect, paint);
}

void *
record_override (const char *name)
{
	static const PinvokeEntry table[] = {
		{ "sk_surface_get_canvas", (void *) get_canvas },
		{ "sk_canvas_clear", (void *) clear },
		{ "sk_canvas_clear_color4f", (void *) clear_color4f },
		{ "sk_canvas_save_layer", (void *) save_layer },
		{ 0, 0 } };
	for (const PinvokeEntry *e = table; e->name; e++)
		if (!strcmp (e->name, name))
			return e->fn;
	return NULL;
}
