#include "dllpack.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "lz4.h"

const char *dllpack_error;

// Lit exactement n octets.
static int
read_all (int fd, void *buf, size_t n)
{
	char *p = buf;
	while (n > 0) {
		ssize_t r = read (fd, p, n);
		if (r <= 0)
			return 0;
		p += r;
		n -= (size_t) r;
	}
	return 1;
}

static void *
fail (const char *why, void *a, void *b, void *c)
{
	dllpack_error = why;
	free (a);
	free (b);
	free (c);
	return NULL;
}

void *
dllpack_read (int fd, size_t file_length, size_t *length)
{
	uint32_t h[4];
	if (file_length < DLLPACK_HEADER || !read_all (fd, h, sizeof (h)) || memcmp (h, DLLPACK_MAGIC, 4) != 0)
		return NULL;
	uint32_t raw = h[1], block = h[2], count = h[3];
	if (raw == 0 || block == 0 || block > 16 * 1024 * 1024 || count != (raw - 1) / block + 1
		|| count > (file_length - DLLPACK_HEADER) / 4)
		return fail ("en-tete invalide", NULL, NULL, NULL);

	uint32_t *sizes = malloc (count * 4);
	char *in = malloc (block);
	char *out = malloc (raw);
	if (!sizes || !in || !out)
		return fail ("memoire insuffisante", sizes, in, out);
	if (!read_all (fd, sizes, count * 4))
		return fail ("table des blocs tronquee", sizes, in, out);
	for (uint32_t i = 0; i < count; i++) {
		char *dst = out + (size_t) i * block;
		uint32_t want = i + 1 < count ? block : raw - i * block;
		if (sizes[i] > want)
			return fail ("taille de bloc invalide", sizes, in, out);
		if (sizes[i] == want) {
			if (!read_all (fd, dst, want))
				return fail ("fichier tronque", sizes, in, out);
			continue;
		}
		if (!read_all (fd, in, sizes[i]))
			return fail ("fichier tronque", sizes, in, out);
		if (LZ4_decompress_safe (in, dst, (int) sizes[i], (int) want) != (int) want)
			return fail ("bloc LZ4 invalide", sizes, in, out);
	}
	free (sizes);
	free (in);
	*length = raw;
	return out;
}
