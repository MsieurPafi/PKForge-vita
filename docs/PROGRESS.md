# Journal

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
