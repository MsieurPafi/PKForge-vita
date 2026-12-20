// G0 : la Vita n'a pas de dlopen (D4). On enveloppe dlopen au lien
// (-Wl,--wrap=dlopen) pour que toute tentative soit loguée et échoue.
// dlopen(NULL) reste permis : Mono l'utilise pour chercher dans l'exécutable
// lui-même, ce qui a un équivalent statique sur Vita.
#if !defined(__vita__) && !defined(PKPROBE_NO_DLOPEN_GUARD)
#include <dlfcn.h>
#include <stddef.h>

#include "pinvoke.h"

void *__real_dlopen (const char *filename, int flags);

void *
__wrap_dlopen (const char *filename, int flags)
{
	if (filename == NULL)
		return __real_dlopen (NULL, flags);
	probe_log ("DLOPEN REFUSE : %s", filename);
	return NULL;
}
#endif
