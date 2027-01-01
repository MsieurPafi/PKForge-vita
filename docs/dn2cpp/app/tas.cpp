// Plafond souple du tas du GC. Au plafond, le GC ramasse au lieu de grandir ; s'il ne trouve toujours pas de place, le
// plafond monte par pas de 4 Mo. Un plafond dur, lui, finit en OutOfMemoryException alors que la console a encore de la mémoire.
// Commun à la Vita et à qemu-arm (hote.cpp). Réglages dans app.txt : PKDN_TAS_MO (96 ; 0 : aucun plafond),
// PKDN_TAS_RESERVE (40 ; 0 : rien n'est pris au lancement) et PKDN_TAS_DIVISEUR (10 ; 0 : celui du GC, 3 ; plus grand, il ramasse plus tôt).
#include <cstdint>
#include <cstdlib>
#include <cstring>
extern "C" {
void GC_set_max_heap_size(size_t);
void GC_set_free_space_divisor(size_t);
size_t GC_get_gc_no(void);
void GC_set_max_retries(size_t);
void* GC_malloc_atomic_ignore_off_page(size_t);
void GC_free(void*);
int GC_expand_hp(size_t);
size_t GC_get_heap_size(void);
void probe_log(const char* fmt, ...);
}
static size_t g_plafond, g_dernier;
static unsigned g_alertes, g_hausses;

// Depuis l'alerte du GC (GC_set_warn_proc), qui tient son verrou : rien ici ne prend de mémoire au GC.
// La première alerte d'une demande déclenche un ramassage complet, qui suffit souvent. Les suivantes montent le plafond de
// 4 Mo chacune : lever le plafond d'un coup laissait le tas prendre 13 Mo de plus. Jusqu'à 3 ramassages entre deux
// alertes : en mode incrémental, le GC finit d'abord celui en cours.
void tas_alerte(const char* message) {
  if (!g_plafond || !strstr(message, "Trying to continue")) return;
  size_t n = GC_get_gc_no();
  if (g_alertes++ && n <= g_dernier + 3) {
    g_plafond += 4u << 20;
    g_hausses++;
    GC_set_max_heap_size(g_plafond);
  }
  g_dernier = n;
}

// À chaque image (Pomper) : les hausses vont au journal.
void tas_pouls() {
  static unsigned dit;
  if (dit == g_hausses) return;
  dit = g_hausses;
  probe_log("tas du GC : plafond monte a %u Mo (%u alertes, %u hausses)", (unsigned)(g_plafond >> 20), g_alertes, g_hausses);
}

void tas_regler() {
  const char* mo = getenv("PKDN_TAS_MO");
  const char* div = getenv("PKDN_TAS_DIVISEUR");
  g_plafond = (size_t)(mo ? atoi(mo) : 96) << 20;
  unsigned d = div ? atoi(div) : 10;
  if (g_plafond) {
    GC_set_max_heap_size(g_plafond);
    GC_set_max_retries(12); // 2 par défaut : de quoi monter de 44 Mo pour une seule demande avant que le GC rende NULL
  }
  if (d) GC_set_free_space_divisor(d);
  probe_log("tas du GC : plafond souple de %u Mo (0 : aucun), diviseur %u (0 : celui du GC)", (unsigned)(g_plafond >> 20), d);
}

// GC démarré : le tas est pris en entier, jusqu'au plafond, et ne bouge plus. Pris au fil de l'heure, il perdait 4 à 16 Mo
// par paliers : le GC s'étend dès qu'il manque une place d'un seul tenant pour les copies d'une save Écarlate (3,2 Mo).
// D'abord une grande section pour ces copies (prise puis rendue au GC), ensuite des blocs de 4 Mo, comme les prend l'arène
// de Radical : d'un seul morceau, le reste ne tiendrait pas dans la mémoire PHYCONT.
// La mémoire libre ne dit alors plus rien d'une fuite : lire les objets vivants et les hausses du plafond.
void tas_reserver() {
  const char* mo = getenv("PKDN_TAS_RESERVE");
  size_t n = (size_t)(mo ? atoi(mo) : 40) << 20;
  if (!g_plafond || !n) return;
  void* p = GC_malloc_atomic_ignore_off_page(n);
  if (p) GC_free(p);
  while (GC_get_heap_size() + (4u << 20) <= g_plafond && GC_expand_hp(4u << 20)) {}
  // Un dernier bloc de 4 Mo entamé de 1 Mo : la pile de marquage du GC, qui grandit en cours de jeu, prend sa place dans la suite.
  GC_expand_hp(1u << 20);
  // Plafond à la taille prise, pas au-dessus : les 2 ou 3 Mo de marge restants coûtaient un bloc de 4 Mo en cours de jeu.
  size_t voulu = g_plafond;
  g_plafond = GC_get_heap_size();
  GC_set_max_heap_size(g_plafond);
  probe_log("tas du GC : %u Mo pris au lancement sur %u, dont %u d'un seul tenant%s", (unsigned)(GC_get_heap_size() >> 20),
            (unsigned)(voulu >> 20), (unsigned)(n >> 20), p ? "" : " (REFUSES)");
}
