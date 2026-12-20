# Journal

## 20/12/2026 (soir) — Vraie save Émeraude en G0 : G3 et G5 passent hors console

**Save :** `saves/emerald.sav` (gitignorée), fournie par Côme. Save publique de 2005 : dresseur EMERALD, un Arcko dans l'équipe, sauvegardée après le sauvetage du Prof. Seko. 131 072 octets, SHA-256 `61c0ee55…3190`. Ce n'est pas une save produite par mGBA sur Vita : il en faudra une pour la console.

**Ajouté à PkProbe :**
- dump de l'équipe en plus de la boîte 1 (la boîte 1 de cette save est vide) ;
- écriture avec modification : le premier Pokémon de l'équipe est copié en boîte 1, slot 30, la save est écrite dans `*.edit.out.sav`, relue et vérifiée ;
- G5 : `SaveEngine.Open`, `OpenSession(…).Serialize()`, puis `SaveEngine.Open` sur la save éditée (D13).

**Résultats G0** (Linux x64, Mono, interpréteur) :

```
[     96.0] save : SAV3E, E, OT EMERALD, 131072 octets, detectee en 28.8 ms
[    193.4]   equipe 1 : Arcko        niv.   5  PID 6CCBFD84  OT EMERALD
[    205.7] round-trip : identique a l'octet pres (131072 octets)
[    208.0] edition : Arcko copie en boite 1 slot 30, relu a l'identique
[    894.4]   legalite equipe 1 : legal en 685.8 ms
[   1355.1] PKForge : SaveEngine.Open -> Gen3, Gen 3, 420 slots, 0 occupes, en 458.3 ms
[   1375.6] PKForge : session.Serialize identique a l'original en 20.3 ms
[   1395.2] PKForge : save editee, boite 1 slot 30 = Arcko, legal
[   1565.6] memoire : GC 28 Mo, processus 74 Mo
[   1565.6] G5: OK
[   1565.6] G3: OK
```

- Oracle CoreCLR : mêmes lignes (hors durées et chemins), et `emerald.out.sav` et `emerald.edit.out.sav` **identiques à l'octet près** entre Mono et CoreCLR.
- La save d'origine n'est jamais modifiée (vérifié avec `cmp`).
- `SaveEngine.Open` coûte 458 ms sous Mono contre 77 ms sous CoreCLR.

## 20/12/2026 (suite) — Fin de la phase 0

**Fait :**
- Étape 6 : l'option A est obligatoire. En `INTERP_ONLY`, la batterie déclenche 19 compilations JIT (wrappers `interp_in`) et environ 400 trampolines. Mesure reproductible : `tools/codegen-count.gdb`.
- Étape 7 : checklist des 19 bugs vérifiée au commit épinglé. Présents : 1, 2, 6, 7, 9, 12, 17 à 19. Corrigé en amont : 15. Plan de correctifs dans `PHASE0.md`.
- Étape 8 : `tools/fetch.sh` clone PKForge @ `8014a25` et ses sous-modules (PKHeX `f220aee`, ALM `8e80759`). API PKHeX confirmées.
- `managed/PkProbe` (G3 et G4) écrit dès maintenant. En G0, il tourne sous Mono sur 30 Pokémon générés et donne **exactement** les mêmes espèces, PID et verdicts que CoreCLR.
- Étape 9 : G5 passera par `SaveEngine` (D13).

**Résultats G0, PkProbe `--pk3`** (Linux x64, interpréteur) :

```
[     59.7] PkProbe : debut (mono), memoire 16 Mo
[    904.1] legalite : 30/30 legaux, premier 677.5 ms, moyenne a chaud 0.6 ms
[   1134.8] memoire : GC 22 Mo, processus 58 Mo ; rapport dans report.json
[   1134.8] P/Invoke : 20 symboles resolus statiquement, 0 refuses
```

CoreCLR sur les mêmes Pokémon : premier 111 ms, moyenne à chaud 0,1 ms.

**Ouvert :**
- Il faut une vraie save Émeraude (idéalement de mGBA sur la Vita) pour tester la détection, le round-trip et G5. Une save Gen 3 vierge de PKHeX ne peut pas être écrite.
- Le test `files.two-open` devra être adapté pour la Vita (bug n°12 : pas de verrou de fichier).
- Toujours rien sur Vita3K ni sur console.

## 20/12/2026 — Phase 0 (partielle) et G0 sur Linux x64

**Fait :**
- Repo restructuré pour ne contenir que le probe (D12).
- `tools/fetch.sh` : packs 10.0.16 `android-arm`, `android-x64`, `android-arm64`, même commit `70751fcf` ; checkout sparse du VMR.
- `tools/build-runtime-dev.sh` : Mono et System.Native avec la config Vita (coop, statique, composants stubs, sans SIMD, sans agent de debug, sans EventPipe, sans GC concurrent). 40 s sur 4 cœurs.
- `host/` : hôte d'embedding `pkprobe` partagé G0 / Vita, table P/Invoke statique, garde `dlopen`, garde de signaux.
- `managed/Hello` (G1) et `managed/Battery` (G2, 39 tests).
- `tools/ListPinvokes` : P/Invoke du pack par bibliothèque.
- Résultats et découvertes : `PHASE0.md`. Décisions D1 à D12 : `DECISIONS.md`.

**Résultats G0** (Linux x64, clang 18, BCL `android-x64`, interpréteur, garde de signaux actif, `dlopen` interdit) :

```
[      0.3] monovm_initialize -> 0
[     17.0] G1a: mono_jit_init_version ok en 16.5 ms
[     54.0] G1b: OK
...
[    812.9] Battery : 39 PASS, 0 FAIL
[    813.8] memoire en fin : GC 8 Mo, processus 40 Mo
[    813.8] G2: OK
[    815.0] P/Invoke : 37 symboles resolus statiquement, 0 refuses
```

- Batterie stable sur 6 lancements consécutifs.
- Auto-test du garde de signaux (`tools/run-dev.sh Battery selftest.signal-guard`) : l'hôte quitte bien avec « FATAL signal 11 ».

**Corrigé en cours de route :**
- sgen s'arrêtait à l'init → D10.
- premier `Exception.StackTrace` en NRE → D11.

**Pas fait / ouvert :**
- G0 sur Mac arm64 : `tools/build-runtime-dev.sh` et `host/CMakeLists.txt` le prévoient (`-force_load`), mais **rien n'a été testé sur macOS**. Le garde `dlopen` y est inactif.
- JIT complet (`PKPROBE_JIT=1`) : SIGSEGV dans du code généré (`PHASE0.md`, découverte 6).
- Phase 0, étapes 6 à 9.
- Rien n'a tourné sur Vita3K ni sur console : G0 ne valide aucun gate Vita.

**Reproduire :**

```
sudo apt-get install dotnet-sdk-10.0 cmake ninja-build clang libicu-dev libssl-dev libkrb5-dev   # Ubuntu 24.04
tools/fetch.sh
tools/build-runtime-dev.sh
cmake -S host -B build/dev/host -G Ninja && ninja -C build/dev/host
tools/run-dev.sh Hello
tools/run-dev.sh Battery
```
