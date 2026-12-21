/*
 * dlfcn.h pour compiler Skia sur la Vita (D23), où il n'y a pas de chargement
 * dynamique. Skia compile toujours src/ports/SkOSLibrary_posix.cpp (dlopen,
 * dlsym, dlclose), qui ne sert qu'au GPU et aux outils, désactivés ici : rien
 * ne l'appelle et l'objet n'est pas lié. Déclarations seulement, sans
 * définition : si un jour il l'était, l'édition de liens échouerait
 * bruyamment au lieu de renvoyer NULL en silence (règle 6).
 */
#pragma once

#define RTLD_LAZY   0x1
#define RTLD_NOW    0x2
#define RTLD_LOCAL  0x0
#define RTLD_GLOBAL 0x100

#ifdef __cplusplus
extern "C" {
#endif

void *dlopen (const char *file, int mode);
void *dlsym (void *handle, const char *name);
int dlclose (void *handle);
char *dlerror (void);

#ifdef __cplusplus
}
#endif
