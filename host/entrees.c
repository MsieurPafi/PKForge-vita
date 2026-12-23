// Entrées de la Vita pour l'app managée (managed/PkForgeApp/Hote/Entrees.cs).
//
// Boutons et tactile : un thread les relève toutes les 8 ms et note chaque
// changement dans une file. L'app la vide à chaque image. Lire l'état une fois
// par image, comme avant le run 49, perdait tout appui plus court qu'une image.
//
// Clavier : sceImeOpen (libime), affiché par le système par-dessus l'app, comme
// le fait SDL avec PVR_PSP2. sceImeDialog demande de dessiner dans une surface GXM.
//
// En G0 : pas de boutons ni de tactile (le scénario les simule en managé) ;
// PKPROBE_CLAVIER=<texte> fait comme si on tapait ce texte puis Entrée.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <mono/metadata/appdomain.h>
#include <mono/metadata/loader.h>
#include <mono/metadata/object.h>

#include "entrees.h"

void probe_log (const char *fmt, ...);

enum { EV_PAD = 1, EV_DOWN = 2, EV_MOVE = 3, EV_UP = 4, EV_STICKS = 5 };
enum { KEY_TEXT = 1, KEY_ENTER = 2, KEY_CLOSED = 4, KEY_SIZE = 8 };
#define TEXT_MAX 2048

static uint16_t g_text [TEXT_MAX + 1];
static int g_key_events, g_key_top;

#ifdef __vita__
#include <psp2/ctrl.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/libime.h>
#include <psp2/sysmodule.h>
#include <psp2/touch.h>

// File à un producteur (le thread) et un consommateur (l'app).
typedef struct { int32_t kind, id, x, y; } Event;
#define QUEUE 512
static Event g_queue [QUEUE];
static volatile uint32_t g_head, g_tail;
static volatile uint32_t g_lost;

static void
push (int kind, int id, int x, int y)
{
	uint32_t head = g_head;
	uint32_t used = head - __atomic_load_n (&g_tail, __ATOMIC_ACQUIRE);
	// Un mouvement perdu ne se voit pas ; un appui ou un lâcher, si.
	if (used >= QUEUE || (kind == EV_MOVE && used > QUEUE / 2)) {
		if (kind != EV_MOVE)
			g_lost++;
		return;
	}
	g_queue [head % QUEUE] = (Event) { kind, id, x, y };
	__atomic_store_n (&g_head, head + 1, __ATOMIC_RELEASE);
}

// -8 à 8, avec une zone morte d'un quart de course.
static int
axis (int raw)
{
	int v = raw - 128;
	if (v > -32 && v < 32)
		return 0;
	v = v > 0 ? (v - 32) / 11 : (v + 32) / 12;
	return v > 8 ? 8 : v < -8 ? -8 : v;
}

static int
input_thread (SceSize args, void *argp)
{
	(void) args;
	(void) argp;
	uint32_t buttons = 0;
	uint32_t sticks = 0;
	// Un seul doigt : PKForge n'a aucun geste à deux doigts.
	int finger = -1, fx = 0, fy = 0;
	sceCtrlSetSamplingMode (SCE_CTRL_MODE_ANALOG);
	sceTouchSetSamplingState (SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
	for (;;) {
		SceCtrlData pad;
		memset (&pad, 0, sizeof (pad));
		if (sceCtrlPeekBufferPositive (0, &pad, 1) > 0) {
			if (pad.buttons != buttons) {
				buttons = pad.buttons;
				push (EV_PAD, (int32_t) buttons, 0, 0);
			}
			// 17 crans par axe, 0 au repos : un stick qui tremble ne remplit pas la file.
			int lx = axis (pad.lx), ly = axis (pad.ly), rx = axis (pad.rx), ry = axis (pad.ry);
			uint32_t now = (uint32_t) (lx + 8) << 24 | (uint32_t) (ly + 8) << 16 | (uint32_t) (rx + 8) << 8 | (uint32_t) (ry + 8);
			if (!sticks)
				sticks = 0x08080808;
			if (now != sticks) {
				sticks = now;
				push (EV_STICKS, 0, lx << 16 | (ly & 0xffff), rx << 16 | (ry & 0xffff));
			}
		}
		SceTouchData touch;
		memset (&touch, 0, sizeof (touch));
		if (sceTouchPeek (SCE_TOUCH_PORT_FRONT, &touch, 1) > 0) {
			const SceTouchReport *r = NULL;
			for (uint32_t i = 0; i < touch.reportNum && i < SCE_TOUCH_MAX_REPORT; i++)
				if (finger < 0 || touch.report [i].id == finger) {
					r = &touch.report [i];
					break;
				}
			if (r) {
				// Le panneau compte 1920x1088 points pour 960x544 pixels.
				int x = r->x / 2, y = r->y / 2;
				if (finger < 0)
					push (EV_DOWN, r->id, x, y);
				else if (x != fx || y != fy)
					push (EV_MOVE, r->id, x, y);
				finger = r->id;
				fx = x;
				fy = y;
			} else if (finger >= 0) {
				push (EV_UP, finger, fx, fy);
				finger = -1;
			}
		}
		sceKernelDelayThread (8 * 1000);
	}
	return 0;
}

static int32_t
icall_input_next (int32_t *out)
{
	static int started;
	if (!started) {
		started = 1;
		SceUID t = sceKernelCreateThread ("pkforge_entrees", input_thread, 0x10000100 - 16 /* un peu avant le thread principal */, 16 * 1024, 0, 0, NULL);
		int rv = t < 0 ? t : sceKernelStartThread (t, 0, NULL);
		probe_log (rv < 0 ? "ERREUR : thread des entrees refuse (0x%x)" : "entrees : thread demarre (%d)", rv);
	}
	uint32_t tail = g_tail;
	if (tail == __atomic_load_n (&g_head, __ATOMIC_ACQUIRE)) {
		if (g_lost) {
			probe_log ("ERREUR : %u entrees perdues, file pleine", (unsigned) g_lost);
			g_lost = 0;
		}
		return 0;
	}
	memcpy (out, &g_queue [tail % QUEUE], sizeof (Event));
	__atomic_store_n (&g_tail, tail + 1, __ATOMIC_RELEASE);
	return 1;
}

static uint32_t g_ime_work [SCE_IME_WORK_BUFFER_SIZE / 4] __attribute__ ((aligned (64)));
static SceWChar16 g_ime_buffer [SCE_IME_MAX_PREEDIT_LENGTH + SCE_IME_MAX_TEXT_LENGTH + 1];
static SceWChar16 g_ime_initial [TEXT_MAX + 1];
static int g_ime_open;

// Appelé dans sceImeUpdate, donc sur le thread de l'app.
static void
ime_event (void *arg, const SceImeEventData *e)
{
	(void) arg;
	static int logged;
	if (logged < 12) {
		logged++;
		if (e->id == SCE_IME_EVENT_OPEN || e->id == SCE_IME_EVENT_CHANGE_SIZE)
			probe_log ("clavier : evenement %u, zone %u,%u %ux%u", (unsigned) e->id, (unsigned) e->param.rect.x,
				(unsigned) e->param.rect.y, (unsigned) e->param.rect.width, (unsigned) e->param.rect.height);
		else
			probe_log ("clavier : evenement %u, curseur %u", (unsigned) e->id, (unsigned) e->param.text.caretIndex);
	}
	switch (e->id) {
	case SCE_IME_EVENT_OPEN:
	case SCE_IME_EVENT_CHANGE_SIZE:
		g_key_top = (int) e->param.rect.y;
		g_key_events |= KEY_SIZE;
		break;
	case SCE_IME_EVENT_UPDATE_TEXT: {
		const SceWChar16 *s = e->param.text.str ? e->param.text.str : g_ime_buffer;
		int n = 0;
		for (; n < TEXT_MAX && s [n]; n++)
			g_text [n] = s [n];
		g_text [n] = 0;
		g_key_events |= KEY_TEXT;
		break;
	}
	case SCE_IME_EVENT_PRESS_ENTER:
		g_key_events |= KEY_ENTER;
		break;
	case SCE_IME_EVENT_PRESS_CLOSE:
		g_key_events |= KEY_CLOSED;
		break;
	default:
		break;
	}
}

static int32_t
keyboard_open (const uint16_t *initial, int length, int32_t numeric, int32_t multiline, int32_t max)
{
	static int loaded;
	if (!loaded) {
		int rv = sceSysmoduleLoadModule (SCE_SYSMODULE_IME);
		if (rv < 0) {
			probe_log ("ERREUR : module du clavier refuse (0x%x)", rv);
			return rv;
		}
		loaded = 1;
	}
	memset (g_ime_buffer, 0, sizeof (g_ime_buffer));
	memcpy (g_ime_initial, initial, length * 2);
	g_ime_initial [length] = 0;
	SceImeParam p;
	sceImeParamInit (&p);
	p.supportedLanguages = SCE_IME_LANGUAGE_FRENCH | SCE_IME_LANGUAGE_ENGLISH | SCE_IME_LANGUAGE_ENGLISH_GB
		| SCE_IME_LANGUAGE_SPANISH | SCE_IME_LANGUAGE_GERMAN | SCE_IME_LANGUAGE_ITALIAN | SCE_IME_LANGUAGE_JAPANESE;
	p.languagesForced = SCE_FALSE;
	p.type = numeric ? SCE_IME_TYPE_NUMBER : SCE_IME_TYPE_DEFAULT;
	p.option = SCE_IME_OPTION_NO_ASSISTANCE | (multiline ? SCE_IME_OPTION_MULTILINE : 0);
	p.inputTextBuffer = g_ime_buffer;
	p.maxTextLength = max;
	p.initialText = g_ime_initial;
	p.handler = ime_event;
	p.work = g_ime_work;
	int rv = sceImeOpen (&p);
	if (rv < 0)
		probe_log ("ERREUR : sceImeOpen 0x%x", rv);
	g_ime_open = rv >= 0;
	return rv;
}

static void
keyboard_update (void)
{
	if (g_ime_open)
		sceImeUpdate ();
}

static void
icall_keyboard_close (void)
{
	if (!g_ime_open)
		return;
	g_ime_open = 0;
	int rv = sceImeClose ();
	if (rv < 0)
		probe_log ("ERREUR : sceImeClose 0x%x", rv);
}
#else
static int32_t
icall_input_next (int32_t *out)
{
	(void) out;
	return 0;
}

static int g_sim;

static int32_t
keyboard_open (const uint16_t *initial, int length, int32_t numeric, int32_t multiline, int32_t max)
{
	(void) initial; (void) length; (void) numeric; (void) multiline; (void) max;
	g_sim = 1;
	return 0;
}

static void
keyboard_update (void)
{
	const char *typed = getenv ("PKPROBE_CLAVIER");
	if (g_sim == 1) {
		g_key_top = 320;
		g_key_events |= KEY_SIZE;
	} else if (g_sim == 2 && typed) {
		int n = 0;
		for (; typed [n] && n < TEXT_MAX; n++)
			g_text [n] = (unsigned char) typed [n];
		g_text [n] = 0;
		g_key_events |= KEY_TEXT;
	} else if (g_sim == 3 && typed)
		g_key_events |= KEY_ENTER;
	if (g_sim)
		g_sim++;
}

static void
icall_keyboard_close (void)
{
	g_sim = 0;
}
#endif

static int32_t
icall_keyboard_open (MonoString *initial, int32_t numeric, int32_t multiline, int32_t max)
{
	int length = mono_string_length (initial);
	if (max <= 0 || max > TEXT_MAX)
		max = TEXT_MAX;
	if (length > max)
		length = max;
	g_key_events = 0;
	return keyboard_open ((const uint16_t *) mono_string_chars (initial), length, numeric, multiline, max);
}

// Ce qui s'est passé depuis le dernier appel : KEY_*, et en 16 bits hauts le
// haut du clavier à l'écran.
static int32_t
icall_keyboard_poll (void)
{
	keyboard_update ();
	int events = g_key_events;
	g_key_events = 0;
	return events | g_key_top << 16;
}

static MonoString *
icall_keyboard_text (void)
{
	return mono_string_from_utf16 ((mono_unichar2 *) g_text);
}

void
probe_input_register (void)
{
	mono_add_internal_call ("PkProbe.Native::InputNext", (const void *) icall_input_next);
	mono_add_internal_call ("PkProbe.Native::KeyboardOpen", (const void *) icall_keyboard_open);
	mono_add_internal_call ("PkProbe.Native::KeyboardPoll", (const void *) icall_keyboard_poll);
	mono_add_internal_call ("PkProbe.Native::KeyboardText", (const void *) icall_keyboard_text);
	mono_add_internal_call ("PkProbe.Native::KeyboardClose", (const void *) icall_keyboard_close);
}
