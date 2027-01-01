// Essais sous qemu-arm ou sur PC : PKDN_EXCEPTIONS=1 écrit le type et la pile de chaque exception levée, même
// rattrapée par PKForge, qui n'en montre souvent rien. À lier avec -Wl,--wrap=__cxa_throw ; pile.py met les noms.
#include <cstdio>
#include <cstdlib>
#include <typeinfo>
#include <unwind.h>
#include "dn2cpp_core.h"
extern "C" [[noreturn]] void __wrap___cxa_throw(void*, std::type_info*, void (*)(void*));
extern "C" [[noreturn]] void __real___cxa_throw(void*, std::type_info*, void (*)(void*));
static _Unwind_Reason_Code cadre(_Unwind_Context* c, void* n) {
  fprintf(stderr, " %ld", (long)_Unwind_GetIP(c) - (long)((uintptr_t)&__wrap___cxa_throw & ~(uintptr_t)1));
  return ++*(int*)n < 40 ? _URC_NO_REASON : _URC_END_OF_STACK;
}
extern "C" [[noreturn]] void __wrap___cxa_throw(void* e, std::type_info* t, void (*d)(void*)) {
  static const bool dire = getenv("PKDN_EXCEPTIONS") != nullptr;
  if (dire) {
    Dn2CppObject* o = *t == typeid(Dn2CppException) ? static_cast<Dn2CppException*>(e)->obj : nullptr;
    int n = 0;
    fprintf(stderr, "[exception] %s :", o && o->type && o->type->name ? o->type->name : t->name());
    _Unwind_Backtrace(cadre, &n);
    fputc('\n', stderr);
  }
  __real___cxa_throw(e, t, d);
}
// Un blocage : « kill -USR2 » à chaque fil (/proc/<pid>/task) écrit les adresses de code trouvées dans sa pile, au même
// format. L'ARM ne sait pas dérouler une pile à travers un signal : il y a donc des restes d'anciens appels.
#include <csignal>
#include <ucontext.h>
#include <unistd.h>
#include <pthread.h>
extern "C" char __executable_start, etext;
static void pile_du_fil(int, siginfo_t*, void* u) {
  uintptr_t bas = (uintptr_t)u, haut = 0, base = (uintptr_t)&__wrap___cxa_throw & ~(uintptr_t)1;
  pthread_attr_t a; void* p; size_t t;
  if (pthread_getattr_np(pthread_self(), &a) == 0) { pthread_attr_getstack(&a, &p, &t); pthread_attr_destroy(&a); haut = (uintptr_t)p + t; }
#ifdef __arm__
  bas = ((ucontext_t*)u)->uc_mcontext.arm_sp;
#endif
  static pthread_mutex_t un = PTHREAD_MUTEX_INITIALIZER;
  pthread_mutex_lock(&un);
  fprintf(stderr, "[exception] fil %d :", (int)gettid());
  int n = 0;
  for (uintptr_t x = bas & ~(uintptr_t)3; x + 4 <= haut && n < 60; x += 4) {
    uintptr_t v = *(uintptr_t*)x;
    if ((v & 1) && v > (uintptr_t)&__executable_start && v < (uintptr_t)&etext) { fprintf(stderr, " %ld", (long)v - (long)base); n++; }
  }
  fputc('\n', stderr);
  pthread_mutex_unlock(&un);
}
__attribute__((constructor)) static void piles_sur_signal() {
  if (!getenv("PKDN_EXCEPTIONS")) return;
  struct sigaction s = {};
  s.sa_sigaction = pile_du_fil;
  s.sa_flags = SA_SIGINFO | SA_RESTART;
  sigaction(SIGUSR2, &s, nullptr);
}
// Le plus haut de malloc, à comparer à _newlib_heap_size_user (hote.cpp). Exact avec les réglages GLIBC_TUNABLES de
// examen/duree.sh : un seul tas, qui ne rend rien. Un fil le relève, l'app sort par _exit.
#include <malloc.h>
static void* releve_malloc(void*) {
  for (size_t haut = 0;; usleep(50000)) {
    struct mallinfo2 m = mallinfo2();
    if (m.uordblks > haut + (1 << 20)) fprintf(stderr, "malloc : %zu Ko utilises au plus, %zu Ko pris\n", (haut = m.uordblks) >> 10, m.arena >> 10);
  }
}
__attribute__((constructor)) static void suivre_malloc() {
  pthread_t t;
  if (getenv("PKDN_EXCEPTIONS") && pthread_create(&t, nullptr, releve_malloc, nullptr) == 0) pthread_detach(t);
}
