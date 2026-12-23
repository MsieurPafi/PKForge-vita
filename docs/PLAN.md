# Port PKForge → PS Vita : plan v2

> v2 du 20/12/2026. Remplace la v1 (probe runtime seul). À placer dans `docs/PLAN.md` du repo `pkforge-vita`. Les consignes de travail pour l'agent sont dans `CLAUDE.md` à la racine.
>
> **Changements majeurs par rapport à la v1 :**
> - le but final est l'app complète avec son UI, donc le probe gagne une **piste UI** (Skia + estimation du re-hosting) en parallèle de la piste runtime ;
> - un **G0 sur la machine de dev** (Linux x64 ou Mac) avant tout run Vita ;
> - les 19 bugs de `Duro02/vita-mono-port` deviennent une checklist préventive ;
> - l'outillage de crash (psp2dmp) est prêt dès la phase 1 ;
> - corrections factuelles : fork PKHeX de PKForge, version du runtime pack, état réel du précédent vita-mono-port, limites du pack android.

## 0. Contexte et questions à trancher

PKForge est une app Android (.NET 10, MAUI, SkiaSharp 3.116) construite sur PKHeX.Core (`net10.0`) et l'Auto Legality Mod (ALM). Structure du code (mesurée sur v3.2.4) :

| Projet | Cible | Rôle | Taille | Portabilité |
|---|---|---|---|---|
| `PKForge.Domain` + `PKForge.Infrastructure` | `net10.0` | modèle, stockage, Bank, saves | ~30 k lignes | pur .NET |
| `PKForge.Engine` | `net10.0` | services PKHeX, légalité, transferts | ~45 k lignes | pur .NET, **dépend d'AutoMod** |
| `PKForge.AutoMod` | `net10.0` | intégration ALM (`PKHeX-Plugins`) | | pur .NET, lourd en réflexion |
| `PKForge.Chrome` | `net10.0` + SkiaSharp | toute la peinture Skia | ~22 k lignes | dépend de `libSkiaSharp` natif |
| `PKForge.App` | `net10.0-android`, MAUI | pages, vues, services plateforme | ~50 k lignes de vues, 4,7 k lignes Android | **à ré-héberger** |

L'UI est **hybride** : la mise en page est en MAUI codé en C# (≈185 `Grid`, ≈97 `Label`, 71 stack layouts, 14 pages, aucun XAML), et le rendu est en Skia (≈132 `SKCanvasView`). Les services MAUI les plus utilisés sont `Preferences` (≈141 appels), `FileSystem`/`FilePicker` (≈120), `MainThread`/`Dispatcher` (≈170). Les ressources pèsent ~57 Mo (polices 11 Mo, logos 14 Mo, sprites Showdown 13 Mo).

Un port Vita demande cinq couches :
1. un runtime .NET ;
2. les libs natives de la BCL (System.Native, etc.) ;
3. Skia (`libSkiaSharp` natif) ;
4. un hôte qui remplace MAUI (fenêtre, entrées, boucle, services plateforme) ;
5. le re-hosting de la mise en page de `PKForge.App`.

**Question 1 (piste runtime) :** le Mono de .NET 10 peut-il exécuter PKHeX.Core **et le cœur de PKForge** (Domain, Infrastructure, Engine) sur une vraie Vita, avec une mémoire et des temps acceptables ?

**Question 2 (piste UI) :** peut-on faire tourner Skia sur la Vita avec des performances jouables, et combien coûte le re-hosting de l'UI existante, comparé à une UI propre à la Vita ?

**Verdict attendu à la fin du probe :** go / no-go sur le runtime, puis un choix argumenté entre « UI PKForge ré-hébergée » et « UI Vita dédiée sur l'Engine », avec une estimation chiffrée de chacune.

**Hors périmètre du probe :** UI réelle, AOT complet, crypto (saves Gen 6+), exécution d'ALM, compression, réseau applicatif.

## 1. Critères de passage (gates)

| Gate | Critère | Validé sur |
|---|---|---|
| **G0 — Config Vita hors console** | Mono buildé avec la config Vita (statique, sans signaux, suspension coopérative, sans `dlopen`, P/Invoke statique) exécute Hello et la batterie du §6 | Machine de dev (Linux x64, puis Mac arm64) |
| **G1a — Runtime vivant** | `mono_jit_init_version` revient, CoreLib est chargée, un `Main` vide retourne | Vita3K, puis console |
| **G1b — Hello** | `Main` logue via un internal call, fait une interpolation, lève et attrape une exception. Mémoire du runtime à vide mesurée | Vita3K, puis console |
| **G2 — Batterie** | Les tests de conformité du §6 passent | Console |
| **G3 — PKHeX** | Une save Émeraude produite par **mGBA Vita** est détectée, la boîte 1 est listée (espèce en français, niveau, PID), et la réécriture sans modification donne un fichier identique à l'octet près | Console |
| **G4 — Mesures** | Voir §1.1 | Console |
| **G5 — Cœur PKForge** | `PKForge.Domain`, `Infrastructure` et `Engine` (avec `AutoMod` chargé mais pas exécuté) se chargent, et un vrai service PKForge tourne sur la save de G3 | Console |
| **U1 — Skia** | Voir piste UI, §5.6 | Vita3K, puis console |

### 1.1 Mesures de G4

Sur les 30 emplacements de la boîte 1 :
- temps d'init du runtime ; mémoire à vide (déjà prise en G1b) ;
- temps de chargement de PKHeX.Core, et **séparément** le chargement à froid des tables de légalité et d'encounters ;
- `LegalityAnalysis` : premier Pokémon (froid) **et** moyenne des 29 suivants (chaud) ;
- pic mémoire : `GC.GetTotalMemory` et mémoire libre système ;
- si l'option A tient : les mêmes chiffres en **JIT complet**, comme deuxième point de données.

G4 n'a pas de seuil bloquant : ses chiffres décident de la suite (interpréteur, JIT ou AOT). Repères d'un résultat confortable : init < 15 s, pic < 200 Mo (le plafond pratique est plus bas que dans la v1, voir §8), analyse chaude < 1 s par Pokémon.

**Verdict runtime :**
- G1 à G3 passent sur console → go pour la suite.
- G5 échoue alors que G3 passe → go limité : PKHeX tourne, mais il faudra alléger le cœur PKForge (ALM en particulier).
- G1a n'est pas atteint dans la timebox globale (§7) → on s'arrête et on réévalue.

## 2. Décisions d'architecture

À recopier et compléter dans `docs/DECISIONS.md`.

- **D1 — Runtime :** le Mono de dotnet/runtime en .NET 10, figé sur le commit exact qui a produit le runtime pack choisi (10.0.16 au 20/12/2026, ou le dernier 10.0.x au démarrage de la phase 0).
  - Pas Mono 6.12 : son profil `net_4_x` est incompatible avec PKHeX.Core en `net10.0`.
  - Pas CoreCLR ni NativeAOT : aucun précédent en dehors de glibc et Bionic.
  - MAUI passe sur CoreCLR en .NET 11 et Mono n'y est plus la voie principale pour le mobile. .NET 10 est LTS (support jusqu'à fin 2028) : on fige et on n'en bouge plus.
- **D2 — Assemblies managées :** reprises du paquet NuGet `Microsoft.NETCore.App.Runtime.Mono.android-arm`, à la même version, au lieu de builder la BCL. Il n'existe pas de pack Mono `linux-arm` sur NuGet (vérifié).
  - Contrainte stricte : `System.Private.CoreLib.dll` et le runtime natif viennent du même commit (table d'icalls couplée).
  - Le commit se lit dans le `.nuspec` (`<repository … commit="…">`), qui pointe vers `dotnet/dotnet` (VMR) ; le runtime est sous `src/runtime/`.
  - **Limite connue :** ces assemblies sont compilées pour `TargetOS=android`. Au moins `System.Console` (logcat via `liblog`), `System.Security.Cryptography` (lib native Android via JNI) et `TimeZoneInfo` (format tzdata d'Android) ont des chemins propres à Android. La phase 0 dresse la liste complète des P/Invoke vers des libs Android dans le pack. Pour le probe, on les évite ou on les stubbe. Pour la suite, l'option de rebuilder certaines assemblies en `TargetOS=linux` au même commit reste ouverte (à consigner).
- **D3 — Mode d'exécution :** option A par défaut (voir §3), confirmée en phase 0.
- **D4 — Liaison statique :** un seul ELF (l'eboot) contenant Mono statique, System.Native statique et les shims. Pas de `dlopen`.
- **D5 — Environnement runtime :** globalisation invariante (`System.Globalization.Invariant=true`, pas d'ICU) et `TZ=UTC`.
- **D6 — Logs :** un internal call enregistré par l'hôte, qui écrit vers `sceClibPrintf`, en UDP vers la machine hôte, et dans `ux0:data/pkprobe/log.txt` (flush à chaque ligne). Pas de `Console` (voir D2).
- **D7 — PKHeX :** le fork utilisé par PKForge, `sofianeelhor/PKForge-PKHeX`, au commit épinglé par le sous-module de PKForge (`f220aee` en v3.2.4). Pas `kwsch/PKHeX`. ALM : `santacrab2/PKHeX-Plugins` au commit épinglé (`8e80759` en v3.2.4).
- **D8 — Chemins :** l'hôte fait un `chdir` dans `ux0:data/pkprobe/`, et on ne passe que des chemins relatifs au runtime (`mono_set_dirs`, `TRUSTED_PLATFORM_ASSEMBLIES`, `APP_PATHS`). Un shim de normalisation des chemins est prévu dès la phase 2 (voir checklist §3.1, bug n°13).
- **D9 — Crash reporter de Mono :** désactivé. Chez vita-mono-port, il crashait à son tour et avalait l'assert d'origine.

## 3. Mode d'exécution et mémoire exécutable

Exécuter en interpréteur seul ne dispense pas, sur ARM, de code généré : il faut des trampolines natif ↔ interpréteur. Sur iOS, ils viennent d'une CoreLib AOT, et WASM y échappe par construction. **Le précédent vita-mono-port le confirme** : en mode interpréteur seul, Mono 6.12 a crashé sur console dans des trampolines générés, dans une page sans droit d'exécution.

- **Option A (retenue par défaut) :** Mono compilé avec le JIT, exécution en mode interpréteur.
  - Mémoire exécutable : `sceKernelAllocMemBlockForVM`, droits basculés avec `sceKernelOpenVMDomain` / `sceKernelCloseVMDomain`, icache synchronisée avec `sceKernelSyncVMDomain`.
  - Allouer la mémoire VM en arènes de 4 Mo ou plus (64 Ko est refusé avec `ILLEGAL_MEMBLOCK_SIZE`), puis la découper avec une free-list alignée sur la page.
  - `__builtin___clear_cache` ne fait rien sur `arm-vita-eabi` : `mono_arch_flush_icache` doit appeler `sceKernelSyncVMDomain`.
  - La console a les homebrews « unsafe » activés (confirmé par Côme, firmware 3.65).
  - Bonus : permet de mesurer le JIT complet en G4.
- **Option B :** `DISABLE_JIT` et interpréteur pur. Considérée comme une impasse sur ARM sans image AOT, sauf preuve contraire en phase 0.
- **Option C (hors probe) :** AOT complet via `mono-aot-cross` armv7, si G4 montre que l'interpréteur et le JIT sont trop lents.

### 3.1 Checklist préventive (bugs de vita-mono-port)

Ces bugs ont été trouvés sur Mono 6.12, qui partage `mono/utils`, eglib et sgen avec le Mono de .NET 10. Pour chacun, la phase 0 vérifie s'il existe au commit épinglé, et la phase 1 ou 2 l'évite d'emblée.

| # | Symptôme | Cause | Correctif à prévoir |
|---|---|---|---|
| 1 | assert `thumb_supported` | hwcap vide sur Vita | caractéristiques Cortex-A9 en dur dans `mono_hwcap_arch_init` |
| 2 | `g_assert(staddr)` | bornes de pile des threads inconnues | `sceKernelGetThreadInfo` |
| 3 | chemins coupés sur `ux0:` | `:` utilisé comme séparateur | D8 |
| 4 | I/O de la BCL en échec | System.Native manquant | phase 2 |
| 5 | fd 1 et 2 perdus | stdio sans sortie | stdout/stderr écrits dans un fichier (`__wrap_write`) |
| 6 | crash dans le thread pool | `getrusage` → EINVAL | shim qui renvoie des zéros |
| 7 | abort pendant un GC complet | pas de `pthread_kill` | suspension coopérative, branche absente gérée |
| 8 | threads jamais suspendus | pas de signaux asynchrones | suspension coopérative uniquement |
| 9 | `Join` / `lock` bloqués, busy-spin | timeouts `pthread_cond` de Vita calculés en temps réel, Mono passe du MONOTONIC | convertir en deadline temps réel dans le shim |
| 10 | GC majeur bloqué | sweep concurrent confié à un worker qui ne démarre jamais | `MONO_GC_PARAMS=no-concurrent-sweep` |
| 11 | heap corrompu après un GC majeur | `munmap` partiel qui libère tout le bloc | free-list de sous-intervalles |
| 12 | `Sharing violation` | `fcntl(F_SETLK)` → EINVAL | lock simulé (une seule app) |
| 13 | double préfixe `app0:/` | `ux0:` vu comme relatif par le code managé | normalisation des chemins dans le shim libc |
| 14 | tous les fichiers « identiques » | `st_ino` constant | inode synthétisé par hash du chemin normalisé |
| 15 | boucle infinie dans `GetFiles` | `ReadDirR` doit renvoyer -1 en fin | respecter le contrat de System.Native |
| 16 | `readdir` de newlib sans fin | bug newlib | `sceIoDopen` / `Dread` / `Dclose` directs |
| 17 | abort en fetch d'instruction | mémoire non exécutable | option A |
| 18 | code généré obsolète | icache non synchronisée | `sceKernelSyncVMDomain` |
| 19 | assert `lock-free-alloc.c` | mémoire VM rendue non alignée | découpe alignée sur la page |

Problèmes connus et non résolus chez eux, à surveiller : `GC.Collect` qui peut bloquer quand un worker du thread pool est vivant, pertes rares de compteurs `Interlocked` au premier pic de contention, et `Math.Round(2.5)` faux (peut-être propre à Vita3K).

**Attention :** au 20/12/2026, vita-mono-port **n'a pas encore validé sa batterie sur console**. Ses correctifs sont des pistes sérieuses, pas des preuves.

## 4. Structure du repo

**Décision à prendre en premier (phase 0, étape 0) :** aujourd'hui, `MsieurPafi/PKForge-vita` contient une copie de PKForge 3.2.4, pas la structure du probe. Recommandation : le repo `pkforge-vita` ne contient **que** le probe, et PKForge y entre en sous-module dans `external/PKForge`. PKHeX et ALM sont pris via ce sous-module, aux commits épinglés par PKForge. La copie actuelle de PKForge est déplacée sur une branche d'archive.

```
pkforge-vita/
  CLAUDE.md
  docs/
    PLAN.md            ← ce fichier
    DECISIONS.md       décision, alternatives, raison
    PROGRESS.md        journal daté (commit, run, résultat, log)
    PHASE0.md          résultats de la reconnaissance
    UI_STUDY.md        piste UI : Skia, inventaire MAUI, estimations
    PROBE_REPORT.md    chiffres finaux + verdict
  external/
    dotnet/            VMR dotnet/dotnet au commit du runtime pack (sparse : src/runtime)
    PKForge/           sous-module, qui amène PKForge-PKHeX et PKHeX-Plugins
    skia/              (piste UI) mono/skia au commit de SkiaSharp 3.116.1
  patches/
    runtime/0001-*.patch …   patchs numérotés, appliqués sur un checkout propre
    skia/0001-*.patch …
  native/
    vita-shim/         compléments POSIX manquants (voir §3.1)
    system-native/     glue de build + pal_config.h écrit à la main + stubs
  host/
    main.c             embedding Mono, logs, mesures
    CMakeLists.txt     VitaSDK (vita_create_self / vita_create_vpk), titre PKFP00001
  managed/
    Hello/             G1
    Battery/           G2
    PkProbe/           G3, G4, G5
    SkiaProbe/         U1
  tools/
    fetch.sh           nupkg, commit, external/
    build-runtime.sh   patchs + build Mono (CMake direct)
    build-runtime-dev.sh  même config sur la machine de dev (G0)
    run-dev.sh         G0 : prépare le dossier d'app et lance pkprobe
    gen-pinvoke-table.sh  table P/Invoke statique (D4)
    ListPinvokes/      phase 0 : P/Invoke du pack par bibliothèque
    build-host.sh      eboot + VPK
    deploy.sh          lib/*.dll + VPK via vitacompanion, relance l'app
    udplog.sh          logs UDP
    coredump.sh        récupère et analyse les .psp2dmp (vita-parse-core)
  saves/               gitignored : saves fournies par Côme
```

Licence : GPL-3.0-or-later (PKHeX.Core, PKForge).

## 5. Phases

Deux pistes en parallèle : **runtime** (phases 0 à 5) et **UI** (phase 6, qui démarre après la phase 0 et ne bloque pas la piste runtime).

### Phase 0 — Reconnaissance (aucun build Vita)

0. Trancher la structure du repo (§4) et la consigner.
1. Télécharger `Microsoft.NETCore.App.Runtime.Mono.android-arm` (dernier 10.0.x), l'extraire, lister les assemblies et `native/`, et lire le commit dans le `.nuspec`.
2. **Lister tous les P/Invoke du pack** (`DllImport` / `LibraryImport`) par lib native. Repérer ceux qui visent des libs Android (`liblog`, `libandroid`, crypto Android) et ceux dont CoreLib a besoin au démarrage.
3. Cloner `dotnet/dotnet` à ce commit dans `external/dotnet` (sparse sur `src/runtime`).
4. Lire `src/mono/CMakeLists.txt` et `mono.proj`, lister les options par cible, et écrire une config « vita » à partir de **wasi** (pas de signaux, pas de `dlopen`, statique) et **android-arm** (arm32, libc non glibc).
5. Extraire la séquence d'init des hôtes de référence (`wasi/runtime/driver.c`, `AppleAppBuilder/Templates/runtime.m`, `AndroidAppBuilder/Templates/monodroid.c`). **Confirmer chaque nom dans les headers du commit épinglé.**
6. Confirmer l'option A (§3) en lisant `mini/` (interpréteur, trampolines), et la consigner.
7. Passer la checklist §3.1 : pour chaque bug, dire s'il existe au commit épinglé et où le corriger.
8. Récupérer PKForge-PKHeX au commit épinglé, le compiler en `net10.0` sur la machine de dev, et noter les API exactes : détection de save, boîtes, noms français, écriture, `LegalityAnalysis`. Noter les ressources embarquées et leur taille.
9. Choisir **le service PKForge** qu'appellera G5 (par exemple la lecture de boîtes via `SaveSessionService`, ou un résumé de légalité via l'Engine) et noter ses dépendances.

**Livrables :** `docs/PHASE0.md` et `docs/DECISIONS.md`. Aucun code Vita.

### Phase 0b — G0 sur la machine de dev

- Builder Mono au même commit, avec la config vita (mêmes options CMake, mêmes composants, suspension coopérative, P/Invoke statique), pour la machine de dev (Linux x64 ou macOS arm64).
- `host/main.c` sert aux deux cibles, avec quelques `#ifdef __vita__`. En G0, l'hôte interdit `dlopen` et remplace les handlers de signaux de Mono par un garde qui quitte bruyamment.
- Lancer Hello et la batterie. Tout ce qui casse ici est un bug de config, pas un bug Vita, et se débogue avec lldb.

**Gate G0.** Ce n'est pas une validation Vita : ça ne remplace jamais un run console.

### Phase 1 — Mono pour `arm-vita-eabi`

- Fichier de toolchain CMake (VitaSDK, thumbv7, hard-float, newlib).
- Patchs dans `patches/runtime/`, en partant de la checklist §3.1. Zones :
  - `mono/utils` : mmap remplacé par des blocs Vita ou `memalign`, mémoire exécutable (option A), pthread de VitaSDK, suspension coopérative, `mono-dl` statique, temps, proclib, hwcap, taille de page, bornes de pile ;
  - `eglib` : environnement, home et tmp, chemins ;
  - `mini` : null checks explicites, pas de handlers de signaux, crash reporter coupé (D9) ;
  - sgen en mode coopératif, sweep non concurrent.
- Composants : garder interpréteur, JIT et marshaling (ilgen). Couper debugger, EventPipe et hot reload.
- **Outillage de crash :** `tools/coredump.sh` récupère les `.psp2dmp` de `ux0:data/` et les analyse avec vita-parse-core. stdout et stderr écrits dans `ux0:data/pkprobe/trace.log`.

**Livrable :** les libs statiques Mono, liées dans un eboot vide qui démarre sur Vita3K.

### Phase 2 — System.Native et libs natives

- Compiler `src/native/libs/System.Native/*.c` pour la Vita, avec un `pal_config.h` écrit à la main.
- Méthode : lier l'eboot, collecter les `SystemNative_*` non résolus, puis implémenter ou stubber chacun. Un stub renvoie `-1` avec `errno = ENOSYS` et **logue une fois**.
- Prioritaires : I/O fichiers (avec les points 12 à 16 de §3.1), horloges, environnement, `sysconf`, `LowLevelMonitor_*`, octets aléatoires via `sceKernelGetRandomNumber`.
- Shim de normalisation des chemins (D8).
- Résolution P/Invoke statique : table générée comme pour WASI, ou hook de résolution, selon la phase 0.
- System.Globalization.Native non liée, et on vérifie qu'aucun appel n'est fait.

**Livrable :** un eboot lié sans aucun symbole manquant.

### Phase 3 — Hôte, G1a et G1b

`host/main.c` :
- Heap newlib de 192 Mo pour commencer (on ajuste avec les mesures de G1b).
- Mono démarré dans un pthread dédié à grosse pile (8 Mo ou plus).
- Propriétés runtime : `TRUSTED_PLATFORM_ASSEMBLIES`, `APP_PATHS` (chemins relatifs, D8), `System.Globalization.Invariant=true`.
- `MONO_GC_PARAMS=no-concurrent-sweep`.
- Internal calls : `PkProbe.Native::Log(string)` et mémoire libre système.
- En fin d'exécution, attendre une touche avant de quitter.
- Assemblies dans `ux0:data/pkprobe/lib/`, hors du VPK, pour itérer sans réinstaller.

`managed/Hello` : un `Main` vide pour G1a, puis le Hello complet pour G1b.

**Gates G1a et G1b :** sur Vita3K (vérifier qu'il gère la mémoire VM de l'option A), puis sur console.

### Phase 4 — Batterie (G2)

`managed/Battery` exécute tous les tests du §6 en un seul lancement. Pour qu'un crash ne masque pas la suite :
- chaque résultat est écrit et flushé dans `ux0:data/pkprobe/battery.txt` dès qu'il est connu ;
- un fichier `run.txt` permet de choisir les tests à lancer, ou de reprendre après le dernier test terminé ;
- les tests de thread pool passent en dernier (problème connu de `GC.Collect`, §3.1).

### Phase 5 — PKHeX et cœur PKForge (G3, G4, G5)

`managed/PkProbe` (référence PKHeX.Core, puis Domain, Infrastructure et Engine) :
1. Lit `ux0:data/pkprobe/saves/emerald.sav`, **produite par mGBA sur la Vita**, et détecte le type de save. Une deuxième save venant d'un autre émulateur Vita (RetroArch, par exemple) est un bonus.
2. Dumpe la boîte 1 : emplacement, espèce en français, niveau, PID.
3. Round-trip dans `emerald.out.sav` (**jamais par-dessus l'original**), puis comparaison octet par octet.
4. `LegalityAnalysis` sur la boîte 1, avec le verdict logué.
5. Mesures de §1.1, écrites dans `ux0:data/pkprobe/report.json`.
6. G5 : charge le cœur PKForge et appelle le service choisi en phase 0.

**Oracle :** le même `PkProbe` sur la machine de dev (CoreCLR). La Vita doit donner exactement les mêmes espèces, PID et verdicts.

### Phase 6 — Piste UI (en parallèle, après la phase 0)

**Objectif :** estimer en jours de travail les deux options, avec des preuves.

**6.1 — Étude Skia (sans build).**
- Identifier le commit de `mono/skia` utilisé par SkiaSharp 3.116.1 et sa version de Skia (m116).
- Regarder si Skia a déjà été porté sur Vita ou sur newlib, et ce que ça a demandé.
- Vérifier les compilateurs supportés : Skia vise officiellement clang, et VitaSDK utilise GCC.
- Lister le minimum à builder : backend raster CPU seul, sans GPU, sans PDF ni SVG ; FreeType et HarfBuzz pour le texte, libpng et libjpeg pour les images.

**6.2 — Build de `libSkiaSharp` raster-only pour `arm-vita-eabi`.**
Patchs dans `patches/skia/`. Timebox stricte : 3 approches réellement différentes au maximum (GCC direct, clang de VitaSDK si disponible, sous-ensemble réduit de Skia).

**6.3 — U1 : SkiaProbe.**
Un petit hôte qui peint, via SkiaSharp managé sur le Mono de la piste runtime, une vraie vue de `PKForge.Chrome` (une boîte PC par exemple) dans un buffer 960×544, affiché comme texture (vita2d ou SDL2).
- Mesures : images par seconde, temps de la première peinture (polices et sprites à froid), mémoire.
- Repère confortable : ≥ 30 i/s sur une vue statique, ≥ 20 i/s pendant une animation.
- Si U1 passe avant G3, la piste UI ne bloque rien ; si la piste runtime échoue, U1 s'arrête aussi.

**6.4 — Inventaire du re-hosting de `PKForge.App`.**
Classer chaque page et vue selon ce qu'elle utilise :
- Skia pur (repris tel quel) ;
- mise en page MAUI simple (`Grid`, stacks, `Label`) ;
- contrôles MAUI interactifs (`Entry`, `Picker`, `CollectionView`, `ScrollView`) ;
- services plateforme (`Preferences`, `FileSystem`, `MainThread`, `Dispatcher`, code Android).

Puis estimer trois options :
- **R1 — Couche de compatibilité :** une mini-implémentation des types MAUI utilisés (layouts, `Label`, quelques contrôles, services) au-dessus de Skia. Les vues restent presque intactes.
- **R2 — Réécriture de la composition :** les pages sont recomposées directement en Skia avec une petite bibliothèque de layout. Les peintres de `PKForge.Chrome` sont repris tels quels.
- **R3 — UI Vita dédiée :** une UI pensée pour 960×544, les boutons et le tactile, sur l'Engine, avec une partie des peintres de `PKForge.Chrome`.

Pour chacune : estimation en jours, points durs (saisie de texte via l'IME de la Vita, navigation à la manette, défilement, polices), et ce qu'on perd en fonctionnalités. Noter aussi le poids des ressources (~57 Mo) et ce qui doit être réduit ou chargé à la demande.

**Livrable :** `docs/UI_STUDY.md`, et une recommandation entre R1, R2 et R3 intégrée au `PROBE_REPORT.md`.

## 6. Batterie de conformité (G2)

Chaque test logue `PASS`/`FAIL` et sa durée.

- Exceptions : throw/catch sur plusieurs frames, `finally`, filtres `when`, exception dans un constructeur statique.
- Génériques : méthodes virtuelles génériques, génériques sur struct, interfaces covariantes, méthodes statiques abstraites d'interface (vérifier si PKHeX en utilise).
- `Span<T>`, `stackalloc`, `MemoryMarshal.Cast`, `BinaryPrimitives` **sur des offsets non alignés**.
- LINQ, tris, `string.Format`, interpolation, `ToString` des nombres et des enums, `Math.Round` sur les cas limites (2.5, -2.5, `MidpointRounding`).
- `Dictionary`, `HashSet`, `HashCode` (aléatoire natif).
- `DateTime.UtcNow`, `Stopwatch`, `Thread.Sleep`, `Monitor.Wait` avec timeout (bug n°9).
- Fichiers : lecture, écriture, listage, `GetFiles` sur un dossier non vide (bug n°15), deux fichiers ouverts en même temps (bugs 12 et 14), dans `ux0:data/pkprobe/`.
- `Assembly.GetManifestResourceStream` (données embarquées de PKHeX).
- Threads : `Task.Run`, `lock`, `Interlocked` sous forte contention (2 000 incréments sur 4 threads, plusieurs tours), `Parallel.For` sur 4 éléments, finalizer.
- GC : 50 000 objets, `GC.Collect` mineur et majeur, finalizer exécuté, churn de 100 Mo sans dépasser le budget.
- Réflexion : `typeof(T).GetProperties()`, `Activator.CreateInstance`, et un appel de méthode par réflexion (ALM en fait beaucoup).
- `System.Text.Json` : sérialisation et désérialisation d'un petit objet (PKForge stocke ses préférences et sa Bank en JSON).
- *(Optionnel, non bloquant)* `Console.WriteLine`, `GZipStream` (demande `System.IO.Compression.Native`).

## 7. Boucle d'itération et timebox

- **Machine de dev (G0)** pour les bugs de config et de logique, avec gdb ou lldb (`tools/run-dev.sh`).
- **Vita3K** pour le gros des itérations Vita.
- **Console** pour la validation, firmware 3.65, homebrews « unsafe » activés, vitacompanion installé.
  - Déploiement et relance via vitacompanion (`tools/deploy.sh`).
  - Logs en UDP (`tools/udplog.sh`), et `trace.log` récupéré après chaque run.
  - Après un crash : `tools/coredump.sh` sur le `.psp2dmp`.
- Un run console regroupe un maximum de tests. Avant chaque run, préparer pour Côme une checklist courte : quoi déployer, quoi lancer, ce qu'on doit voir, ce qui signalerait un échec.
- Tout passage de gate est validé sur console et consigné dans `PROGRESS.md` : date, commit, extrait de log.

**Timebox :**
- par étape : 3 approches réellement différentes, puis point d'étape écrit et question à Côme ;
- **globale, piste runtime :** si G1a n'est pas atteint sur console après **8 runs console**, ou après la durée que Côme fixera au démarrage, on s'arrête pour réévaluer (option C, ou abandon) ;
- **globale, piste UI :** si `libSkiaSharp` ne se lie pas après 3 approches, on passe directement à l'estimation de R3, sans Skia natif complet.

## 8. Risques et plans B

| Risque | Signal | Réponse |
|---|---|---|
| L'interpréteur demande des trampolines générés | Crash au premier appel natif ↔ managé | Option A, déjà prévue |
| Bug déjà connu de vita-mono-port | Symptôme de la checklist §3.1 | Appliquer le correctif listé |
| CoreLib appelle une fonction native non portable à l'init | Stub ENOSYS logué au démarrage | Implémenter, ou contourner via une propriété runtime |
| Code Android dans le pack (D2) | P/Invoke vers `liblog`, `libandroid` ou la crypto Android | Stubber pour le probe ; pour la suite, rebuild ciblé en `TargetOS=linux` |
| Fautes d'alignement (LDRD/LDM non alignés) | Data abort dans du code natif | Flags du compilateur + patch ciblé |
| Pile insuffisante | Crash aléatoire en profondeur d'appel | Thread dédié avec une pile plus grosse |
| Décalage CoreLib / runtime | Icall introuvable au démarrage | Revérifier commit et version du pack |
| RAM | Mémoire à vide élevée en G1b, ou pic au-dessus de ~200 Mo | Mesurer tôt ; ILLink sur les assemblies ; chargement à la demande des ressources |
| ALM trop lourd (G5) | Chargement lent ou pic mémoire | Charger ALM à la demande, ou le sortir du cœur Vita |
| Interpréteur trop lent (G4) | Analyse chaude ≫ 1 s par Pokémon | Pas un échec : JIT (option A) ou AOT (option C) |
| Skia impossible à builder | Échec après 3 approches | Estimer R3 avec un rendu plus simple (vita2d) |
| Skia trop lent | U1 < 20 i/s | Peinture incrémentale, cache de calques, ou R3 |
| Enlisement | Une phase tourne en rond | Timebox (§7) |

## 9. Après le probe (pour mémoire, pas maintenant)

1. Choisir interpréteur, JIT ou AOT d'après G4.
2. Choisir R1, R2 ou R3 d'après `UI_STUDY.md`.
3. Hôte définitif (SDL2 ou vita2d) : fenêtre, manette, tactile, IME, sons. À caler sur l'abstraction plateforme que PKForge introduira pour Windows et Linux.
4. Chemins de saves des émulateurs Vita (mGBA, RetroArch, NooDS) dans `EmulatorSaveHeuristics` / le Pkforge folder.
5. Crypto des saves Gen 6+ : seulement si un vrai besoin apparaît sur Vita. Les saves viendront surtout d'émulateurs GB, GBA et DS (Gen 1 à 5). Le cas échéant : rebuild de `System.Security.Cryptography` hors Android, ou implémentations managées.
6. Exécution d'ALM : mesurée à part (réflexion, CPU).

7. Leviers Skia non mesurés en U1 : surface `BGRA` (format natif de Skia, `SK_R32_SHIFT=16`), pipeline `lowp`, Ganesh sur vitaGL. Skia comme rastériseur de calques pour une UI composée au GPU (R3).
8. Brancher l'accueil de PKForge (`HomePage`) : choisir une save, Poképark, Bank. L'hôte ouvre aujourd'hui `BoxBrowserPage` avec une save fixée. Demandé par Côme le 23/12/2026, à faire après la vitesse. Un seul écran : le second de PKForge vise les consoles à deux écrans.

## 10. Références

- Runtime pack : `Microsoft.NETCore.App.Runtime.Mono.android-arm` 10.0.x (NuGet). Commit dans le `.nuspec`, code dans `dotnet/dotnet` sous `src/runtime/`.
- `Duro02/vita-mono-port` (MIT) : Mono 6.12 sur Vita. Voir `docs/PROGRESS.md` pour les 19 bugs et la méthode d'analyse des `.psp2dmp`. Pas encore validé sur console au 20/12/2026.
- PKForge (`sofianeelhor/PKForge`, GPL-3), fork PKHeX `sofianeelhor/PKForge-PKHeX`, ALM `santacrab2/PKHeX-Plugins`.
- SkiaSharp 3.116.1 et `mono/skia`.
- VitaSDK, Vita3K, vitacompanion, VitaShell, vita-parse-core, mGBA Vita.
- [.NET MAUI passe à CoreCLR en .NET 11](https://devblogs.microsoft.com/dotnet/dotnet-maui-moves-to-coreclr-in-dotnet-11/).
