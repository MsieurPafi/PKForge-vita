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
// (dllpack_error dit alors pourquoi).
void *dllpack_read (int fd, size_t file_length, size_t *length);

// Vérifie l'en-tête et la table des blocs. have : octets déjà lus dans data,
// file_length : taille du fichier.
int dllpack_header (const char *data, size_t have, size_t file_length, uint32_t *raw, uint32_t *block, uint32_t *count);

// Un bloc : 1 si dst contient bien ses raw octets.
int dllpack_decode_block (const char *src, uint32_t size, char *dst, uint32_t raw);

extern const char *dllpack_error;     // dernière erreur, NULL sinon
