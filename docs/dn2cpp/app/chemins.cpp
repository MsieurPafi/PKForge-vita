// Le PAL de Radical (File.ReadAllBytes, WriteAllText, Exists, Delete) appelle sceIo directement, sans passer par newlib
// ni par vita/shim/fs.c. Or le code managé donne « /ux0:/data/x » (ce que renvoie getcwd), « ux0:data/app/ux0:data/x » ou un
// chemin relatif, que sceIo refuse. Ici, tout chemin est ramené à « ux0:data/… ». Seizième paquet : l'accueil s'arrêtait là.
#include <cstdio>
#include <cstring>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
extern "C" {
const char* vita_path_normalize(const char* in, char* out, size_t outsize);  // vita/shim/fs.c
void probe_log(const char* fmt, ...);
}

static const char DIR[] = "ux0:data/pkdnapp";  // hote.cpp

static const char* chemin(const char* p, char (&b)[1024]) {
  if (!p) return p;
  const char* n = vita_path_normalize(p, b, sizeof b);
  if (n == b || !*p || p[0] == '/' || strlen(p) + sizeof DIR > sizeof b - 1) return n;
  snprintf(b, sizeof b, "%s/%s", DIR, p);  // relatif au dossier de l'app
  return b;
}
static int dire(const char* nom, const char* p, int r) {
  static int dits;
  // Absent (2) ou déjà là (17) : réponses normales.
  if (r < 0 && (r & 0xffff) != 2 && (r & 0xffff) != 17 && dits < 60) { dits++; probe_log("[chemins] %s(%s) : 0x%x", nom, p ? p : "", r); }
  return r;
}
#define ENVELOPPE(nom, args, appel) \
  extern "C" int __real_##nom args; \
  extern "C" int __wrap_##nom args { char b[1024]; p = chemin(p, b); return dire(#nom, p, __real_##nom appel); }
ENVELOPPE(sceIoOpen, (const char* p, int f, int m), (p, f, m))
ENVELOPPE(sceIoRemove, (const char* p), (p))
ENVELOPPE(sceIoGetstat, (const char* p, SceIoStat* s), (p, s))
ENVELOPPE(sceIoChstat, (const char* p, const SceIoStat* s, int b2), (p, s, b2))
ENVELOPPE(sceIoMkdir, (const char* p, int m), (p, m))
ENVELOPPE(sceIoRmdir, (const char* p), (p))
ENVELOPPE(sceIoDopen, (const char* p), (p))
extern "C" int __real_sceIoRename(const char*, const char*);
extern "C" int __wrap_sceIoRename(const char* p, const char* q) {
  char b[1024], c[1024];
  p = chemin(p, b);
  return dire("sceIoRename", p, __real_sceIoRename(p, chemin(q, c)));
}
