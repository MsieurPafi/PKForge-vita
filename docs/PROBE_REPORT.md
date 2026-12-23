# Rapport du probe PKForge → PS Vita

21/12/2026, complété le 22/12/2026 avec U2 et le JIT (runs 24 à 35). Console PCH-1000, firmware 3.65, HENkaku. Mono de .NET 10.0.16 (`dotnet/dotnet@70751fcf`), interpréteur. Le détail est dans `PROGRESS.md` (runs 1 à 23).

## Verdict

- **Runtime : GO.** Tous les gates passent sur la console : G1a, G1b, G2 (39/39), G3, G4 et G5. PKHeX.Core et le cœur de PKForge (`Domain`, `Infrastructure`, `Engine`, avec ALM chargé) tournent sur la Vita et donnent les mêmes résultats que CoreCLR.
- **Condition : du code natif.** L'interpréteur suffit pour prouver que tout marche, pas pour une application : les démarrages à froid prennent 3 à 4 minutes. Le JIT complet marche maintenant sur la console (runs 33 à 35) et divise ces temps par 10 (18 s à froid, 29 ms par analyse à chaud). Il reste un bug du stop-the-world coopératif avec plusieurs threads (`threadpool.gc`). L'AOT ferait mieux encore à froid.
- **UI, mise à jour après le run 47 : R1 est possible et devient la recommandation.** Un écran complet de l'UI d'origine tourne sur la console : 0,10 s du bouton à l'image, animations à 28 i/s. Limites : la mémoire et les premières ouvertures (`UI_STUDY.md` §4). Le choix revient à Côme. Les points UI ci-dessous sont l'avis d'avant.
- **UI (avis d'avant) : R3**, une UI Vita dédiée dessinée au GPU. La reprise de l'UI de PKForge sur Skia (R1, R2) est écartée par U1 : le rendu plein écran de Skia au CPU plafonne sous 4 i/s, même en C pur.
- **GPU (U2) :** Skia au GPU par PVR_PSP2 marche et va vite (scène en C en 19,5 ms, 51 i/s), tant que les textures ne changent plus après leur premier envoi. La vue de PKForge en C# reste à 0,4 i/s : le pilote attend 1,2 à 2,4 s quand Skia réécrit son atlas de texte, et la peinture managée coûte encore 0,7 à 0,9 s par image sur l'interpréteur.

## Gates

| Gate | Résultat console | Run |
|---|---|---|
| G1a — runtime vivant | OK (`mono_jit_init_version` en 1,2 s au run 13) | 8, 13 |
| G1b — Hello | OK | 8, 13 |
| G2 — batterie | 39/39 en 74 s | 9 |
| G3 — PKHeX | OK : save mGBA Vita détectée, round-trip identique à l'octet près | 10 |
| G4 — mesures | voir ci-dessous | 10, 35b (JIT) |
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

Repères de `PLAN.md` §1.1 : init < 15 s et pic < 200 Mo tenus ; analyse à chaud < 1 s, tout juste.

### G4 en JIT complet (run 35b, 333 MHz, arène de 8 Mo)

| Mesure | Interpréteur (run 10) | JIT (run 35b) | Gain |
|---|---|---|---|
| Première `LegalityAnalysis` (à froid) | 224,9 s | 17,7 s | ×12,7 |
| `SaveEngine.Open` | 174,8 s | 17,7 s | ×9,9 |
| `LegalityAnalysis` à chaud | 897 ms | 28,8 ms | ×31 |
| Détection de la save | 2,0 s | 2,7 s | ×0,76 (compilation) |
| Temps total de `Main` | 548 s | 65 s | ×8,4 |
| Mémoire en fin | GC 23 Mo, 80 Mo | GC 24 Mo, 75 Mo | ≈ |

G3, G4 et G5 passent en JIT. Code généré : 2,5 Mo au pic. Batterie : 38/39 (exceptions.cctor, écart permis par ECMA ; `threadpool.gc` plante, voir « Ouvert »). Les deux causes du crash du JIT : les variables `__thread` (emutls) sont partagées entre threads sur la Vita (patch 0020), et sgen libérait le milieu d'un lot memalign (patch 0021).

**Suite :** le JIT donne déjà un ordre de grandeur ; l'AOT (option C) reste la voie pour les démarrages à froid. Mesurée seule, la fréquence de 444 MHz ne donne que 1,33×.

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

### U2 après les runs 24 à 35c

- La réécriture de l'atlas à chaque image vient de `StoragePaint.Chevron` (PKForge.Chrome), qui recrée le chemin des chevrons « << >> » à chaque image : Ganesh rate son cache de masques et renvoie un morceau d'atlas, que le pilote fait payer 2,4 s puis 1,2 s. Correctif à faire dans le fork PKForge : construire ces chemins une seule fois. Règle Vita : ne jamais recréer un chemin antialiasé à chaque image.
- Scène enregistrée une fois en `SKPicture` et rejouée : 10,8 i/s (interpréteur), 11,1 i/s (JIT).
- En JIT, la peinture managée de la vue passe de 760–1016 ms à 63–70 ms par image (×12 à ×15). Une fois les chevrons corrigés, la vue réelle viserait 10 à 15 i/s.

## Recommandation

1. **Runtime :** garder Mono de .NET 10, et lancer en premier le chantier AOT (option C). Il conditionne tout le reste.
2. **UI : voir `UI_STUDY.md` §4 (R1 après le run 47).** Avis d'avant, R3 : une UI en 960×544, à la manette, sur `PKForge.Engine`, dessinée au GPU : GLES2 par PVR_PSP2 (U2), ou vita2d/GXM. Skia Ganesh est utilisable si les textures restent fixes (planche d'icônes, atlas de texte rempli au chargement). Skia sert seulement à rastériser une fois des éléments complexes. Estimation : base commune 8 à 12 jours, plus 23 à 35 jours pour R3 (`UI_STUDY.md` §3). On perd ce qui n'est pas dans le cœur (Poképark, succès, musée…).
3. **Repli si Côme tient à l'UI d'origine :** une « R1 tronquée » au GPU, avec les peintres de PKForge sans certains effets. Elle demande l'AOT, et de supprimer ce qui fait réécrire l'atlas de Skia à chaque image. À tester avant de chiffrer : c'est le premier essai à faire si on suit cette voie.

## Ouvert

- JIT complet : `threadpool.gc` plante (`Cannot read suspend state … ASYNC_SUSPEND_REQUESTED`) pendant le stop-the-world coopératif avec des threads du pool (run 35a). PkProbe et SkiaProbe ne le rencontrent pas.
- `tools/coredump.sh` et `tools/coredump-regs.py` lisent maintenant les dumps (DFSR, DFAR, DACR par thread, traces).
- Leviers Skia non mesurés (`PLAN.md` §9).
- U2 : le cache de binaires de shaders (24 compilations, 2,6 s à la première image).
