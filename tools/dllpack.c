// dllpack <fichier...> : compresse chaque .dll sur place (host/dllpack.h), et
// relit le résultat avec le décodeur de l'hôte avant de remplacer l'original.
// En cas d'erreur, l'original reste intact et <fichier>.pack est laissé là.
#include "dllpack.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define LZ4_HC_STATIC_LINKING_ONLY
#include "lz4.h"
#include "lz4hc.h"

static int
die (const char *path, const char *why)
{
	fprintf (stderr, "ERREUR : %s : %s\n", path, why);
	return 1;
}

static int
pack (const char *path)
{
	FILE *f = fopen (path, "rb");
	if (!f)
		return die (path, "illisible");
	fseek (f, 0, SEEK_END);
	long n = ftell (f);
	rewind (f);
	char *raw = malloc (n > 0 ? (size_t) n : 1);
	if (n <= 0 || !raw || fread (raw, 1, (size_t) n, f) != (size_t) n)
		return die (path, "lecture incomplète");
	fclose (f);
	if (n >= 4 && memcmp (raw, DLLPACK_MAGIC, 4) == 0) {
		free (raw);
		return 0;
	}

	uint32_t count = ((uint32_t) n - 1) / DLLPACK_BLOCK + 1;
	uint32_t head[3] = { (uint32_t) n, DLLPACK_BLOCK, count };
	uint32_t *sizes = calloc (count, 4);
	size_t cap = (size_t) LZ4_compressBound (DLLPACK_BLOCK);
	char *out = malloc (cap * count), *p = out;
	LZ4_streamHC_t *stream = LZ4_createStreamHC ();
	if (!sizes || !out || !stream)
		return die (path, "mémoire insuffisante");
	for (uint32_t i = 0; i < count; i++) {
		const char *src = raw + (size_t) i * DLLPACK_BLOCK;
		int len = i + 1 < count ? DLLPACK_BLOCK : (int) (n - (long) i * DLLPACK_BLOCK);
		// Un peu plus gros, mais plus rapide à décompresser.
		LZ4_resetStreamHC_fast (stream, LZ4HC_CLEVEL_MAX);
		LZ4_favorDecompressionSpeed (stream, 1);
		int c = LZ4_compress_HC_continue (stream, src, p, len, (int) cap);
		if (c <= 0 || c >= len) {
			memcpy (p, src, (size_t) len);
			c = len;
		}
		sizes[i] = (uint32_t) c;
		p += c;
	}

	char tmp[4096];
	snprintf (tmp, sizeof (tmp), "%s.pack", path);
	f = fopen (tmp, "wb");
	if (!f || fwrite (DLLPACK_MAGIC, 1, 4, f) != 4 || fwrite (head, 4, 3, f) != 3 || fwrite (sizes, 4, count, f) != count
		|| fwrite (out, 1, (size_t) (p - out), f) != (size_t) (p - out) || fclose (f) != 0)
		return die (tmp, "écriture incomplète");

	int fd = open (tmp, O_RDONLY);
	size_t back_len = 0, packed_len = (size_t) lseek (fd, 0, SEEK_END);
	lseek (fd, 0, SEEK_SET);
	char *back = dllpack_read (fd, packed_len, &back_len);
	close (fd);
	if (!back || back_len != (size_t) n || memcmp (back, raw, (size_t) n) != 0)
		return die (path, dllpack_error ? dllpack_error : "relecture différente");
	if (rename (tmp, path) != 0)
		return die (path, "remplacement impossible");
	LZ4_freeStreamHC (stream);
	free (back);
	free (raw);
	free (sizes);
	free (out);
	return 0;
}

int
main (int argc, char **argv)
{
	for (int i = 1; i < argc; i++)
		if (pack (argv[i]) != 0)
			return 1;
	return 0;
}
