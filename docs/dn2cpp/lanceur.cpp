// Lanceur Vita de PkProbe converti par dn2cpp. Eboot « safe », titre PKDN00001 :
// l'app PKFP00001 et ses données ne sont pas touchées.
//
// La save de Côme est lue une fois dans ux0:data/pkprobe/saves/ et copiée dans
// ux0:data/pkdn/ ; le programme ne travaille que sur cette copie.
#include <pthread.h>
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>

#define DIR "ux0:data/pkdn/"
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
  if (!dit) { dit = true; printf("OutputDebugStringW : non implemente\n"); }
}
int32_t BCryptDuplicateHash(void*, void**, void*, uint32_t, uint32_t) {
  printf("BCryptDuplicateHash : non implemente\n");
  return (int32_t)0xC0000002;
}
}

static void memoire(const char* quand) {
  SceKernelFreeMemorySizeInfo m = {};
  m.size = sizeof m;
  sceKernelGetFreeMemorySize(&m);
  struct mallinfo mi = mallinfo();
  printf("[hote] memoire %s : libre user %d Ko, phycont %d Ko ; tas GC %u Ko dont %u libres ; malloc %u Ko\n", quand,
         m.size_user / 1024, m.size_phycont / 1024, (unsigned)GC_get_heap_size() / 1024,
         (unsigned)GC_get_free_bytes() / 1024, (unsigned)mi.uordblks / 1024);
  fflush(stdout);
}

static bool copier(const char* de, const char* vers) {
  SceUID a = sceIoOpen(de, SCE_O_RDONLY, 0);
  if (a < 0) { printf("[hote] %s : absent (0x%08x)\n", de, a); return false; }
  SceUID b = sceIoOpen(vers, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  bool ok = b >= 0;
  static char buf[64 * 1024];
  int n = 0;
  while (ok && (n = sceIoRead(a, buf, sizeof buf)) > 0) ok = sceIoWrite(b, buf, n) == n;
  ok = ok && n == 0;
  sceIoClose(a);
  if (b >= 0) sceIoClose(b);
  printf("[hote] copie %s -> %s : %s\n", de, vers, ok ? "OK" : "ECHEC");
  return ok;
}

static void* eveil(void*) {
  for (;;) { sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT); sleep(5); }
}

static uint64_t t0;
// dn2cpp quitte par exit() depuis le fil de l'app : le bilan passe donc par atexit.
static void bilan() {
  printf("[hote] fin en %llu ms\n", (unsigned long long)(sceKernelGetProcessTimeWide() - t0) / 1000);
  memoire("a la fin");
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
  if (!freopen(DIR "log.txt", "w", stdout)) sceKernelExitProcess(3);
  setvbuf(stdout, nullptr, _IOLBF, 1024);
  freopen(DIR "err.txt", "w", stderr);
  setvbuf(stderr, nullptr, _IONBF, 0);
  printf("[hote] PkProbe dn2cpp, ARM %d MHz, bus %d MHz\n", scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency());
  memoire("au lancement");
  // L'ancien résultat d'abord : une copie manquée ne doit pas laisser lire un vieux fichier.
  sceIoRemove(DIR "emerald.sav");
  bool ok = copier("app0:etude.sav", DIR "etude.sav") && copier("app0:box1.pk3", DIR "box1.pk3");
  copier("ux0:data/pkprobe/saves/emerald.sav", DIR "emerald.sav");
  if (dn2cpp_pal_chdir(DIR) != 0) { printf("[hote] ECHEC : chdir\n"); ok = false; }
  if (!ok) { fflush(stdout); sceKernelExitProcess(2); }

  pthread_t t;
  pthread_create(&t, nullptr, eveil, nullptr);
  pthread_attr_t at;
  pthread_attr_init(&at);
  pthread_attr_setstacksize(&at, 4 * 1024 * 1024);
  atexit(bilan);
  t0 = sceKernelGetProcessTimeWide();
  printf("[hote] debut a %llu ms\n", (unsigned long long)t0 / 1000);
  if (int rc = pthread_create(&t, &at, app, nullptr)) { printf("[hote] ECHEC : pthread_create %d\n", rc); fflush(stdout); sceKernelExitProcess(4); }
  pthread_join(t, nullptr);
  sceKernelExitProcess(5);  // jamais atteint : app() quitte par exit()
}
