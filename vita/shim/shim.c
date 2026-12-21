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
