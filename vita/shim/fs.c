/*
 * Fichiers sur la Vita : normalisation des chemins et inodes synthétiques.
 * Ces fonctions enveloppent celles de newlib par `ld --wrap=<nom>` (voir
 * VITA_SHIM_WRAP_FLAGS dans CMakeLists.txt) : __wrap_open est appelé à la
 * place de open, et __real_open désigne l'original.
 *
 * 1. Chemins (D8, PLAN.md §3.1 bug 13). Le code managé ne sait pas que
 *    « ux0:data/x » est absolu : il le colle au répertoire courant, ce qui
 *    donne « ux0:data/pkprobe/ux0:data/x » ou « app0:/ux0:data/x ». On garde
 *    le chemin à partir du DERNIER préfixe de périphérique (« xxx: » en début
 *    de chemin ou juste après un « / »). Les « // » sont réduits à « / ».
 *    Un chemin sans préfixe de périphérique n'est pas modifié.
 *
 *    Dans l'autre sens, getcwd renvoie « /ux0:/data/pkprobe » au lieu de
 *    « ux0:/data/pkprobe » : pour le code managé (et Mono), un chemin est
 *    absolu s'il commence par « / ». Sans ce « / », Path.GetFullPath le
 *    recollait au répertoire courant, et les tests de fichiers échouaient
 *    (run console 8). Le « / » de tête est retiré à l'appel suivant (1.).
 *
 * 2. Inodes (bug 14). newlib renvoie le même st_ino pour tous les fichiers,
 *    ce qui fait croire au code managé que deux fichiers sont le même. On
 *    met dans st_ino un hachage FNV-1a du chemin normalisé (ino_t fait 16 bits
 *    ici, jamais 0). Pour fstat, le hachage est noté à l'ouverture du fd.
 *
 * 3. Accès lents. Au run 61, des appuis bloquaient l'écran 3 à 4 s sans que le
 *    calcul l'explique. Un accès de plus de 100 ms est donné à l'hôte, qui le
 *    logue (vita_fs_lent).
 */
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>

#include <psp2/kernel/processmgr.h>

#include "vita_shim.h"

void (*vita_fs_lent) (const char *quoi, const char *chemin, unsigned ms);

/* errno est celui de l'appel mesuré : le log ne doit pas le changer. */
static void
mesurer (const char *quoi, const char *chemin, SceUInt64 debut)
{
	SceUInt64 us = sceKernelGetProcessTimeWide () - debut;
	if (us > 100 * 1000 && vita_fs_lent) {
		int e = errno;
		vita_fs_lent (quoi, chemin, (unsigned) (us / 1000));
		errno = e;
	}
}
#define DEBUT SceUInt64 debut = sceKernelGetProcessTimeWide ()

/* Position d'un préfixe de périphérique valide en s[i] : [A-Za-z0-9]+ suivi de ':'. */
static size_t
device_prefix_len (const char *s)
{
	size_t n = 0;
	while ((s [n] >= 'a' && s [n] <= 'z') || (s [n] >= 'A' && s [n] <= 'Z') || (s [n] >= '0' && s [n] <= '9'))
		n++;
	return (n > 0 && s [n] == ':') ? n + 1 : 0;
}

const char *
vita_path_normalize (const char *in, char *out, size_t outsize)
{
	const char *start = NULL;
	size_t i, o;

	if (!in)
		return in;
	/* Dernier préfixe de périphérique, au début ou juste après un '/'. */
	for (i = 0; in [i]; i++) {
		if ((i == 0 || in [i - 1] == '/') && device_prefix_len (in + i))
			start = in + i;
	}
	if (!start)
		return in;
	/* Copie en réduisant les '/' répétés. */
	for (i = 0, o = 0; start [i] && o + 1 < outsize; i++) {
		if (start [i] == '/' && o > 0 && out [o - 1] == '/')
			continue;
		out [o++] = start [i];
	}
	if (start [i]) {
		/* Trop long : on laisse l'appel échouer avec le chemin d'origine. */
		errno = ENAMETOOLONG;
		return in;
	}
	out [o] = '\0';
	return out;
}

ino_t
vita_path_inode (const char *normalized)
{
	uint32_t h = 2166136261u;
	const unsigned char *p;
	ino_t ino;

	for (p = (const unsigned char *) normalized; *p; p++) {
		h ^= *p;
		h *= 16777619u;
	}
	ino = (ino_t) (h ^ (h >> 16));
	return ino ? ino : 1;
}

/* Inode par fd, noté à l'ouverture. Les fd de newlib sont de petits entiers. */
#define MAX_FDS 256
static ino_t fd_inode [MAX_FDS];
static char fd_nom [MAX_FDS][48]; /* fin du chemin, pour les accès lents */
#define NOM(fd) ((fd) >= 0 && (fd) < MAX_FDS ? fd_nom [fd] : "")

#define NORM(var, path) char var##_buf [1024]; const char *var = vita_path_normalize ((path), var##_buf, sizeof (var##_buf))

int __real_open (const char *path, int flags, ...);
int __wrap_open (const char *path, int flags, ...)
{
	va_list ap;
	int mode, fd;
	NORM (p, path);

	va_start (ap, flags);
	mode = (flags & O_CREAT) ? va_arg (ap, int) : 0;
	va_end (ap);
	DEBUT;
	fd = __real_open (p, flags, mode);
	mesurer ("open", p, debut);
	if (fd >= 0 && fd < MAX_FDS) {
		size_t n = strlen (p);
		fd_inode [fd] = vita_path_inode (p);
		strcpy (fd_nom [fd], n < sizeof (fd_nom [fd]) ? p : p + n - sizeof (fd_nom [fd]) + 1);
	}
	return fd;
}

int __real_close (int fd);
int __wrap_close (int fd)
{
	if (fd >= 0 && fd < MAX_FDS)
		fd_inode [fd] = 0;
	DEBUT;
	int r = __real_close (fd);
	mesurer ("close", NOM (fd), debut);
	return r;
}

ssize_t __real_read (int fd, void *buf, size_t n);
ssize_t __wrap_read (int fd, void *buf, size_t n)
{
	DEBUT;
	ssize_t r = __real_read (fd, buf, n);
	mesurer ("read", NOM (fd), debut);
	return r;
}

ssize_t __real_write (int fd, const void *buf, size_t n);
ssize_t __wrap_write (int fd, const void *buf, size_t n)
{
	DEBUT;
	ssize_t r = __real_write (fd, buf, n);
	mesurer ("write", NOM (fd), debut);
	return r;
}

int __real_fsync (int fd);
int __wrap_fsync (int fd)
{
	DEBUT;
	int r = __real_fsync (fd);
	mesurer ("fsync", NOM (fd), debut);
	return r;
}

int __real_stat (const char *path, struct stat *st);
int __wrap_stat (const char *path, struct stat *st)
{
	NORM (p, path);
	DEBUT;
	int r = __real_stat (p, st);
	mesurer ("stat", p, debut);
	if (r == 0)
		st->st_ino = vita_path_inode (p);
	return r;
}

int __real_lstat (const char *path, struct stat *st);
int __wrap_lstat (const char *path, struct stat *st)
{
	NORM (p, path);
	DEBUT;
	int r = __real_lstat (p, st);
	mesurer ("lstat", p, debut);
	if (r == 0)
		st->st_ino = vita_path_inode (p);
	return r;
}

int __real_fstat (int fd, struct stat *st);
int __wrap_fstat (int fd, struct stat *st)
{
	int r = __real_fstat (fd, st);
	/* fd sans chemin connu (stdio…) : inode propre au fd, jamais 0. */
	if (r == 0)
		st->st_ino = (fd >= 0 && fd < MAX_FDS && fd_inode [fd]) ? fd_inode [fd] : (ino_t) (0xF000 | (fd & 0xFFF));
	return r;
}

/* Fonctions à un seul chemin : on normalise et on passe la main. */
#define WRAP1(ret, name, proto, args) \
	ret __real_##name proto; \
	ret __wrap_##name proto { NORM (p, path); DEBUT; ret r = __real_##name args; mesurer (#name, p, debut); return r; }

WRAP1 (DIR *, opendir, (const char *path), (p))
/* newlib n'appelle pas open mais _open_r : sans ceci, Skia n'ouvrait ni image ni
 * police par un chemin venu du code managé (« /ux0:/… »), et se taisait (run 74). */
WRAP1 (FILE *, fopen, (const char *path, const char *mode), (p, mode))
WRAP1 (int, mkdir, (const char *path, mode_t mode), (p, mode))
WRAP1 (int, rmdir, (const char *path), (p))
WRAP1 (int, unlink, (const char *path), (p))
WRAP1 (int, access, (const char *path, int mode), (p, mode))
WRAP1 (int, chdir, (const char *path), (p))
WRAP1 (int, chmod, (const char *path, mode_t mode), (p, mode))
WRAP1 (int, truncate, (const char *path, off_t len), (p, len))
WRAP1 (int, utimes, (const char *path, const struct timeval tv [2]), (p, tv))
WRAP1 (char *, realpath, (const char *path, char *resolved), (p, resolved))

int __real_rename (const char *from, const char *to);
int __wrap_rename (const char *from, const char *to)
{
	NORM (a, from);
	NORM (b, to);
	DEBUT;
	int r = __real_rename (a, b);
	mesurer ("rename", b, debut);
	return r;
}

/* getcwd : voir 1. Le « / » ajouté devant un préfixe de périphérique. */
char *__real_getcwd (char *buf, size_t size);
char *__wrap_getcwd (char *buf, size_t size)
{
	char tmp [1024];
	size_t n;

	if (!__real_getcwd (tmp, sizeof (tmp)))
		return NULL;
	if (!device_prefix_len (tmp))
		n = 0;
	else
		n = 1;
	if (strlen (tmp) + n + 1 > (buf ? size : sizeof (tmp))) {
		errno = ERANGE;
		return NULL;
	}
	if (!buf) {
		/* getcwd (NULL, 0) : extension POSIX courante, le tampon est alloué. */
		buf = malloc (strlen (tmp) + n + 1);
		if (!buf) {
			errno = ENOMEM;
			return NULL;
		}
	}
	if (n)
		buf [0] = '/';
	strcpy (buf + n, tmp);
	return buf;
}
