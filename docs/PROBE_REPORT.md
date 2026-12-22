# Rapport du probe PKForge → PS Vita

21/12/2026, complété le 22/12/2026 avec U2. Console PCH-1000, firmware 3.65, HENkaku. Mono de .NET 10.0.16 (`dotnet/dotnet@70751fcf`), interpréteur. Le détail est dans `PROGRESS.md` (runs 1 à 23).

## Verdict

- **Runtime : GO.** Tous les gates passent sur la console : G1a, G1b, G2 (39/39), G3, G4 et G5. PKHeX.Core et le cœur de PKForge (`Domain`, `Infrastructure`, `Engine`, avec ALM chargé) tournent sur la Vita et donnent les mêmes résultats que CoreCLR.
- **Condition : l'AOT.** L'interpréteur suffit pour prouver que tout marche, pas pour une application : les démarrages à froid prennent 3 à 4 minutes.
- **UI : R3**, une UI Vita dédiée dessinée au GPU. La reprise de l'UI de PKForge sur Skia (R1, R2) est écartée par U1 : le rendu plein écran de Skia au CPU plafonne sous 4 i/s, même en C pur.
- **GPU (U2) :** Skia au GPU par PVR_PSP2 marche et va vite (scène en C en 19,5 ms, 51 i/s), tant que les textures ne changent plus après leur premier envoi. La vue de PKForge en C# reste à 0,4 i/s : le pilote attend 1,2 à 2,4 s quand Skia réécrit son atlas de texte, et la peinture managée coûte encore 0,7 à 0,9 s par image sur l'interpréteur.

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
| U2 — Skia au GPU | **LENT** pour la vue C# : 0,4 à 0,5 i/s ; scène en C à 51 i/s | 14 à 23 |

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

## U2 (Skia au GPU, PVR_PSP2)

Ganesh en GLES2 sur PVR_PSP2 v3.9 (D24). Image identique au rendu CPU.

| 444 MHz | GPU | CPU (U1) |
|---|---|---|
| Scène en C (fond, voile, 360 icônes, texte) | 19,5 ms | 414 ms |
| Dégradé plein écran | 2,1 ms | 70 ms |
| Image plein écran bilinéaire | 1,6 ms | 167 ms |
| Vue de PKForge en C# | 0,4 à 0,5 i/s | 1,0 i/s |

- Le pilote prend 73 Mo à l'initialisation : il reste 31 Mo libres.
- Le pilote bloque 2,39 s fixes quand on modifie une texture qui a déjà servi à dessiner. La vue de PKForge fait réécrire à Skia son atlas de texte à chaque image (source non identifiée), d'où la lenteur. Une copie CPU avec envoi complet ramène l'envoi à 115 ms, mais le dessin suivant attend encore 1,2 s.
- Sans ces attentes, la peinture managée (0,7 à 0,9 s par image) limiterait encore la vue à environ 1 i/s sans AOT.

## Recommandation

1. **Runtime :** garder Mono de .NET 10, et lancer en premier le chantier AOT (option C). Il conditionne tout le reste.
2. **UI : R3.** Une UI en 960×544, à la manette, sur `PKForge.Engine`, dessinée au GPU : GLES2 par PVR_PSP2 (U2), ou vita2d/GXM. Skia Ganesh est utilisable si les textures restent fixes (planche d'icônes, atlas de texte rempli au chargement). Skia sert seulement à rastériser une fois des éléments complexes. Estimation : base commune 8 à 12 jours, plus 23 à 35 jours pour R3 (`UI_STUDY.md` §3). On perd ce qui n'est pas dans le cœur (Poképark, succès, musée…).
3. **Repli si Côme tient à l'UI d'origine :** une « R1 tronquée » au GPU, avec les peintres de PKForge sans certains effets. Elle demande l'AOT, et de supprimer ce qui fait réécrire l'atlas de Skia à chaque image. À tester avant de chiffrer : c'est le premier essai à faire si on suit cette voie.

## Ouvert

- JIT complet : SIGSEGV en G0, non résolu.
- `tools/coredump.sh` n'est pas écrit : les dumps ont été comptés par FTP.
- Leviers Skia non mesurés (`PLAN.md` §9).
- U2 : la source du morceau d'atlas ajouté à chaque image dans la vue de PKForge ; le cache de binaires de shaders (24 compilations, 2,6 s à la première image).
