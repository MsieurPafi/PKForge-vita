// .dll compressées en LZ4 (D28). La Vita lit sa carte mémoire à environ
// 10 Mo/s, et Mono lit chaque .dll en entier : 27 Mo avant Main pour PkProbe.
//
// Fichier (entiers 32 bits petit-boutistes) :
//   "PKZ4", taille d'origine, taille d'un bloc, nombre de blocs,
//   taille compressée de chaque bloc, puis les blocs. Un bloc aussi gros
//   compressé que brut est stocké tel quel.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define DLLPACK_MAGIC "PKZ4"
#define DLLPACK_BLOCK (256 * 1024)
#define DLLPACK_HEADER 16

// Si fd est un fichier compressé, rend son contenu d'origine (malloc) et sa
// taille. Rend NULL si ce n'en est pas un, ou s'il est abîmé
// (dllpack_error dit alors pourquoi). Signature de
// mono_file_map_set_unpacker (patch 0024).
void *dllpack_read (int fd, size_t file_length, size_t *length);

extern const char *dllpack_error;     // dernière erreur, NULL sinon
