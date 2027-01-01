// Fonctions de System.Native demandées par l'app et absentes de dn2cpp (PC seulement).
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <sys/statvfs.h>
static int manque(const char *nom, bool &dit) {
  if (!dit) { dit = true; fprintf(stderr, "[stub] %s : non implémenté\n", nom); }
  errno = ENOSYS; return -1;
}
#define STUB(nom, args) extern "C" intptr_t nom args { static bool dit; return manque(#nom, dit); }
STUB(SystemNative_INotifyInit, ())
STUB(SystemNative_INotifyAddWatch, (intptr_t, const char *, uint32_t))
STUB(SystemNative_INotifyRemoveWatch, (intptr_t, int32_t))
// Erreur au format du PAL (0x10023 = ENOSYS de System.Native).
extern "C" int32_t SystemNative_Poll(void *, uint32_t, int32_t, uint32_t *n) {
  static bool dit; if (n) *n = 0; manque("SystemNative_Poll", dit); return 0x10023;
}
struct Espace { uint64_t libre, dispo, total; };
extern "C" int32_t SystemNative_GetSpaceInfoForMountPoint(const char *p, Espace *e) {
  struct statvfs s; if (statvfs(p, &s)) { *e = {}; return -1; }
  *e = { s.f_frsize * s.f_bfree, s.f_frsize * s.f_bavail, s.f_frsize * s.f_blocks }; return 0;
}
#include <cstdlib>
extern "C" char *SystemNative_MkdTemp(char *modele) { return mkdtemp(modele); }
