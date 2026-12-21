/*
 * mmap et voisins : absents sur la Vita (pas de MMU exposée aux apps).
 * System.Native les référence (MMap, MProtect, MSync, MAdvise, MLock, ShmOpen).
 * Mono ne les appelle pas : sa mémoire passe par mono-mmap-vita.c (D17).
 * Chaque fonction échoue avec ENOSYS et logue une fois son nom (règle 6).
 */
#include <errno.h>
#include <sys/types.h>

extern void vita_shim_log_once (int *flag, const char *fmt, ...);

#define MAP_FAILED ((void *) -1)
#define FAIL(name) do { static int logged; \
	vita_shim_log_once (&logged, name " : pas de mmap sur la Vita, ENOSYS"); \
	errno = ENOSYS; } while (0)

void *mmap (void *a, size_t l, int p, int f, int fd, off_t o) { FAIL ("mmap"); return MAP_FAILED; }
int munmap (void *a, size_t l) { FAIL ("munmap"); return -1; }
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
