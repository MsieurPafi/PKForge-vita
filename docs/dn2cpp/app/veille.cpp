// Veille de l'app dn2cpp : dit où l'app s'arrête (troisième essai console : figée après 18 s, sans dump ni erreur).
//
// Pomper() donne le pouls, à chaque tour de la boucle de l'écran. Sans pouls pendant 20 s, ce fil écrit dans le journal
// l'état de chaque fil connu, ses registres et les adresses de code trouvées sur sa pile, en décalages depuis le début
// du code de l'eboot (addr2line sur l'ELF non strippé). Trois relevés, puis l'app se ferme à 60 s.
//
// Quatrième essai console : le fil de l'écran était « suspendu » (état 256) sans que personne chez nous l'ait arrêté, et
// une faute voulue n'a pas laissé de dump. Une faute de l'app la fige donc au lieu de la fermer. Un fil suspendu depuis
// 3 s donne le relevé d'une faute : registres, à quoi pointe chacun, modules chargés et pile brute.
//
// L'app arrêtée peut tenir le verrou de malloc ou celui de stdio : ici, rien que sceClib et sceIo.
// La lecture d'un fil suit la veille de Radical (hosts/vita/game_main.cpp).
#ifdef __vita__
#include <cstdarg>
#include <cstdint>
#include <cstring>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>

extern "C" {
struct RegsCpu { SceSize size; SceUInt32 cpsr, reg[16], tpidrurw, teehbr, sb, st; };
struct RegsVfp { SceSize size; SceUInt32 fpscr, reg[64]; };
int sceKernelSuspendThreadForVM(SceUID);
int sceKernelResumeThreadForVM(SceUID);
int sceKernelGetThreadContextForVM(SceUID, RegsCpu*, RegsVfp*);
int radical_gc_try_hold(void);
void radical_gc_unhold(void);
uintptr_t GC_get_gc_no(void);
extern const char _init[], _fini[];  // les bouts du code ; les constantes le suivent, dans le même segment
int __real_sceKernelStartThread(SceUID, SceSize, void*);
int __real_sceClibPrintf(const char*, ...);
}

static SceUID g_log = -1;
static uint64_t g_t0;
static volatile uint32_t g_pouls;
static volatile bool g_fin;
static volatile SceUID g_ecran;
static uint32_t g_code, g_taille;

static void ecrire(const char* fmt, va_list ap) {
  char b[1200];  // sur la pile : plusieurs fils peuvent écrire
  unsigned t = (unsigned)((sceKernelGetProcessTimeWide() - g_t0) / 100);
  int n = sceClibSnprintf(b, 32, "[%7u.%u] ", t / 10, t % 10);
  int m = sceClibVsnprintf(b + n, sizeof b - n - 1, fmt, ap);
  if (m < 0) m = 0;
  n += m < (int)sizeof b - n - 2 ? m : (int)sizeof b - n - 2;
  if (b[n - 1] != '\n') b[n++] = '\n';
  if (g_log >= 0) sceIoWrite(g_log, b, n);
}
static void dire(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  ecrire(fmt, ap);
  va_end(ap);
}

// Les messages du GC de Radical (arrêt du monde refusé, barrière des cœurs) n'allaient qu'à la sortie de débogage.
extern "C" int __wrap_sceClibPrintf(const char* fmt, ...) {
  if (!strncmp(fmt, "[pkdn ", 6)) return 0;  // copie de probe_log, déjà dans le journal
  va_list ap;
  va_start(ap, fmt);
  ecrire(fmt, ap);
  va_end(ap);
  return 0;
}

// Le noyau ne liste pas les fils : on note ceux que l'eboot démarre. Ceux du pilote GPU ne sont que dans le dump.
static SceUID g_fils[96];
static uint32_t g_nfils;
extern "C" int __wrap_sceKernelStartThread(SceUID id, SceSize n, void* arg) {
  g_fils[__atomic_fetch_add(&g_nfils, 1, __ATOMIC_RELAXED) % 96] = id;
  return __real_sceKernelStartThread(id, n, arg);
}

static bool code(uint32_t a) { return a - g_code < g_taille; }

static void registres(SceUID id, const SceKernelThreadInfo& ti, bool suspendre) {
  static RegsCpu c;
  static RegsVfp v;
  static uint32_t pile[4096];
  memset(&c, 0, sizeof c);
  c.size = sizeof c;
  memset(&v, 0, sizeof v);
  v.size = sizeof v;
  int s = suspendre ? sceKernelSuspendThreadForVM(id) : 0;
  int r = s < 0 ? s : sceKernelGetThreadContextForVM(id, &c, &v);
  uint32_t sp = c.reg[13], bas = (uint32_t)ti.stack, haut = bas + ti.stackSize, mots = 0;
  if (r >= 0 && sp >= bas && sp < haut) {
    mots = (haut - sp) / 4;
    if (mots > 4096) mots = 4096;
    memcpy(pile, (const void*)sp, mots * 4);
  }
  if (suspendre && s >= 0) sceKernelResumeThreadForVM(id);
  if (r < 0) { dire("veille :   registres refuses, 0x%x", r); return; }
  dire("veille :   pc %08x lr %08x sp %08x (code+%x, code+%x)", c.reg[15], c.reg[14], sp,
       code(c.reg[15]) ? c.reg[15] - g_code : 0, code(c.reg[14]) ? (c.reg[14] & ~1u) - g_code : 0);
  char l[900];
  int o = 0, vus = 0;
  // Une adresse de retour Thumb est impaire ; l'app est en Thumb.
  for (uint32_t i = 0; i < mots && vus < 80 && o < (int)sizeof l - 12; i++)
    if ((pile[i] & 1) && code(pile[i])) { o += sceClibSnprintf(l + o, sizeof l - o, " %x", (pile[i] & ~1u) - g_code); vus++; }
  if (vus) dire("veille :   pile (code+) :%s", l);
}

// Les modules chargés, pour nommer une adresse du pilote ou du système.
static struct { char nom[28]; uint32_t debut, taille; } g_mod[128];
static int g_nmod;
static void lire_modules() {
  static SceUID ids[128];
  static SceKernelModuleInfo m;
  SceSize n = 128;
  g_nmod = 0;
  int rv = sceKernelGetModuleList(0xFF, ids, &n);
  if (rv < 0) { dire("faute : liste des modules refusee, 0x%x", rv); return; }
  for (SceSize i = 0; i < n; i++) {
    memset(&m, 0, sizeof m);
    m.size = sizeof m;
    if (sceKernelGetModuleInfo(ids[i], &m) < 0) continue;
    for (auto& g : m.segments) {
      if (!g.memsz || g_nmod == 128) continue;
      memcpy(g_mod[g_nmod].nom, m.module_name, 27);
      g_mod[g_nmod].debut = (uint32_t)g.vaddr;
      g_mod[g_nmod].taille = g.memsz;
      dire("faute : module %s, %08x a %08x", g_mod[g_nmod].nom, g_mod[g_nmod].debut, g_mod[g_nmod].debut + g.memsz);
      g_nmod++;
    }
  }
}
static int module(uint32_t a) {
  for (int i = 0; i < g_nmod; i++)
    if (a - g_mod[i].debut < g_mod[i].taille) return i;
  return -1;
}

// Où mène une adresse : un module, un bloc du noyau, ou rien (la faute).
static void decrire(const char* nom, uint32_t a) {
  int m = module(a);
  if (m >= 0) { dire("faute :   %s %08x = %s+%x", nom, a, g_mod[m].nom, a - g_mod[m].debut); return; }
  SceKernelMemBlockInfo b;
  memset(&b, 0, sizeof b);
  b.size = sizeof b;
  int rv = sceKernelGetMemBlockInfoByAddr((void*)a, &b);
  if (rv >= 0) dire("faute :   %s %08x = bloc %08x a %08x, type %08x, acces %x", nom, a, (uint32_t)b.mappedBase,
                    (uint32_t)b.mappedBase + b.mappedSize, (unsigned)b.type, (unsigned)b.access);
  else dire("faute :   %s %08x = aucun bloc (0x%x)", nom, a, rv);
}

static void faute(SceUID id) {
  static RegsCpu c;
  static RegsVfp v;
  dire("ERREUR : faute, le fil de l'ecran est suspendu par le systeme (%u tours faits, %u ramassages)", g_pouls,
       (unsigned)GC_get_gc_no());
  lire_modules();
  memset(&c, 0, sizeof c);
  c.size = sizeof c;
  memset(&v, 0, sizeof v);
  v.size = sizeof v;
  int r = sceKernelGetThreadContextForVM(id, &c, &v);
  if (r < 0) { dire("faute : registres refuses, 0x%x", r); return; }
  dire("faute : cpsr %08x", c.cpsr);
  static const char* const noms[16] = {"r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "sp", "lr", "pc"};
  for (int i = 0; i < 16; i++) decrire(noms[i], c.reg[i]);
  SceKernelThreadInfo ti;
  memset(&ti, 0, sizeof ti);
  ti.size = sizeof ti;
  uint32_t sp = c.reg[13];
  if (sceKernelGetThreadInfo(id, &ti) < 0) return;
  uint32_t haut = (uint32_t)ti.stack + ti.stackSize;
  if (sp < (uint32_t)ti.stack || sp >= haut) { dire("faute : sp hors de la pile"); return; }
  dire("faute : pile %08x a %08x", (uint32_t)ti.stack, haut);
  const uint32_t* p = (const uint32_t*)sp;
  uint32_t n = (haut - sp) / 4;
  for (uint32_t i = 0; i < 384 && i + 8 <= n; i += 8)
    dire("faute :   +%03x %08x %08x %08x %08x %08x %08x %08x %08x", i * 4, p[i], p[i + 1], p[i + 2], p[i + 3], p[i + 4],
         p[i + 5], p[i + 6], p[i + 7]);
  // Le reste : les adresses de retour (impaires), tous modules confondus.
  for (uint32_t i = 0, vus = 0; i < n && vus < 160; i++) {
    int m = (p[i] & 1) ? module(p[i]) : -1;
    if (m < 0 || (g_mod[m].debut == g_code && !code(p[i]))) continue;
    dire("faute :   retour +%x %s+%x", i * 4, g_mod[m].nom, (p[i] & ~1u) - g_mod[m].debut);
    vus++;
  }
}

static void releve(uint32_t secondes, bool forcer) {
  // Le verrou du GC tenu par nous : aucun arrêt du monde en cours, suspendre un fil est sûr. Sinon, un ramassage ou une
  // allocation ne finit pas : les fils qu'il a déjà arrêtés se lisent sans les suspendre.
  bool libre = radical_gc_try_hold() != 0;
  dire("ERREUR : veille, plus d'image depuis %u s (%u tours faits), %u ramassages, verrou du GC %s", secondes,
       g_pouls, (unsigned)GC_get_gc_no(), libre ? "libre" : "PRIS");
  SceUID moi = sceKernelGetThreadId();
  for (SceUID id : g_fils) {
    SceKernelThreadInfo i;
    memset(&i, 0, sizeof i);
    i.size = sizeof i;
    if (!id || id == moi || sceKernelGetThreadInfo(id, &i) < 0) continue;
    uint64_t us;
    memcpy(&us, &i.runClocks, sizeof us);
    dire("veille : fil %08x %s, etat %u, attente %u sur %08x, priorite %d, coeur %d, %u ms de calcul", id, i.name, i.status,
         i.waitType, i.waitId, i.currentPriority, i.lastExecutedCpuId, (unsigned)(us / 1000));
    registres(id, i, libre || forcer);
  }
  if (libre) radical_gc_unhold();
}

static int g_patience = 1;  // secondes par tour : une action de l'examen peut durer des minutes sans pouls
void veille_patienter(int s) { g_patience = s; }

static int veiller(SceSize, void*) {
  uint32_t vu = g_pouls, sans = 0;
  for (;;) {
    sceKernelDelayThread(g_patience * 1000 * 1000);
    if (g_fin) return 0;
    if (g_pouls != vu) { vu = g_pouls; sans = 0; continue; }
    sans++;
    if (sans >= 3 && sans < 20) {
      SceKernelThreadInfo i;
      memset(&i, 0, sizeof i);
      i.size = sizeof i;
      if (sceKernelGetThreadInfo(g_ecran, &i) >= 0 && i.status == 256 && radical_gc_try_hold()) {  // pas un arrêt du GC
        radical_gc_unhold();
        faute(g_ecran);
        releve(sans, false);
        sans = 60;
      }
    }
    if (sans == 20 || sans == 25) releve(sans, false);
    if (sans == 58) releve(sans, true);
    if (sans == 60) {
      dire("ERREUR : veille, arret force");
      sceKernelExitProcess(60);
    }
  }
}

void veille_pouls() {
  if (!g_ecran) g_ecran = sceKernelGetThreadId();
  g_pouls = g_pouls + 1;
}
void veille_finir() { g_fin = true; }
void veille_demarrer(SceUID journal, uint64_t t0) {
  g_log = journal;
  g_t0 = t0;
  SceKernelModuleInfo m;
  memset(&m, 0, sizeof m);
  m.size = sizeof m;
  if (sceKernelGetModuleInfo(sceKernelGetModuleIdByAddr((void*)&veille_pouls), &m) >= 0) {
    g_code = (uint32_t)m.segments[0].vaddr;
    g_taille = (uint32_t)(_fini - _init);
  }
  // Prioritaire : un fil qui tourne en rond ne doit pas l'empêcher de parler.
  SceUID id = sceKernelCreateThread("veille", veiller, 65, 64 * 1024, 0, 0, nullptr);
  int r = id < 0 ? id : __real_sceKernelStartThread(id, 0, nullptr);
  dire("veille : code en %08x, %u Ko, fil 0x%x", g_code, g_taille >> 10, r < 0 ? r : id);
}
#endif
