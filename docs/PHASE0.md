# Phase 0 : résultats de la reconnaissance

> Mis à jour le 20/12/2026. Étapes de `PLAN.md` §5, phase 0. Ce qui n'est pas encore fait est marqué « à faire ».

## Étape 0 — Structure du repo

Fait : voir D12 dans `DECISIONS.md`. Le repo ne contient plus que le probe. PKForge 3.2.4 reste accessible par le tag `v3.2.4` (commit `8014a25`).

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

À faire par lecture de `mini/` : confirmer quels trampolines sont générés en `INTERP_ONLY` sur ARM32. Indice G0 : en `INTERP_ONLY`, des allocations de code ont lieu (trampolines), ce qui confirme l'option A.

## Étape 7 — Checklist §3.1

À faire : vérifier chaque bug au commit épinglé.

## Étapes 8 et 9 — PKHeX et service PKForge

À faire (phase 5). Le sous-module PKForge n'est pas encore ajouté (voir D12).

## Découvertes de G0

1. **Sans GC concurrent au build, il faut `major=marksweep`.** Avec `sgen_major_marksweep_conc` dans `ENABLE_MINIMAL`, sgen choisit quand même le major concurrent par défaut et s'arrête à l'init (« Sgen was build with the concurent collector disabled »). L'hôte fixe `MONO_GC_PARAMS=major=marksweep,no-concurrent-sweep`.
2. **Il faut désactiver EventSource.** Sans le switch `System.Diagnostics.Tracing.EventSource.IsSupported=false`, le tout premier `ArrayPool<T>.Shared.Rent` lève une `NullReferenceException` (initialisation récursive de `ArrayPoolEventSource.Log`). Symptôme visible : le premier `Exception.StackTrace` du processus lève une NRE. Le SDK pose ce switch pour les apps mobiles via `runtimeconfig.json` ; notre hôte doit le faire lui-même. **Piste :** générer les propriétés depuis le `runtimeconfig.json` de l'app plutôt que de les coder en dur.
3. **Mono cherche des images AOT `*.dll.so` via `dlopen`** pour chaque assembly. C'est inoffensif (échec puis interpréteur), mais sur Vita il faudra que ce chemin échoue proprement sans `dlopen` (à vérifier en phase 1).
4. **Mono rend les chemins absolus** avec `getcwd` (les logs montrent `/…/lib/System.Runtime.dll.so`). Sur Vita, ça donnera `ux0:data/…` : c'est le terrain du bug n°13 (double préfixe). Le shim de normalisation (D8) est donc nécessaire.
5. **Les null checks sont explicites dans l'interpréteur**, même pour un pointeur `unsafe` nul (`*(int*)0` lève une NRE). Seul un accès à une adresse invalide non nulle produit un vrai signal. Le garde de signaux de l'hôte est vérifié par `tools/run-dev.sh Battery selftest.signal-guard`.
6. **Le JIT complet plante** (SIGSEGV dans du code généré, dès le premier appel managé) avec cette config sur Linux x64. Non bloquant (le JIT n'est qu'un deuxième point de mesure en G4). Pistes : options retirées (`ssa`, `simd`), liaison statique. À reprendre avant G4.

### Technique de diagnostic utile

Pour trouver l'origine d'une exception rattrapée puis relancée (l'interpréteur ne garde que le point du `rethrow`), s'abonner à `AppDomain.CurrentDomain.FirstChanceException` et loguer `new StackTrace(1)` dans le handler.
