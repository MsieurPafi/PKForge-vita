# pkforge-vita — consignes pour Claude Code

## Mission

Le but final est PKForge sur PS Vita, avec son UI si c'est raisonnable. On commence par un **probe** à deux pistes (voir `docs/PLAN.md`) :

- **piste runtime** : le Mono de .NET 10 (celui de dotnet/runtime) exécute-t-il PKHeX.Core et le cœur de PKForge sur une vraie Vita ?
- **piste UI** : Skia tourne-t-il sur la Vita, et combien coûte le re-hosting de l'UI de PKForge, comparé à une UI dédiée ?

Ce n'est pas encore le port : pas d'UI réelle, pas de MAUI.

**Avant toute action, lis `docs/PLAN.md` en entier.** La phase en cours et l'historique sont dans `docs/PROGRESS.md`. Les choix déjà faits sont dans `docs/DECISIONS.md`.

## Environnement

- Machine hôte : macOS ou Linux, VitaSDK installé (`$VITASDK`), SDK .NET 10.
- Cible : `arm-vita-eabi` (thumbv7, hard-float, newlib), console PCH-1000 en firmware 3.65 sous HENkaku, homebrews « unsafe » activés, vitacompanion installé.
- Le build de Mono passe par **le CMake de Mono piloté directement** avec la toolchain VitaSDK. `build.sh` de dotnet/runtime ne connaît pas la Vita.

## Règles

1. **La console est la vérité.** La machine de dev (G0) et Vita3K servent à itérer vite, ils ne valident rien. Un gate n'est validé qu'avec un log console consigné dans `PROGRESS.md`.
2. **Les runs console coûtent cher.** Regroupe un maximum de tests par lancement. Avant chaque run, prépare pour Côme :
   - ce qu'il faut déployer et lancer ;
   - ce qu'on doit voir dans les logs ;
   - ce qui signalerait un échec.
3. **Versions figées.**
   - Le runtime est au commit exact du runtime pack `Microsoft.NETCore.App.Runtime.Mono.android-arm` choisi. CoreLib et runtime natif doivent impérativement venir du même commit.
   - PKHeX est le fork `sofianeelhor/PKForge-PKHeX`, et ALM est `santacrab2/PKHeX-Plugins`, tous deux au commit épinglé par le sous-module PKForge (`external/PKForge`). Jamais `kwsch/PKHeX`.
   - Aucune mise à jour sans une entrée dans `DECISIONS.md`.
4. **Jamais de modification directe dans `external/`.** Chaque changement devient un patch numéroté dans `patches/runtime/`, `patches/skia/` ou `patches/pkforge/` (`git format-patch`), et les scripts de build les appliquent sur un checkout propre.
5. **Avant de patcher le runtime**, cherche comment les cibles wasi, android et ios règlent le même problème dans le code de dotnet/runtime, puis regarde `Duro02/vita-mono-port` et la checklist de `PLAN.md` §3.1. Réutilise avant d'inventer. Attention : vita-mono-port n'a pas encore validé sa batterie sur console, ses correctifs sont des pistes, pas des preuves.
6. **Stubs bruyants.** Une fonction native non implémentée retourne une erreur (`-1` / `ENOSYS`) et logue une fois son nom. Jamais de no-op silencieux.
7. **Confirme les noms d'API** (embedding Mono, PKHeX) dans les sources du commit épinglé avant de les utiliser. Le plan donne des noms indicatifs, ils ont pu évoluer.
8. **Pas de dérive de périmètre** : pas d'UI réelle, d'AOT complet, de crypto, d'exécution d'ALM (le charger pour G5 suffit), de compression ni de réseau applicatif. Skia n'entre que par la piste UI (phase 6). Note les idées dans `PLAN.md` §9 et passe à la suite.
9. **Les saves de Côme sont sacrées.** `saves/` est gitignored. Ne jamais écrire par-dessus une save : écrire dans `*.out.sav` puis comparer.
10. **Timebox.** Si une étape bloque après 3 approches réellement différentes, arrête-toi. Rédige un point d'étape dans `PROGRESS.md` : ce qui a été tenté, ce qu'on a observé, les hypothèses restantes. Puis demande à Côme. Respecte aussi les timebox globales de `PLAN.md` §7.
11. **Crashs : lire le dump avant de deviner.** Après un crash console, récupère le `.psp2dmp` et analyse-le (`tools/coredump.sh`) avant toute hypothèse. Le crash reporter de Mono reste désactivé.
12. **Pas de `Console` côté managé** pour les logs : les assemblies du pack android l'envoient vers logcat. Utilise l'internal call de log.

## Journal

- `docs/PROGRESS.md` : une entrée datée par session, avec le commit, ce qui a été fait, les résultats (Vita3K ou console) et un extrait de log pertinent.
- `docs/DECISIONS.md` : pour chaque décision, le contexte, les options envisagées, le choix et sa raison.
- `docs/PHASE0.md` : les résultats bruts de la reconnaissance.
- `docs/UI_STUDY.md` : la piste UI (Skia, inventaire MAUI, estimations R1, R2, R3).
- `docs/PROBE_REPORT.md` : à la fin, les chiffres de G4, G5 et U1, le verdict go / no-go et la recommandation UI.

## Scripts attendus

Ils sont à créer au fil des phases 0 et 1. Chacun doit être idempotent, échouer bruyamment (`set -euo pipefail`) et afficher ce qu'il fait.

- `tools/fetch.sh` — télécharge et extrait le nupkg, lit le commit dans le `.nuspec`, prépare `external/`.
- `tools/fetch-vitasdk.sh` — installe VitaSDK depuis l'image Docker épinglée, si `$VITASDK` n'existe pas déjà (D14).
- `tools/prepare-runtime-src.sh` — copie propre des sources du runtime dans `build/vita/runtime-src`, puis applique `patches/runtime/` avec `git am`.
- `tools/build-runtime.sh` — applique les patchs et builde Mono et System.Native pour la Vita, puis l'eboot vide (`vita/empty`) qui les lie et lance les tests P1 et P2.
- `tools/build-runtime-dev.sh` — builde la même config pour la machine de dev (G0, Linux x64 ou macOS arm64).
- `tools/run-dev.sh` — G0 : prépare le dossier d'app (BCL du pack android de l'arch de dev) et lance `pkprobe`.
- `tools/gen-pinvoke-table.sh` — génère la table P/Invoke statique depuis `libSystem.Native.a` (et les stubs sur la Vita).
- `tools/gen-native-stubs.sh` — stubs bruyants des points d'entrée de System.Native non compilés pour la Vita (réseau).
- `tools/build-host.sh` — builde l'eboot de l'hôte et le VPK (titre `PKFP00001`), et prépare `build/vita/app/` (lib/ et apps).
- `tools/build-aot-cross.sh` — AOT (D26) : `mono-aot-cross` pour la Vita, avec les offsets de `tools/gen-aot-offsets.sh`. Appelé par `AOT=1 tools/build-host.sh`.
- `tools/build-aot.sh` — AOT : compile la BCL et les apps en objets ARM à lier dans l'eboot, avec les profils `managed/<App>/<App>.aotprofile`.
- `tools/g0-arm.sh` — G0-ARM : la config Vita sous `qemu-arm`, en interpréteur, JIT ou AOT, et la capture des profils AOT.
- `tools/pack-dll.sh` — compresse les .dll à envoyer en LZ4 (D28). Appelé par `tools/build-host.sh` ; LZ4 vient de `tools/fetch-lz4.sh`.
- `tools/deploy.sh` — envoie l'eboot et `build/vita/app/` sur la console par vitacompanion, puis lance l'app.
- `tools/udplog.sh` — écoute les logs UDP de la console.
- `tools/fetch-skia.sh` — piste UI : sources de `mono/skia` au commit de SkiaSharp 3.116.1 dans `external/skia`, puis `patches/skia/` (D23).
- `tools/build-skia.sh` — piste UI : `libSkiaSharp` raster en statique, pour la Vita (clang) ou la machine de dev (`DEV=1`). L'hôte le lie s'il existe.
- `tools/compare-oracle.sh` — compare un log de PkProbe sous Mono avec l'oracle CoreCLR.
- `tools/coredump.sh` — récupère les `.psp2dmp` et `trace.log` de la console et analyse les dumps avec vita-parse-core.

## Style

- Le C reste minimal et commenté là où c'est spécifique à la Vita.
- Les commits sont petits, un sujet chacun, avec un message en français.
- En cas de doute entre deux approches, prends la plus simple à vérifier sur console.
