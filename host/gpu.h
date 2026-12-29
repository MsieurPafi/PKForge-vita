// U2 : contexte OpenGL ES 2 par EGL (host/gpu.c). Sur la Vita : PVR_PSP2.
// En G0 : Mesa, sans fenêtre (pbuffer 960×544).
#pragma once

// Ouvre le pilote dans un autre fil ; gpu_init attend qu'il ait fini.
void gpu_prepare (void);

// Charge les modules du pilote (Vita), crée la fenêtre EGL 960×544 et rend le
// contexte courant dans le thread appelant. 0 si tout va bien. Idempotent.
int gpu_init (void);

// Affiche l'image (eglSwapBuffers), sans attendre la vsync.
void gpu_swap (void);
unsigned gpu_copy_screen (int w, int h);

// Attend la fin du travail du GPU (glFinish).
void gpu_finish (void);

// Vita : table statique des fonctions GL du stub de PVR_PSP2 (générée par
// tools/gen-gl-table.sh), consultée par le wrapper d'eglGetProcAddress.
typedef struct {
	const char *name;
	void *fn;
} GpuGlEntry;
extern const GpuGlEntry probe_gl_table[];

// Compteurs des appels GL enveloppés (--wrap, run 18) : logue une ligne
// « gl [label] par image : … » pour <frames> images, puis remet à zéro.
void gpu_stats_log (const char *label, int frames);
#ifdef __vita__
// Logue l'usage du tas de la libc de Sony, une fois qu'elle est chargée (D49).
void gpu_libc_log (void);
#endif
void gpu_texbench (void);
// Coût du premier dessin après un envoi, par taille et format (D32).
void gpu_drawbench (void);
// Textures de rendu (FBO) : état rendu par le pilote selon le nombre de textures (run 46).
void gpu_fbotest (void);
