// SHA-256 pour PKForge (D33, run 46) : poser un Pokémon écrit la save de travail, et
// PKForge en garde l'empreinte. La BCL du pack android la demande à
// libSystem.Security.Cryptography.Native.Android, qui passe par Java : absente ici.
// Seulement les empreintes SHA-256, rien d'autre ; le reste est refusé bruyamment
// par pinvoke.c. Signatures : Interop.Evp.cs, dotnet/runtime au commit épinglé.

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "pinvoke.h"

#define SHA256_SIZE 32

typedef struct {
	uint32_t h[8];
	uint64_t len;
	uint8_t buf[64];
} Ctx;

static const uint32_t K[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void
block (uint32_t *h, const uint8_t *p)
{
	uint32_t w[64], s[8];
	for (int i = 0; i < 16; i++)
		w[i] = (uint32_t) p[i * 4] << 24 | (uint32_t) p[i * 4 + 1] << 16 | (uint32_t) p[i * 4 + 2] << 8 | p[i * 4 + 3];
	for (int i = 16; i < 64; i++)
		w[i] = w[i - 16] + (ROR (w[i - 15], 7) ^ ROR (w[i - 15], 18) ^ w[i - 15] >> 3)
			+ w[i - 7] + (ROR (w[i - 2], 17) ^ ROR (w[i - 2], 19) ^ w[i - 2] >> 10);
	memcpy (s, h, sizeof (s));
	for (int i = 0; i < 64; i++) {
		uint32_t t1 = s[7] + (ROR (s[4], 6) ^ ROR (s[4], 11) ^ ROR (s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
		uint32_t t2 = (ROR (s[0], 2) ^ ROR (s[0], 13) ^ ROR (s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
		memmove (s + 1, s, 7 * sizeof (s[0]));
		s[4] += t1;
		s[0] = t1 + t2;
	}
	for (int i = 0; i < 8; i++)
		h[i] += s[i];
}

static void
reset (Ctx *c)
{
	static const uint32_t start[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
	memcpy (c->h, start, sizeof (start));
	c->len = 0;
}

static void
update (Ctx *c, const uint8_t *p, size_t n)
{
	size_t have = c->len & 63;
	c->len += n;
	if (have) {
		size_t take = n < 64 - have ? n : 64 - have;
		memcpy (c->buf + have, p, take);
		p += take;
		n -= take;
		if (have + take < 64)
			return;
		block (c->h, c->buf);
	}
	for (; n >= 64; p += 64, n -= 64)
		block (c->h, p);
	if (n)
		memcpy (c->buf, p, n);
}

static void
final (Ctx *c, uint8_t *md)
{
	uint64_t bits = c->len * 8;
	uint8_t pad[72] = { 0x80 };
	size_t n = ((c->len & 63) < 56 ? 56 : 120) - (c->len & 63);
	for (int i = 0; i < 8; i++)
		pad[n + i] = (uint8_t) (bits >> (56 - 8 * i));
	update (c, pad, n + 8);
	for (int i = 0; i < SHA256_SIZE; i++)
		md[i] = (uint8_t) (c->h[i / 4] >> (24 - 8 * (i % 4)));
}

// Le type d'empreinte : un pointeur opaque pour la BCL.
static const int sha256_type = 256;
static const void *evp_sha256 (void) { return &sha256_type; }
static int is_sha256 (const void *type) { return type == &sha256_type; }
static int32_t initialized (void) { return 0; } // rien à préparer
static int32_t max_md_size (void) { return SHA256_SIZE; }
static int32_t md_size (const void *type) { return is_sha256 (type) ? SHA256_SIZE : -1; }

static int32_t
one_shot (const void *type, const uint8_t *src, int32_t n, uint8_t *md, uint32_t *size)
{
	Ctx c;
	if (!is_sha256 (type) || !md || n < 0 || (n && !src))
		return 0;
	reset (&c);
	update (&c, src, (size_t) n);
	final (&c, md);
	if (size)
		*size = SHA256_SIZE;
	return 1;
}

static Ctx *
ctx_create (const void *type)
{
	Ctx *c = is_sha256 (type) ? malloc (sizeof (Ctx)) : NULL;
	if (c)
		reset (c);
	return c;
}

static Ctx *
ctx_copy (const Ctx *from)
{
	Ctx *c = from ? malloc (sizeof (Ctx)) : NULL;
	if (c)
		*c = *from;
	return c;
}

static int32_t
ctx_reset (Ctx *c, const void *type)
{
	if (!c || !is_sha256 (type))
		return 0;
	reset (c);
	return 1;
}

static int32_t
ctx_update (Ctx *c, const uint8_t *p, int32_t n)
{
	if (!c || n < 0 || (n && !p))
		return 0;
	update (c, p, (size_t) n);
	return 1;
}

static int32_t
ctx_final (Ctx *c, uint8_t *md, uint32_t *size)
{
	if (!c || !md)
		return 0;
	final (c, md);
	if (size)
		*size = SHA256_SIZE;
	return 1;
}

static int32_t
ctx_current (const Ctx *c, uint8_t *md, uint32_t *size)
{
	Ctx copy;
	if (!c)
		return 0;
	copy = *c;
	return ctx_final (&copy, md, size);
}

const PinvokeEntry probe_sha256_table[] = {
	{ "CryptoNative_EnsureOpenSslInitialized", (void *) initialized },
	{ "CryptoNative_EvpSha256", (void *) evp_sha256 },
	{ "CryptoNative_GetMaxMdSize", (void *) max_md_size },
	{ "CryptoNative_EvpMdSize", (void *) md_size },
	{ "CryptoNative_EvpDigestOneShot", (void *) one_shot },
	{ "CryptoNative_EvpMdCtxCreate", (void *) ctx_create },
	{ "CryptoNative_EvpMdCtxDestroy", (void *) free },
	{ "CryptoNative_EvpMdCtxCopyEx", (void *) ctx_copy },
	{ "CryptoNative_EvpDigestReset", (void *) ctx_reset },
	{ "CryptoNative_EvpDigestUpdate", (void *) ctx_update },
	{ "CryptoNative_EvpDigestFinalEx", (void *) ctx_final },
	{ "CryptoNative_EvpDigestCurrent", (void *) ctx_current },
	{ 0, 0 } };
