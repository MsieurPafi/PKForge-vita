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
#include <stdlib.h>
#include <unistd.h>
#include "../native/compat/sys/mman.h"
#include <sys/types.h>

extern void vita_shim_log_once (int *flag, const char *fmt, ...);

#define FAIL(name) do { static int logged; \
	vita_shim_log_once (&logged, name " : pas de mmap sur la Vita, ENOSYS"); \
	errno = ENOSYS; } while (0)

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
	return copy;
}

// Seul mmap ci-dessus donne des adresses : un tampon entier, rendu d'un coup.
int munmap (void *a, size_t l) { (void) l; free (a); return 0; }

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
