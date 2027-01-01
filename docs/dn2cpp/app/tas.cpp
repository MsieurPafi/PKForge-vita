// Plafond souple du tas du GC. Au plafond, le GC ramasse au lieu de grandir ; s'il ne trouve toujours pas de place, le
// plafond monte de 4 Mo. Un plafond dur, lui, finit en OutOfMemoryException alors que la console a encore de la mémoire.
// Commun à la Vita et à qemu-arm (hote.cpp). Réglages dans app.txt : PKDN_TAS_MO (80 ; 0 : aucun plafond) et
// PKDN_TAS_DIVISEUR (10 ; 0 : celui du GC, 3 ; plus il est grand, plus le GC ramasse avant de grandir).
#include <cstdint>
#include <cstdlib>
#include <cstring>
extern "C" {
void GC_set_max_heap_size(size_t);
void GC_set_free_space_divisor(size_t);
size_t GC_get_gc_no(void);
void probe_log(const char* fmt, ...);
}
static size_t g_plafond, g_dernier;
static unsigned g_alertes, g_hausses;

// Depuis l'alerte du GC (GC_set_warn_proc), qui tient son verrou : rien ici ne prend de mémoire au GC.
void tas_alerte(const char* message) {
  if (!g_plafond || !strstr(message, "Trying to continue")) return;
  size_t n = GC_get_gc_no();
  g_alertes++;
  // La première alerte déclenche un ramassage complet, qui suffit souvent. Une deuxième aussitôt après : il n'a pas suffi.
  if (n <= g_dernier + 1 && g_dernier) {
    g_plafond += 4u << 20;
    g_hausses++;
    GC_set_max_heap_size(g_plafond);
    probe_log("tas du GC : plafond monte a %u Mo (%u alertes, %u hausses)", (unsigned)(g_plafond >> 20), g_alertes, g_hausses);
  }
  g_dernier = n;
}

void tas_regler() {
  const char* mo = getenv("PKDN_TAS_MO");
  const char* div = getenv("PKDN_TAS_DIVISEUR");
  g_plafond = (size_t)(mo ? atoi(mo) : 80) << 20;
  unsigned d = div ? atoi(div) : 10;
  if (g_plafond) GC_set_max_heap_size(g_plafond);
  if (d) GC_set_free_space_divisor(d);
  probe_log("tas du GC : plafond souple de %u Mo (0 : aucun), diviseur %u (0 : celui du GC)", (unsigned)(g_plafond >> 20), d);
}
