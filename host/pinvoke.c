// Résolution P/Invoke statique : Mono demande (bibliothèque, symbole), on
// répond depuis une table liée dans l'exécutable. Tout ce qui n'est pas dans
// la table est refusé et logué une fois (règle des stubs bruyants), et
// l'hôte interdit dlopen (voir dlopen_guard.c) pour imiter la Vita.

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "pinvoke.h"

#define MAX_TRACKED 1024

typedef struct {
	char *key;
	int ok;
} Seen;

static Seen g_seen[MAX_TRACKED];
static int g_nseen;

static int
already_seen (const char *lib, const char *sym, int ok)
{
	char key[512];
	snprintf (key, sizeof (key), "%s!%s", lib, sym);
	for (int i = 0; i < g_nseen; i++)
		if (!strcmp (g_seen[i].key, key))
			return 1;
	if (g_nseen < MAX_TRACKED) {
		g_seen[g_nseen].key = strdup (key);
		g_seen[g_nseen].ok = ok;
		g_nseen++;
	}
	return 0;
}

static int
lib_is (const char *library, const char *base)
{
	// Mono peut passer "libSystem.Native", "System.Native", avec ou sans suffixe.
	const char *p = library;
	if (!strncmp (p, "lib", 3))
		p += 3;
	size_t n = strlen (base);
	return !strncmp (p, base, n) && (p[n] == 0 || p[n] == '.');
}

void *
probe_pinvoke_override (const char *library, const char *entrypoint)
{
	if (lib_is (library, "System.Native")) {
		for (const PinvokeEntry *e = probe_system_native_table; e->name; e++) {
			if (!strcmp (e->name, entrypoint)) {
				already_seen (library, entrypoint, 1);
				return e->fn;
			}
		}
	}
#ifdef PKPROBE_HAVE_SKIA
	// SkiaSharp : [DllImport("libSkiaSharp")], plus de 900 points d'entrée.
	if (lib_is (library, "SkiaSharp")) {
		for (const PinvokeEntry *e = probe_skiasharp_table; e->name; e++) {
			if (!strcmp (e->name, entrypoint)) {
				already_seen (library, entrypoint, 1);
				return e->fn;
			}
		}
	}
#endif
	// CoreLib du pack android logue par liblog (PHASE0.md, étape 2).
	if (lib_is (library, "log") && !strcmp (entrypoint, "__android_log_print")) {
		already_seen (library, entrypoint, 1);
		return (void *) probe_android_log_print;
	}
	if (!already_seen (library, entrypoint, 0))
		probe_log ("PINVOKE REFUSE : %s!%s (pas de lib dynamique sur Vita)", library, entrypoint);
	return NULL;
}

void
pinvoke_report (void)
{
	int ok = 0, ko = 0;
	for (int i = 0; i < g_nseen; i++)
		g_seen[i].ok ? ok++ : ko++;
	probe_log ("P/Invoke : %d symboles resolus statiquement, %d refuses (liste dans pinvoke.txt)", ok, ko);
	// Liste complète, pour savoir quoi porter en priorité sur Vita (phase 2).
	FILE *f = fopen ("pinvoke.txt", "w");
	if (f) {
		for (int i = 0; i < g_nseen; i++)
			fprintf (f, "%s %s\n", g_seen[i].ok ? "ok" : "refuse", g_seen[i].key);
		fclose (f);
	}
	for (int i = 0; i < g_nseen; i++)
		if (!g_seen[i].ok)
			probe_log ("  refuse : %s", g_seen[i].key);
}
