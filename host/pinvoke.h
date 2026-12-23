// Résolution P/Invoke statique (D4).
#pragma once

typedef struct {
	const char *name;
	void *fn;
} PinvokeEntry;

// Table générée par tools/gen-pinvoke-table.sh.
extern const PinvokeEntry probe_system_native_table[];
#ifdef PKPROBE_HAVE_SKIA
// libSkiaSharp lié dans l'hôte (U1, host/skia.cmake).
extern const PinvokeEntry probe_skiasharp_table[];
// Toiles sans texture (host/enregistre.c), avec Skia seulement.
void record_begin (void *surface, void *canvas);
int record_end (void);
void *record_override (const char *name);

#endif

// SHA-256 seulement (host/empreinte.c).
extern const PinvokeEntry probe_sha256_table[];

// Branché sur Mono via la propriété PINVOKE_OVERRIDE de monovm_initialize.
void *probe_pinvoke_override (const char *library, const char *entrypoint);

// Résumé en fin d'exécution : symboles résolus et refusés.
void pinvoke_report (void);

void probe_log (const char *fmt, ...);

// liblog du pack android, redirigé vers probe_log (main.c).
int probe_android_log_print (int prio, const char *tag, const char *fmt, ...);
