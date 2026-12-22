#include "dllpack.h"

#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

int
dllpack_header (const char *data, size_t have, size_t file_length, uint32_t *raw, uint32_t *block, uint32_t *count)
{
	uint32_t h[4];
	if (have < DLLPACK_HEADER || memcmp (data, DLLPACK_MAGIC, 4) != 0)
		return 0;
	memcpy (h, data, sizeof (h));
	*raw = h[1];
	*block = h[2];
	*count = h[3];
	if (h[1] == 0 || h[2] == 0 || h[2] > 16 * 1024 * 1024 || h[3] != (h[1] - 1) / h[2] + 1
		|| h[3] > (file_length - DLLPACK_HEADER) / 4)
		return 0;
	return have == DLLPACK_HEADER || have >= DLLPACK_HEADER + 4 * (size_t) h[3];
}

int dllpack_lz4_fast (const char *src, char *dst, int src_size, int dst_size);

int
dllpack_decode_block (const char *src, uint32_t size, char *dst, uint32_t raw)
{
	if (size == raw) {
		memcpy (dst, src, raw);
		return 1;
	}
	return size < raw && dllpack_lz4_fast (src, dst, (int) size, (int) raw) == (int) raw;
}

void *
dllpack_read (int fd, size_t file_length, size_t *length)
{
	char h[DLLPACK_HEADER];
	uint32_t raw, block, count;
	if (file_length < DLLPACK_HEADER || !read_all (fd, h, sizeof (h)) || memcmp (h, DLLPACK_MAGIC, 4) != 0)
		return NULL;
	if (!dllpack_header (h, sizeof (h), file_length, &raw, &block, &count))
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
		if (!dllpack_decode_block (in, sizes[i], dst, want))
			return fail ("bloc LZ4 invalide", sizes, in, out);
	}
	free (sizes);
	free (in);
	*length = raw;
	return out;
}
