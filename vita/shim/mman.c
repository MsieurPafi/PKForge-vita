/*
 * mmap et voisins : absents sur la Vita (pas de MMU exposée aux apps).
 * System.Native les référence (MMap, MProtect, MSync, MAdvise, MLock, ShmOpen).
 * Mono ne les appelle pas : sa mémoire passe par mono-mmap-vita.c (D17).
 * Chaque fonction échoue avec ENOSYS et logue une fois son nom (règle 6).
 *
 * Exception : un fichier demandé en lecture seule et en privé est lu en entier dans le tas.
 * C'est ainsi que Skia ouvre une police (SkOSFile_posix.cpp). Avec un échec, il gardait un flux
 * sur le fichier et le relisait sur ux0 deux octets à la fois à chaque nouvelle lettre.
 */
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../native/compat/sys/mman.h"
#include <sys/types.h>

extern void vita_shim_log_once (int *flag, const char *fmt, ...);

#define FAIL(name) do { static int logged; \
	vita_shim_log_once (&logged, name " : pas de mmap sur la Vita, ENOSYS"); \
	errno = ENOSYS; } while (0)

// PKForge ouvre la même police jusqu'à trois fois, dont une par une copie du cache : on compare
// les octets, pas les noms, et on n'en garde qu'un exemplaire (3,4 Mo chacun).
#define COPIES 16
static struct { void *octets; size_t taille; int usages; } copies[COPIES];
static pthread_mutex_t verrou = PTHREAD_MUTEX_INITIALIZER;

static void *
partager (void *neuve, size_t taille)
{
	int libre = -1;
	pthread_mutex_lock (&verrou);
	for (int i = 0; i < COPIES; i++) {
		if (!copies[i].octets) {
			libre = i;
		} else if (copies[i].taille == taille && !memcmp (copies[i].octets, neuve, taille)) {
			copies[i].usages++;
			free (neuve);
			neuve = copies[i].octets;
			libre = -1;
			break;
		}
	}
	if (libre >= 0) { // table pleine : la copie reste simplement à part
		copies[libre].octets = neuve;
		copies[libre].taille = taille;
		copies[libre].usages = 1;
	}
	pthread_mutex_unlock (&verrou);
	return neuve;
}

void *
mmap (void *a, size_t l, int p, int f, int fd, off_t o)
{
	if (a || !l || p != PROT_READ || !(f & MAP_PRIVATE) || fd < 0) {
		FAIL ("mmap");
		return MAP_FAILED;
	}
	char *copy = malloc (l);
	if (!copy) {
		errno = ENOMEM;
		return MAP_FAILED;
	}
	for (size_t done = 0; done < l;) {
		ssize_t n = pread (fd, copy + done, l - done, o + (off_t) done);
		if (n < 0) {
			free (copy);
			return MAP_FAILED;
		}
		if (n == 0) { // au-delà de la fin : des zéros, comme mmap
			for (; done < l; done++)
				copy[done] = 0;
			break;
		}
		done += (size_t) n;
	}
	static int logged;
	vita_shim_log_once (&logged, "mmap : fichier lu en entier en memoire (%u octets)", (unsigned) l);
	return partager (copy, l);
}

// Seul mmap ci-dessus donne des adresses : un tampon entier, rendu d'un coup.
int
munmap (void *a, size_t l)
{
	(void) l;
	pthread_mutex_lock (&verrou);
	for (int i = 0; i < COPIES; i++) {
		if (copies[i].octets != a)
			continue;
		if (--copies[i].usages > 0)
			a = NULL; // encore lu ailleurs
		else
			copies[i].octets = NULL;
		break;
	}
	pthread_mutex_unlock (&verrou);
	free (a);
	return 0;
}

int mprotect (void *a, size_t l, int p) { FAIL ("mprotect"); return -1; }
int msync (void *a, size_t l, int f) { FAIL ("msync"); return -1; }
int madvise (void *a, size_t l, int adv) { FAIL ("madvise"); return -1; }
int mlock (const void *a, size_t l) { FAIL ("mlock"); return -1; }
int munlock (const void *a, size_t l) { FAIL ("munlock"); return -1; }
int shm_open (const char *n, int o, mode_t m) { FAIL ("shm_open"); return -1; }
int shm_unlink (const char *n) { FAIL ("shm_unlink"); return -1; }

int
ioctl (int fd, unsigned long request, ...)
{
	static int logged;
	vita_shim_log_once (&logged, "ioctl(%d, 0x%lx) : pas d'ioctl sur la Vita, ENOSYS", fd, request);
	errno = ENOSYS;
	return -1;
}
