#define _GNU_SOURCE
// Imite les blocs mémoire de la Vita sous qemu-arm : même budget, mêmes tailles, adresses qui se suivent depuis 0x81000000.
// À lier à l'app PC en ARM avec -Wl,--wrap=GC_unix_get_mem, le GC compilé avec -DGC_LARGE_REGIONS=262144
// -DGC_LARGE_GET_MEM=vita_large_get_mem. Lancer avec qemu-arm -E VITA_USER_MO=84 -E DN2CPP_GC_INCREMENTAL=1.
#include "/home/user/ext/radical/runtime/dn2cpp/gc/vita_mem_arena.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
static size_t pris, budget;
static void *bloc(size_t n) {
  // Adresses de la Vita : de 0x81000000 vers le haut, un bloc à la suite de l'autre (VITA_ADRESSE pour changer).
  static uintptr_t suite; if (!suite) { const char *e = getenv("VITA_ADRESSE"); suite = e ? strtoul(e, 0, 16) : 0x81000000u; }
  char *p = mmap((void *)suite, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (p != (char *)suite) { fprintf(stderr, "vita: adresse %lx refusee\n", (long)suite); abort(); }
  suite += n;
  return p;
}
long long memvita_libre(void) { return budget ? (long long)(budget - pris) : -1; } // lu par hote.cpp (épreuve 4)
static void *phy(size_t n, void *c) { return bloc(n); }
static void *user(size_t n, void *c) {
  if (!budget) { const char *e = getenv("VITA_USER_MO"); budget = (size_t)(e ? atoi(e) : 95) << 20; }
  if (pris + n > budget) { fprintf(stderr, "vita: bloc de %zu refuse (user %zu)\n", n, pris); return 0; }
  pris += n; fprintf(stderr, "vita: +%zu Ko, user %zu Ko\n", n >> 10, pris >> 10);
  return bloc(n);
}
static RadicalBlockPool pool = {phy, user, 0, 20u << 20, 0, 0, 0};
static RadicalMemArena arene;
// VITA_CONTIGU=1 : deux grandes réserves d'un seul tenant, prises au démarrage.
static char *r[2], *rf[2];
void *__wrap_GC_unix_get_mem(size_t n) {
  if (getenv("VITA_CONTIGU")) {
    n = (n + 4095) & ~4095u;
    if (!r[0]) { const char *e = getenv("VITA_USER_MO"); size_t u = (size_t)(e ? atoi(e) : 95) << 20; r[0] = bloc(20u << 20); rf[0] = r[0] + (20u << 20); r[1] = bloc(u); rf[1] = r[1] + u; }
    for (int i = 0; i < 2; i++) if ((size_t)(rf[i] - r[i]) >= n) { void *p = r[i]; r[i] += n; fprintf(stderr, "vita: +%zu Ko en %d, reste %zu Ko\n", n >> 10, i, (size_t)(rf[i] - r[i]) >> 10); return p; }
    fprintf(stderr, "vita: %zu Ko refuse\n", n >> 10); return 0;
  } size_t s; return radical_arena_alloc(&arene, n, radical_block_pool_alloc, &pool, &s); }
void *vita_large_get_mem(size_t n) { static int a; void *p = user((n + 4095) & ~4095u, 0); if (!p) p = 0; return p; }
