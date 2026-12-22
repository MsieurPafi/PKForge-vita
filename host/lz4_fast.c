// LZ4 avec sa boucle rapide (copies de 16 à 32 octets). La bibliothèque ne
// l'active que sur x86 et ARM 64 bits. PKPROBE_IO_BENCH compare les deux
// versions sur la console. Pour cohabiter avec lz4.c, l'API est static et les
// fonctions internes que LZ4 exporte sont renommées.
#define LZ4_FAST_DEC_LOOP 1
#define LZ4LIB_VISIBILITY static __attribute__ ((unused))
#define LZ4_compress_destSize_extState fast_LZ4_compress_destSize_extState
#define LZ4_compress_fast_extState_fastReset fast_LZ4_compress_fast_extState_fastReset
#define LZ4_compress_forceExtDict fast_LZ4_compress_forceExtDict
#define LZ4_decompress_safe_forceExtDict fast_LZ4_decompress_safe_forceExtDict
#define LZ4_decompress_safe_partial_forceExtDict fast_LZ4_decompress_safe_partial_forceExtDict
#define LZ4_loadDict_internal fast_LZ4_loadDict_internal
#include "lz4.c"

int dllpack_lz4_fast (const char *src, char *dst, int src_size, int dst_size);
int
dllpack_lz4_fast (const char *src, char *dst, int src_size, int dst_size)
{
	return LZ4_decompress_safe (src, dst, src_size, dst_size);
}
