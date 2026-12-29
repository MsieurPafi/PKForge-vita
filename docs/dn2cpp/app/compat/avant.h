// Inclus de force avant le PAL POSIX de dn2cpp : ce que newlib de VitaSDK n'a pas (systeme.cpp).
#pragma once
#include <cstdlib>
#include <malloc.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <time.h>
extern "C" {
ssize_t readv(int fd, const struct iovec* v, int n);
ssize_t writev(int fd, const struct iovec* v, int n);
int posix_fadvise(int fd, off_t pos, off_t n, int conseil);
}
namespace std { inline void* aligned_alloc(size_t a, size_t n) { return memalign(a, n); } }
// L'heure de démarrage : l'horloge monotone de la Vita compte depuis le démarrage.
#define CLOCK_BOOTTIME CLOCK_MONOTONIC
#define CLOCK_REALTIME_COARSE CLOCK_REALTIME
