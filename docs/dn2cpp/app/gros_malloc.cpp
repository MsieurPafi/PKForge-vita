// Les malloc de 1 Mo et plus, chacun dans un bloc du noyau rendu dès sa libération. Ce sont surtout les images décodées
// par Skia : le décor du Poképark en demande une quarantaine de Mo d'un coup, alors que le tas newlib est réservé en
// entier au démarrage et coupé en morceaux ensuite. Sans place au noyau, on retombe sur le malloc de newlib.
#include <errno.h>
#include <malloc.h>
#include <stdint.h>
#include <string.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>

extern "C" {
void* __real_malloc(size_t);
void* __real_calloc(size_t, size_t);
void* __real_realloc(void*, size_t);
void* __real_memalign(size_t, size_t);
void __real_free(void*);
size_t __real_malloc_usable_size(void*);
uint32_t pk_gros_malloc, pk_gros_malloc_max;  // octets pris, pour probe_mem_log
}

static const size_t kSeuil = 1 << 20, kPage = 4096, kNombre = 64;
// Un calque de l'écran (2 Mo) se demande parfois à chaque image : le dernier bloc rendu est gardé pour lui.
static const size_t kGarde = 3 << 20;
struct Bloc { char* p; size_t taille; SceUID id; };
static Bloc g_blocs[kNombre], g_garde;
static volatile char g_verrou;
struct Verrou {
  Verrou() { while (__atomic_test_and_set(&g_verrou, __ATOMIC_ACQUIRE)) sceKernelDelayThread(50); }
  ~Verrou() { __atomic_clear(&g_verrou, __ATOMIC_RELEASE); }
};

static void* prendre(size_t n) {
  if (n > SIZE_MAX - 0xffff) return nullptr;
  size_t taille = (n + 0xffff) & ~(size_t)0xffff;
  Bloc b = {};
  {
    Verrou v;
    if (g_garde.p && g_garde.taille >= taille && g_garde.taille <= taille + taille / 4) { b = g_garde; g_garde = {}; }
  }
  if (!b.p) {
    b.id = sceKernelAllocMemBlock("gros malloc", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, taille, nullptr);
    if (b.id < 0) return nullptr;
    void* base = nullptr;
    if (sceKernelGetMemBlockBase(b.id, &base) < 0) { sceKernelFreeMemBlock(b.id); return nullptr; }
    b.p = (char*)base; b.taille = taille;
  }
  {
    Verrou v;
    for (Bloc& c : g_blocs)
      if (!c.p) {
        c = b;
        pk_gros_malloc += b.taille;
        if (pk_gros_malloc > pk_gros_malloc_max) pk_gros_malloc_max = pk_gros_malloc;
        return b.p;
      }
  }
  sceKernelFreeMemBlock(b.id);
  return nullptr;
}

// Les blocs du noyau sont alignés sur une page, ceux de newlib presque jamais : pas de verrou pour les petits.
static bool peut_etre_gros(void* p) { return p && ((uintptr_t)p & (kPage - 1)) == 0; }

static size_t taille_du_gros(void* p) {
  if (!peut_etre_gros(p)) return 0;
  Verrou v;
  for (Bloc& c : g_blocs) if (c.p == p) return c.taille;
  return 0;
}

static bool rendre(void* p) {
  if (!peut_etre_gros(p)) return false;
  Bloc b = {};
  {
    Verrou v;
    for (Bloc& c : g_blocs) if (c.p == p) { b = c; c = {}; break; }
    if (!b.p) return false;
    pk_gros_malloc -= b.taille;
    if (b.taille <= kGarde) { Bloc ancien = g_garde; g_garde = b; b = ancien; }
  }
  if (b.p) sceKernelFreeMemBlock(b.id);
  return true;
}

extern "C" void* __wrap_malloc(size_t n) {
  if (n >= kSeuil) if (void* p = prendre(n)) return p;
  return __real_malloc(n);
}

extern "C" void __wrap_free(void* p) { if (!rendre(p)) __real_free(p); }

extern "C" void* __wrap_calloc(size_t a, size_t b) {
  size_t n;
  if (!__builtin_mul_overflow(a, b, &n) && n >= kSeuil) if (void* p = prendre(n)) return memset(p, 0, n);
  return __real_calloc(a, b);
}

extern "C" void* __wrap_memalign(size_t alignement, size_t n) {
  if (n >= kSeuil && alignement <= kPage) if (void* p = prendre(n)) return p;
  return __real_memalign(alignement, n);
}

extern "C" size_t __wrap_malloc_usable_size(void* p) {
  size_t t = taille_du_gros(p);
  return t ? t : __real_malloc_usable_size(p);
}

extern "C" void* __wrap_realloc(void* p, size_t n) {
  if (!p) return __wrap_malloc(n);
  size_t avant = taille_du_gros(p);
  if (!avant && n < kSeuil) return __real_realloc(p, n);
  if (avant && n == 0) { __wrap_free(p); return nullptr; }
  if (avant && n <= avant && n >= avant / 2) return p;
  void* q = __wrap_malloc(n);
  if (!q) return avant ? nullptr : __real_realloc(p, n);
  size_t garde = avant ? avant : __real_malloc_usable_size(p);
  memcpy(q, p, garde < n ? garde : n);
  __wrap_free(p);
  return q;
}
