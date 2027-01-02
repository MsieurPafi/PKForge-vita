# Décisions

> Format : contexte, options envisagées, choix, raison. Toute mise à jour de version passe par ici (CLAUDE.md, règle 3).

## D1 — Runtime : Mono de .NET 10.0.16, commit `70751fcf`

- **Contexte :** il faut un runtime .NET 10 (PKHeX.Core cible `net10.0`) qui ait déjà tourné sur ARM32 hors glibc.
- **Options :** Mono 6.12 (profil `net_4_x`, incompatible), CoreCLR ou NativeAOT (aucun précédent hors glibc et Bionic), Mono de dotnet/runtime.
- **Choix :** Mono de dotnet/runtime, version **10.0.16**, figé sur `dotnet/dotnet` @ `70751fcf866e05a69b085a8d9e233b5da81aef80` (lu dans le `.nuspec` des packs `android-arm`, `android-x64` et `android-arm64`). `tools/fetch.sh` refuse tout autre commit.
- **Raison :** seule voie qui exécute du `net10.0` sur arm32 avec un précédent (android-arm). .NET 10 est LTS, et MAUI passe à CoreCLR en .NET 11 : on fige.

## D2 — Assemblies managées : celles du pack android

- **Contexte :** CoreLib et runtime natif doivent venir du même commit (table d'icalls couplée).
- **Options :** rebuilder la BCL ; reprendre les assemblies d'un runtime pack.
- **Choix :** assemblies de `Microsoft.NETCore.App.Runtime.Mono.android-arm` 10.0.16 pour la Vita, et du pack android de l'architecture de dev pour G0 (même commit). Pas de pack Mono `linux-*` sur NuGet.
- **Raison :** aucun build de la BCL à maintenir. Limite connue : ces assemblies sont compilées pour Android (`liblog`, crypto via JNI, tzdata Android). Voir `PHASE0.md`, étape 2.

## D3 — Mode d'exécution : option A

- **Choix :** Mono compilé avec le JIT, exécution en `MONO_AOT_MODE_INTERP_ONLY` (équivalent de `--interp`). Le JIT sert aux trampolines.
- **Raison :** confirmé en G0 (`PHASE0.md`, étape 6). Même en `INTERP_ONLY`, Mono JIT-compile les wrappers `interp_in` et crée des centaines de trampolines. Sans image AOT, l'option B (sans JIT) est impossible.
- **Mise en œuvre prévue :** arène `sceKernelAllocMemBlockForVM`, et W^X branché sur les points d'accroche existants `mono_codeman_enable_write` / `mono_codeman_disable_write`.
- `PKPROBE_JIT=1` passe en JIT complet (G4). Ne marche pas encore en G0 (`PHASE0.md`, découverte 6).

## D4 — Liaison statique et P/Invoke statique

- **Choix :** un seul exécutable avec Mono, ses composants et System.Native en statique. Les P/Invoke sont résolus par une table générée (`tools/gen-pinvoke-table.sh`) passée à Mono via la propriété `PINVOKE_OVERRIDE`. Tout autre P/Invoke est refusé et logué une fois.
- **Options :** table générée comme WASI ; hook `mono_dl_fallback_register` comme vita-mono-port.
- **Raison :** `PINVOKE_OVERRIDE` est le mécanisme officiel de `monovm_initialize`, il évite tout `dlopen`, et la table se régénère depuis le `.a`. En G0, `dlopen` est enveloppé (`--wrap=dlopen`) pour échouer et loguer, comme sur Vita.

## D5 — Globalisation invariante, TZ=UTC

- **Choix :** `System.Globalization.Invariant=true`, `TZ=UTC`, pas d'ICU.

## D6 — Logs

- **Choix :** internal call `PkProbe.Native::Log`, qui écrit sur stdout et dans `log.txt` (flush à chaque ligne) en G0. Sur Vita : `sceClibPrintf`, UDP et fichier (phase 3).

## D7 — PKHeX et ALM

- **Choix :** fork `sofianeelhor/PKForge-PKHeX` et `santacrab2/PKHeX-Plugins`, aux commits épinglés par PKForge (`f220aee` et `8e80759` en v3.2.4).

## D8 — Chemins relatifs

- **Choix :** l'hôte fait un `chdir` dans le dossier de l'app et ne passe que des chemins relatifs (`lib/…` dans `TRUSTED_PLATFORM_ASSEMBLIES`, `.` pour `APP_PATHS`).
- **Raison :** `:` est le séparateur de la liste TPA, et les chemins Vita contiennent `ux0:`. Mono rend quand même les chemins absolus via `getcwd` (`PHASE0.md`, découverte 4) : un shim de normalisation reste nécessaire sur Vita.

## D9 — Pas de crash reporter

- **Choix :** `mono_set_signal_chaining(0)`, `mono_set_crash_chaining(0)`, `MONO_DEBUG=no-gdb-backtrace`. Sur Vita, la désactivation complète du crash reporter se fera par patch.
- **Raison :** chez vita-mono-port, le crash reporter crashait à son tour et masquait l'assert d'origine.

## D10 — GC : marksweep non concurrent

- **Contexte :** G0 a montré que retirer le GC concurrent au build (`sgen_major_marksweep_conc`) ne suffit pas : sgen le choisit quand même par défaut et s'arrête à l'init.
- **Choix :** `ENABLE_MINIMAL` inclut `sgen_major_marksweep_conc`, et l'hôte fixe `MONO_GC_PARAMS=major=marksweep,no-concurrent-sweep`.
- **Raison :** pas de thread de GC en arrière-plan (bug n°10 de vita-mono-port), et moins de surface sur Vita.

## D11 — Feature switches d'une app mobile

- **Contexte :** G0 a montré que, sans `System.Diagnostics.Tracing.EventSource.IsSupported=false`, le premier `ArrayPool.Rent` lève une NRE (`PHASE0.md`, découverte 2). Le SDK pose ce switch pour les apps mobiles via `runtimeconfig.json`.
- **Choix :** l'hôte passe `System.Diagnostics.Tracing.EventSource.IsSupported=false`. EventPipe est de toute façon retiré au build.
- **Suite :** passer à des propriétés lues depuis le `runtimeconfig.json` de l'app (comme `monodroid.c` le fait avec `runtimeconfig.bin`), pour ne pas oublier d'autres switches.

## D12 — Structure du repo

- **Contexte :** `MsieurPafi/PKForge-vita` contenait une copie de PKForge 3.2.4.
- **Options :** probe dans un sous-dossier de la copie ; repo dédié au probe avec PKForge en sous-module.
- **Choix :** le repo ne contient que le probe (validé par Côme le 20/12/2026). La copie de PKForge reste dans l'historique et sous le tag `v3.2.4` (`8014a25`), donc pas besoin de branche d'archive.
- **PKForge :** cloné par `tools/fetch.sh` dans `external/PKForge` (amont `sofianeelhor/PKForge` @ `8014a25`, qui y est bien la v3.2.4), avec ses sous-modules PKHeX et PKHeX-Plugins. Pas de sous-module git dans ce repo, puisque `external/` est ignoré et recréé par les scripts, comme le VMR.

## D13 — G5 passe par `SaveEngine`

- **Contexte :** G5 doit appeler « un vrai service PKForge ».
- **Options :** `SaveSessionService` (Infrastructure, demande un accès fichiers et un store d'identités) ; `SaveEngine` (Engine).
- **Choix :** `PKForge.Engine.SaveEngine` : `Open(bytes)` pour le `SaveSnapshot`, `OpenSession(bytes).Serialize()` pour le round-trip.
- **Raison :** c'est l'objet que l'app crée au démarrage pour ouvrir une save, il ne dépend d'aucun service MAUI, et il charge ALM comme dans l'app.

## D14 — VitaSDK épinglé via l'image Docker officielle

- **Contexte :** l'environnement cloud ne joint pas les releases GitHub de `vitasdk/autobuilds`, mais joint Docker Hub.
- **Choix :** `tools/fetch-vitasdk.sh` tire l'image `vitasdk/vitasdk` (amd64) par digest, sans Docker, et n'en extrait que `usr/local/vitasdk`. Digest épinglé : `sha256:8bb36fa8…70c3`, canal VitaSDK 2026.08, image du 17/12/2026, GCC 15.2.0.
- **Raison :** même SDK partout, reproductible. Sur une machine où `$VITASDK` existe déjà (le Mac de Côme), le script ne fait rien. Changer de digest demande une entrée ici.

## D15 — Hôte « vita » dans le CMake du runtime

- **Contexte :** la toolchain VitaSDK garde `CMAKE_SYSTEM_NAME=Generic`, inconnu du CMake de dotnet/runtime.
- **Options :** se faire passer pour Linux ou Android ; ajouter un OS « vita ».
- **Choix :** un OS « vita » dans `eng/native/configureplatform.cmake` et dans le CMake de Mono (patch 0001), qui pose `HOST_VITA` et `TARGET_VITA`, unix, ARM, ni PIE ni PIC, tout statique. Les stubs de newlib (fork, pthread_kill, dlopen…) sont forcés à absents.
- **Raison :** chaque comportement Vita est gardé par `HOST_VITA`, visible et grep-able, sans hériter en silence des chemins Linux (auxv, /proc, signaux).

## D16 — ABI hard-float et ARMv7 fixés

- **Contexte :** Mono ARM choisit son ABI flottante au build. `mono.proj` passe `-DMONO_ARM_FPU=vfp-hard` pour linux-arm, mais pas pour android-arm (softfp). Sans auxv, la détection des capacités à l'exécution donne tout à FALSE.
- **Choix :** `MONO_ARM_FPU=vfp-hard` et `HAVE_ARMV7` pour la Vita, capacités Cortex-A9 en dur (ARMv7, Thumb-2, VFPv3-D32, sans division entière).
- **Raison :** VitaSDK compile en hard-float. Avec le défaut softfp, les transitions interpréteur → natif passeraient les flottants dans les mauvais registres.

## D17 — Mémoire de code : arène VM et W^X

- **Contexte :** la Vita n'a ni `mmap` ni `mprotect`. Le seul bloc exécutable pour une app est `sceKernelAllocMemBlockForVM` (16 Mo au plus). Y écrire demande d'ouvrir le « domaine VM », qui est global au processus. La doc ne dit pas si le code reste exécutable pendant que le domaine est ouvert.
- **Choix :**
  - mémoire ordinaire par `memalign`, mémoire de code dans une arène VM de 8 Mo découpée en pages de 4 Ko (`MONO_VITA_JIT_ARENA_KB` pour changer) ;
  - toutes les écritures de code ARM32 encadrées par `MINI_BEGIN_CODEGEN` / `MINI_END_CODEGEN`, comme arm64 le fait pour le W^X d'Apple (patch 0006) ;
  - sur Vita, ces crochets ouvrent et ferment le domaine avec un compteur global, et le flush d'I-cache passe par `sceKernelSyncVMDomain` ;
  - mode alternatif `MONO_VITA_JIT_DOMAIN=open` : domaine ouvert une fois pour toutes, plus de bascule.
- **À trancher sur console :** l'eboot vide appelle du code écrit dans l'arène (domaine fermé, puis réécrit), et, si `ux0:data/pkprobe/vm-open-test` existe, l'appelle aussi domaine ouvert. Si ce dernier test passe, le mode `open` supprime tout risque de bascule pendant qu'un autre thread exécute du code de l'arène.
- **Résultat console (21/12, run 3) :** le code s'exécute domaine ouvert. Les deux modes marchent. La bascule reste le défaut, et `open` sert de repli si plusieurs threads posent problème.

## D18 — G0 builde l'arbre patché

- **Choix :** `tools/build-runtime-dev.sh` builde `build/vita/runtime-src` (sources épinglées + `patches/runtime/`), comme `tools/build-runtime.sh`.
- **Raison :** les patchs sont gardés par `HOST_VITA` ou propres à ARM ; G0 vérifie à chaque build qu'ils ne cassent rien sur la machine de dev.

## D19 — System.Native pour la Vita

- **Contexte :** phase 2. Le `configure.cmake` de `src/native/libs` teste les fonctions par compilation et lien. Or newlib de VitaSDK déclare et lie beaucoup de fonctions POSIX qui ne font rien d'utile, et `ino_t` n'y fait que 16 bits.
- **Choix :**
  - **`pal_config.h` écrit à la main** (`vita/native/pal_config.h`) : tout à 0, sauf 16 entrées justifiées en commentaire. `HAVE_PTHREAD_CONDATTR_SETCLOCK = 0` (bug 9 : `LowLevelMonitor_TimedWait` calcule alors sa deadline avec `gettimeofday`, en temps réel, comme pthread de VitaSDK).
  - **Build dédié** `vita/native/CMakeLists.txt`, sur les sources patchées. Variantes WASI pour processus, signaux, `dlopen`, montages et uid (elles renvoient déjà des erreurs propres). Headers de compatibilité `sys/mman.h`, `sys/ioctl.h`, `sys/uio.h` dans `vita/native/compat/`.
  - **Réseau non compilé** (règle 8). `tools/gen-native-stubs.sh` compare `entrypoints.c` à la bibliothèque et génère un stub bruyant pour chaque manquant : 78, tous réseau. La table P/Invoke couvre ainsi les 253 points d'entrée.
  - **Patchs** 0010 (minipal : id de thread par `sceKernelGetThreadId`, aléa cryptographique par `sceKernelGetRandomNumber`) et 0011 (System.Native : `FLock` et `LockFileRegion` simulés, bug 12 ; `MkNod` ENOTSUP ; `GetFileSystemType` = inconnu).
  - **Chemins et inodes dans le shim libc** (`vita/shim/fs.c`, `ld --wrap`) plutôt que dans System.Native : un seul endroit, qui couvre aussi les accès de Mono. Le chemin est gardé à partir du dernier préfixe `xxx:` (bug 13). `st_ino` est un hachage du chemin normalisé, noté aussi par fd pour `fstat` (bug 14).
- **Limites connues :** inode sur 16 bits, donc une collision possible sur 65 536 entre deux fichiers. Ça ne gêne que la détection « même fichier » (copie sur soi-même), pas PKHeX. `readdir` reste celui de newlib : le test P2 vérifie sur console qu'il se termine (bug 16) avant d'envisager `sceIoDread`.

## D20 — Hôte Vita

- **Contexte :** phase 3. L'hôte de G0 (`host/main.c`) prend le dossier d'app et l'assembly en arguments. Une app Vita n'a pas d'arguments, et son thread principal a une petite pile.
- **Choix :**
  - **Une seule source** pour G0 et la Vita (`host/main.c`, branches `__vita__`). L'eboot est buildé par `vita/host/` avec le même lien que l'eboot vide (`vita/mono-link.cmake`).
  - **Dossier d'app fixe** `ux0:data/pkprobe` (D8) : `chdir` dedans, puisque le répertoire courant vaut `app0:` au démarrage (run 4). Assembly et arguments lus dans `app.txt`, une ligne, `Hello.dll` par défaut. Changer d'app ne demande ni rebuild ni réinstallation.
  - **Mono dans un pthread à pile de 8 Mo.**
  - **liblog** : `__android_log_print`, appelé par CoreLib, est résolu statiquement vers le log de l'hôte (aussi en G0).
  - **Mémoire** pour `Native.SystemMemoryUsed` : `mallinfo().uordblks`, les octets alloués dans le tas newlib de 192 Mo.
  - **Fin :** l'hôte attend une touche pendant 30 s au plus, puis quitte. Côme peut lire l'écran, et un run lancé à distance ne reste pas bloqué.
  - **Déploiement** (`tools/deploy.sh`) : seuls `eboot.bin` de l'app installée et `ux0:data/pkprobe/` sont remplacés. L'ancien eboot est sauvegardé avant.

## D21 — Répertoire courant « /ux0:/… »

- **Contexte :** run console 8. Le répertoire courant vaut `ux0:/data/pkprobe`. Pour .NET sous Unix (`Path.IsPathRooted`) comme pour Mono (`g_path_is_absolute`), un chemin est absolu seulement s'il commence par `/`. Résultat : les tests `files.*` levaient `IndexOutOfRangeException`, et Mono doublait le préfixe (`ux0:/data/pkprobe/ux0:/data/pkprobe/lib/…`).
- **Options :** patcher `Path` dans CoreLib (hors de question : CoreLib vient du pack, pas de notre build) ; patcher Mono ; ou présenter des chemins absolus « à la Unix ».
- **Choix :** `getcwd` (shim, `--wrap`) ajoute un `/` devant un préfixe de périphérique. Les chemins complets deviennent `/ux0:/data/pkprobe/…`, que la normalisation du shim (`vita/shim/fs.c`) ramène à `ux0:/…` au moment de l'appel système. Aucun patch du runtime, et le même mécanisme couvre .NET et Mono.

## D22 — G4 sur une boîte de référence versionnée

- **Contexte :** PLAN.md §1.1 demande les mesures sur les 30 emplacements de la boîte 1. La save mGBA de Côme a les boîtes vides : seule l'équipe est remplie.
- **Options :** demander à Côme une save avec une boîte pleine ; remplir la boîte sur la console (écrire dans la save, interdit par la règle 9) ; ou analyser une boîte de référence à côté de la save.
- **Choix :** `managed/PkProbe/box1.pk3`, 30 Pokémon générés une fois par PKHeX sous CoreCLR (`--synthetic`), versionnés et déployés avec PkProbe. Un même lancement traite la save (G3, G5) puis cette boîte (G4).
- **Raison :** aucune écriture dans une save, des données identiques pour Mono et l'oracle (les PID sont aléatoires à la génération), et un seul run console.

## D23 — Skia pour la Vita : SkiaSharp 3.116.1, clang, raster seul, lié dans l'hôte

- **Contexte :** piste UI, phase 6.2. PKForge référence SkiaSharp 3.116.1. Aucun port de Skia sur Vita n'existe. Avec GCC, le pipeline raster de Skia passe en scalaire (`SkRasterPipeline_opts.h` : `#if !defined(__clang__)` force `JUMPER_IS_SCALAR`).
- **Choix :**
  - **Version :** `mono/skia` au commit du sous-module de SkiaSharp `v3.116.1` (`c16e9135`, Skia m116), vérifié par `tools/fetch-skia.sh`. Aucun patch de Skia pour l'instant.
  - **Compilateur :** le clang de l'hôte (`--target=armv7a-none-eabihf`, cortex-a9, NEON, Thumb-2), avec les en-têtes newlib et libstdc++ de VitaSDK, `-femulated-tls` (le TLS de VitaSDK) et `-fno-pic`. L'édition de liens reste celle de VitaSDK.
  - **Enums de 4 octets** côté Skia, alors que GCC de VitaSDK les fait « small » : l'API C de SkiaSharp et sa partie managée supposent 4 octets (`static_assert` de `src/c/sk_structs.cpp`). Les structures publiques de FreeType, libpng et expat qui traversent la frontière ont des enums sur 4 octets ou suivis d'un champ aligné sur 4.
  - **Raster seul :** pas de GPU (pas de backend GXM), pas de PDF, de HarfBuzz, de JPEG ni de WebP. FreeType, libpng, zlib et expat sont ceux de VitaSDK. Les 8 fonctions C++ que l'API C référence sans qu'elles soient compilées (GPU, encodeurs JPEG et WebP) sont des stubs bruyants (`vita/skia/stubs.cpp`).
  - **Lien :** `libSkiaSharp` est lié statiquement dans l'hôte, avec une seconde table P/Invoke (`probe_skiasharp_table`, 912 entrées `sk_`, `gr_`, `skottie_`…, générée par `tools/gen-pinvoke-table.sh`). Le même hôte sert toutes les apps, sans nouveau VPK.
  - **Affichage :** l'internal call `Native.Present` copie le buffer RGBA dans une texture vita2d, sans attente de vsync, pour mesurer le vrai débit.
- **Raison :** clang est la seule façon d'avoir NEON dans Skia. Les dépendances de VitaSDK évitent de builder FreeType et libpng, dont les sources sont sur `googlesource.com`, injoignable depuis le cloud.


## D24 — U2 : Skia au GPU par PVR_PSP2 (OpenGL ES 2)

- **Contexte :** U1 a montré que Skia au CPU plafonne sous 4 i/s sur la Vita, même en C pur (runs 11 à 13). Côme fait tourner LÖVE sur la Vita avec PVR_PSP2 (GrapheneCt), un portage du pilote OpenGL ES 2 de la puce SGX543 : 60 i/s, shaders, canvas (dépôt `MsieurPafi/love-vita`). Skia a un moteur GPU, Ganesh, qui sait dessiner en OpenGL ES 2.
- **Options :** Ganesh sur vitaGL (couche GL au-dessus de GXM) ; Ganesh sur PVR_PSP2 ; un backend GXM pour Skia (hors de portée).
- **Choix :**
  - **PVR_PSP2 v3.9**, comme love-vita : release `PSVita_Release.zip` (sha256 `ed69be89…`) et `vitasdk_stubs.zip` (sha256 `7ee2498b…`) vérifiées par empreinte, en-têtes pris dans le dépôt au tag `v3.9` (`bb441056`). Tout va dans `external/pvr` (`tools/fetch-pvr.sh`) : rien n'est installé dans `$VITASDK`.
  - **Skia :** un second build, `GPU=1 tools/build-skia.sh` → `build/<cible>/skia-gl`, avec `skia_enable_ganesh=true skia_use_gl=true skia_use_egl=true skia_gl_standard="gles"`. `GrGLMakeNativeInterface_egl` lie les fonctions GL de base en statique : le défaut d'`eglGetProcAddress` de l'EGL 1.4 de PVR (il ne rend pas les fonctions communes avec ES 1.1) ne nous touche donc pas.
  - **Hôte :** `-DPKPROBE_SKIA_GPU=ON`. `host/gpu.c` charge les cinq modules (dans `ux0:data/pkprobe/module`, sinon `app0:module`), pose les apphints comme SDL, crée une `Psp2NativeWindow` 960×544 à deux tampons et un contexte GLES2 avec un stencil de 8 bits. Chaque retour est logué. En G0 : Mesa, plateforme « surfaceless » et pbuffer.
  - **Mémoire :** avec le build GPU, tas newlib 128 Mo (au lieu de 192) et `sceLibcHeapSize` 64 Mo, les valeurs de love-vita : le pilote prend environ 76 Mo à la création de la fenêtre (love-vita, K9).
- **Raison :** PVR_PSP2 est un vrai pilote GLES2 avec un compilateur GLSL, déjà éprouvé sur la console de Côme. Ganesh vise GLES2 depuis toujours (les anciens Android). C'est la voie la plus courte vers un Skia accéléré.
- **Risques connus (love-vita) :** 31 synchros partagées par les textures et les cibles de rendu (K1, K2) ; mises à jour partielles de texture perdues (K8), qui menacent l'atlas de glyphes de Ganesh ; shaders compilés à la première utilisation, 150 à 200 ms chacun (K13).
- **Ajouts en cours de route (runs 14 à 23) :**
  - `eglGetProcAddress` de PVR ne rend pas toutes les fonctions (`glGetFloatv` manquait) : `-Wl,--wrap=eglGetProcAddress` et une table statique générée depuis le stub (`tools/gen-gl-table.sh`).
  - Texture max 4 096 : la planche d'icônes (480×4110) est coupée en deux.
  - Copies de textures (`PKPROBE_GL_SHADOW=1`, comme K8) : une mise à jour partielle devient un envoi complet, ce qui évite l'attente de 2,39 s du pilote. Option du probe, pas une solution : il reste 1,2 s d'attente au dessin suivant.
  - L'hôte empêche la veille pendant un run (`sceKernelPowerTick`) : un écran verrouillé a figé le run 20.

## D25 — JIT complet : SIMD en G0, null checks explicites, SIGFPE en G0

- **Contexte :** le JIT complet (`PKPROBE_JIT=1`) plantait en G0 dès le premier appel managé (PHASE0, découverte 6). Côme veut le mesurer sur la console (G4, peinture U2).
- **Cause (lue dans gdb) :** débordement de pile dans `System.Runtime.Intrinsics.X86.Sse2:get_IsSupported`, qui s'appelle lui-même. La CoreLib android-x64 implémente 28 propriétés `IsSupported` ou `IsHardwareAccelerated` ainsi, et compte sur le JIT pour les remplacer. Le build de dev avait `DISABLE_SIMD`, et le repli de `intrinsics.c` ne traite que `get_IsHardwareAccelerated`. La CoreLib android-arm de la Vita n'a que deux cas récursifs, tous deux `get_IsHardwareAccelerated`, gérés par ce repli : le problème ne touche que G0.
- **Choix :**
  - G0 garde le SIMD (`simd` retiré d'`ENABLE_MINIMAL` dans `tools/build-runtime-dev.sh`). Le build Vita ne change pas : ARM32 n'a pas d'intrinsèques SIMD dans Mono.
  - En JIT, l'hôte passe `--explicit-null-checks` (`mono_jit_parse_options`) : la Vita n'a pas de signaux, le code JIT ne peut pas compter sur un SIGSEGV pour lever `NullReferenceException`.
  - En JIT sur G0, le garde de signaux laisse SIGFPE à Mono : `idiv` x64 lève SIGFPE sur une division par zéro. Sur ARM32, le JIT teste le diviseur lui-même (`MONO_ARCH_NEED_DIV_CHECK`) : rien n'est masqué pour la Vita.
- **Écart connu :** `exceptions.cctor` échoue en JIT : le JIT exécute le constructeur statique d'un type `beforefieldinit` dès la compilation de la méthode, hors du `try`. ECMA le permet, CoreCLR ne le fait pas. Le nouveau test `exceptions.cctor-explicit` (constructeur statique explicite) passe.
- **Résultat G0 :** batterie 39/40 en JIT ; PkProbe synthétique : première analyse 374 ms (672 en interpréteur), 0,2 ms à chaud ; SkiaProbe 206 i/s.
- **Ajout (run 26a) :** en JIT complet sur la console, data abort dans `arm_patch_general` : un thread écrivait dans l'arène (une instruction BL, correction d'un site d'appel) alors que le domaine VM avait été ouvert par un autre thread (compteur global de D17). Le droit d'écrire semble tenu par thread. Patch 0013 : chaque thread ouvre le domaine à sa première écriture. En mode `MONO_VITA_JIT_DOMAIN=open`, il ne le referme jamais ; sinon, le dernier écrivain le referme et les autres le rouvrent à leur écriture suivante. Le mode `open` est le plus simple à vérifier et passe en premier sur la console.
- **Ajout (run 27a) :** le patch 0013 ne suffit pas : même plantage, cette fois dans le second thread qui compile (memset des thunks dans `mono_codegen`), dans la même page de l'arène. Patch 0014 : les écritures sont sérialisées. Un seul thread à la fois tient le domaine, entre `sceKernelOpenVMDomain` et `sceKernelCloseVMDomain`, sous un verrou coop (attente en mode GC-safe). Chaque thread logue sa première ouverture et son code de retour. `MONO_VITA_JIT_DOMAIN=open` est ignoré. Troisième approche sur ce point (règle 10).
- **Ajout (run 28a, 4e approche validée par Côme) :** patch 0015 : `sceKernelSyncVMDomain` se fait sous le verrou des écritures, domaine ouvert, et les 12 premiers Sync sont logués (thread, adresse, taille, retour).

- **Runs 26 à 35 (console) :** le crash du JIT venait de `__thread` partagé entre threads (emutls de la libgcc VitaSDK, confirmé par un test de l'hôte au run 34a). Le propriétaire de la fenêtre d'écriture est maintenant identifié par `sceKernelGetThreadId` (patch 0020). Le JIT a ensuite révélé un bug latent de sgen, qui libérait le milieu d'un lot memalign ; la Vita rejoint Windows et PS4 et garde ses blocs vides (patch 0021). Résultat : PkProbe en JIT 8 à 30 fois plus rapide (run 35b). Reste `threadpool.gc` (stop-the-world coopératif). Choix : patches gardés, l'interpréteur reste le mode par défaut, le JIT s'active par `PKPROBE_JIT=1`.

## D26 — AOT : code compilé d'avance lié dans l'eboot, JIT pour le reste

- **Contexte :** en JIT, le premier contrôle de légalité et l'ouverture de la save prennent encore 17,7 s chacun (run 35b), presque tout en compilation. Côme a demandé de passer à l'AOT (22/12/2026). Cette demande lève, pour ce chantier, la limite « pas d'AOT complet » de la règle 8 de CLAUDE.md et du périmètre de PLAN.md (option C).
- **Options (mode de `mono-aot-cross`) :**
  - `full` ou `hybrid` : tout est compilé d'avance, wrappers compris. PKHeX.Core seule fait 29 Mo, et l'objet de CoreLib n'est pas sorti (cause non cherchée). Trop gros pour 256 Mo de mémoire.
  - `interp` : seulement les trampolines, aucun gain.
  - `normal` : ce qui est compilable l'est, le JIT (qui marche sur la console) prend le reste.
- **Choix : mode `normal`, avec un profil.**
  - **Compilateur :** `tools/build-aot-cross.sh`, au même commit que le runtime, cible `armv7-vita-eabi` (patch 0022 : la Vita suit les choix d'Android, sans débogueur ni pièges matériels). Les offsets des structures viennent du vrai compilateur de la cible (`tools/gen-aot-offsets.sh`).
  - **Modules :** 14 assemblies de la BCL et toutes celles des apps, liées en statique et enregistrées par `mono_aot_register_module` : 45,3 Mo de code, eboot de 18 Mo une fois compressé.
  - **Profil :** l'AOT ne devine pas toutes les instances génériques sur des types valeur. `tools/g0-arm.sh profile` note celles que le JIT compile, dans `managed/<App>/<App>.aotprofile` (versionné). PkProbe : 3673 méthodes prises dans l'AOT, 372 compilées par le JIT, surtout des wrappers. À refaire quand le code des apps change beaucoup ; un profil en retard ne casse rien.
  - **Activation :** `AOT=1 tools/build-host.sh`, puis `PKPROBE_AOT=1` dans `app.txt`. Le même eboot tourne aussi en JIT ou en interpréteur.
- **Contraintes :**
  - Le runtime compare le MVID des .dll à celui des modules : l'eboot et `build/vita/app/` viennent du même build et s'envoient ensemble.
  - Mémoire : tas newlib à 128 Mo au lieu de 192. Avec le pilote PVR (73 Mo) ça ne tient pas, `build-host.sh` refuse `AOT=1 GPU=1`. Piste : `AOT_PROFILE_ONLY=1`, qui ne garde que les méthodes du profil (pas encore essayé).
- **Runtime en Release, `-O2` :** toutes les mesures console jusqu'au run 35 viennent d'un runtime en Debug (`-O0`), le défaut des scripts. La comparaison AOT / JIT se fait donc avec un JIT remesuré en Release. Pas de `-O3` (défaut de CMake) : avec GCC 13 ARM (G0-ARM), il casse `read_enum_value` (assertion `icall.c:3712`), dans tous les modes ; en `-O2` les mêmes tests passent.
- **G0-ARM (`tools/g0-arm.sh`) :** le runtime en config Vita, compilé pour Linux ARM et lancé par `qemu-arm`, avec le même compilateur AOT et les mêmes .dll que la console. G0 (x64) ne dit rien du code ARM. Il ne valide ni les relocations de `vita-elf-create`, ni la mémoire, ni les temps (règle 1).
- **Résultat console (run 36) :** la première analyse passe de 8,5 s (JIT `-O2`) à 3,8 s, l'ouverture de la save de 8,0 s à 3,6 s, le total de PkProbe de 30 s à 15 s. Le passage de `-O0` à `-O2` avait déjà divisé par deux les temps du JIT.

## D27 — `sem_post` corrigé dans vita-shim

- **Contexte :** `threadpool.gc` s'arrête en JIT (run 35a) et en AOT (run 36) : Mono lit l'état d'un thread encore en train de s'arrêter. Il attend pourtant un signal par thread, sur un sémaphore.
- **Cause (lue dans le binaire de `libpthread.a`) :** le `sem_post` de VitaSDK 2026.08 signale le sémaphore du noyau à chaque appel, alors que `sem_wait` ne le consomme que s'il doit bloquer. Quand le signal arrive avant l'attente, il en reste un de trop, et une attente suivante revient sans qu'aucun thread n'ait répondu. pthread-embedded a corrigé ce défaut en amont, après notre image.
- **Options :** changer d'image VitaSDK (la version épinglée et celle du Mac, pour une ligne) ; passer Mono aux sémaphores Sce (ne corrige pas `pthread_cond_wait`, qui utilise `sem_post` pour son verrou interne) ; ou envelopper `sem_post` (`--wrap`), comme les autres corrections de newlib.
- **Choix :** `--wrap=sem_post` dans `vita/shim/sem.c`, avec la correction amont. Il s'applique aussi à l'intérieur de libpthread. Sans effet si VitaSDK est mis à jour plus tard. L'hôte teste les deux versions à chaque démarrage : `semaphores (1 = ok, 0 = signal en trop) : shim 1, VitaSDK 0`.

## D28 — .dll compressées en LZ4 sur la console

- **Contexte :** 4,5 s avant la première ligne de `Main` (runs 36 et 37), en JIT comme en AOT. 3,4 s passent entre l'ouverture de PkProbe et son début. Mono ouvre alors toutes les .dll référencées et les lit en entier : 27 Mo, dont 19 pour PKHeX.Core. Le temps colle avec une carte mémoire à environ 10 Mo/s, ce que la lecture de CoreLib (4,9 Mo en 0,4 s) suggère aussi.
- **Options :**
  - retirer du code ou des ressources de PKHeX : modifie le fork, gain limité ;
  - mettre les .dll dans l'eboot : même quantité à lire au lancement ;
  - ne lire que les pages utiles : impossible, la Vita n'a pas de `mmap` ;
  - compresser les .dll.
- **Choix :** LZ4 par blocs de 256 Ko (`tools/pack-dll.sh`, format dans `host/dllpack.h`). 48 Mo deviennent 20 Mo, PKHeX.Core passe de 19,2 à 6,0 Mo. zlib compresse un peu mieux (5,0 Mo) mais se décompresse bien plus lentement.
  - Patch 0024 : Mono demande à l'hôte s'il sait décoder un fichier avant de le lire. Le contenu rendu est identique, donc le MVID aussi, et l'AOT ne voit pas la différence.
  - Une .dll non compressée marche toujours. Un fichier abîmé donne une ligne `ERREUR` dans le log.
  - LZ4 1.10.0 vient du dépôt officiel, vérifié par empreinte (`tools/fetch-lz4.sh`).
- **Contraintes :** un eboot sans ce patch ne lit pas les .dll compressées : l'eboot et `lib/` s'envoient ensemble. La mémoire ne baisse pas, Mono garde toujours le contenu complet.
- « Compression » dans la règle 8 vise celle des fonctions de l'app ; ici c'est un format de déploiement, demandé pour réduire le démarrage.
- **Complément (préchargement) :** au run 38, `Main` commence à 3,7 s au lieu de 4,6 s, mais Mono attend encore 2,7 s ses .dll. L'hôte les charge donc d'avance (`host/dllpreload.c`) : un thread lit, deux décompressent, sur les cœurs que le thread principal n'occupe pas. Mono ouvre les .dll toujours dans le même ordre, noté par `tools/g0-arm.sh profile` dans `managed/<App>/<App>.preload`. Une liste périmée ne casse rien : la .dll absente de la liste est lue comme avant. Au run 40, `Main` commence à 2,8 s. La liste des .dll de `lib/` est lue dans `lib.txt`, car lister le dossier prenait 1,2 s. Au run 42, `Main` commence à 2,5 s.

## D29 — Budget mémoire étendu, AOT et pilote GPU ensemble, patchs de PKForge

- **Contexte :** l'AOT (45 Mo de code) et le pilote PVR_PSP2 (73 Mo) ne tenaient pas ensemble (D26). Côme a remarqué qu'on n'utilisait pas toute la RAM. C'est exact : sans rien demander, une app reçoit 256 Mo de mémoire principale. `ATTRIBUTE2=12` dans `param.sfo` porte ce budget à 365 Mo ([livre Rust Vita](https://vita-rust.github.io/book/dev/mem.html)), et `param.sfo` ne le demandait pas.
- **Options :** `AOT_PROFILE_ONLY=1` (eboot plus petit, mais du JIT pour tout ce que le profil n'a pas vu) ; réduire les tas ; ou demander le budget étendu.
- **Choix : `-d ATTRIBUTE2=12`** (`vita/host/CMakeLists.txt`). Une ligne, et rien à perdre côté AOT. En contrepartie, la Vita ferme les autres apps au lancement. Le budget se lit dans le `param.sfo` installé : il faut réinstaller le VPK une fois, remplacer `eboot.bin` ne suffit pas.
- **Compte prévu avec tout PKForge en AOT et le GPU :** eboot 59 Mo, tas newlib 128, tas de la libc de Sony 64, piles et arène 16, soit 267 Mo, plus ce que le pilote prend lui-même.
- **Les « 73 Mo du pilote » (U2) :** la mesure entourait aussi le chargement de la libc de Sony, dont notre hôte fixe le tas à 64 Mo (`sceLibcHeapSize`). Le pilote lui-même n'en prendrait qu'une dizaine. Hypothèse : l'hôte logue maintenant la mémoire libre à chaque étape. Si c'est confirmé, ce tas pourra baisser.
- **PKForge :** ses corrections deviennent des patchs numérotés dans `patches/pkforge/`, appliqués par `tools/fetch.sh` sur le commit épinglé. 0001 : les chevrons « << >> » sont construits une fois (image identique au pixel près sur CPU, à quatre échelles). 0002 : `BankOverviewPaint` peut prendre ses icônes dans une planche unique, au choix de l'appelant.
- **Résultat console (run 39) :** confirmé. 82 Mo libres avec tout PKForge en AOT, Mono et le pilote. La libc de Sony prend 65 Mo, le pilote environ 8 Mo de mémoire principale et 21 Mo de CDRAM : `sceLibcHeapSize` est la prochaine réserve à réduire si la mémoire manque.

## D30 — Registres d8 à d15 restaurés faux après une exception (patch 0025)

- **Contexte :** au run 38, l'hôte loguait un `temps total` absurde après une batterie. Reproduit sous qemu en JIT et en AOT, pas en interpréteur : après toute exception managée attrapée, les registres d8 à d15 sont faux au retour dans le code C, alors que l'ABI ARM impose de les préserver.
- **Cause :** dans `get_throw_trampoline` (`exceptions-arm.c`), l'adresse de la zone où sont sauvés d0 à d15 est `sp + 8`, mais la zone de paramètres réservée au-dessous est alignée et plus grande. Mono relit donc les registres décalés.
- **Options :** sauver d8 à d15 dans l'hôte autour de chaque appel managé (à refaire dans chaque callback) ; corriger l'adresse.
- **Choix :** corriger l'adresse, `sp + param_size`. L'hôte place un motif dans d8 à d15 avant `Main` et logue une `ERREUR` s'il a changé.

## D31 — Atlas de texte : une texture neuve au lieu d'une modification

- **Contexte :** au run 39, l'écran se fige 3,6 s chaque fois que Skia ajoute un morceau à son atlas A8 déjà utilisé : 2,4 s dans `glTexSubImage2D`, 1,2 s dans le dessin suivant. Une vraie app affiche sans cesse du texte nouveau.
- **Options :** remplir l'atlas au chargement (impossible pour des noms saisis ou d'autres tailles) ; `PKPROBE_GL_SHADOW=1`, qui renvoie tout dans la même texture (l'attente de 1,2 s reste, runs 20 à 22) ; ou remplacer la texture par une neuve.
- **Choix, `PKPROBE_GL_FRESH=1` (`host/gpu.c`) :** l'hôte garde une copie des textures à un octet par pixel d'au moins 256x256. Si Skia en modifie une qui a servi, il envoie la copie dans une texture neuve et rend l'ancienne 4 images plus tard. Skia ne voit que des noms donnés par l'hôte. Les petites textures, que le pilote modifie sans attendre, ne sont pas touchées.
- **Coût :** un envoi complet de l'atlas à chaque ajout, d'où un atlas de 1024x1024 (`PKPROBE_GLYPH_ATLAS_KB=1024`) au lieu de 2048x2048.
- **État :** en G0, image identique au pixel près après 56 remplacements. Run console 41 : le blocage passe de 3,6 à 0,3 s avec un atlas de 1024x1024 (0,8 s sans texture neuve). Actif par défaut depuis le run 43 (`PKPROBE_GL_FRESH=0` le coupe).

## D32 — Un atlas de texte de 512x512

- **Contexte :** au run 41, il reste 0,3 s de blocage par ajout de texte. Le dessin qui suit l'envoi coûte 276 ms en 1024x1024 et 1 203 ms en 2048x2048 : le coût suit la surface de la texture.
- **Options :** un atlas plus petit, sans toucher à Skia (512x512 est le minimum de `GrDrawOpAtlasConfig` en A8, avec jusqu'à 4 pages) ; une texture dont la taille n'est pas une puissance de 2, que le pilote range peut-être autrement ; un patch de Skia pour des pages de 256x256.
- **Choix :** essayer d'abord `PKPROBE_GLYPH_ATLAS_KB=256` (512x512), la plus simple à vérifier. `PKPROBE_GL_DRAWBENCH=1` mesure dans le même run les autres tailles, formats et formes, pour choisir la suite sur des chiffres.
- **État :** validé au run console 43. Un ajout de texte coûte 0,07 s, et le défilement n'a plus d'image de plus de 200 ms. C'est le réglage par défaut.
- **Marge restante, non codée :** le banc montre que l'attente disparaît presque si l'atlas passe en RGBA (envoi 20 ms, dessin 0,1 ms) ou si un côté n'est pas une puissance de 2 (7 + 3 ms). La première option se fait dans l'hôte, la seconde demande un patch de Skia.
- **Suite (run 53) :** la seconde, `patches/skia/0003`, pour le texte et les petits chemins : pages de 512x768. Le run 52 montrait encore 57 ms d'attente par déplacement dans un menu. En G0, images identiques au pixel près. Validé au run 53 : 67 ms par déplacement dans un menu, contre 130 au run 51.

## D33 — Un écran de PKForge sur la Vita : le vrai MAUI, un seul handler dessiné en Skia

- **Contexte :** Côme a accepté de porter un écran complet, la vue des boîtes, pour mesurer l'effort réel avant de choisir entre l'UI d'origine et une UI dédiée (R1, R2, R3 dans `UI_STUDY.md`). Les autres écrans restent hors périmètre.
- **Options :** réécrire l'écran en Skia avec une petite bibliothèque de mise en page (R2) ; reprendre OpenMaui `maui-linux` (Harmony, qui patche l'IL à l'exécution, et des couches X11 et Wayland à retirer) ; compiler les vues telles quelles contre le vrai `Microsoft.Maui.Controls` (`net10.0`, sans plateforme) avec nos propres handlers.
- **Choix :** la troisième (`managed/PkForgeApp`).
  - Les sources de PKForge.App entrent sans modification : 223 fichiers sur 229 hors `Platforms/`. Les 6 autres sont liés à Android (vsync, sons, mise à jour, widgets) et ont un remplaçant bruyant (règle 6).
  - Des classes du même nom dans l'espace `PKForge.App` (`MainThread`, `FileSystem`, `Preferences`…) passent devant celles de MAUI Essentials, qui lèvent une exception sans plateforme. Aucun patch de PKForge.
  - Un seul handler, `Hote/Noeud.cs`, tient lieu de vue native pour tous les contrôles. MAUI garde ses algorithmes de mise en page.
  - Chaque `SKCanvasView` garde sa dernière peinture jusqu'à son `InvalidateSurface`. Au repos, rien n'est redessiné.
  - **Sans texture de rendu (run 45) :** les peintures sont enregistrées en `SKPicture` et rejouées droit sur l'écran, redessiné en entier à chaque image. Le premier choix, une scène en texture dont seules les zones abîmées étaient redessinées, donnait un écran noir sur la Vita ; il reste derrière `PKPROBE_UI_FBO=1`.
- **MAUI épinglé** à 10.0.20, SkiaSharp à 3.116.1, comme PKForge.
- **Règle 8 :** Côme a accepté une exception à « pas d'UI réelle », pour cet écran seulement. zlib (`host/compression.cmake`, le `pal_zlib.c` du runtime sur le zlib-ng déjà lié) touche aussi à « pas de compression » : c'est mon interprétation de cet accord, car le panneau d'édition ne se charge pas sans (`DexFacts`). Confirmé par Côme le 22/12/2026 (D34).
- **SHA-256 :** PKForge garde l'empreinte de chaque save écrite, donc poser un Pokémon la demande (run 46). `host/empreinte.c` fournit cette seule empreinte. Comme zlib, c'est à la limite de la règle 8 (« pas de crypto ») : confirmé par Côme (D34).
- **Fuseau horaire :** la BCL android appelle `SystemNative_GetDefaultTimeZone`, qui n'existe que sur Android (assert ailleurs). L'hôte rend NULL, donc UTC, et le logue.
- **Saves :** l'écran n'ouvre qu'une copie de travail (`data/boites.sav`), et l'écriture irait dans un `.out.sav` (règle 9).
- **Mémoire :** le tas newlib est à 168 Mo avec `AOT=1 GPU=1` (128 avant D33, 144 aux runs 45 à 47). À 144, une modification a échoué au run 47 : 132 Mo pris à la fin du scénario. Suite possible si ça ne suffit pas : alléger les .dll, dont PKHeX.Core (19 Mo) et ses ressources.
- **Copies de textures en arrière-plan :** coupées dans le pilote depuis le run 45, après le plantage du run 44. `PKPROBE_GL_ASYNC_TEX=1` les remet.

## D34 — On porte l'UI d'origine de PKForge (R1)

- **Contexte :** l'écran des boîtes tourne sur la console (runs 46 et 47), à 0,10 s du bouton à l'image, et n'a pas demandé de réécrire les vues.
- **Options :** garder l'UI d'origine (R1), en écrire une dédiée à la Vita (R3), ou décider après un test de mémoire.
- **Choix de Côme (22/12/2026) : l'UI d'origine.** R3 reste le repli si la mémoire ne suffit pas.
- **`CLAUDE.md` mis à jour avec son accord :** la mission décrit le portage, et la règle 8 n'interdit plus l'UI réelle, MAUI, l'AOT, la compression ni la crypto quand PKForge en a besoin. Les autres règles ne changent pas.

## D35 — Ressources dans un seul fichier, caches d'images bornés

- **Contexte :** avant d'ouvrir d'autres écrans, vérifier que les sprites tiennent en mémoire (168 Mo de tas, 132 utilisés au run 47). Il manquait des sprites au run 47, et envoyer des milliers de petits fichiers avait figé le FTP de la Vita (run 44).
- **Le pack de 600 Mo ne sert pas aux boîtes :** ses images (rendus HOME de 512x512, GIF animés) ne servent qu'à la Bank et au Poképark. Les boîtes et l'éditeur utilisent les petits sprites livrés avec l'APK.
- **Choix :**
  - `assets.pak` (`tools/pack-assets.py`) contient tous ces petits sprites, pour toutes les générations : 6 620 fichiers, 9 Mo.
  - Les caches de `SpriteService` sont bornés en octets, 12 Mo d'images et 8 Mo d'animations (`patches/pkforge/0004`). Avant, 1 024 images et 160 animations, quelle que soit leur taille : un seul rendu HOME prend 1 Mo.
  - Une image partage les pixels de son bitmap au lieu de les copier (`patches/pkforge/0005`) : 8 Mo de moins pour la planche d'icônes seule.
  - Skia garde au plus 40 Mo de textures (256 par défaut, plus que la CDRAM).

## D36 — Manette, tactile, clavier et animations

- **Contexte :** les défauts vus par Côme au run 48 (appuis perdus, animations lentes, saisie sans retour).
- **Manette et tactile :** un thread de l'hôte (`host/entrees.c`) les relève toutes les 8 ms et note chaque changement dans une file, vidée à chaque image. L'autre option, lire le tampon de `sceCtrlReadBufferPositive`, ne garde que 64 relevés, soit une seconde. Un seul doigt : PKForge n'a pas de geste à deux doigts.
- **Clavier :** `sceImeOpen` (libime), que le système affiche par-dessus l'app, comme SDL avec PVR_PSP2. `sceImeDialog` voudrait une surface GXM, que le pilote GLES2 ne donne pas. La page se réduit à la place laissée par le clavier, comme `AdjustResize` sur Android.
- **`SoftInputExtensions`** a un remplaçant dans l'espace `PKForge.App`, comme les classes de D33. Aucun patch de PKForge.
- **Fondus :** sans texture de rendu, une vue qui apparaît en fondu est dessinée opaque tout de suite, et une grande fenêtre à sa taille d'arrivée. C'est un écart visible avec Android, limité à 130 à 200 ms par animation. Une opacité fixe reste exacte.
- **Peintures gardées :** une partie de l'arbre qui n'a pas changé depuis deux images est rejouée depuis une `SKPicture` (`Hote/Economie.cs`).
- **Erreurs :** une exception dans un écran est loguée en entier et l'app continue. Le scénario, lui, échoue s'il y en a une.
- **État :** clavier validé au run 49. Les fondus instantanés sont remplacés par D37.

## D37 — L'entrée des fenêtres, entre deux copies de l'écran

- **Contexte :** D36 supprimait les fondus. Côme a trouvé les popups plus rapides, mais sans animation (run 49).
- **Options :** aplatir la fenêtre au CPU une seule fois (200 à 450 ms avant la première image) ; des textures de rendu, refusées par le pilote ; copier l'écran dans une texture avec `glCopyTexImage2D`.
- **Choix :** la troisième (`Hote/Transition.cs`). Une fenêtre à demi transparente sur une page immobile est un mélange de deux images, la page sans elle et avec elle. On les dessine et on les copie une fois, puis chaque image n'est que deux rectangles, avec le fondu et le grossissement de `Kit.AnimateIn`.
- **Limites :** seulement l'entrée des grandes fenêtres. Les petites vues (moins d'un dixième de l'écran) gardent leur vrai fondu. L'écran attend la fin de l'animation, 160 ms ; les appuis sont gardés dans la file. L'animation se coupe seule si la préparation dépasse 400 ms.
- **État :** la copie marche sur la console (runs 50 et 51), mais les deux prennent au moins 180 ms. Au run 52, seule la page sans la fenêtre était copiée, et la fenêtre redessinée à chaque taille : 200 ms par image. Pour le run 53, c'est l'inverse : la fenêtre est copiée, et la page redessinée, dont les peintures sont déjà gardées. L'animation ne se coupe plus. Validé au run 53 : 6 à 10 images par entrée.

## D38 — Programmes GL gardés d'un lancement à l'autre

- **Contexte :** compiler un shader prend de 50 ms à 5,7 s sur la Vita (runs 48 et 49).
- **Options :** le cache de Skia (`GrContextOptions::PersistentCache`), que l'API C de SkiaSharp n'expose pas, donc un patch de Skia ; ou se placer entre Skia et GL avec `--wrap`, comme les compteurs de `gpu.c`.
- **Choix :** la seconde (`host/shaders.c`). `GL_OES_get_program_binary` est dans les sources du pilote et dans le `libGLESv2.suprx` livré. Le fichier `shaders.bin` contient une somme par programme, et l'identité du pilote.
- **Suite :** une fois `shaders.bin` rempli par la console, le livrer avec l'app, pour que le premier lancement en profite aussi.
- **État :** validé au run 50.

## D39 — Pas de réseau pour l'instant

- **Contexte :** l'app se bloque à la première requête HTTP (run 49).
- **Choix :** `managed/PkForgeApp/Reseau.cs` remplace `HttpClient` dans PKForge.App, et chaque requête échoue tout de suite, comme hors ligne sur Android. PKForge a déjà ses replis.
- **Ce que ça enlève :** images et descriptions des objets, cris, rendus HOME, boîtes de la communauté, météo du Poképark. Les images d'objets pourraient être livrées avec l'app.

## D40 — De la place dans le tas

- **Contexte :** l'app manque de mémoire aux runs 47 et 50, avec 131 Mo utilisés sur 168. Un tableau de 131 Ko est alors refusé, sans doute parce que le tas est morcelé (sgen demande des blocs alignés).
- **Options :** agrandir le tas (il reste 4 à 17 Mo de mémoire principale, trop peu) ; réduire le tas de la libc de Sony, dont on ne connaît pas l'usage par le pilote ; sortir du tas des données qui ne bougent pas.
- **Choix :** la troisième. Les .dll décompressées (48 Mo) restent en mémoire jusqu'à la fin. 24 Mo vont dans la mémoire physiquement contiguë, dont les 26 Mo restaient libres du début à la fin du run 50 (`host/dllpreload.c`).
- **En plus :** les images de Skia pèsent peu pour le GC, qui tarde à les rendre. `Programme.Suivre` force un ramassage au-dessus de 135 Mo, au plus toutes les 20 s. Depuis le run 59, il attend aussi 12 Mo de plus que le plus bas atteint depuis le dernier ; au-dessus de 150 Mo, il ramasse toutes les 2 minutes au plus. Ces seuils montent de 32 Mo avec le tas (D49) : 167 et 182 Mo.
- **État :** validé au run 51 (24 572 Ko hors du tas, aucune erreur de mémoire en 10 minutes de jeu).

## D41 — Mise en page partielle

- **Contexte :** MAUI signale une mesure à refaire, et le nœud remontait jusqu'à la racine : chaque appui remesurait tous les parents et repositionnait tout l'arbre, 44 ms sur 99 (run 51).
- **Options :** alléger les vues de PKForge (contraire à D34) ; compiler mieux le même travail ; s'arrêter au premier parent dont la taille ne change pas.
- **Choix :** la troisième (`Noeud.RemesurerSales`). Les mesures d'avant sont refaites avec les mêmes contraintes, du plus profond au moins profond. Une taille, une marge ou un alignement qui change fait remonter d'un cran, sinon le nœud est replacé sur place.
- **Contrôle :** `PKPROBE_UI_VERIFIER`, hors console.
- **État :** validé au run 52 pour l'affichage et les comptes. Au run 53, avec un Mono optimisé : curseur à 73 ms, contre 99 au run 51.

## D42 — L'accueil, et le choix des saves

- **Contexte :** l'app ouvrait `BoxBrowserPage` avec une save fixée. L'accueil d'Android passe par le sélecteur de dossiers du système et par des `Uri`, qui n'existent pas sur la Vita.
- **Options :** réécrire la recherche de saves pour la Vita ; garder celle de PKForge, et lui fournir les quelques types Android qu'elle appelle, posés sur des chemins.
- **Choix :** la seconde (`managed/PkForgeApp/Dossiers.cs`). Le sélecteur est un explorateur fait avec le menu de PKForge (`ux0:`, `uma0:`, `imc0:`, `xmc0:`, `ur0:`). Le dossier `saves/` de l'app est relié au premier lancement.
- **Les saves d'origine ne sont jamais écrites.** Ouvrir `a.sav` et l'enregistrer écrit `a.out.sav`, relu à l'ouverture suivante. Le reste de l'app ne voit que `a.sav`. Si `a.sav` a changé depuis (partie continuée dans l'émulateur), c'est lui qui est lu, et l'ancienne sortie est renommée en `.a.out.sav.<date>.old` au prochain enregistrement. Une save que PKForge veut effacer est renommée de la même façon.
- **La liste :** `CollectionView` de MAUI demande un contrôle natif. `Liste.cs` la remplace, avec une colonne et seulement les lignes visibles.
- **Le Poképark :** le patch 0009 garde une seule copie de la carte, au lieu de quatre.
- **Lancement :** `--accueil`. Sans cet argument, l'app ouvre toujours la boîte d'une save donnée, pour comparer les runs.
- **État :** validé au run 54, sauf l'explorateur de dossiers, pas encore essayé sur la console.

## D43 — Pas de code généré à l'exécution, et des profils AOT entiers

- **Contexte :** au run 54, l'app compile encore 2 642 méthodes au JIT, surtout à la première ouverture de chaque fenêtre (230 à 820 ms, contre 90 ms pour une fenêtre déjà vue).
- **D'où elles viennent :** `System.Text.Json` et la réflexion fabriquent du code (`DynamicMethod`), que l'AOT ne peut pas connaître ; nos objets AOT ne contiennent pas les wrappers du runtime, que Mono réserve à l'AOT complet ; un profil perd les génériques dont un type vient d'une assembly que celle en cours ne référence pas.
- **Options :** l'AOT complet (`full` ou `hybrid`), qui ajoute toutes les instances et tous les wrappers, pour un eboot bien plus gros ; élargir encore les profils, sans effet sur ces trois causes ; traiter chaque cause.
- **Choix :** la troisième.
  - `RuntimeFeature.IsDynamicCodeSupported` est à `false`, comme sur iOS et en NativeAOT. .NET prend alors ses chemins sans génération de code. `PKPROBE_DYNAMIC_CODE=1` remet l'ancien comportement, pour comparer.
  - `patches/runtime/0028` ajoute l'option `wrappers` à `mono-aot-cross` : les wrappers courants vont dans les objets, et un profil charge les assemblies qui lui manquent. Pas pour CoreLib : elle prendrait les instances de toutes les autres, et l'app plantait au démarrage.
- **Résultat sous `qemu-arm` :** 1 654 méthodes au JIT, puis 998, puis 331, pour 1,1 Mo de code en plus.
- **Limite :** sous `qemu-arm`, la première ouverture des boîtes ne gagne rien : le code de PKForge va deux fois plus vite, mais la peinture qui suit est plus lente, sans point chaud. Cause non trouvée.
- **État :** vérifié hors console, pas encore sur la Vita.

## D44 — Le journal s'écrit dans un fil à part

- **Contexte :** sur la Vita, une ligne de `log.txt` prend environ 5 ms (écriture, puis `fflush`), et l'ouverture d'une fenêtre en écrit quatre.
- **Options :** loguer moins, et perdre les mesures ; vider le fichier moins souvent, et perdre la fin en cas de crash ; écrire dans un autre fil.
- **Choix :** la troisième (`host/main.c`). Le fil écrit dès qu'une ligne arrive. Une ligne qui contient `ERREUR`, ou une exception non gérée, attend que le fichier soit écrit, comme la sortie de l'app.
- **Limite :** un crash natif peut emporter les dernières lignes. Elles restent dans le dump (`g_log.text`).
- **État :** vérifié hors console, pas encore sur la Vita.

## D45 — Les sons de PKForge

- **Contexte :** PKForge joue deux fanfares (badge, évolution), les cris des Pokémon et la musique choisie par le joueur, tous avec le `MediaPlayer` d'Android. Sur la Vita, tout était muet.
- **Options :** réécrire les trois services pour la Vita ; ou fournir le `MediaPlayer` qu'ils appellent.
- **Choix :** la seconde (`managed/PkForgeApp/Sons.cs`). `GameSound`, `CryService` et `MusicPlayer` sont compilés sans changement. `CryService` ne joue que sous `#if ANDROID` : le csproj compile son texte avec ce symbole, pour lui seul.
- **Côté console :** `host/son.c`, un fil qui mélange jusqu'à six sons vers `sceAudioOut`, et qui dort quand rien ne joue. Il ne dépend pas de Mono, donc un ramassage mémoire ne coupe pas la musique.
- **Décodage :** miniaudio 0.11.26 (`tools/fetch-miniaudio.sh`, archive figée et vérifiée), pour WAV, MP3, FLAC et Ogg Vorbis. Pas d'AAC : les deux fanfares, en `.m4a`, sont converties en WAV à la construction, par ffmpeg ou par `afconvert` sur macOS. Une musique en `.m4a` affiche une erreur et passe à la suivante.
- **Les cris :** PKForge les télécharge au premier usage, et la Vita n'a pas de réseau (D39). `tools/fetch-cris.sh` télécharge les 2 024 cris (environ 29 Mo) sur le Mac et les regroupe dans `cris.pak`. À l'adresse que demande `CryService`, `Reseau.cs` répond avec le contenu du paquet, et PKForge garde le cri dans `data/cries/` comme sur Android. Un seul fichier, car des centaines figent le FTP de la Vita (run 44).
- **Reprise d'une musique :** un MP3 n'a pas de table de positions, et miniaudio le décode depuis le début pour rejoindre un endroit. Un fil à part s'en charge : l'app et les autres sons continuent, et la musique reste muette en attendant.
- **Pourquoi les deux jeux de cris :** PKForge joue les cris rétro (Pokémon 1 à 649) pour les saves des générations 1 à 5, et les cris modernes pour les générations 6 à 9 et le Poképark. Sans le bon fichier, c'est le silence, sans repli d'un jeu sur l'autre. Les cris rétro seuls (6 Mo) laisseraient ces écrans muets.
- **État :** vérifié hors console en réécoutant le mélange (`PKPROBE_SON=<fichier.wav>`), pas encore sur la Vita.

## D46 — Un démarrage plus court

- **Contexte :** au run 54, la première image arrive à 14,6 s. Trois causes se voient dans le log : Mono ouvre les 72 .dll (environ 20 Mo) avant de lancer `Main`, à 3,7 s ; l'écran attend 2,2 s l'ouverture du pilote graphique ; environ 285 méthodes sont encore compilées sur place.
- **Options :** cacher l'attente derrière un écran de chargement ; ouvrir MAUI plus tard (contraire à D34) ; enlever les attentes inutiles.
- **Choix :** la troisième.
  - Le pilote, la surface et le contexte sont ouverts dans un fil à part, dès le lancement (`gpu_prepare`, `host/gpu.c`). Le fil de l'app prend ensuite le contexte. `PKPROBE_GPU_FIL=0` remet l'ancien ordre.
  - Une .dll n'est ouverte que si l'app s'en sert (`--aot-lazy-assembly-load`, une option de Mono) : 55 au lieu de 72. `PKPROBE_DLL_TOUT=1` remet l'ancien comportement. `PkForgeApp.preload` suit le nouvel ordre.
  - `patches/runtime/0029` : un seul wrapper pour les appels venus du runtime, au lieu d'un par signature et par assembly. Mono le réserve à l'AOT complet.
- **Résultat sous `qemu-arm` :** 183 méthodes au JIT au lieu de 285, dans le même scénario. Pas de gain de temps mesurable : `qemu-arm` n'a ni l'attente du disque ni celle du pilote.
- **Gain attendu sur la Vita :** 2 s pour le pilote et au moins 1,5 s pour les .dll, d'après les durées du run 54. C'est une estimation.
- **Risque :** ce pilote n'a jamais été ouvert hors du fil principal sur la console.
- **État :** validé au run 57. Première image à 11,8 s au lieu de 14,6, et le pilote n'est plus attendu.

## D47 — Le travail des premières ouvertures, fait d'avance

- **Contexte :** au run 57, une fenêtre déjà vue s'ouvre en 0,3 s, mais 0,7 à 1,4 s la première fois. Un profil sous `qemu-arm` (`tools/piles.py`) montre un travail qui ne sert qu'une fois : Mono charge des classes et instancie des génériques, PKForge lit ses tables à la première save (celle des jeux dérivés d'Émeraude à elle seule : un quart de l'attente), et MAUI construit sa première page.
- **Options :** montrer un écran de chargement ; garder les pages en mémoire et les réutiliser, ce qui change PKForge ; faire ce travail d'avance.
- **Choix :** la troisième, en trois parties.
  - **Les méthodes** (`host/chauffe.c`, `patches/runtime/0030`) : l'app note les méthodes prises dans l'AOT dans `chauffe.txt`. Au lancement suivant, un fil à part résout leurs références, sans les lancer et sans constructeur statique. La liste ne vaut que pour un build ; `tools/chauffe.py` en fabrique une à livrer avec l'app. `PKPROBE_CHAUFFE=0` pour comparer.
  - **La première save** (`Hote/Avance.cs`) : un fil l'ouvre une fois, puis l'oublie. Rien n'est écrit, et les réglages du moteur (`MakeActive`) ne bougent pas.
  - **Les pages** Boîtes, Bank et Saves : construites et mises en page une fois sur le fil de l'interface, quand l'accueil est au repos, puis oubliées. PKForge fait pareil avec le Poképark. `PKPROBE_AVANCE=0` pour comparer.
- **Aussi :** `patches/pkforge/0012`, le fond d'une boîte est teinté avant d'être agrandi. Une image des boîtes passe de 280 à 85 ms sous `qemu-arm`, et aucun pixel ne change de plus de 1 sur 255.
- **Résultat sous `qemu-arm` :** des boîtes ouvertes en 0,77 s au lieu de 1,16, du bouton à l'image finale. La première fenêtre passe de 122 à 98 ms.
- **Limite :** si le joueur appuie pendant qu'une page se construit, son appui attend (0,4 s sous `qemu-arm` pour les boîtes, 1,6 s sur la Vita).
- **État :** essayé au run 59. Bank et Saves s'ouvrent 0,2 s plus vite, le choix de la save 0,04 s au premier tour. Les pages, préparées alors pendant la lecture des saves, retardaient l'étagère de 1,5 s : elles passent maintenant après. Le premier cri est chargé d'avance de la même façon. Ces deux changements ne sont pas encore essayés sur la Vita.

## D48 — Le verrou d'écriture du code est toujours pris en dernier

- **Contexte :** au run 60, l'app s'est figée au démarrage. Un seul fil à la fois peut écrire du code sur la Vita (patch 0014). Mono prenait d'autres verrous pendant ces écritures, et les prenait ailleurs dans l'ordre inverse.
- **Options :** un verrou unique pour tout le JIT, qui ferait attendre l'écran derrière les fils de préparation ; prendre le verrou d'écriture avant tous les autres, impossible à garantir dans le code de Mono ; ne garder ce verrou que le temps d'écrire.
- **Choix :** la troisième (`patches/runtime/0031`). `mono_codegen` résout toutes les adresses, puis ouvre l'écriture. `handle_thunk` se protège par ce seul verrou. Entre `mono_vita_jit_write_begin` et `end`, on ne fait qu'écrire : ni verrou de Mono, ni code managé.
- **Aussi :** l'attente ne passe plus en mode GC-safe. Un fil qui attend peut tenir un verrou simple de Mono, et s'arrêter pour le GC à la sortie figerait ceux qui veulent ce verrou.
- **Et si ça recommence :** `host/veille.c` décrit les fils dans le log, puis force un dump. `PKPROBE_VEILLE_S=0` la coupe.
- **État :** vérifié sous `qemu-arm` avec le verrou activé, et un lancement complet sur la Vita au run 61. La veille ne s'est pas déclenchée.

## D49 — Le tas de la libc de Sony grandit à la demande

- **Contexte :** au run 61, la mémoire de l'app est montée jusqu'à 146 Mo sur un tas de 168, et une animation en a manqué. Pendant ce temps, 64 Mo étaient réservés d'avance pour la libc de Sony, dont se sert le pilote graphique (valeur reprise de love-vita, D29). Son usage réel n'a jamais été mesuré.
- **Options :** réserver moins, 32 Mo par exemple, sans savoir si le pilote s'en contente ; mettre les .dll en CDRAM (62 Mo libres), dont la lecture par le processeur est lente ; laisser ce tas grandir selon le besoin.
- **Choix :** la troisième. `sceLibcHeapExtendedAlloc`, 8 Mo au départ, 64 au plus : le pilote garde le même plafond qu'avant. Les 32 premiers mégaoctets libérés vont au tas de l'app, qui passe à 200 Mo. Le reste, environ 38 Mo d'après les chiffres du run 61, sert de réserve commune.
- **Mesure :** chaque ligne « memoire » est suivie de l'usage de ce tas (`malloc_stats_fast`, pris seul dans le stub de Sony pour ne pas remplacer le `malloc` de newlib). La forme de sa réponse n'est pas documentée par VitaSDK, elle est loguée telle quelle.
- **Résultat (run 62) :** validé. 38 Mo libres pendant tout le jeu, au lieu de 6 à 13, avec un tas de 200 Mo. Le pilote se contente d'environ 10 Mo, d'après la mémoire libre : `malloc_stats_fast` n'a pas été appelée, à cause du point suivant.
- **Appris :** depuis que l'eboot importe une fonction de cette libc, le système la charge avant `main`. Le réglage de secours `PKPROBE_TAS_SONY` arrivait donc trop tard, il est retiré. Les valeurs de `main.c` sont celles qui comptent.

## D50 — Les images du parc sont livrées avec l'app

- **Contexte :** PKForge télécharge chez PMDCollab les portraits et les animations des Pokémon du parc. La Vita n'a pas de réseau (D39) : un cadre vide sur la fiche, et des sprites fixes. Côme a choisi de livrer les deux (29/12/2026).
- **Choix :** comme pour les cris (D45), un seul fichier. `tools/fetch-pmd.sh` télécharge et regroupe dans `pmd.pak`, et `Reseau.cs` répond à l'adresse que demande PKForge.
- **Contenu (93 Mo) :** 11 401 portraits dans les humeurs dont se sert le parc (19 Mo), et les animations de marche, de repos et de sommeil de 2 403 formes, chromatiques compris (69 Mo).
- **Ce qui manque :** les autres poses (saut, danse…). Les `AnimData.xml` du paquet ne les citent plus, et PKForge montre le repos à la place, comme pour un Pokémon qui ne les a pas. `PMD_ANIMS` en ajoute.
- **Licence :** CC BY-NC 4.0. Les noms des artistes sont dans le paquet. `patches/pkforge/0016` cite ceux du portrait dans l'écran des crédits quand l'animation manque. Les images ne vont pas dans git. Une version payante de l'app ne pourrait pas les contenir.
- **Correction (31/12/2026) :** tout n'est pas en CC BY-NC. Les crédits donnent quatre licences, et une partie des images vient des jeux officiels (`docs/v1/LICENCES.md`).
- **État :** validé au run 63.

## D51 — L'app vit à l'heure de la console

- **Contexte :** tout était en UTC (D5). Le Poképark suit l'heure du jour : son soir et sa nuit arrivaient une ou deux heures trop tard en France, et les dates des saves étaient décalées.
- **Options :** livrer la base des fuseaux d'Android et choisir un pays, que la Vita ne donne pas ; fabriquer un fuseau à écart fixe depuis l'horloge de la console.
- **Choix :** la seconde. `host/main.c` lit l'écart entre l'heure locale et UTC (`sceRtcConvertUtcToLocalTime`), `Hote/Heure.cs` en fait le fuseau local de .NET au démarrage. Il passe par deux champs privés de `TimeZoneInfo`, car aucune API ne le permet ; la version de .NET est figée (règle 3).
- **Limite :** l'écart est lu au lancement. Un changement d'heure pendant une partie n'est vu qu'au lancement suivant.
- **État :** validé au run 64 (`locale = UTC +60 minutes`).

## D52 — Compléter les profils AOT, et savoir ce que la console compile encore

- **Contexte :** au run 62, une fenêtre s'ouvre en 0,3 à 1 s. Quand rien ne reste à compiler, préparer sa première image prend 112 à 155 ms ; avec 6 à 26 méthodes compilées par le JIT, 195 à 322 ms. La Vita compile environ 1 000 méthodes par partie.
- **Causes, vues avec la liste des méthodes compilées :**
  - Le profileur de Mono oubliait toute instance générique sur un tableau (`Dictionary<string, (byte[], X)>`), et ne notait que le dernier parent d'une classe imbriquée deux fois (la machine à états d'une lambda `async`).
  - Cinq assemblies peu utilisées n'étaient pas compilées du tout (`System.Threading.Channels`, `System.Net.Http`…).
  - Les profils venaient de l'ancien parcours et de `qemu-arm`, qui ne passe pas par le GPU.
- **Choix :**
  - `patches/runtime/0033` corrige le profileur et le compilateur AOT.
  - Cinq nouveaux profils (`gpu0` à `gpu4.aotprofile`), pris en G0 avec le GPU et le JIT : l'accueil complet, et quatre suites de boutons tirées au hasard. Il faut un `host-gl` construit avec `-DPKPROBE_AOT_PROFILER=ON`, et `PKPROBE_AOT_PROFILE=<fichier>`.
  - Les cinq assemblies sont compilées, mais seulement pour les méthodes des profils (`AOT_BCL_PROFIL`).
  - `patches/runtime/0032` et `host/jitnote.c` : l'app écrit dans `jit.txt` chaque méthode encore compilée et sa durée.
- **Résultat sous `qemu-arm`,** sur quatre suites de boutons qui n'ont pas servi aux profils : de 278-379 méthodes compilées à 53-76, de 1,03-1,30 s de compilation à 0,24-0,34 s. L'eboot grossit de 0,5 Mo.
- **État :** au run 64, sans appui à la main, la console compile 251 méthodes en 756 ms (`jit.txt`). L'ouverture des fenêtres : voir le run 64b (91 à 408 ms, sans méthode compilée).
- **Ensuite, hors console :** la `jit.txt` du run 64 montrait surtout la lecture des `AnimData.xml` du parc. `System.Private.Xml` et `System.Private.Xml.Linq` rejoignent `AOT_BCL_PROFIL`, avec un sixième profil pris dans le parc (`gpu5`). Sous `qemu-arm`, le scénario de l'accueil passe de 214 méthodes compilées à 81.

## D53 — Un défilement décale les peintures gardées au lieu de les refaire

- **Contexte :** au run 64, Côme trouve la fiche d'un Pokémon peu fluide quand on la tire au doigt. `Noeud` donnait à chaque vue sa place à l'écran : un défilement la changeait pour toutes, et chacune oubliait sa peinture gardée (D36, D41). En G0, 95 vues étaient redessinées à chaque image.
- **Options :** peindre la fiche entière dans une texture, que le pilote refuse (textures de rendu, run 45) ; garder les places et poser le défilement comme une translation.
- **Choix :** la seconde. Une vue défilante a un `_glissement` en pixels entiers, ajouté à la matrice de ses enfants. Leur rectangle ne change plus, leurs peintures restent. Une garde contient donc aussi ce qui est hors de l'écran. Un nœud à demi transparent, aplati au CPU, suit le défilement s'il tient dans l'écran.
- **Vérifié en G0 :** 13 à 25 vues redessinées par image au lieu de 95. Captures identiques au pixel près, pendant et après le défilement. Un bouton de la fiche défilée répond au bon endroit. `ACCUEIL: OK`.
- **Run 65 :** 50,6 ms par image quand la fiche défile (dessin 17, affichage 16,7, positions 14,4, toiles 2,6). Trop encore. Le temps restant vient de `Positionner`, qui relisait les propriétés MAUI de chaque vue de la fiche, et d'une peinture gardée qui contient maintenant toute la fiche, visible ou non.
- **Suite :** quand un parent n'a fait que défiler, `Decaler` ajoute l'écart aux places connues sans rien relire. Les peintures gardées ont un index des zones (`BeginRecording(…, useRTree)`) : Skia ne rejoue que ce qui touche l'écran. Captures identiques au pixel près en G0. Run 66 : 37,2 ms par image, positions 1,3, mais dessin et affichage toujours à 17 chacun.

## D54 — Pendant un défilement, garder le reste de l'écran en texture

- **Contexte :** au run 66, la fiche défile à 27 images par seconde et saccade « un poil » quand Côme va vite. Sans tampon gardé d'une image à l'autre (D37), chaque image repeint aussi la grille des boîtes et ses sprites, qui ne bougent pas.
- **Options :** une texture de rendu, refusée par le pilote (run 45) ; un tampon d'affichage conservé, que PVR_PSP2 ne promet pas ; la copie de l'écran en texture, qui sert déjà à l'entrée des fenêtres (D37).
- **Choix :** la copie (`Hote/Decor.cs`). Après quatre images d'un même défilement, l'écran est copié une fois, environ 66 ms. Les images suivantes posent cette copie et ne peignent que la vue qui défile. Toute autre zone abîmée rend la copie caduque. Au plus une copie par seconde.
- **Contrepartie :** une toile animée hors de la vue (la carte de l'équipe, toutes les 45 ms) attend la fin du défilement, 200 ms après le dernier mouvement. Sinon la copie serait refaite sans arrêt.
- **Seulement au doigt :** une relecture a trouvé qu'une flèche pressée pendant l'élan ne changeait la grille à l'écran qu'à la fin de celui-ci, 1,3 s plus tard en G0. Un bouton arrête maintenant l'élan et l'attente (4 à 15 ms), et un défilement qui suit le curseur n'utilise pas la copie. Pseudo-bouton `Lance` de `--boutons`.
- **Vérifié en G0 :** avec `PKPROBE_UI_VERIFIER`, chaque image posée sur la copie est comparée à l'écran entièrement repeint : 232 images, aucune différence. `PKPROBE_UI_FOND=0` coupe la copie.
- **État :** validé au run 67 : 16,0 ms par image une fois la copie faite, contre 37,2 au run 66.

## D55 — Garder d'avance une page des boîtes

- **Contexte :** ouvrir les boîtes prend 1 147 ms au run 67, dont 1 015 à construire `BoxBrowserPage` dans MAUI. `Avance` en construisait déjà une pendant l'accueil, puis la jetait, parce que le constructeur lit la save ouverte.
- **Options :** construire le panneau d'édition après l'affichage, ce qui déplace l'attente au premier curseur ; accélérer MAUI, dont le profil est plat ; garder la page faite d'avance et relire ce qui dépend de la save.
- **Choix :** garder la page. `patches/pkforge/0017` note ce que le constructeur lit de la save (nom, lignes selon la génération, DV ou IV, mode Hardcore) et le relit quand la page est donnée. Elle n'écoute rien en attendant, ne sert qu'une fois, et un changement de thème la fait refaire. `Avance` la met aussi en page, panneau d'édition ouvert puis fermé.
- **Contrepartie :** au retour à l'accueil, une nouvelle page se construit après 1,5 s de calme. Un bouton pressé à ce moment-là attend environ 1 s, une fois.
- **Vérifié en G0 :** `--pages-gardees` compare la page gardée et une page neuve, vue par vue (textes, couleurs, places), sur des saves de générations 1, 2, 3 et 5, chacune après une autre, sans et avec un Pokémon choisi : 24 comparaisons, toutes identiques. Sans la relecture, l'essai échoue bien. Les captures sont aussi identiques avec et sans `Avance`.
- **État :** mesuré au run 68 : ouvrir une save prend 1 225 ms la première fois et 539 ensuite, contre 2 039 et 1 219 au run 67. Le ressenti de Côme reste à recueillir.

## D56 — Arrêter la minuterie de l'équipe en quittant la page des boîtes

- **Contexte :** aux runs 69 et 70b, la mémoire monte de save en save. Le curseur de l'équipe « respire » grâce à une minuterie de 45 ms, que PKForge n'arrête qu'en dessinant une boîte. Quitter la page depuis l'équipe la laisse tourner : elle garde la page et la save, et la redessine 22 fois par seconde.
- **Choix :** `patches/pkforge/0018` l'arrête dans `OnDisappearing` et la relance au retour. Le défaut vient de PKForge et vaudrait d'être signalé en amont.
- **Vérifié en G0 :** `--fiabilite` compte les saves fermées encore en mémoire. Une seule reste parfois, sans champ statique qui la tienne, et part ensuite.

## D57 — Grands objets du GC : pas de sections de 1 Mo, et un ramassage avant de refuser

- **Contexte :** sgen range les objets de 8 Ko à 1 Mo dans des sections de 1 Mo alignées sur 1 Mo. `memalign` a besoin de près de 2 Mo d'un seul tenant, introuvables dans un tas morcelé. Et sgen ne ramasse rien quand le système refuse : il lève `OutOfMemoryException`.
- **Options :** agrandir le tas (essayé au run 70b, sans effet) ; éviter les copies dans PKForge, une par une ; faire comme wasm, qui a la même contrainte et se passe de sections.
- **Choix :** comme wasm (`patches/runtime/0034`), plus un ramassage complet et un deuxième essai avant de refuser. Le patch rend aussi l'espace compté quand l'allocation échoue. Le journal donne maintenant le plus grand bloc libre du tas.

## D58 — SHA-1, MD5 et AES pour les saves de 7e génération

- **Contexte :** Soleil et Lune signent leur save (MemeCrypto). Sans la bibliothèque crypto d'Android, l'écriture échouait : « Not moved ».
- **Choix :** SHA-1 et MD5 dans `host/empreinte.c`, à côté de SHA-256 ; AES en C# (`Aes128.cs`), par le point d'extension prévu par PKHeX (`RuntimeCryptographyProvider`). Comparés à .NET et à hashlib : 2 400 et 900 cas, tous identiques.

## D59 — Les polices lues en entier en mémoire

- **Contexte :** Skia ouvre une police par `mmap`. Le nôtre échouait, et FreeType relisait le fichier sur ux0 deux octets à la fois à chaque nouvelle lettre (vu dans l'étude dn2cpp).
- **Choix :** `mmap` en lecture seule et en privé lit tout le fichier (`vita/shim/mman.c`), avec un seul exemplaire quand le même contenu est ouvert plusieurs fois.
- **Contrepartie :** environ 11 Mo de tas.

## D60 — Corriger PKHeX aussi, dans `patches/pkhex/`

- **Contexte :** au run 71, chaque modification d'Écarlate met 13 s à s'enregistrer. PKForge relit et réécrit la save plusieurs fois pour s'assurer de ne rien abîmer, et chaque passage coûte 2 à 5 s : SHA-256 638 ms, écriture des blocs 1 576, masque 234. PKHeX traite les blocs un octet à la fois, et `Vector<T>` est une émulation logicielle dans notre Mono.
- **Options :** retirer des contrôles à PKForge (non : ils protègent les saves) ; écrire ces boucles en C et les brancher à la place de celles de PKHeX ; corriger PKHeX à la source.
- **Choix :** un patch court de PKHeX, qui travaille par mots de quatre octets, et le SHA-256 de `host/empreinte.c` déroulé. `tools/fetch.sh` applique `patches/pkhex/` comme `patches/pkforge/`. La version épinglée ne change pas.
- **Vérifié :** 20 000 flux au hasard identiques à l'ancienne version, avec et sans vecteurs matériels ; 1 000 tailles de SHA-256 comparées à hashlib ; les trois saves écrites gardent leur sha256. Sous qemu-arm, poser un Pokémon dans Écarlate passe de 3 067 à 1 017 ms. Pas encore mesuré sur console.

## D61 — Les gros objets du GC hors du tas de l'app

- **Contexte :** au run 72, après quatre minutes de jeu, une copie d'Écarlate (3,2 Mo) échoue avec 47 Mo libres : aucun trou assez grand. D57 évitait seulement d'en demander 2 Mo pour un petit objet.
- **Options :** un tas plus grand (sans effet au run 70b) ; réserver une zone pour les saves, à gérer nous-mêmes ; demander chaque gros bloc au noyau, qui assemble des pages de 4 Ko prises n'importe où.
- **Choix :** le noyau (`patches/runtime/0035`), pour les objets du GC d'au moins 256 Ko. 12 Mo restent aux bibliothèques de Sony ; au-delà, on revient au tas, puis au noyau avec une marge de 4 Mo. Le tas passe de 200 à 184 Mo pour leur laisser la place.
- **Vérifié hors console :** cette partie du code avec un faux noyau, sous AddressSanitizer (marge, table pleine, tas plein, tout rendu). Le vrai comportement se voit au prochain run, tas morcelé exprès.

## D62 — Une première installation contrôlée au lancement

- **Contexte :** l'app s'installe en deux temps, un `.vpk` puis un dossier de plus de 200 fichiers à copier dans `ux0:data/`. S'il manque, l'app se fermait sans un mot. Et un eboot avec des .dll d'une autre version ne marche pas (D26).
- **Options :** tout mettre dans le `.vpk`, donc séparer les fichiers lus des fichiers écrits partout dans l'hôte et l'app ; contrôler chaque fichier à chaque lancement, des secondes en plus ; ou les contrôler une fois par version.
- **Choix :** la troisième (`host/complet.c`). `tools/build-release.sh` met dans le `.vpk` la version et la taille de chaque fichier. Le premier lancement d'une version vérifie tout et l'écrit dans `installe.txt`. Les suivants ne regardent que la version et deux fichiers indispensables. S'il manque quelque chose, un écran en anglais, comme l'app, dit quoi refaire.
- **Limites :** la taille est comparée, pas le contenu. Un fichier effacé après le premier lancement n'est plus vu.
- **La bulle** s'appelle PKForge, avec son logo. L'identifiant reste `PKFP00001` et le dossier `ux0:data/pkprobe` : les saves et les réglages déjà là servent toujours. Réinstaller le `.vpk` suffit.
- **État :** validé au run 79. L'installation par VitaShell reste à voir : le run a utilisé « promote ».

## D63 — Les fils de travail au repos s'arrêtent après une seconde

- **Contexte :** après un enregistrement, des fils de travail de .NET restent en attente 20 s. Leur pile garde d'anciennes références, que le GC doit croire : vu au débogueur, l'une d'elles retenait une copie entière de la save.
- **Options :** lancer chaque contrôle de save sur un fil à part, donc toucher PKForge à plusieurs endroits ; vider la pile des fils au repos (essayé, sans effet net) ; raccourcir leur attente, un réglage prévu par .NET.
- **Choix :** l'attente passe de 20 s à 1 s (`DOTNET_ThreadPool_ThreadTimeoutMs`, `host/main.c`).
- **Vérifié hors console :** save Violet avec DLC (4,4 Mo), mémoire gardée par le GC après un enregistrement. Machine de dev : 50 à 54 Mo au lieu de 61 à 108. `qemu-arm` : 58 à 62 Mo au lieu de 58 à 88. Mêmes saves écrites.
- **Console (run 79) :** Violet avec DLC passe sur trois tours, et la mémoire ne grandit pas d'un tour à l'autre. Le gain lui-même n'y est pas mesuré, et personne n'a encore joué longtemps avec ce réglage.

## D64 — Le décor du Poképark est rendu avant d'ouvrir une save de 9e génération

- **Contexte :** PKForge garde la page du parc toute la session, avec sa carte : le sol (5,5 Mo), la planche des objets, et une copie teintée des deux hors du plein jour. Au run 79, il restait 13 Mo avec Violet, sans être passé par le parc.
- **Options :** tout rendre en quittant le parc, mais le décor manque alors 2 s à chaque visite ; ne pas garder l'image d'origine à côté de la teintée, mais il faudrait relire la carte quand la lumière change ; rendre le décor seulement quand la place manque.
- **Choix :** le rendre juste avant d'ouvrir une save de 9e génération (3 à 4,4 Mo, et une modification en tient plusieurs copies). Avec les autres saves, rien ne change (`patches/pkforge/0026`, et `0028` si on quitte le parc pendant qu'il charge).
- **Vérifié hors console :** machine de dev, un tour par le parc avant chaque save : Émeraude et Violet passent sur trois tours, et la mémoire ne grandit pas d'un tour à l'autre.
- **À voir sur la console :** `--fiabilite` passe maintenant par le parc avant chaque save. Le moment le plus serré est la relecture du décor avec Violet encore ouverte.
