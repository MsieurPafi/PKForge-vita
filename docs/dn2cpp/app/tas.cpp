// Plafond souple du tas du GC. Au plafond, le GC ramasse au lieu de grandir ; s'il ne trouve toujours pas de place, le
// plafond est levé, puis remis à la taille atteinte. Un plafond dur, lui, finit en OutOfMemoryException alors que la console a encore de la mémoire.
// Commun à la Vita et à qemu-arm (hote.cpp). Réglages dans app.txt : PKDN_TAS_MO (80 ; 0 : aucun plafond) et
// PKDN_TAS_DIVISEUR (10 ; 0 : celui du GC, 3 ; plus il est grand, plus le GC ramasse avant de grandir).
#include <cstdint>
#include <cstdlib>
#include <cstring>
extern "C" {
void GC_set_max_heap_size(size_t);
void GC_set_free_space_divisor(size_t);
size_t GC_get_gc_no(void);
size_t GC_get_heap_size(void);
void probe_log(const char* fmt, ...);
}
static size_t g_plafond, g_dernier;
static unsigned g_alertes, g_hausses;
static volatile bool g_leve;

// Depuis l'alerte du GC (GC_set_warn_proc), qui tient son verrou : rien ici ne prend de mémoire au GC.
// GC_max_retries vaut 2 : deux alertes pour une même demande, puis NULL. La première déclenche un ramassage complet, qui
// suffit souvent. La deuxième est la dernière chance : plus de plafond du tout, quelle que soit la taille demandée.
// Jusqu'à 3 ramassages entre les deux : en mode incrémental, le GC finit d'abord celui en cours.
void tas_alerte(const char* message) {
  if (!g_plafond || g_leve || !strstr(message, "Trying to continue")) return;
  size_t n = GC_get_gc_no();
  if (g_alertes++ && n <= g_dernier + 3) {
    g_leve = true;
    GC_set_max_heap_size(0);
  }
  g_dernier = n;
}

// À chaque image (Pomper) : le plafond revient, à la taille que le tas a prise.
void tas_pouls() {
  if (!g_leve) return;
  size_t pris = GC_get_heap_size();
  if (pris > g_plafond) g_plafond = pris;
  GC_set_max_heap_size(g_plafond);
  g_leve = false;
  g_hausses++;
  probe_log("tas du GC : plafond leve puis remis a %u Ko (%u alertes, fois %u)", (unsigned)(g_plafond >> 10), g_alertes, g_hausses);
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
