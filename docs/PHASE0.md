# Phase 0 : résultats de la reconnaissance

> Mis à jour le 20/12/2026. Étapes de `PLAN.md` §5, phase 0 : toutes faites.

## Étape 0 — Structure du repo

Fait : voir D12 dans `DECISIONS.md`. Le repo ne contient plus que le probe. PKForge 3.2.4 reste accessible par le tag `v3.2.4` (commit `8014a25`), et `tools/fetch.sh` le clone depuis l'amont dans `external/PKForge`.

## Étape 1 — Runtime pack

- Paquet : `Microsoft.NETCore.App.Runtime.Mono.android-arm` **10.0.16** (le plus récent des 10.0.x au 20/12/2026).
- Commit source, lu dans le `.nuspec` : `dotnet/dotnet` @ **`70751fcf866e05a69b085a8d9e233b5da81aef80`**.
- Les packs `android-x64` et `android-arm64` 10.0.16 viennent du même commit. On les utilise pour G0.
- Le SDK .NET 10.0.116 (runtime 10.0.16) vient lui aussi de ce commit.
- Contenu de `runtimes/android-arm/` :
  - `lib/net10.0/` : 172 assemblies, 19 Mo ;
  - `native/System.Private.CoreLib.dll` : 4,7 Mo ;
  - `native/` contient aussi des `.a` et `.so` Android (`libmonosgen-2.0`, les composants, `libSystem.Native`, la crypto Android, ICU, compression, brotli) et `include/`. On ne réutilise que le `.dll`, les libs natives sont rebuildées.
- Il n'existe pas de pack Mono `linux-*` sur NuGet.

## Étape 2 — P/Invoke du pack android-arm

Obtenu avec `dotnet run tools/ListPinvokes/ListPinvokes.cs -- <dossier>`.

| Bibliothèque | Points d'entrée | Pour le probe |
|---|---|---|
| `libSystem.Native` | 282 | à porter (phase 2) |
| `libSystem.Security.Cryptography.Native.Android` | 152 | hors périmètre ; les hachages (`CryptoNative_Evp*`, MD5, SHA) y passent par JNI |
| `libSystem.Globalization.Native` | 36 | évitée par le mode invariant (D5) |
| `libSystem.IO.Compression.Native` | 26 | hors périmètre |
| `libSystem.Security.Cryptography.Native.OpenSsl` | 7 | `System.Net.Quic` seulement, hors périmètre |
| `liblog` | 2 | `__android_log_print`, appelé par `System.Console` **et par `System.Private.CoreLib`** |

À retenir :
- `liblog` est appelé par CoreLib elle-même : il faudra un stub `__android_log_print` qui redirige vers le log de l'hôte (bonne nouvelle : ça donne un canal de log gratuit).
- Pour une future crypto Gen 6+, il suffirait probablement de fournir une petite poignée de `CryptoNative_Evp*` (MD5, SHA-1, SHA-256) en C pur. C'est bien plus simple qu'un shim mbedTLS complet. À confirmer plus tard (hors périmètre).

### P/Invoke réellement appelés en G0

Liste écrite par l'hôte dans `pinvoke.txt` en fin d'exécution. C'est la liste prioritaire pour le System.Native de la Vita (phase 2).

- **Hello (3)** : `GetEnv`, `CanGetHiddenFlag`, `LChflagsCanSetHiddenFlag`.
- **Batterie (37)** : `CanGetHiddenFlag`, `Close`, `CloseDir`, `ConvertErrorPlatformToPal`, `FLock`, `FStat`, `FTruncate`, `GetCpuUtilization`, `GetCwd`, `GetEUid`, `GetEnv`, `GetErrNo`, `GetFileSystemType`, `GetLowResolutionTimestamp`, `GetNonCryptographicallySecureRandomBytes`, `GetSystemTimeAsTicks`, `GetTimestamp`, `LChflagsCanSetHiddenFlag`, `LSeek`, `LStat`, `LowLevelMonitor_Acquire`, `LowLevelMonitor_Create`, `LowLevelMonitor_Destroy`, `LowLevelMonitor_Release`, `LowLevelMonitor_Signal_Release`, `LowLevelMonitor_TimedWait`, `LowLevelMonitor_Wait`, `MkDir`, `Open`, `OpenDir`, `PRead`, `PWrite`, `ReadDir`, `SchedGetCpu`, `SetErrNo`, `Stat`, `TryGetUInt32OSThreadId` (tous préfixés `SystemNative_`).

Points d'attention pour la Vita : `FLock` (bug n°12), `ReadDir` (bugs 15 et 16), `GetCpuUtilization` (`getrusage`, bug n°6), `LowLevelMonitor_TimedWait` (bug n°9), `GetFileSystemType`, `SchedGetCpu`.

## Étape 3 — Checkout du VMR

`tools/fetch.sh` fait un checkout sparse et blobless de `dotnet/dotnet` au commit ci-dessus (`src/runtime/src/mono`, `src/native`, `eng/native` et les templates d'hôtes). Environ 60 Mo, quelques secondes.

## Étape 4 — Options de configuration par cible

Lues dans `src/mono/mono.proj` et `src/mono/cmake/options.cmake`.

| Option | android | wasi | ios | **vita (retenu)** |
|---|---|---|---|---|
| `GC_SUSPEND` | hybrid | preemptive (sans threads) | hybrid | **coop** (pas de signaux) |
| `ENABLE_MINIMAL` | `ssa,logging` | `jit,…,interpreter,qcalls,threads…` | — | **`ssa,simd,debugger_agent,eventpipe,sgen_major_marksweep_conc`** |
| Composants | dynamiques | `STATIC_COMPONENTS=1` | statiques | **statiques**, stubs pour debugger, diagnostics, hot reload |
| Libs | partagées | `DISABLE_SHARED_LIBS` | — | **statiques seulement** (`DISABLE_SHARED_LIBS`, `DISABLE_EXECUTABLES`) |
| Flags ARM | `-march=armv7-a -mfpu=vfp -mfloat-abi=softfp` | — | — | à faire : `-mthumb -mfloat-abi=hard -mfpu=neon` (VitaSDK) |
| Perftracing | PAL TCP | désactivé | PAL TCP | **désactivé** |

Le build pilote directement le CMake de `src/mono` (pas `build.sh`) : ça marche tel quel pour la machine de dev (`tools/build-runtime-dev.sh`, 40 s). Pour la Vita, il faudra un fichier de toolchain et un `CLR_CMAKE_HOST_OS` adapté (à faire, phase 1).

## Étape 5 — Séquence d'init

Reprise de `src/tasks/AndroidAppBuilder/Templates/monodroid.c`, noms vérifiés dans `src/native/public/mono/` au commit épinglé :

1. `chdir` dans le dossier de l'app (D8) ;
2. `monovm_initialize(n, keys, values)` avec `TRUSTED_PLATFORM_ASSEMBLIES`, `APP_PATHS`, `APP_CONTEXT_BASE_DIRECTORY`, `RUNTIME_IDENTIFIER`, les feature switches (D5, D11) et `PINVOKE_OVERRIDE` (adresse de la fonction de résolution, en texte) ;
3. `mono_trace_set_log_handler`, `mono_install_unhandled_exception_hook`, `mono_set_signal_chaining(0)`, `mono_set_crash_chaining(0)` ;
4. `mono_jit_set_aot_mode(MONO_AOT_MODE_INTERP_ONLY)` (équivalent de `--interp`) ;
5. `mono_jit_init_version` ;
6. `mono_add_internal_call` pour les icalls de l'hôte ;
7. `mono_assembly_open` puis `mono_jit_exec`.

`mono_jit_parse_options` ne connaît pas `--interp=…` : pour passer des options à l'interpréteur, l'hôte écrit `mono_interp_opts_string` (diagnostic uniquement).

## Étape 6 — Interpréteur et mémoire exécutable

**Conclusion : l'option A est obligatoire.** Même en `MONO_AOT_MODE_INTERP_ONLY`, Mono génère du code natif à l'exécution. Mesuré en G0 avec gdb sur la batterie complète (39 tests) :

| Fonction | Appels | Rôle |
|---|---|---|
| `mini_method_compile` | 19 | JIT des wrappers `interp_in` / `interp_in_static` (entrées natif → interpréteur : threads, finalizers, delegates appelés depuis le natif) |
| `mono_arch_create_specific_trampoline` | 251 | trampolines de résolution |
| `mono_create_ftnptr_arg_trampoline` | 148 | pointeurs de fonction vers des méthodes interprétées |
| `mono_arch_create_generic_trampoline` | 7 | trampolines génériques |
| `mono_arch_get_interp_to_native_trampoline` | 1 | appels interpréteur → natif (P/Invoke, icalls) |

Sur iOS, ces morceaux viennent d'une CoreLib compilée en AOT. Sans image AOT, il faut donc de la mémoire exécutable et un backend JIT ARM qui marche, au moins pour ces wrappers. L'option B (`DISABLE_JIT`) est écartée.

D'où vient la mémoire de code (`utils/mono-codeman.c`) :
- `codechunk_valloc` → `mono_valloc(…, RWX)` pour les code managers normaux ;
- `dlmemalign` du dlmalloc interne (`utils/dlmalloc.c`, qui fait des `mmap` avec `PROT_EXEC`) pour les code managers dynamiques.

**Bonne nouvelle pour la phase 1 :** Mono a déjà des points d'accroche W^X, `mono_codeman_enable_write` / `mono_codeman_disable_write`, utilisés pour `pthread_jit_write_protect_np` sur macOS arm64 (appels imbriqués, compteur par thread). Sur Vita, on peut y brancher `sceKernelOpenVMDomain` / `sceKernelCloseVMDomain`. Attention : le domaine VM est global au processus, alors que le compteur de Mono est par thread. Il faudra un compteur global protégé par un mutex.

Plan pour la phase 1 :
1. une arène de mémoire exécutable (`sceKernelAllocMemBlockForVM`, blocs de 4 Mo ou plus, découpe alignée sur la page : bugs 17 et 19) ;
2. `mono_valloc` avec `MONO_MMAP_EXEC` et le `MMAP` de dlmalloc pris dans cette arène ;
3. enable/disable write → Open/CloseVMDomain ;
4. `mono_arch_flush_icache` → `sceKernelSyncVMDomain` (bug n°18 : au commit épinglé, `mini-arm.c` appelle toujours `__builtin___clear_cache`, qui ne fait rien sur `arm-vita-eabi`).

## Étape 7 — Checklist §3.1 au commit épinglé

| # | Présent ? | Où | Correctif prévu (phase 1 ou 2) |
|---|---|---|---|
| 1 hwcap | **oui** | `utils/mono-hwcap-arm.c` : sans `getauxval` ni `__APPLE__` ni `_WIN32`, tout reste à FALSE | branche `__vita__` qui déclare v7, VFPv3, Thumb-2 (Cortex-A9) |
| 2 bornes de pile | **oui** | une implémentation par plateforme (`mono-threads-linux.c`, `-android.c`…) | nouveau `mono-threads-vita.c` avec `sceKernelGetThreadInfo` |
| 3 `:` dans les chemins | contourné | D8 | — |
| 4 System.Native | — | phase 2 | liste prioritaire : `PHASE0.md`, étape 2 |
| 5 fd 1 et 2 | à vérifier | côté Vita | `__wrap_write` vers le fichier de trace |
| 6 `getrusage` | **oui** | `System.Native/pal_time.c` (`SystemNative_GetCpuUtilization`, appelé par le thread pool en G0) | shim qui renvoie des zéros, logué une fois |
| 7 `pthread_kill` | **oui** | `utils/mono-threads-posix.c` : `mono_threads_suspend_abort_syscall` l'appelle même en coop | `#ifdef __vita__` : pas de signal, on compte sur les points de sûreté coop |
| 8 suspension par signaux | évité | `GC_SUSPEND=coop` | — |
| 9 timeouts des conditions | **oui, évitable à la source** | `utils/mono-os-mutex.h` exige `pthread_condattr_setclock(CLOCK_MONOTONIC)` sauf si `BROKEN_CLOCK_SOURCE` | définir `BROKEN_CLOCK_SOURCE` pour `__vita__` (deadline en temps réel, cohérente avec le pthread de VitaSDK) ; dans `pal_config.h`, `HAVE_PTHREAD_CONDATTR_SETCLOCK=0` |
| 10 sweep concurrent | évité | D10 | — |
| 11 `munmap` partiel | dépend du shim | arène Vita | free-list de sous-intervalles |
| 12 verrous de fichiers | **oui** | `System.Native/pal_io.c` : `SystemNative_FLock` → `flock()` (pas `fcntl` comme en Mono 6.12) | stub qui réussit (une seule app). **Conséquence :** le test `files.two-open` de la batterie attend un verrou effectif, il faudra l'adapter pour la Vita |
| 13 double préfixe | **probable** | Mono rend les chemins absolus (`PHASE0.md`, découverte 4) | shim de normalisation (D8) |
| 14 `st_ino` constant | dépend de newlib | côté Vita | inode synthétisé |
| 15 fin de `ReadDir` | **corrigé en amont** | `SystemNative_ReadDir` renvoie -1 en fin de flux | — (dépend de `readdir`, voir 16) |
| 16 `readdir` de newlib | à vérifier | côté Vita | `sceIoDopen` / `Dread` directs |
| 17 à 19 mémoire exécutable | **oui** | étape 6 | plan de l'étape 6 |

## Étape 8 — PKHeX

- Source : `sofianeelhor/PKForge-PKHeX` @ `f220aee` (tête de la branche `pkforge-3.2`), version 26.10.18. `tools/fetch.sh` clone PKForge @ `8014a25` (le `HEAD` amont est bien la v3.2.4) puis ses sous-modules.
- `PKHeX.Core.dll` : **19 Mo**, dont 18 Mo de ressources embarquées (1 741 fichiers : `text` 9 Mo, `legality` 5,2 Mo, `byte` 2,5 Mo, `localize` 0,5 Mo). Build `net10.0` en 20 s.
- API confirmées dans les sources :
  - détection : `SaveUtil.TryGetSaveFile(Memory<byte>, out SaveFile?, string? path)` ;
  - boîtes : `SaveFile.GetBoxData(int box)`, `BoxCount`, `BoxSlotCount` ;
  - noms : `SpeciesName.GetSpeciesName(ushort species, int language)`, avec `LanguageID.French = 3` ;
  - écriture : `SaveFile.Write()` → `Memory<byte>` ;
  - légalité : `new LegalityAnalysis(PKM)`, champ `Valid`.
- Dépendances sensibles :
  - crypto : MD5, SHA-1, SHA-256 et AES pour les saves Gen 6+, **et SHA-1 pour Colosseum/XD et My Pokémon Ranch**. Elle est déjà isolée derrière `IMd5Provider` et `IAesCryptographyProvider` : des implémentations managées pourraient s'y brancher plus tard ;
  - `Regex` dans `WordFilter` (vérification des surnoms) ;
  - `ZipReader` pour la détection de certains formats (NSO).
- Une save Gen 3 vierge de PKHeX (`BlankSaveFile.Get(GameVersion.E)`) n'a pas de secteurs valides : `Write()` lève une exception. La détection, le round-trip et G5 sont donc testés avec la vraie save de Côme (voir `PROGRESS.md`, 20/12 au soir).

### PkProbe en G0 (avant la phase 5)

`managed/PkProbe` existe déjà. En mode `--synthetic`, il remplit une boîte d'Émeraude vierge avec 30 Pokémon générés par PKHeX et écrit `box1.pk3`. En mode `--pk3 box1.pk3`, il relit exactement ces Pokémon, pour comparer Mono et CoreCLR.

| | CoreCLR (oracle) | Mono G0 (interpréteur) |
|---|---|---|
| Boîte 1 (espèces en français, niveaux, PID) | 30 Pokémon | **identique** |
| Légalité | 30/30 légaux | **identique** |
| Premier `LegalityAnalysis` (à froid) | 111 ms | 677 ms |
| Moyenne à chaud | 0,1 ms | 0,57 ms |
| Mémoire en fin | GC 26 Mo, processus 75 Mo | GC 22 Mo, processus 58 Mo |
| P/Invoke System.Native | — | 20, aucun refusé |

C'est sur un x64 récent. La Vita (Cortex-A9 à 444 MHz) sera bien plus lente : un facteur 10 à 20 donnerait de l'ordre de 7 à 14 s pour le premier Pokémon et de 6 à 12 ms ensuite. **Ce n'est qu'un ordre de grandeur, seul G4 sur console compte.** Le coût est surtout à froid (chargement des tables de légalité), ce qui va dans le sens de la mesure séparée prévue au §1.1.

## Étape 9 — Service PKForge pour G5

`PKForge.Engine.SaveEngine`, l'objet que l'app crée au démarrage (`MauiProgram.cs`) :
- `SaveEngine.Open(bytes)` → `SaveSnapshot` (format, génération, et pour chaque slot : espèce, surnom, shiny, **légal ou non**). C'est ce que l'app fait quand on ouvre une save ;
- `SaveEngine.OpenSession(bytes).Serialize()` → les octets tels qu'ils seraient écrits, pour un round-trip côté PKForge.

Dépendances : `PKForge.Domain`, `PKForge.Engine`, `PKForge.AutoMod` (qui compile les sources de `PKHeX-Plugins`) et PKHeX.Core. `SaveEngineSession.cs` importe `PKHeX.Core.AutoMod` : ALM sera chargé, même s'il n'est pas exécuté. G5 demande une vraie save (même limite qu'à l'étape 8).

## Découvertes de G0

1. **Sans GC concurrent au build, il faut `major=marksweep`.** Avec `sgen_major_marksweep_conc` dans `ENABLE_MINIMAL`, sgen choisit quand même le major concurrent par défaut et s'arrête à l'init (« Sgen was build with the concurent collector disabled »). L'hôte fixe `MONO_GC_PARAMS=major=marksweep,no-concurrent-sweep`.
2. **Il faut désactiver EventSource.** Sans le switch `System.Diagnostics.Tracing.EventSource.IsSupported=false`, le tout premier `ArrayPool<T>.Shared.Rent` lève une `NullReferenceException` (initialisation récursive de `ArrayPoolEventSource.Log`). Symptôme visible : le premier `Exception.StackTrace` du processus lève une NRE. Le SDK pose ce switch pour les apps mobiles via `runtimeconfig.json` ; notre hôte doit le faire lui-même. **Piste :** générer les propriétés depuis le `runtimeconfig.json` de l'app plutôt que de les coder en dur.
3. **Mono cherche des images AOT `*.dll.so` via `dlopen`** pour chaque assembly. C'est inoffensif (échec puis interpréteur), mais sur Vita il faudra que ce chemin échoue proprement sans `dlopen` (à vérifier en phase 1).
4. **Mono rend les chemins absolus** avec `getcwd` (les logs montrent `/…/lib/System.Runtime.dll.so`). Sur Vita, ça donnera `ux0:data/…` : c'est le terrain du bug n°13 (double préfixe). Le shim de normalisation (D8) est donc nécessaire.
5. **Les null checks sont explicites dans l'interpréteur**, même pour un pointeur `unsafe` nul (`*(int*)0` lève une NRE). Seul un accès à une adresse invalide non nulle produit un vrai signal. Le garde de signaux de l'hôte est vérifié par `tools/run-dev.sh Battery selftest.signal-guard`.
6. **Le JIT complet plante** (SIGSEGV dans du code généré, dès le premier appel managé) avec cette config sur Linux x64. Non bloquant (le JIT n'est qu'un deuxième point de mesure en G4). Pistes : options retirées (`ssa`, `simd`), liaison statique. À reprendre avant G4.

### Technique de diagnostic utile

Pour trouver l'origine d'une exception rattrapée puis relancée (l'interpréteur ne garde que le point du `rethrow`), s'abonner à `AppDomain.CurrentDomain.FirstChanceException` et loguer `new StackTrace(1)` dans le handler.
