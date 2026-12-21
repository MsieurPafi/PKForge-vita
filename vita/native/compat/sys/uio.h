/*
 * sys/uio.h de compatibilité : newlib de VitaSDK n'a pas ce header.
 * System.Native n'a besoin que du type struct iovec (HAVE_PREADV = 0, les
 * lectures vectorisées passent par une boucle de pread/pwrite).
 */
#pragma once
#include <stddef.h>
struct iovec {
	void *iov_base;
	size_t iov_len;
};
