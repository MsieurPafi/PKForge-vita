# Rapport du probe PKForge → PS Vita

21/12/2026. Console PCH-1000, firmware 3.65, HENkaku. Mono de .NET 10.0.16 (`dotnet/dotnet@70751fcf`), interpréteur. Le détail est dans `PROGRESS.md` (runs 1 à 13).

## Verdict

- **Runtime : GO.** Tous les gates passent sur la console : G1a, G1b, G2 (39/39), G3, G4 et G5. PKHeX.Core et le cœur de PKForge (`Domain`, `Infrastructure`, `Engine`, avec ALM chargé) tournent sur la Vita et donnent les mêmes résultats que CoreCLR.
- **Condition : l'AOT.** L'interpréteur suffit pour prouver que tout marche, pas pour une application : les démarrages à froid prennent 3 à 4 minutes.
- **UI : R3**, une UI Vita dédiée dessinée au GPU. La reprise de l'UI de PKForge sur Skia (R1, R2) est écartée par U1 : le rendu plein écran de Skia au CPU plafonne sous 4 i/s, même en C pur.

## Gates

| Gate | Résultat console | Run |
|---|---|---|
| G1a — runtime vivant | OK (`mono_jit_init_version` en 1,2 s au run 13) | 8, 13 |
| G1b — Hello | OK | 8, 13 |
| G2 — batterie | 39/39 en 74 s | 9 |
| G3 — PKHeX | OK : save mGBA Vita détectée, round-trip identique à l'octet près | 10 |
| G4 — mesures | voir ci-dessous | 10 |
| G5 — cœur PKForge | OK : `SaveEngine.Open`, resérialisation identique, légalité | 10 |
| U1 — Skia | **LENT** : 1,0 i/s à 444 MHz (repères 30 et 20) | 11 à 13 |

## G4 (interpréteur, 333 MHz)

| Mesure | Vita | CoreCLR (Mac) |
|---|---|---|
| Init jusqu'à `Main` | 5,2 s | — |
| Détection de la save | 1,5 s | 27 ms |
| Première `LegalityAnalysis` (à froid) | 225 s | 82 ms |
| `LegalityAnalysis` à chaud | 0,90 s par Pokémon | 0,2 ms |
| `SaveEngine.Open` | 175 s | 84 ms |
| Mémoire en fin | GC 23 Mo, processus 80 Mo | GC 47 Mo, 102 Mo |

Repères de `PLAN.md` §1.1 : init < 15 s et pic < 200 Mo tenus ; analyse à chaud < 1 s, tout juste. Le JIT complet plante encore en G0 (SIGSEGV dans du code généré) : il n'a pas été mesuré sur la console.

**Suite :** l'AOT (option C) est la voie à prendre. Mesurée seule, la fréquence de 444 MHz ne donne que 1,33×.

## U1 (Skia)

`libSkiaSharp` (Skia m116, raster seul) compile pour la Vita avec clang et NEON, sans patch de Skia (D23). SkiaProbe peint une vraie vue de `PKForge.Chrome` (vue d'ensemble des boîtes, 12 boîtes, 360 icônes), et l'image est identique à celle de G0.

| | 444 MHz |
|---|---|
| SkiaProbe, statique | 1,0 i/s (1 033 ms par image) |
| SkiaProbe, défilement | 1,1 i/s (925 ms) |
| C pur : dégradé plein écran | 70 ms |
| C pur : image plein écran bilinéaire | 167 ms |
| C pur : 360 icônes | 120 ms |
| C pur : 30 lignes de texte | 27 ms |
| Affichage par vita2d | 9 ms |

Le plafond est natif : le CPU de la Vita ne peut pas repeindre un écran de PKForge au-dessus de 4 i/s, quoi qu'on fasse côté managé.

## Recommandation

1. **Runtime :** garder Mono de .NET 10, et lancer en premier le chantier AOT (option C). Il conditionne tout le reste.
2. **UI : R3.** Une UI en 960×544, à la manette, sur `PKForge.Engine`, dessinée avec vita2d ou GXM. Skia sert seulement à rastériser une fois des éléments complexes. Estimation : base commune 8 à 12 jours, plus 23 à 35 jours pour R3 (`UI_STUDY.md` §3). On perd ce qui n'est pas dans le cœur (Poképark, succès, musée…).
3. **Repli si Côme tient à l'UI d'origine :** un compositeur à calques sous R1 (peinture incrémentale, textures, composition au GPU). C'est un chantier de moteur de rendu à risque, d'au moins 15 à 25 jours de plus que R1.

## Ouvert

- JIT complet : SIGSEGV en G0, non résolu.
- `tools/coredump.sh` n'est pas écrit : les dumps ont été comptés par FTP.
- Leviers Skia non mesurés (`PLAN.md` §9).
