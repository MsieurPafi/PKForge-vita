// SHA-256, SHA-1 et MD5 pour PKForge. SHA-1 signe les saves de 7e génération (MemeCrypto) et
// MD5 celles de Diamant Étincelant / Perle Scintillante.
// SHA-256 pour PKForge (D33, run 46) : poser un Pokémon écrit la save de travail, et
// PKForge en garde l'empreinte. La BCL du pack android la demande à
// libSystem.Security.Cryptography.Native.Android, qui passe par Java : absente ici.
// Seulement ces empreintes, rien d'autre (l'AES est dans Hote/Aes128.cs) ; le reste est refusé bruyamment
// par pinvoke.c. Signatures : Interop.Evp.cs, dotnet/runtime au commit épinglé.

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "pinvoke.h"

#define SHA256_SIZE 32

typedef struct {
	const int *type;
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

// Écarlate fait relire 3 Mo une dizaine de fois par sauvegarde : les registres tournent par les
// noms au lieu d'être recopiés, et le tableau w ne garde que 16 mots (638 ms par lecture avant).
#define W(i) (w[(i) & 15] += (ROR (w[((i) - 15) & 15], 7) ^ ROR (w[((i) - 15) & 15], 18) ^ w[((i) - 15) & 15] >> 3) \
	+ w[((i) - 7) & 15] + (ROR (w[((i) - 2) & 15], 17) ^ ROR (w[((i) - 2) & 15], 19) ^ w[((i) - 2) & 15] >> 10))
#define TOUR(a, b, c, d, e, f, g, h, i, mot) do { \
	h += (ROR (e, 6) ^ ROR (e, 11) ^ ROR (e, 25)) + (g ^ (e & (f ^ g))) + K[i] + (mot); \
	d += h; \
	h += (ROR (a, 2) ^ ROR (a, 13) ^ ROR (a, 22)) + ((a & b) | (c & (a | b))); } while (0)
#define HUIT(i, M) \
	TOUR (a, b, c, d, e, f, g, h, (i), M ((i))); TOUR (h, a, b, c, d, e, f, g, (i) + 1, M ((i) + 1)); \
	TOUR (g, h, a, b, c, d, e, f, (i) + 2, M ((i) + 2)); TOUR (f, g, h, a, b, c, d, e, (i) + 3, M ((i) + 3)); \
	TOUR (e, f, g, h, a, b, c, d, (i) + 4, M ((i) + 4)); TOUR (d, e, f, g, h, a, b, c, (i) + 5, M ((i) + 5)); \
	TOUR (c, d, e, f, g, h, a, b, (i) + 6, M ((i) + 6)); TOUR (b, c, d, e, f, g, h, a, (i) + 7, M ((i) + 7))
#define W0(i) w[i]

static void
block256 (uint32_t *s, const uint8_t *p)
{
	uint32_t w[16], a = s[0], b = s[1], c = s[2], d = s[3], e = s[4], f = s[5], g = s[6], h = s[7];
	memcpy (w, p, sizeof (w));
	for (int i = 0; i < 16; i++)
		w[i] = __builtin_bswap32 (w[i]);
	HUIT (0, W0);
	HUIT (8, W0);
	for (int i = 16; i < 64; i += 8) {
		HUIT (i, W);
	}
	s[0] += a; s[1] += b; s[2] += c; s[3] += d; s[4] += e; s[5] += f; s[6] += g; s[7] += h;
}

#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static void
block1 (uint32_t *h, const uint8_t *p)
{
	uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
	for (int i = 0; i < 16; i++)
		w[i] = (uint32_t) p[i * 4] << 24 | (uint32_t) p[i * 4 + 1] << 16 | (uint32_t) p[i * 4 + 2] << 8 | p[i * 4 + 3];
	for (int i = 16; i < 80; i++)
		w[i] = ROL (w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
	for (int i = 0; i < 80; i++) {
		uint32_t f = i < 20 ? ((b & c) | (~b & d)) + 0x5a827999 : i < 40 ? (b ^ c ^ d) + 0x6ed9eba1
			: i < 60 ? ((b & c) | (b & d) | (c & d)) + 0x8f1bbcdc : (b ^ c ^ d) + 0xca62c1d6;
		uint32_t t = ROL (a, 5) + f + e + w[i];
		e = d; d = c; c = ROL (b, 30); b = a; a = t;
	}
	h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

static const uint32_t M[64] = {
	0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
	0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
	0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
	0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
	0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
	0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
	0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
	0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391 };

static void
block5 (uint32_t *h, const uint8_t *p)
{
	static const uint8_t turn[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } };
	uint32_t w[16], a = h[0], b = h[1], c = h[2], d = h[3];
	for (int i = 0; i < 16; i++)
		w[i] = (uint32_t) p[i * 4 + 3] << 24 | (uint32_t) p[i * 4 + 2] << 16 | (uint32_t) p[i * 4 + 1] << 8 | p[i * 4];
	for (int i = 0; i < 64; i++) {
		uint32_t f = i < 16 ? (b & c) | (~b & d) : i < 32 ? (d & b) | (~d & c) : i < 48 ? b ^ c ^ d : c ^ (b | ~d);
		int g = i < 16 ? i : i < 32 ? 5 * i + 1 : i < 48 ? 3 * i + 5 : 7 * i;
		uint32_t t = a + f + M[i] + w[g & 15];
		a = d; d = c; c = b; b += ROL (t, turn[i / 16][i % 4]);
	}
	h[0] += a; h[1] += b; h[2] += c; h[3] += d;
}

// Le type d'empreinte : un pointeur opaque pour la BCL, vers sa taille en octets.
static const int sha256_type = SHA256_SIZE, sha1_type = 20, md5_type = 16;
static int known (const void *type) { return type == &sha256_type || type == &sha1_type || type == &md5_type; }

static void
block (Ctx *c, const uint8_t *p)
{
	(c->type == &sha256_type ? block256 : c->type == &sha1_type ? block1 : block5) (c->h, p);
}

static void
reset (Ctx *c, const void *type)
{
	static const uint32_t start[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
	static const uint32_t start1[8] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476, 0xc3d2e1f0 }; // MD5 : les quatre premiers
	c->type = type;
	memcpy (c->h, type == &sha256_type ? start : start1, sizeof (start));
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
		block (c, c->buf);
	}
	for (; n >= 64; p += 64, n -= 64)
		block (c, p);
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
		pad[n + i] = (uint8_t) (bits >> (c->type == &md5_type ? 8 * i : 56 - 8 * i));
	update (c, pad, n + 8);
	for (int i = 0; i < *c->type; i++)
		md[i] = (uint8_t) (c->h[i / 4] >> (c->type == &md5_type ? 8 * (i % 4) : 24 - 8 * (i % 4)));
}

static const void *evp_sha256 (void) { return &sha256_type; }
static const void *evp_sha1 (void) { return &sha1_type; }
static const void *evp_md5 (void) { return &md5_type; }
static int32_t initialized (void) { return 0; } // rien à préparer
static int32_t max_md_size (void) { return SHA256_SIZE; }
static int32_t md_size (const void *type) { return known (type) ? *(const int *) type : -1; }

static int32_t
one_shot (const void *type, const uint8_t *src, int32_t n, uint8_t *md, uint32_t *size)
{
	Ctx c;
	if (!known (type) || !md || n < 0 || (n && !src))
		return 0;
	reset (&c, type);
	update (&c, src, (size_t) n);
	final (&c, md);
	if (size)
		*size = (uint32_t) *c.type;
	return 1;
}

static Ctx *
ctx_create (const void *type)
{
	Ctx *c = known (type) ? malloc (sizeof (Ctx)) : NULL;
	if (c)
		reset (c, type);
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
	if (!c || !known (type))
		return 0;
	reset (c, type);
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
		*size = (uint32_t) *c->type;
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
	{ "CryptoNative_EvpSha1", (void *) evp_sha1 },
	{ "CryptoNative_EvpMd5", (void *) evp_md5 },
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
