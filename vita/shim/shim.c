/*
 * vita-shim : compléments POSIX absents de newlib / VitaSDK.
 *
 * Règle (CLAUDE.md, n° 6) : une fonction non implémentée renvoie une erreur
 * (-1 / ENOSYS) et logue une fois son nom. Jamais de no-op silencieux.
 * Une fonction implémentée pour de vrai (même trivialement) dit pourquoi
 * son comportement est le bon sur la Vita.
 */
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/types.h>
#include <unistd.h>

#include <psp2/kernel/clib.h>

/* Une ligne sur la sortie de debug (Vita3K, psp2shell) et sur stderr. */
void
vita_shim_log_once (int *flag, const char *fmt, ...)
{
	char buf [256];
	va_list ap;

	if (*flag)
		return;
	*flag = 1;
	va_start (ap, fmt);
	vsnprintf (buf, sizeof (buf), fmt, ap);
	va_end (ap);
	sceClibPrintf ("[vita-shim] %s\n", buf);
	fprintf (stderr, "[vita-shim] %s\n", buf);
}

/*
 * readlink : les systèmes de fichiers de la Vita n'ont pas de liens
 * symboliques. EINVAL est la réponse POSIX pour « ce n'est pas un lien »,
 * ce que Mono (mono-path.c) traite comme un chemin final.
 */
ssize_t
readlink (const char *path, char *buf, size_t bufsiz)
{
	static int logged;
	vita_shim_log_once (&logged, "readlink(%s) : pas de liens symboliques, EINVAL (signalé une fois)", path);
	errno = EINVAL;
	return -1;
}

/* Pas de liens symboliques ni de FIFO sur la Vita (System.Native : SymLink, MkFifo). */
int
symlink (const char *target, const char *linkpath)
{
	static int logged;
	vita_shim_log_once (&logged, "symlink(%s) : pas de liens symboliques, ENOSYS", linkpath);
	errno = ENOSYS;
	return -1;
}

int
mkfifo (const char *path, mode_t mode)
{
	static int logged;
	vita_shim_log_once (&logged, "mkfifo(%s) : pas de FIFO, ENOSYS", path);
	errno = ENOSYS;
	return -1;
}

/*
 * sync : newlib de VitaSDK n'a pas de cache d'écriture global à vider. Les
 * fichiers ouverts se vident par fsync (sceIoSyncByFd). sync ne peut pas
 * signaler d'erreur (void) : on logue une fois pour que l'appel se voie.
 */
void
sync (void)
{
	static int logged;
	vita_shim_log_once (&logged, "sync : rien à vider globalement sur la Vita (fsync par fichier)");
}
