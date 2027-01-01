// Diagnostic sous qemu-arm : quels objets restent dans le tas de dn2cpp, et qui garde les gros. « touch dump » dans le dossier de
// l’essai écrit le relevé dans err.txt. À compiler comme le code généré et à lier à l’app non strippée avec -Wl,--wrap=memvita_libre.
// Limite : une racine dans la pile ou un registre s’affiche « PILE? ».
#include "dn2cpp_core.h"
#include <gc.h>
#include <gc_mark.h>
#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include <cstdio>
#include <unistd.h>
struct Obj { char* p; size_t n; int pere; bool vu; };
static Obj* T; static int N, C;
extern "C" { extern char __data_start, _end, __executable_start, etext; }
static void un(void* p, size_t n, void*) { if (N < C) T[N++] = {(char*)p, n, -9, false}; }
static int trouver(uintptr_t w, bool pile) {
  if (w < 0x80000000u) return -1;
  int a = 0, b = N; while (a < b) { int m = (a + b) / 2; if ((uintptr_t)T[m].p <= w) a = m + 1; else b = m; }
  if (!a) return -1; Obj& o = T[a - 1]; size_t d = w - (uintptr_t)o.p;
  return (pile ? d < o.n : d <= 3 || d == sizeof(Dn2CppString)) ? a - 1 : -1;
}
#include <unordered_map>
static bool lisible(uintptr_t a) { static int f[2]; if (!f[0]) pipe(f); char c[4]; if (a < 4096 || write(f[1], (void*)a, 4) != 4) return false; read(f[0], c, 4); return true; }
static std::string nomType(uintptr_t w, int prof) {
  static std::unordered_map<uintptr_t, std::string> memo; auto it = memo.find(w); if (it != memo.end()) return it->second;
  std::string r; if (!(w & 3) && lisible(w)) { auto* t = (const Dn2CppTypeInfo*)w; uintptr_t s = (uintptr_t)t->name;
    if (s > (uintptr_t)&__executable_start && s < (uintptr_t)&_end && lisible(s)) { r = std::string(t->name).substr(0, 80); for (char c : r) if (c < 32 || c > 126) { r = ""; break; }
      if (!r.empty()) { if (t->genericArgCount > 0 && t->genericArgCount < 8 && prof < 2 && lisible((uintptr_t)t->genericArgs)) { r += "<"; for (int i = 0; i < t->genericArgCount; i++) r += nomType((uintptr_t)t->genericArgs[i], prof + 1) + ","; r += ">"; }
        if (t->elementType && prof < 3) r += "{" + nomType((uintptr_t)t->elementType, prof + 1) + "}"; } } }
  return memo[w] = r;
}
static std::string nom(const Obj& o) {
  std::string r = nomType(*(uintptr_t*)o.p, 0); if (!r.empty()) return r;
  char b[64]; int c = 0; while ((16u << c) < o.n) c++; snprintf(b, sizeof b, "?brut k%d <=%u", GC_get_kind_and_size(o.p, nullptr), 16u << c); return b;
}
static int ptrfree;
static void dump() {
  GC_gcollect(); GC_gcollect();
  C = 3000000; T = (Obj*)malloc(C * sizeof(Obj)); N = 0;
  GC_alloc_lock(); GC_enumerate_reachable_objects_inner(un, 0); GC_alloc_unlock();
  std::sort(T, T + N, [](const Obj& a, const Obj& b) { return a.p < b.p; });
  std::map<std::string, std::pair<size_t, int>> par; size_t tot = 0;
  for (int i = 0; i < N; i++) { auto& x = par[nom(T[i])]; x.first += T[i].n; x.second++; tot += T[i].n; }
  std::vector<std::pair<std::string, std::pair<size_t, int>>> v(par.begin(), par.end());
  std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second.first > b.second.first; });
  fprintf(stderr, "RETENUE %d objets, %zu Ko\n", N, tot >> 10);
  for (int i = 0; i < 70 && i < (int)v.size(); i++) fprintf(stderr, "  %8zu Ko %7d %s\n", v[i].second.first >> 10, v[i].second.second, v[i].first.c_str());
  std::vector<int> file; std::vector<uintptr_t> ou(N, 0);
  auto racine = [&](char* a, char* b, int code) { for (uintptr_t* w = (uintptr_t*)a; w < (uintptr_t*)b; w++) { int k = trouver(*w, true); if (k >= 0 && !T[k].vu) { T[k].vu = true; T[k].pere = code; ou[k] = (uintptr_t)w; file.push_back(k); } } };
  size_t q = 0;
  auto suivre = [&] { for (; q < file.size(); q++) { int i = file[q]; { int kk = GC_get_kind_and_size(T[i].p, nullptr); if (kk == 0 || kk == 3) continue; }
    for (uintptr_t* w = (uintptr_t*)T[i].p; w < (uintptr_t*)(T[i].p + T[i].n); w++) { int k = trouver(*w, false); if (k >= 0 && !T[k].vu) { T[k].vu = true; T[k].pere = i; ou[k] = (char*)w - T[i].p; file.push_back(k); } } } };
  racine(&__data_start, &_end, -3); suivre();
  for (int i = 0; i < N; i++) if (T[i].n >= 1000000 || (T[i].n < 1000 && nom(T[i]) == "PKForge.Engine.SaveEngineSession")) {
    fprintf(stderr, "GROS %zu Ko %s", T[i].n >> 10, nom(T[i]).c_str()); int k = i, g = 0;
    while (k >= 0 && g++ < 24) { int p = T[k].pere; if (p >= 0) fprintf(stderr, " <- +%lx %s", (long)ou[k], nom(T[p]).c_str()); else fprintf(stderr, " <- %s %lx", p == -2 ? "STATIQUE" : p == -3 ? "DONNEES" : "PILE?", p == -9 ? 0L : (long)(ou[k] - (uintptr_t)&__executable_start)); k = p; }
    fputc('\n', stderr);
  }
  free(T); fprintf(stderr, "RETENUE fin\n");
}
extern "C" long long __real_memvita_libre(void);
extern "C" long long __wrap_memvita_libre(void) {
  if (access("dump", F_OK) == 0) { unlink("dump"); ptrfree = GC_get_kind_and_size(GC_malloc_atomic(8), nullptr); dump(); }
  return __real_memvita_libre();
}
