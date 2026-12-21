// U1 : banc d'essai de Skia en C, sans Mono (host/skia_bench.c).
#pragma once

void probe_log (const char *fmt, ...);

// Mesure quelques opérations plein écran (960×544) et logue les ms par image.
// now : horloge de l'hôte en ms ; tag : étiquette des lignes (ex. « 333 MHz »).
int skia_native_bench (double (*now) (void), const char *tag);

#ifdef PKPROBE_HAVE_SKIA_GPU
// U2 : le même banc au GPU (Ganesh, GLES2), sur la fenêtre EGL de gpu_init.
int skia_gpu_bench (double (*now) (void), const char *tag);
#endif
