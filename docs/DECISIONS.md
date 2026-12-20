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
