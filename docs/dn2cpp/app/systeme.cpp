// Ce que le PAL POSIX de dn2cpp appelle et que newlib de VitaSDK n'a pas. Règle 6 de CLAUDE.md :
// une fonction non implémentée renvoie une erreur et logue son nom une fois.
#include <cerrno>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <pthread.h>
#include <pwd.h>
#include <malloc.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <sys/utsname.h>
#include <time.h>
#include <unistd.h>
#include <psp2/appmgr.h>
#include <psp2/io/devctl.h>
#include <psp2/io/fcntl.h>
#include "sys/statfs.h"
extern "C" void probe_log(const char* fmt, ...);

static int manque(const char* nom, bool& dit) {
  if (!dit) { dit = true; probe_log("[systeme] %s : non implemente, ENOSYS", nom); }
  errno = ENOSYS;
  return -1;
}
#define STUB(type, nom, args) extern "C" type nom args { static bool dit; return (type)manque(#nom, dit); }
STUB(int, fstatfs, (int, struct statfs*))
STUB(int, flock, (int, int))  // Le PAL le prend comme « verrous non pris en charge », comme sous Mono (D21).
STUB(intptr_t, SystemNative_INotifyInit, ())
STUB(intptr_t, SystemNative_INotifyAddWatch, (intptr_t, const char*, uint32_t))
STUB(int32_t, SystemNative_INotifyRemoveWatch, (intptr_t, int32_t))
extern "C" char* SystemNative_MkdTemp(char*) { static bool dit; manque("SystemNative_MkdTemp", dit); return nullptr; }
extern "C" unsigned if_nametoindex(const char*) { static bool dit; manque("if_nametoindex", dit); return 0; }
extern "C" int getpwuid_r(uid_t, struct passwd*, char*, size_t, struct passwd** r) {
  static bool dit;
  manque("getpwuid_r", dit);
  *r = nullptr;
  return ENOSYS;
}
extern "C" int32_t SystemNative_Poll(void*, uint32_t, int32_t, uint32_t* n) {
  static bool dit;
  manque("SystemNative_Poll", dit);
  if (n) *n = 0;
  return 0x10023;  // ENOSYS dans la numérotation de .NET
}
int uname(struct utsname*) { static bool dit; return manque("uname", dit); }
// Le conseil de lecture anticipée n'a pas d'équivalent ; 0 est la réponse du PAL de .NET dans ce cas.
extern "C" int posix_fadvise(int, off_t, off_t, int) { return 0; }

extern "C" void syslog(int, const char* fmt, ...) {
  char b[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  probe_log("[syslog] %s", b);
}

// newlib n'a que utimes. vita/shim/fs.c y ramène le chemin à « ux0: ».
extern "C" int utimensat(int, const char* chemin, const struct timespec* t, int) {
  struct timeval v[2] = {{t[0].tv_sec, t[0].tv_nsec / 1000}, {t[1].tv_sec, t[1].tv_nsec / 1000}};
  int r = utimes(chemin, v);
  if (r < 0) {
    static int dits;
    int e = errno;
    if (dits++ < 5) probe_log("[systeme] utimes(%s) : errno %d", chemin, e);
    errno = e;
  }
  return r;
}

// Des fichiers ordinaires seulement : une boucle vaut l'appel unique.
extern "C" ssize_t readv(int fd, const struct iovec* v, int n) {
  ssize_t total = 0;
  for (int i = 0; i < n; i++) {
    ssize_t r = read(fd, v[i].iov_base, v[i].iov_len);
    if (r < 0) return total ? total : r;
    total += r;
    if ((size_t)r < v[i].iov_len) break;
  }
  return total;
}
extern "C" ssize_t writev(int fd, const struct iovec* v, int n) {
  ssize_t total = 0;
  for (int i = 0; i < n; i++) {
    ssize_t r = write(fd, v[i].iov_base, v[i].iov_len);
    if (r < 0) return total ? total : r;
    total += r;
    if ((size_t)r < v[i].iov_len) break;
  }
  return total;
}
extern "C" ssize_t sendfile(int out, int in, off_t* pos, size_t n) {
  static char b[64 * 1024];  // File.Copy est protégé par le verrou ci-dessous
  static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
  if (pos) { errno = EINVAL; return -1; }
  pthread_mutex_lock(&m);
  ssize_t r = read(in, b, n < sizeof b ? n : sizeof b);
  for (ssize_t fait = 0; fait < r;) {
    ssize_t e = write(out, b + fait, r - fait);
    if (e <= 0) { r = -1; break; }
    fait += e;
  }
  pthread_mutex_unlock(&m);
  return r;
}

struct Espace { uint64_t libre, dispo, total; };
extern "C" int32_t SystemNative_GetSpaceInfoForMountPoint(const char*, Espace* e) {
  SceIoDevInfo i = {};
  *e = {};
  int rv = sceIoDevctl("ux0:", 0x3001, nullptr, 0, &i, sizeof i);
  if (rv < 0) {  // refusé à une app « safe »
    uint64_t total = 0, libre = 0;
    rv = sceAppMgrGetDevInfo("ux0:", &total, &libre);
    i.max_size = total;
    i.free_size = libre;
  }
  if (rv < 0) { probe_log("[systeme] espace libre de ux0: 0x%x", rv); errno = EIO; return -1; }
  *e = {(uint64_t)i.free_size, (uint64_t)i.free_size, (uint64_t)i.max_size};
  return 0;
}

// Pas de réseau sur la Vita (comme managed/PkForgeApp/Reseau.cs) : chaque appel échoue, avec un message.
struct Dn2CppHttp2Call { int vide; };
#define H(type, nom, args, val) extern "C" type dn2cpp_http2_call_##nom args { return val; }
extern "C" Dn2CppHttp2Call* dn2cpp_http2_call_open(const char*, const char* url, const char* const*, int32_t, int32_t, const uint8_t*,
    int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, int32_t) {
  static Dn2CppHttp2Call appel;
  probe_log("[systeme] reseau absent : %s", url ? url : "?");
  return &appel;
}
H(int32_t, write, (Dn2CppHttp2Call*, const uint8_t*, int32_t), 0)
H(int32_t, await_send_drain, (Dn2CppHttp2Call*), 0)
H(int32_t, wait_headers, (Dn2CppHttp2Call*), 0)
H(int32_t, status, (Dn2CppHttp2Call*), 0)
H(int32_t, http_version, (Dn2CppHttp2Call*), 0)
H(const char*, reason, (Dn2CppHttp2Call*), "")
H(const char*, error, (Dn2CppHttp2Call*), "There is no network on this device.")
H(int32_t, header_count, (Dn2CppHttp2Call*), 0)
H(const char*, header_name, (Dn2CppHttp2Call*, int32_t), "")
H(const char*, header_value, (Dn2CppHttp2Call*, int32_t), "")
H(int32_t, read, (Dn2CppHttp2Call*, uint8_t*, int32_t), -1)
H(int32_t, trailer_count, (Dn2CppHttp2Call*), 0)
H(const char*, trailer_name, (Dn2CppHttp2Call*, int32_t), "")
H(const char*, trailer_value, (Dn2CppHttp2Call*, int32_t), "")
extern "C" void dn2cpp_http2_call_finish_send(Dn2CppHttp2Call*) {}
extern "C" void dn2cpp_http2_call_abort(Dn2CppHttp2Call*) {}
extern "C" void dn2cpp_http2_call_free(Dn2CppHttp2Call*) {}

// Les appels de fichiers qui échouent, avec leur errno (--wrap, CMakeLists.txt) : PKForge ne dit au joueur que « the file
// could not be read or written ». Un fichier absent est une réponse normale.
static void echec(const char* nom, const char* chemin, long long r) {
  static int dits;
  int e = errno;
  if (r < 0 && e != ENOENT && dits < 60) { dits++; probe_log("[systeme] %s(%s) : errno %d", nom, chemin ? chemin : "", e); }
  errno = e;
}
#define SUIVI(type, nom, args, passes, chemin) \
  extern "C" type __real_SystemNative_##nom args; \
  extern "C" type __wrap_SystemNative_##nom args { type r = __real_SystemNative_##nom passes; echec(#nom, chemin, r); return r; }
SUIVI(intptr_t, Open, (const char* p, int32_t f, int32_t m), (p, f, m), p)
SUIVI(int32_t, Rename, (const char* a, const char* b), (a, b), b)
SUIVI(int32_t, Link, (const char* a, const char* b), (a, b), b)
SUIVI(int32_t, Unlink, (const char* p), (p), p)
SUIVI(int32_t, MkDir, (const char* p, int32_t m), (p, m), p)
SUIVI(int32_t, FStat, (intptr_t f, void* s), (f, s), nullptr)
SUIVI(int32_t, FTruncate, (intptr_t f, int64_t n), (f, n), nullptr)
SUIVI(int32_t, Write, (intptr_t f, const void* b, int32_t n), (f, b, n), nullptr)
SUIVI(int32_t, PWrite, (intptr_t f, const void* b, int32_t n, int64_t p), (f, b, n, p), nullptr)
SUIVI(int32_t, PRead, (intptr_t f, void* b, int32_t n, int64_t p), (f, b, n, p), nullptr)

// File.Copy : le contenu seul décide du résultat. Le PAL de dn2cpp finit par fchmod, que la console refuse (EINVAL) : la
// banque ne s'ouvrait pas. Les droits ne servent à rien sur ux0: ; les dates sont copiées si possible.
extern "C" int32_t __wrap_SystemNative_CopyFile(intptr_t source, intptr_t dest, int64_t) {
  int in = (int)source, out = (int)dest;
  ssize_t r;
  while ((r = sendfile(out, in, nullptr, 64 * 1024)) > 0) {}
  if (r < 0) { echec("CopyFile", nullptr, r); return -1; }
  struct stat st;
  struct timespec t[2];
  bool date = fstat(in, &st) == 0;
  if (date) { t[0] = {st.st_atime, 0}; t[1] = {st.st_mtime, 0}; date = futimens(out, t) == 0; }
  static bool dit;
  if (!date && !dit) { dit = true; probe_log("[systeme] CopyFile : contenu copie, dates refusees (errno %d)", errno); }
  return 0;
}

// fsync refusé : on demande la même chose pour tout ux0:. Si c'est refusé aussi, EINVAL dit à .NET que le système ne sait
// pas le faire ; il continue. Le fichier est écrit, mais rien ne le garantit en cas de coupure de courant.
extern "C" int32_t __real_SystemNative_FSync(intptr_t fd);
extern "C" int32_t __wrap_SystemNative_FSync(intptr_t fd) {
  static bool dit;
  int32_t r = __real_SystemNative_FSync(fd);
  if (r >= 0) return r;
  int e = errno, rv = sceIoSync("ux0:", 0);
  if (!dit) { dit = true; probe_log("[systeme] fsync refuse (errno %d), sync de ux0: 0x%x", e, (unsigned)rv); }
  if (rv >= 0) return 0;
  errno = EINVAL;
  return -1;
}

// Skia ouvre une police par mmap et, sans lui, la relit par pread, deux octets à la fois : 21 s pour les lettres d'une
// fenêtre (huitième essai). Une lecture seule de fichier entier devient une copie en mémoire ; le reste échoue comme avant.
static struct { void* p; size_t n; } g_copies[16];
static pthread_mutex_t g_copies_verrou = PTHREAD_MUTEX_INITIALIZER;
extern "C" void* __real_mmap(void*, size_t, int, int, int, off_t);
extern "C" int __real_munmap(void*, size_t);
extern "C" void* __wrap_mmap(void* a, size_t n, int prot, int flags, int fd, off_t off) {
  if (a || fd < 0 || prot != PROT_READ || !(flags & MAP_PRIVATE) || !n) return __real_mmap(a, n, prot, flags, fd, off);
  char* p = (char*)memalign(64, n);
  size_t lu = 0;
  while (p && lu < n) {
    ssize_t r = pread(fd, p + lu, n - lu, off + (off_t)lu);
    if (r <= 0) break;
    lu += (size_t)r;
  }
  bool note = false;
  if (p && lu == n) {
    pthread_mutex_lock(&g_copies_verrou);
    for (auto& c : g_copies)
      if (!c.p) { c = {p, n}; note = true; break; }
    pthread_mutex_unlock(&g_copies_verrou);
  }
  probe_log("[systeme] fichier lu en memoire : %u Ko%s", (unsigned)(n / 1024), note ? "" : ", ECHEC");
  if (note) return p;
  free(p);
  errno = ENOMEM;
  return MAP_FAILED;
}
extern "C" int __wrap_munmap(void* p, size_t n) {
  bool ici = false;
  pthread_mutex_lock(&g_copies_verrou);
  for (auto& c : g_copies)
    if (c.p == p && p) { c.p = nullptr; ici = true; break; }
  pthread_mutex_unlock(&g_copies_verrou);
  if (!ici) return __real_munmap(p, n);
  free(p);
  return 0;
}
