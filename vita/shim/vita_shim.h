/* vita-shim : fonctions partagées avec l'hôte et les tests. */
#pragma once
#include <stddef.h>
#include <sys/types.h>

/* Une ligne de log la première fois seulement (*flag passe à 1). */
void vita_shim_log_once (int *flag, const char *fmt, ...);

/* Chemin à partir du dernier préfixe « xxx: », « // » réduits (fs.c). */
const char *vita_path_normalize (const char *in, char *out, size_t outsize);

/* Inode synthétique d'un chemin normalisé, jamais 0 (fs.c). */
ino_t vita_path_inode (const char *normalized);

/* Si posé par l'hôte : reçoit chaque accès aux fichiers de plus de 100 ms (fs.c). */
extern void (*vita_fs_lent) (const char *quoi, const char *chemin, unsigned ms);

/* Test de sem_post (sem.c), avec l'original de VitaSDK ou le nôtre :
 * 1 = correct, 0 = signal en trop, -1 = le test n'a pas pu se faire. */
int vita_sem_check (int original);
