// Lanceur Vita de PkProbe converti par dn2cpp. Eboot « safe », titre PKDN00001 :
// l'app PKFP00001 et ses données ne sont pas touchées.
//
// La save de Côme est lue une fois dans ux0:data/pkprobe/saves/ et copiée dans
// ux0:data/pkdn/ ; le programme ne travaille que sur cette copie.
#include <pthread.h>
#include <malloc.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>

#define DIR "ux0:data/pkdn/"
// Le log passe par sceIoWrite, une ligne à la fois : dn2cpp quitte par _Exit, qui ne
// vide pas stdout, et la couche de Radical envoie la console vers sceClibPrintf.
static SceUID g_log = -1;
static void journal(const char* f, ...) __attribute__((format(printf, 1, 2)));
static void journal(const char* f, ...) {
  char b[512];
  va_list ap;
  va_start(ap, f);
  int n = vsnprintf(b, sizeof b, f, ap);
  va_end(ap);
  if (n >= (int)sizeof b) n = sizeof b - 1;
  if (n > 0) sceIoWrite(g_log, b, n);
}
int dn2cpp_app_main(int argc, char** argv);  // le main de generated.cpp, renommé
int dn2cpp_pal_chdir(const char* path);

extern "C" {
unsigned int _newlib_heap_size_user = 32 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 1024 * 1024;
void* __stack_base__ = nullptr;
size_t GC_get_heap_size(void);
size_t GC_get_free_bytes(void);

// Fonctions Windows que la couche de Radical n'a pas.
void* GetCurrentProcess() { return (void*)-1; }
int32_t K32GetProcessMemoryInfo(void*, void* out, uint32_t cb) {
  // PROCESS_MEMORY_COUNTERS (x64) : WorkingSetSize à l'octet 16. Tas du GC + malloc.
  memset(out, 0, cb);
  uint64_t n = GC_get_heap_size() + mallinfo().uordblks;
  if (cb >= 24) memcpy((char*)out + 16, &n, 8);
  return 1;
}
void OutputDebugStringW(const char16_t*) {
  static bool dit;
  if (!dit) { dit = true; journal("OutputDebugStringW : non implemente\n"); }
}
int32_t BCryptDuplicateHash(void*, void**, void*, uint32_t, uint32_t) {
  journal("BCryptDuplicateHash : non implemente\n");
  return (int32_t)0xC0000002;
}
}

static void memoire(const char* quand) {
  SceKernelFreeMemorySizeInfo m = {};
  m.size = sizeof m;
  sceKernelGetFreeMemorySize(&m);
  struct mallinfo mi = mallinfo();
  journal("[hote] memoire %s : libre user %d Ko, phycont %d Ko ; tas GC %u Ko dont %u libres ; malloc %u Ko\n", quand,
         m.size_user / 1024, m.size_phycont / 1024, (unsigned)GC_get_heap_size() / 1024,
         (unsigned)GC_get_free_bytes() / 1024, (unsigned)mi.uordblks / 1024);
}

static bool copier(const char* de, const char* vers) {
  SceUID a = sceIoOpen(de, SCE_O_RDONLY, 0);
  if (a < 0) { journal("[hote] %s : absent (0x%08x)\n", de, a); return false; }
  SceUID b = sceIoOpen(vers, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  bool ok = b >= 0;
  static char buf[64 * 1024];
  int n = 0;
  while (ok && (n = sceIoRead(a, buf, sizeof buf)) > 0) ok = sceIoWrite(b, buf, n) == n;
  ok = ok && n == 0;
  sceIoClose(a);
  if (b >= 0) sceIoClose(b);
  journal("[hote] copie %s -> %s : %s\n", de, vers, ok ? "OK" : "ECHEC");
  return ok;
}

static uint64_t t0;
static SceUInt32 g_libre_min = 0xffffffff;

// _Exit de newlib libère le tas pendant que les autres fils tournent encore : le fil
// principal plantait dans pthread_join (premier run console). On sort sans rien libérer.
extern "C" void __wrap__exit(int code) {
  journal("[hote] sortie %d en %llu ms, libre user au plus bas %u Ko\n", code,
          (unsigned long long)(sceKernelGetProcessTimeWide() - t0) / 1000, (unsigned)g_libre_min / 1024);
  memoire("a la fin");
  sceIoClose(g_log);
  sceKernelExitProcess(code);
  for (;;) {}
}

// La console managée, par lignes entières.
extern "C" void __wrap__Z24dn2cpp_pal_console_writeiPKcj(int, const char* o, size_t n) {
  static char b[4096];
  static size_t p;
  while (n--) {
    b[p++] = *o++;
    if (b[p - 1] == '\n' || p == sizeof b) { sceIoWrite(g_log, b, p); p = 0; }
  }
}

static void* eveil(void*) {
  for (int i = 0;; i++) {
    if (i % 100 == 0) sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
    SceKernelFreeMemorySizeInfo m = {};
    m.size = sizeof m;
    if (sceKernelGetFreeMemorySize(&m) >= 0 && (SceUInt32)m.size_user < g_libre_min) g_libre_min = m.size_user;
    sceKernelDelayThread(50 * 1000);
  }
}

static void* app(void*) {
  SceKernelThreadInfo ti = {};
  ti.size = sizeof ti;
  if (sceKernelGetThreadInfo(sceKernelGetThreadId(), &ti) >= 0) __stack_base__ = (uint8_t*)ti.stack + ti.stackSize;
  char nom[] = "PkProbe";
  char dossier[] = DIR;
  char* argv[] = {nom, dossier, nullptr};
  return (void*)(intptr_t)dn2cpp_app_main(2, argv);
}

int main() {
  sceIoMkdir("ux0:data", 0777);
  sceIoMkdir(DIR, 0777);
  g_log = sceIoOpen(DIR "log.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  if (g_log < 0) sceKernelExitProcess(3);
  freopen(DIR "err.txt", "w", stderr);
  setvbuf(stderr, nullptr, _IONBF, 0);
  journal("[hote] PkProbe dn2cpp, ARM %d MHz, bus %d MHz\n", scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency());
  memoire("au lancement");
  // L'ancien résultat d'abord : une copie manquée ne doit pas laisser lire un vieux fichier.
  sceIoRemove(DIR "emerald.sav");
  bool ok = copier("app0:etude.sav", DIR "etude.sav") && copier("app0:box1.pk3", DIR "box1.pk3");
  copier("ux0:data/pkprobe/saves/emerald.sav", DIR "emerald.sav");
  if (dn2cpp_pal_chdir(DIR) != 0) { journal("[hote] ECHEC : chdir\n"); ok = false; }
  if (!ok) { sceKernelExitProcess(2); }

  pthread_t t;
  pthread_create(&t, nullptr, eveil, nullptr);
  pthread_attr_t at;
  pthread_attr_init(&at);
  pthread_attr_setstacksize(&at, 4 * 1024 * 1024);
  t0 = sceKernelGetProcessTimeWide();
  journal("[hote] debut a %llu ms\n", (unsigned long long)t0 / 1000);
  if (int rc = pthread_create(&t, &at, app, nullptr)) { journal("[hote] ECHEC : pthread_create %d\n", rc); sceKernelExitProcess(4); }
  pthread_join(t, nullptr);
  sceKernelExitProcess(5);  // jamais atteint : app() quitte par _exit()
}
