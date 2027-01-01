// Hôte Vita de l'app PKForge convertie par dn2cpp (titre PKDN00002, données dans ux0:data/pkdnapp/).
// Remplace host/main.c et host/pinvoke.c ; l'écran (host/gpu.c, shaders.c), les entrées
// (host/entrees.c) et les toiles (host/enregistre.c) sont ceux de l'app Mono, sans changement.
//
// PC et émulateur (sans __vita__) : seulement la table « pkhote », avec un hôte absent.
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <malloc.h>

void dn2cpp_sched_pump();
[[noreturn]] void dn2cpp_throw_entry_point_not_found(const char* name);

extern "C" {
void probe_log(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
struct PinvokeEntry { const char* name; void* fn; };
// Sons (son.c), sur PC aussi : le mélange y avance au même rythme, sans carte son.
int32_t pkh_sound_open(const uint16_t* chemin, int32_t n);
int32_t pkh_sound_play(int32_t son, int32_t marche);
void pkh_sound_volume(int32_t son, float volume);
int32_t pkh_sound_state(int32_t son);
int32_t pkh_sound_position(int32_t son);
void pkh_sound_seek(int32_t son, int32_t ms);
void pkh_sound_close(int32_t son);
#ifdef __vita__
extern const PinvokeEntry probe_skiasharp_table[];
void record_begin(void* surface, void* canvas);
int record_end(void);
void* record_override(const char* name);
int gpu_init(void);
void gpu_swap(void);
unsigned gpu_copy_screen(int w, int h);
void gpu_stats_log(const char* label, int frames);
void probe_mem_log(const char* step);
int32_t pkh_input_next(int32_t* out);
int32_t pkh_keyboard_open(const uint16_t* texte, int32_t n, int32_t nombre, int32_t lignes, int32_t max);
int32_t pkh_keyboard_poll(void);
const uint16_t* pkh_keyboard_text(void);
void pkh_keyboard_close(void);
#endif
}

#ifdef __vita__
#include <malloc.h>
#include <pthread.h>
#include <unistd.h>
#include <sys/stat.h>
#include <psp2/appmgr.h>
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <EGL/eglplatform.h>
#include <gpu_es4/psp2_pvr_hint.h>

#define DIR "ux0:data/pkdnapp"
extern "C" {
// Tas newlib : malloc de Skia et de dn2cpp. Le tas du GC est pris à part, au système (gc/vita_platform.inc).
// VitaSDK réserve toute cette taille dès le démarrage. Les demandes de 1 Mo et plus n'y sont pas (gros_malloc.cpp) :
// l'essai 14 en prenait 26,5 Mo au plus, polices comprises. probe_mem_log donne le vrai maximum.
unsigned int _newlib_heap_size_user = 48 * 1024 * 1024;
// Le pilote graphique : 64 Mo au plus, pris au fur et à mesure (D49, validé au run 62).
unsigned int sceLibcHeapSize = 64 * 1024 * 1024;
unsigned int sceLibcHeapInitialSize = 8 * 1024 * 1024;
unsigned int sceLibcHeapExtendedAlloc = 1;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;
void* __stack_base__ = nullptr;
size_t GC_get_heap_size(void);
size_t GC_get_free_bytes(void);
void GC_set_abort_func(void (*)(const char*));
void GC_set_all_interior_pointers(int);
void GC_set_max_heap_size(size_t);
void GC_set_free_space_divisor(size_t);
void GC_set_warn_proc(void (*)(char*, uintptr_t));
}
extern "C" int sceLibcGetFD(void*);  // jamais appelée, voir GpuInit
int dn2cpp_app_main(int argc, char** argv);  // le main de generated.cpp, renommé
int dn2cpp_pal_chdir(const char* path);
void veille_demarrer(SceUID journal, uint64_t t0);  // veille.cpp
void veille_patienter(int secondes);
void veille_pouls();
void veille_finir();

static SceUID g_log = -1;
static uint64_t g_t0;
static double ms() { return (sceKernelGetProcessTimeWide() - g_t0) / 1000.0; }
extern "C" double now_ms(void) { return sceKernelGetProcessTimeWide() / 1000.0; }  // host/gpu.c

// sceIoWrite, une ligne à la fois : rien n'est perdu si l'app plante.
extern "C" void probe_log(const char* fmt, ...) {
  char b[2100];
  int n = snprintf(b, 32, "[%9.1f] ", ms());
  va_list ap;
  va_start(ap, fmt);
  int m = vsnprintf(b + n, 2048, fmt, ap);
  va_end(ap);
  if (m < 0) m = 0;
  if (m > 2047) m = 2047;
  b[n + m] = '\n';
  if (g_log >= 0) sceIoWrite(g_log, b, n + m + 1);
  b[n + m] = 0;
  sceClibPrintf("[pkdn %s\n", b + 1);
}

// Ce que malloc prend au tas newlib : le maximum, et le premier refus.
struct _reent;
static uint32_t g_malloc_pris, g_malloc_max;
extern "C" uint32_t pk_gros_malloc, pk_gros_malloc_max;  // gros_malloc.cpp
extern "C" void* __real__sbrk_r(struct _reent*, ptrdiff_t);
extern "C" void* __wrap__sbrk_r(struct _reent* r, ptrdiff_t n) {  // sous le verrou de malloc
  void* p = __real__sbrk_r(r, n);
  if (p != (void*)-1) {
    g_malloc_pris += (uint32_t)n;
    if (g_malloc_pris > g_malloc_max) g_malloc_max = g_malloc_pris;
    return p;
  }
  static bool dit;
  if (n > 0 && !dit) {  // sans probe_log : son %f peut appeler malloc
    dit = true;
    char b[120];
    int l = sceClibSnprintf(b, sizeof b, "ERREUR : tas newlib plein, %u Ko demandes, %u Ko pris sur %u\n", (unsigned)(n >> 10),
                            (unsigned)(g_malloc_pris >> 10), _newlib_heap_size_user >> 10);
    if (g_log >= 0 && l > 0) sceIoWrite(g_log, b, l);
  }
  return p;
}

extern "C" void probe_mem_log(const char* step) {
  static bool budget;
  if (!budget) {
    budget = true;
    SceAppMgrBudgetInfo b = {};
    b.size = sizeof b;
    int rv = sceAppMgrGetBudgetInfo(&b);
    probe_log("memoire : budget (0x%x) principale %u Mo, supplement %s %u Mo, CDRAM %u Mo, PHYCONT %u Mo", (unsigned)rv,
              (unsigned)(b.total_user_rw_mem >> 20), b.extra_mem_allowed ? "oui" : "non", (unsigned)(b.total_extra_mem >> 20),
              (unsigned)(b.total_cdram_mem >> 20), (unsigned)(b.total_phycont_mem >> 20));
  }
  SceKernelFreeMemorySizeInfo m = {};
  m.size = sizeof m;
  sceKernelGetFreeMemorySize(&m);
  struct mallinfo mi = mallinfo();
  probe_log("memoire : libre principale %.1f Mo, CDRAM %.1f Mo, PHYCONT %.1f Mo ; tas GC %.1f Mo dont %.1f libres ; malloc %.1f Mo, %.1f au plus sur %u, et %.1f en gros blocs, %.1f au plus (%s)",
            m.size_user / 1048576.0, m.size_cdram / 1048576.0, m.size_phycont / 1048576.0, GC_get_heap_size() / 1048576.0,
            GC_get_free_bytes() / 1048576.0, mi.uordblks / 1048576.0, g_malloc_max / 1048576.0, _newlib_heap_size_user >> 20,
            pk_gros_malloc / 1048576.0, pk_gros_malloc_max / 1048576.0, step);
}

#define EXPORT static
#else
static double ms() { return 0; }
extern "C" void probe_log(const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vprintf(fmt, ap);
  va_end(ap);
  putchar('\n');
}
#define EXPORT static
static int32_t absent(const char* nom) {
  fprintf(stderr, "[pkhote] %s : pas d'hote sur PC\n", nom);
  return -1;
}
#endif

// ---- Fonctions de PkProbe.Native (Natif.cs) ------------------------------------------------

EXPORT void Pomper() {
#ifdef __vita__
  veille_pouls();
#endif
  dn2cpp_sched_pump();
}
EXPORT void Pouls() {
#ifdef __vita__
  veille_pouls();
#endif
}
// Morcelle le tas de malloc en trous de `ko` Ko, comme host/main.c (essai de fiabilité) ; 0 rend tout.
EXPORT int32_t Morceler(int32_t ko) {
  static void* blocs[256];
  static int n;
  if (ko <= 0) {
    for (int i = 0; i < n; i++) free(blocs[i]);
    n = 0;
    return 0;
  }
#ifdef __vita__
  while (n < 256 && (blocs[n] = malloc((size_t)ko << 10))) n++;
  for (int i = 0; i < n; i += 2) { free(blocs[i]); blocs[i] = nullptr; }
  probe_mem_log("tas morcele expres");
#endif
  return n / 2;
}
EXPORT double UptimeMs() { return ms(); }
EXPORT void Log(const char16_t* s, int32_t n) {
  // Le journal est en UTF-8. Une paire de substitution seule devient U+FFFD.
  static thread_local char b[2048];
  size_t o = 0;
  for (int32_t i = 0; i < n && o + 4 < sizeof b; i++) {
    uint32_t c = s[i];
    if (c >= 0xD800 && c < 0xE000) {
      if (c < 0xDC00 && i + 1 < n && s[i + 1] >= 0xDC00 && s[i + 1] < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (s[++i] - 0xDC00);
      else c = 0xFFFD;
    }
    if (c < 0x80) b[o++] = c;
    else if (c < 0x800) { b[o++] = 0xC0 | c >> 6; b[o++] = 0x80 | (c & 63); }
    else if (c < 0x10000) { b[o++] = 0xE0 | c >> 12; b[o++] = 0x80 | (c >> 6 & 63); b[o++] = 0x80 | (c & 63); }
    else { b[o++] = 0xF0 | c >> 18; b[o++] = 0x80 | (c >> 12 & 63); b[o++] = 0x80 | (c >> 6 & 63); b[o++] = 0x80 | (c & 63); }
  }
  b[o] = 0;
  probe_log("%s", b);
}

#ifdef __vita__
EXPORT int32_t Hote() { return 1; }
EXPORT int64_t SystemMemoryUsed() { return (int64_t)mallinfo().uordblks + pk_gros_malloc + GC_get_heap_size(); }
static void lister_modules(const char* quand) {
  SceUID ids[128];
  SceSize n = 128;
  int rv = sceKernelGetModuleList(0xFF, ids, &n);
  if (rv < 0) { probe_log("modules (%s) : 0x%x", quand, (unsigned)rv); return; }
  char l[1500];
  int o = 0;
  for (SceSize i = 0; i < n && o < (int)sizeof l - 40; i++) {
    SceKernelModuleInfo m = {};
    m.size = sizeof m;
    if (sceKernelGetModuleInfo(ids[i], &m) >= 0) o += snprintf(l + o, sizeof l - o, " %.27s", m.module_name);
  }
  l[o] = 0;
  probe_log("modules (%s) :%s", quand, l);
}
// Compte des objets noyau : le std::mutex de VitaSDK crée un sémaphore et ne le rend jamais (fork dn2cpp, branche vita).
static int g_semas, g_mutex;
extern "C" {
SceUID __real_sceKernelCreateSema(const char*, SceUInt, int, int, SceKernelSemaOptParam*);
int __real_sceKernelDeleteSema(SceUID);
SceUID __real_sceKernelCreateMutex(const char*, SceUInt, int, SceKernelMutexOptParam*);
int __real_sceKernelDeleteMutex(SceUID);
SceUID __wrap_sceKernelCreateSema(const char* n, SceUInt a, int i, int m, SceKernelSemaOptParam* o) {
  SceUID id = __real_sceKernelCreateSema(n, a, i, m, o);
  if (id >= 0) __atomic_add_fetch(&g_semas, 1, __ATOMIC_RELAXED);
  return id;
}
int __wrap_sceKernelDeleteSema(SceUID id) {
  int rv = __real_sceKernelDeleteSema(id);
  if (rv >= 0) __atomic_sub_fetch(&g_semas, 1, __ATOMIC_RELAXED);
  return rv;
}
SceUID __wrap_sceKernelCreateMutex(const char* n, SceUInt a, int i, SceKernelMutexOptParam* o) {
  SceUID id = __real_sceKernelCreateMutex(n, a, i, o);
  if (id >= 0) __atomic_add_fetch(&g_mutex, 1, __ATOMIC_RELAXED);
  return id;
}
int __wrap_sceKernelDeleteMutex(SceUID id) {
  int rv = __real_sceKernelDeleteMutex(id);
  if (rv >= 0) __atomic_sub_fetch(&g_mutex, 1, __ATOMIC_RELAXED);
  return rv;
}
}
EXPORT void MesurerMemoire(int64_t* v) {
  SceKernelFreeMemorySizeInfo m = {};
  m.size = sizeof m;
  sceKernelGetFreeMemorySize(&m);
  struct mallinfo mi = mallinfo();
  v[0] = m.size_user >> 10; v[1] = m.size_cdram >> 10; v[2] = m.size_phycont >> 10;
  v[3] = GC_get_heap_size() >> 10; v[4] = GC_get_free_bytes() >> 10;
  v[5] = (mi.uordblks + pk_gros_malloc) >> 10; v[6] = (mi.arena + pk_gros_malloc) >> 10; v[7] = g_semas; v[8] = g_mutex;
}
// Ce que fait le pilote pour agrandir un tas, et ce dont sceClibMspaceCreate peut manquer.
static void essai_tas(const char* quand) {
  SceKernelLwMutexWork verrou;
  int lw = sceKernelCreateLwMutex(&verrou, "essai", 0, 0, nullptr);
  if (lw >= 0) sceKernelDeleteLwMutex(&verrou);
  SceUID mx = sceKernelCreateMutex("essai", 0, 0, nullptr);
  if (mx >= 0) sceKernelDeleteMutex(mx);
  SceUID se = sceKernelCreateSema("essai", 0, 0, 1, nullptr);
  if (se >= 0) sceKernelDeleteSema(se);
  void* tas[2] = {};
  SceUID bloc[2];
  const SceKernelMemBlockType types[2] = {SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE};
  for (int i = 0; i < 2; i++) {
    void* base = nullptr;
    bloc[i] = sceKernelAllocMemBlock("essai", types[i], 1024 * 1024, nullptr);
    if (bloc[i] < 0) continue;
    if (sceKernelGetMemBlockBase(bloc[i], &base) >= 0) tas[i] = sceClibMspaceCreate((char*)base + 20, 1024 * 1024 - 20);
    if (tas[i]) sceClibMspaceDestroy(tas[i]);
    sceKernelFreeMemBlock(bloc[i]);
  }
  probe_log("essai tas (%s) : LwMutex 0x%x, mutex 0x%x, semaphore 0x%x, mspace %p (bloc 0x%x), sans cache %p (bloc 0x%x) ; vivants %d semaphores, %d mutex", quand,
            (unsigned)lw, (unsigned)mx, (unsigned)se, tas[0], (unsigned)bloc[0], tas[1], (unsigned)bloc[1], g_semas, g_mutex);
}
// Le pilote agrandit son tas de textures en RAM par blocs de la taille de départ, 4 Ko par défaut. Pour une petite texture
// (40x30, cinquième essai console), le bloc fait 8 Ko : sceClibMspaceCreate le refuse, le pilote ne regarde pas le
// résultat et alloue dans un tas nul (libGLESv2+163800). La cause : plus aucun objet noyau disponible dans le processus
// (septième essai, 0x8002450d), corrigé dans le fork de dn2cpp. Les tas restent assez grands pour ne pas s'agrandir.
extern "C" IMG_UINT32 __real_PVRSRVCreateVirtualAppHint(PVRSRV_PSP2_APPHINT*);
extern "C" IMG_UINT32 __wrap_PVRSRVCreateVirtualAppHint(PVRSRV_PSP2_APPHINT* h) {
  h->ui32UNCTexHeapSize = 16 * 1024 * 1024;
  h->ui32CDRAMTexHeapSize = 32 * 1024 * 1024;
  return __real_PVRSRVCreateVirtualAppHint(h);
}
EXPORT int32_t GpuInit() {
  // Le GC est démarré : ses erreurs vont au journal (sinon, au descripteur 2, que freopen a pu déplacer).
  GC_set_abort_func([](const char* m) { probe_log("ECHEC : le GC abandonne : %s", m ? m : "(sans message)"); });
  GC_set_warn_proc([](char* f, uintptr_t a) { char m[300]; snprintf(m, sizeof m, f, a); probe_log("gc : %s", m); });
  // Une app « safe » n'a pas accès à vs0: : c'est le noyau qui charge la libc de Sony, avant main, parce que l'eboot
  // en importe une fonction (CMakeLists.txt). Les pilotes GLES en ont besoin.
  const uint32_t* w = (const uint32_t*)((uintptr_t)&sceLibcGetFD & ~3u);
  probe_log("libc de Sony : fonction importee %08x %08x %08x", (unsigned)w[0], (unsigned)w[1], (unsigned)w[2]);
  lister_modules("avant le pilote");
  essai_tas("avant le pilote");
  int rv = gpu_init();
  if (rv != 0) {
    for (const char* m : {"libGLESv2", "libGLESv1_CM", "libpvrPSP2_WSEGL"}) {
      char chemin[64];
      int etat = 0;
      snprintf(chemin, sizeof chemin, "app0:module/%s.suprx", m);
      SceUID id = sceKernelLoadStartModule(chemin, 0, nullptr, 0, nullptr, &etat);
      probe_log("ERREUR : pilote refuse ; essai de %s : 0x%08x (etat %d)", chemin, (unsigned)id, etat);
    }
    lister_modules("apres l'echec du pilote");
  }
  return rv;
}
EXPORT double GpuSwap() { double t = ms(); gpu_swap(); return ms() - t; }
EXPORT void GpuStats(int32_t images) { gpu_stats_log("managé", images); probe_mem_log("mesure"); essai_tas("mesure"); }
EXPORT int32_t Record(void* surface, void* canvas) {
  if (!canvas) return record_end();
  record_begin(surface, canvas);
  return 0;
}
EXPORT uint32_t GpuCopyScreen(int32_t w, int32_t h) { return gpu_copy_screen(w, h); }
// Secours, si le pilote GLES refuse l'app : l'image peinte par le processeur, dans deux tampons d'écran.
EXPORT double Present(void* pixels, int32_t w, int32_t h, int32_t pas) {
  static uint8_t* tampon[2];
  static int suivant = -1;
  double t = ms();
  if (!pixels || w != 960 || h != 544) { probe_log("ERREUR : Present, image %dx%d", (int)w, (int)h); return -1; }
  if (suivant == -2) return -1;
  if (suivant == -1) {
    for (int i = 0; i < 2; i++) {
      SceUID bloc = sceKernelAllocMemBlock("ecran", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 2 * 1024 * 1024, nullptr);
      void* base = nullptr;
      int rv = bloc < 0 ? bloc : sceKernelGetMemBlockBase(bloc, &base);
      if (rv < 0) { probe_log("ERREUR : Present, tampon d'ecran 0x%x", (unsigned)rv); suivant = -2; return -1; }
      tampon[i] = (uint8_t*)base;
    }
    suivant = 0;
    probe_log("affichage : sans GPU, deux tampons de 960x544");
  }
  for (int y = 0; y < h; y++) memcpy(tampon[suivant] + y * 960 * 4, (const uint8_t*)pixels + y * pas, 960 * 4);
  SceDisplayFrameBuf fb = {};
  fb.size = sizeof fb;
  fb.base = tampon[suivant];
  fb.pitch = 960;
  fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
  fb.width = 960;
  fb.height = 544;
  int rv = sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
  static bool dit;
  if (rv < 0 && !dit) { dit = true; probe_log("ERREUR : sceDisplaySetFrameBuf 0x%x", (unsigned)rv); }
  suivant ^= 1;
  return ms() - t;
}
#define InputNext pkh_input_next
#define KeyboardOpen pkh_keyboard_open
#define KeyboardPoll pkh_keyboard_poll
#define KeyboardText pkh_keyboard_text
#define KeyboardClose pkh_keyboard_close
#else
EXPORT int32_t Hote() { return 0; }
EXPORT int64_t SystemMemoryUsed() { return absent("SystemMemoryUsed"); }
extern "C" size_t GC_get_heap_size(void);
extern "C" size_t GC_get_free_bytes(void);
extern "C" int64_t memvita_libre(void) __attribute__((weak));  // examen/memvita.c : le budget de la Vita imité
EXPORT void MesurerMemoire(int64_t* v) {
  struct mallinfo2 mi = mallinfo2();
  if (memvita_libre) v[0] = memvita_libre() >> 10;
  v[3] = GC_get_heap_size() >> 10; v[4] = GC_get_free_bytes() >> 10;
  v[5] = (mi.uordblks + mi.hblkhd) >> 10; v[6] = (mi.arena + mi.hblkhd) >> 10;
}
EXPORT int32_t GpuInit() { return absent("GpuInit"); }
EXPORT double GpuSwap() { return absent("GpuSwap"); }
EXPORT void GpuStats(int32_t) { absent("GpuStats"); }
EXPORT int32_t Record(void*, void*) { return absent("Record"); }
EXPORT uint32_t GpuCopyScreen(int32_t, int32_t) { absent("GpuCopyScreen"); return 0; }
EXPORT double Present(void*, int32_t, int32_t, int32_t) { return absent("Present"); }
EXPORT int32_t InputNext(int32_t*) { return 0; }  // pas de manette : le scénario simule les boutons
EXPORT int32_t KeyboardOpen(const uint16_t*, int32_t, int32_t, int32_t, int32_t) { return absent("KeyboardOpen"); }
EXPORT int32_t KeyboardPoll() { return 0; }
EXPORT const uint16_t* KeyboardText() { static const uint16_t vide = 0; return &vide; }
EXPORT void KeyboardClose() {}
#endif

#define E(nom, fn) {nom, (void*)&fn}
static const PinvokeEntry g_pkhote[] = {
    E("Hote", Hote), E("Pomper", Pomper), E("Log", Log), E("SystemMemoryUsed", SystemMemoryUsed), E("MesurerMemoire", MesurerMemoire), E("UptimeMs", UptimeMs),
    E("Present", Present), E("GpuInit", GpuInit), E("GpuSwap", GpuSwap), E("GpuStats", GpuStats), E("Record", Record),
    E("GpuCopyScreen", GpuCopyScreen), E("InputNext", InputNext), E("KeyboardOpen", KeyboardOpen), E("KeyboardPoll", KeyboardPoll),
    E("KeyboardText", KeyboardText), E("KeyboardClose", KeyboardClose), E("Pouls", Pouls), E("Morceler", Morceler),
    E("SoundOpen", pkh_sound_open), E("SoundPlay", pkh_sound_play), E("SoundVolume", pkh_sound_volume), E("SoundState", pkh_sound_state),
    E("SoundPosition", pkh_sound_position), E("SoundSeek", pkh_sound_seek), E("SoundClose", pkh_sound_close), {nullptr, nullptr}};

static void* chercher(const PinvokeEntry* t, const char* nom) {
  for (; t->name; t++)
    if (!strcmp(t->name, nom)) return t->fn;
  return nullptr;
}

// Résolution des P/Invoke que dn2cpp ne lie pas lui-même (--wrap=_Z22dn2cpp_pinvoke_resolvePKcS0_S0_ii).
extern "C" void* __real__Z22dn2cpp_pinvoke_resolvePKcS0_S0_ii(const char*, const char*, const char*, int32_t, int32_t);
extern "C" void* __wrap__Z22dn2cpp_pinvoke_resolvePKcS0_S0_ii(const char* lib, const char* nom, const char* assembly,
                                                              int32_t a, int32_t b) {
  void* f = nullptr;
  if (!strcmp(lib, "pkhote")) f = chercher(g_pkhote, nom);
#ifdef __vita__
  else if (!strcmp(lib, "libSkiaSharp")) {
    f = record_override(nom);
    if (!f) f = chercher(probe_skiasharp_table, nom);
  }
  if (!f) probe_log("PINVOKE REFUSE : %s!%s (pas de lib dynamique sur Vita)", lib, nom);
#else
  else return __real__Z22dn2cpp_pinvoke_resolvePKcS0_S0_ii(lib, nom, assembly, a, b);
#endif
  if (!f) dn2cpp_throw_entry_point_not_found(nom);
  return f;
}

#ifdef __vita__
// La console managée, par lignes entières (Out.Log passe par probe_log ; ici, le reste).
extern "C" void __wrap__Z24dn2cpp_pal_console_writeiPKcj(int, const char* o, size_t n) {
  static char b[2000];
  static size_t p;
  while (n--) {
    b[p++] = *o++;
    if (b[p - 1] == '\n' || p == sizeof b - 1) {
      b[b[p - 1] == '\n' ? p - 1 : p] = 0;
      probe_log("%s", b);
      p = 0;
    }
  }
}

// _exit de newlib libère le tas pendant que d'autres fils tournent : on sort sans rien libérer.
extern "C" void __wrap__exit(int code) {
  veille_finir();
  probe_log("fin : code %d", code);
  probe_mem_log("a la fin");
  if (g_log >= 0) sceIoClose(g_log);
  sceKernelExitProcess(code);
  for (;;) {}
}

// Un bloc noyau pour un gros objet du GC (GC_LARGE_REGIONS, fork de dn2cpp). Appelé sous le verrou du GC : pas de malloc.
extern "C" void* pk_gros_bloc(size_t taille) {
  SceUID id = sceKernelAllocMemBlock("gros objet", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, (taille + 4095) & ~4095u, nullptr);
  if (id < 0) {  // la réserve contiguë, en laissant 6 Mo aux modules du système
    SceKernelFreeMemorySizeInfo m = {};
    m.size = sizeof m;
    size_t arrondi = (taille + 0xfffff) & ~0xfffffu;
    if (sceKernelGetFreeMemorySize(&m) >= 0 && m.size_phycont >= (int)(arrondi + (6 << 20)))
      id = sceKernelAllocMemBlock("gros objet", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW, arrondi, nullptr);
  }
  void* p = nullptr;
  if (id < 0 || sceKernelGetMemBlockBase(id, &p) < 0) p = nullptr;
  probe_log("gros bloc : %u Ko%s, tas %u Ko", (unsigned)(taille >> 10), p ? "" : " refuse", (unsigned)(GC_get_heap_size() >> 10));
  return p;
}

// dn2cpp finit ici après une erreur fatale (mémoire) ; le message est dans err.txt. Le script d'essai attend « ECHEC ».
extern "C" void __wrap_abort() {
  probe_log("ECHEC : arret du programme, voir err.txt");
  probe_mem_log("a l'arret");
  sceKernelExitProcess(1);  // sans la fenêtre d'erreur du système, qu'il faut fermer à la main
  for (;;) {}
}

static void* garder_eveille(void*) {
  for (;;) {
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_OLED_OFF);
    sceKernelDelayThread(5 * 1000 * 1000);
  }
}

// app.txt : « [NOM=valeur…] arg1 arg2… » sur une ligne, comme l'app Mono.
static char g_ligne[512] = "PKPROBE_CPU_MHZ=444 --accueil --libre";
static char g_nom[] = "PkForgeApp";
static char* g_argv[32] = {g_nom};
static int g_argc = 1;

static void lire_arguments() {
  SceUID f = sceIoOpen(DIR "/app.txt", SCE_O_RDONLY, 0);
  if (f >= 0) {
    int n = sceIoRead(f, g_ligne, sizeof g_ligne - 1);
    g_ligne[n > 0 ? n : 0] = 0;
    sceIoClose(f);
  }
  probe_log("arguments : %s", g_ligne);
  for (char* tok = strtok(g_ligne, " \t\r\n"); tok && g_argc < 31; tok = strtok(nullptr, " \t\r\n")) {
    char* eq = strchr(tok, '=');
    if (g_argc == 1 && eq && eq != tok) { *eq = 0; setenv(tok, eq + 1, 1); }
    else g_argv[g_argc++] = tok;
    if (!strcmp(tok, "--examen")) veille_patienter(10);
  }
}

static void* app(void*) {
  // Le GC lit les racines de ce fil jusqu'au haut de sa pile.
  SceKernelThreadInfo ti = {};
  ti.size = sizeof ti;
  if (sceKernelGetThreadInfo(sceKernelGetThreadId(), &ti) >= 0) __stack_base__ = (uint8_t*)ti.stack + ti.stackSize;
  // La couche de Radical compile le GC avec ALL_INTERIOR_POINTERS : tout mot du tas qui tombe au milieu d'un objet le
  // garde en vie. Avec des saves de plusieurs Mo, elles restent toutes (onzième essai). dn2cpp n'en a pas besoin.
  GC_set_all_interior_pointers(0);
  // PKDN_TAS_MO=100 dans app.txt : plafond du tas, pour les mesures. Aucun par défaut : il est dur, et l'app partie de
  // l'accueil avec une save Écarlate s'y arrête sur OutOfMemory à 100 comme à 110 Mo (qemu-arm, 70 Mo vivants).
  const char* plafond = getenv("PKDN_TAS_MO");
  unsigned mo = plafond ? atoi(plafond) : 0;
  if (mo) GC_set_max_heap_size((size_t)mo << 20);
  // Diviseur 3 par défaut : le tas grandit plutôt que de ramasser. 10 laisse 33 Mo libres au lieu de 10,5 après une
  // heure sur une save Écarlate (qemu-arm, 126 Mo).
  const char* diviseur = getenv("PKDN_TAS_DIVISEUR");
  unsigned d = diviseur ? atoi(diviseur) : 10;
  if (d) GC_set_free_space_divisor(d);
  probe_log("tas du GC : plafond de %u Mo (0 : aucun), diviseur %u", mo, d);
  return (void*)(intptr_t)dn2cpp_app_main(g_argc, g_argv);
}

// Les appels dont dépend l'écriture d'une save, un par un et sans newlib : le deuxième essai console a échoué là.
static void essai_fichiers() {
  static const char a[] = DIR "/.essai.tmp", b[] = DIR "/essai.bin";
  sceIoRemove(a);
  SceUID f = sceIoOpen(b, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (f >= 0) sceIoClose(f);
  f = sceIoOpen(a, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_EXCL, 0666);
  int e = f < 0 ? f : sceIoWrite(f, "essai", 5), s0 = sceIoSyncByFd(f, 0), s1 = sceIoSyncByFd(f, 1), c = sceIoClose(f);
  int s = sceIoSync("ux0:", 0), dest = sceIoRename(a, b), r = sceIoRemove(b), n = sceIoRename(a, b);
  probe_log("fichiers : creation 0x%x, ecriture 0x%x, sync 0x%x et 0x%x, fermeture 0x%x, sync ux0 0x%x, renommage sur un "
            "fichier 0x%x, suppression 0x%x, renommage 0x%x", f, e, s0, s1, c, s, dest, r, n);
  sceIoRemove(a);
  sceIoRemove(b);
}

int main() {
  g_t0 = sceKernelGetProcessTimeWide();
  mkdir("ux0:data", 0777);
  mkdir(DIR, 0777);
  g_log = sceIoOpen(DIR "/log.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  if (g_log < 0) sceKernelExitProcess(3);
  freopen(DIR "/err.txt", "w", stderr);
  setvbuf(stderr, nullptr, _IONBF, 0);
  probe_log("PKForge en dn2cpp : demarrage");
  veille_demarrer(g_log, g_t0);
  probe_mem_log("demarrage");
  essai_fichiers();
  lire_arguments();
  if (chdir(DIR) != 0 || dn2cpp_pal_chdir(DIR) != 0) { probe_log("ECHEC : chdir %s", DIR); sceKernelExitProcess(2); }
  if (const char* mhz = getenv("PKPROBE_CPU_MHZ")) {
    int rv = scePowerSetArmClockFrequency(atoi(mhz));
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    probe_log("cpu : %d MHz (demande %s, retour 0x%x)", scePowerGetArmClockFrequency(), mhz, rv);
  }
  setenv("TZ", "UTC", 1);
  // L'heure de la console, que l'app règle elle-même (Heure.cs, D51), comme host/main.c.
  SceRtcTick utc, local;
  int rtc = sceRtcGetCurrentTickUtc(&utc);
  if (rtc >= 0) rtc = sceRtcConvertUtcToLocalTime(&utc, &local);
  if (rtc >= 0) {
    char texte[16];
    snprintf(texte, sizeof texte, "%d", (int)(((long long)local.tick - (long long)utc.tick) / 60000000));
    setenv("PKPROBE_DECALAGE_MIN", texte, 0);
    probe_log("heure : locale = UTC %s minutes", texte);
    // DateTime.Now de dn2cpp lit l'heure par newlib, pas par TimeZoneInfo : TZ aussi (signe inverse, règle POSIX).
    int m = atoi(getenv("PKPROBE_DECALAGE_MIN"));
    char tz[24];
    snprintf(tz, sizeof tz, "VITA%c%02d:%02d", m < 0 ? '+' : '-', abs(m) / 60, abs(m) % 60);
    setenv("TZ", tz, 1);
    tzset();
  } else {
    probe_log("heure : ERREUR, decalage illisible (0x%x), l'app reste en UTC", (unsigned)rtc);
  }
  pthread_t t;
  if (int rc = pthread_create(&t, nullptr, garder_eveille, nullptr)) probe_log("ERREUR : pthread_create de la veille %d", rc);
  pthread_attr_t at;
  pthread_attr_init(&at);
  pthread_attr_setstacksize(&at, 8 * 1024 * 1024);
  if (int rc = pthread_create(&t, &at, app, nullptr)) { probe_log("ECHEC : pthread_create %d (eboot UNSAFE ?)", rc); sceKernelExitProcess(4); }
  pthread_join(t, nullptr);
  sceKernelExitProcess(5);  // jamais atteint : dn2cpp quitte par _exit
}
#endif
