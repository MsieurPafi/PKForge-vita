// Préchargement des .dll compressées (D28), pendant que Mono démarre : un
// thread lit la carte mémoire, deux autres décompressent, chacun sur un cœur
// que le thread principal n'occupe pas. Une .dll demandée trop tôt est
// attendue, et le thread qui attend aide à la décompresser.
#pragma once
#include <stddef.h>

// Lance le préchargement des fichiers nommés dans <list> (un par ligne,
// chemins relatifs au répertoire courant, dans l'ordre où Mono les ouvre).
// Rend leur nombre, 0 si la liste n'existe pas.
int dllpreload_start (const char *list);

// Contenu de <path> (à libérer avec dllpreload_release) s'il est ou va être
// préchargé, NULL sinon : l'appelant lit alors le fichier lui-même.
void *dllpreload_take (const char *path, size_t *length);

// Fichiers préchargés mais jamais demandés (liste périmée).
int dllpreload_unused (void);

// Libère un contenu rendu par dllpreload_take ou alloué par malloc.
void dllpreload_release (void *p);

// Octets rangés dans la mémoire contiguë de la Vita, hors du tas.
size_t dllpreload_arena_used (void);

void probe_log (const char *fmt, ...);
