// Ce que le programme de test demande et que les ajouts Vita de Radical n'ont pas.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <malloc.h>
extern "C" {
unsigned int _newlib_heap_size_user = 16 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize = 2 * 1024 * 1024;
void* __stack_base__ = nullptr;
void* GetCurrentProcess() { return (void*)-1; }
int32_t K32GetProcessMemoryInfo(void*, void* out, uint32_t cb) { // PROCESS_MEMORY_COUNTERS (x64) : WorkingSetSize a l'octet 16
  static bool dit; if (!dit) { dit = true; printf("K32GetProcessMemoryInfo : malloc seul\n"); }
  memset(out, 0, cb); uint64_t n = mallinfo().uordblks; if (cb >= 24) memcpy((char*)out + 16, &n, 8); return 1; }
void OutputDebugStringW(const char16_t*) { static bool dit; if (!dit) { dit = true; printf("OutputDebugStringW : non implemente\n"); } }
int32_t BCryptDuplicateHash(void*, void**, void*, uint32_t, uint32_t) { printf("BCryptDuplicateHash : non implemente\n"); return (int32_t)0xC0000002; }
}
