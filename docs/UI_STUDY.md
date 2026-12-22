# Piste UI : étude (phase 6)

État au 21/12/2026. Ce document couvre les étapes 6.1 (étude de Skia, sans build) et 6.4 (inventaire et estimations). Les étapes 6.2 (build) et 6.3 (U1 sur console) viendront le compléter.

Sources lues : PKForge `8014a25` (v3.2.4, sous-module `external/PKForge`), SkiaSharp `v3.116.1` (`e57e2a11`), et `mono/skia` au commit de son sous-module.

## 1. Skia (6.1)

### Version

- SkiaSharp 3.116.1 pointe sur `mono/skia` **`c16e913577083761d847146db7a04b8d3b3bf755`** (branche `xamarin-mobile-bindings`), soit Skia **m116** (`SK_MILESTONE 116`).
- `libSkiaSharp` = Skia, plus l'API C de SkiaSharp (`sk_*`, dans `src/c/` de `mono/skia`). La partie managée (`SkiaSharp.dll`) est en IL pur et appelle `libSkiaSharp` par P/Invoke. Sur la Vita, ces appels passeront par la table P/Invoke statique, comme System.Native (`tools/gen-pinvoke-table.sh` lit déjà des `.a`).

### Ports existants

- Aucun port de Skia sur la Vita ni sur newlib n'a été trouvé. Les homebrews Vita dessinent avec vita2d, SDL2 ou vitaGL.
- Le précédent utile, c'est Rust : sa cible officielle `armv7-sony-vita-newlibeabihf` compile avec LLVM puis lie avec le GCC de VitaSDK. Des objets produits par clang se lient donc bien dans un eboot.

### GCC ou clang

- D'après [skia.org](https://skia.org/docs/user/build), Skia « devrait compiler avec GCC », mais il est écrit pour aller vite avec clang, et l'écart de performance est « spectaculaire ».
- La cause est dans le code (`src/opts/SkRasterPipeline_opts.h`, m116) : `#if !defined(__clang__)` force `JUMPER_IS_SCALAR`. Avec GCC, le pipeline raster n'utilise **jamais NEON**, alors que c'est lui qui fait les dégradés, le blending et les images.
- Conclusion : **clang** (celui de l'hôte, `--target=armv7a-none-eabihf -mfpu=neon -mfloat-abi=hard`, avec les en-têtes et le sysroot de VitaSDK) est la première approche du build. GCC 15 de VitaSDK sert de repli, en sachant que ce serait plus lent.

### Le minimum à builder

Ce que PKForge utilise vraiment (recherche dans `PKForge.Chrome` et `PKForge.App`) :

| Usage | Occurrences | Besoin côté Skia |
|---|---|---|
| `SKBitmap.Decode`, `SKImage.FromBitmap`, `SKCodec` | 145 | codec PNG (3 363 PNG dans les ressources, aucun autre format) |
| `SKShader.CreateLinearGradient` / `RadialGradient` | 29 | cœur |
| `SKPathEffect.CreateDash` | 6 | cœur (effets) |
| `SKTypeface.Default`, `FromFile`, `FromFamilyName`, `FromData`, `SKFontManager.Default` | 26 | FreeType et un gestionnaire de polices sans fontconfig |
| `SKTextBlobBuilder` | 1 | cœur |

Rien n'utilise HarfBuzz (`SKShaper`), Skottie, SVG, PDF, `SKRuntimeEffect` ou le GPU.

Configuration visée : `skia_enable_ganesh=false`, `skia_use_gl=false`, `skia_use_vulkan=false`, `skia_enable_pdf=false`, `skia_enable_svg=false`, `skia_enable_skottie=false`, `skia_use_harfbuzz=false`, `skia_use_icu=false`, `skia_use_libjpeg_turbo_*=false`, `skia_use_libwebp_*=false`, `skia_use_expat=false`, `skia_use_fontconfig=false`, `skia_enable_fontmgr_custom_directory=true` (polices lues depuis `ux0:data/…/fonts`), `skia_use_freetype=true`, et PNG.

**Bonne nouvelle :** VitaSDK fournit déjà `libpng`, `libfreetype`, `libz` (et `libjpeg`, `libwebp`, `libexpat`, `libharfbuzz`, `vita2d`, `SDL2`). On peut donc builder avec `skia_use_system_*=true`, sans télécharger les dépendances de Skia (hébergées sur `googlesource.com`, que l'environnement cloud ne joint pas). `gn` est disponible dans Ubuntu (`generate-ninja`).

### Points durs attendus

- **newlib** : pas de `mmap`, pas de `pthread` complet, pas de `dlopen`. Skia n'a besoin que de `SkMemory` (malloc), de mutex et de `SkOSFile`. Il faudra une cible `SK_BUILD_FOR_*` (probablement celle d'Unix, avec quelques `#ifdef __vita__` dans `src/ports/`).
- **C++** : m116 demande C++17. GCC 15 et clang 18 conviennent, mais l'en-tête `<thread>` et les `std::mutex` de la libstdc++ de VitaSDK sont à vérifier.
- **Affichage** : Skia dessine dans un buffer CPU 960×544 (RGBA), copié dans une texture vita2d ou SDL2 à chaque image. Le Cortex-A9 à 444 MHz est la vraie inconnue : c'est ce que mesure U1.

### Build (6.2) : réussi à la première approche

- `tools/fetch-skia.sh` puis `tools/build-skia.sh` (D23) : `libskia.a` (8 Mo), `libSkiaSharp.a`, skottie, sksg, skshaper, skresources, skcms. Aucun patch de Skia : `-DSK_BUILD_FOR_UNIX` (sinon Skia se croit sur Mac) et le `sys/mman.h` de compatibilité de `vita/native` suffisent.
- Trois pièges rencontrés et réglés :
  - **TLS :** VitaSDK utilise le TLS émulé (`__emutls_get_address`). Clang doit le suivre (`-femulated-tls`), sinon `__aeabi_read_tp` reste non résolu.
  - **PIC :** gn ajoute `-fPIC`, et `vita-elf-create` refuse les relocations GOT (« Invalid relocation type 96 »). Les wrappers remettent `-fno-pic` après les arguments de gn.
  - **Taille des enums :** GCC de VitaSDK fait des enums « small ». Avec `-fshort-enums`, les `static_assert` de l'API C de SkiaSharp échouent (`sk_imageinfo_t` 16 octets contre 20). On garde donc des enums de 4 octets côté Skia (D23).
- L'eboot de l'hôte avec Skia et vita2d fait 4,6 Mo.
- **G0 (Linux x64, interpréteur Mono) :** SkiaProbe peint la vue d'ensemble des boîtes de `PKForge.Chrome` (12 boîtes, 360 icônes) : première peinture 45 ms, 140 i/s en statique, 146 i/s en défilement, 54 Mo. Image : `docs/images/u1-g0-frame.png`. Ce n'est pas un chiffre Vita : c'est U1 sur console qui compte.

### U1 sur console (6.3) : LENT, et le plafond est natif

Runs 11 à 13 (`PROGRESS.md`). Pas de crash, image identique à G0, affichage vita2d à 9 ms par image.

**SkiaProbe** (managé, interpréteur), vue d'ensemble des boîtes en 960×544 :

| | 333 MHz (run 11) | 444 MHz (run 12) | G0 |
|---|---|---|---|
| Statique | 0,7 i/s (1 461 ms) | 1,0 i/s (1 033 ms) | 140 i/s |
| Défilement | 0,8 i/s (1 306 ms) | 1,1 i/s (925 ms) | 146 i/s |
| Raster seul (dégradé + image) | 3,0 i/s (326 ms) | 4,0 i/s (240 ms) | 188 i/s |
| Première peinture | 5,1 s | 3,8 s | 45 ms |
| `AverageColor` 256×256 (une fois) | — | 4,6 s | 16 ms |
| Mémoire du processus | 63 Mo | 52 Mo | 54 Mo |

**Banc en C pur** (`host/skia_bench.c`, API C de Skia, sans Mono), ms par image plein écran (run 13) :

| | 333 MHz | 444 MHz | G0 |
|---|---|---|---|
| `clear` | 2,4 | 1,8 | 0,04 |
| Dégradé linéaire | 95 | 70 | 1,2 |
| Image agrandie, bilinéaire | 226 | 167 | 4,1 |
| Image agrandie, plus proche voisin | 58 | 43 | 1,1 |
| 360 icônes 40×30 (×1,2) | 154 | 120 | 2,4 |
| 30 lignes de texte | 36 | 27 | 0,4 |

Lecture :
- Tout va 1,33 fois plus vite à 444 MHz, le rapport exact des fréquences : le raster est limité par le CPU, pas par la mémoire. NEON est bien utilisé (`SkOpts.o`).
- **Le plafond est natif.** Une image de PKForge, qui contient au moins un fond, un dégradé, des icônes et du texte, coûte déjà plus de 300 ms en C pur à 444 MHz, soit moins de 4 i/s. L'AOT supprimerait le surcoût managé (environ 0,8 s par image), mais pas ce plafond.
- Le repère de 20 i/s demande moins de 50 ms par image : il faudrait diviser le coût natif par 6 au moins. Repeindre tout l'écran au CPU à chaque image n'est donc pas possible sur la Vita.
- Le dessin par élément coûte cher (environ 0,3 ms par icône), et le filtrage bilinéaire coûte 4 fois le plus proche voisin.

Ce qui reste possible avec Skia : s'en servir pour **rastériser une fois** des calques (une carte de boîte, un panneau, du texte) en textures, puis composer et faire défiler ces textures au **GPU** (GXM, vita2d). Une carte de boîte faite une fois en 100 à 300 ms se tolère au chargement, pas à chaque image.

### U2 sur console : Skia au GPU par PVR_PSP2 (runs 14 à 23)

Skia Ganesh en GLES2 sur le pilote PVR_PSP2 v3.9 (D24), même vue et même banc que U1. Pas de crash, image identique à celle du rendu CPU (0,8 % de pixels différents sur les bords antialiasés).

**Banc en C pur, au GPU** (run 21, ms par image en régime établi) :

| | 333 MHz | 444 MHz | CPU 444 MHz (U1) |
|---|---|---|---|
| Dégradé plein écran | 3,8 | 2,1 | 70 |
| Image plein écran bilinéaire | 2,2 | 1,6 | 167 |
| 360 icônes (planche en 2 textures) | 16,8 | 12,5 | 120 |
| 30 lignes de texte | 8,3 | 6,5 | 27 |
| Scène (fond, voile, icônes, texte) | 25,5 | 19,5 | 414 |
| 60 rectangles arrondis antialiasés | 11,7 | 5,9 | 87 |

**Vue de PKForge en C# au GPU :** 0,2 i/s, puis 0,4 à 0,5 i/s avec le contournement ci-dessous (repères 30 et 20).

Ce que les runs ont établi :
- **Le GPU fait le travail en quelques ms.** La scène en C tient en 19,5 ms (51 i/s). L'attente du GPU au flush ne dépasse pas 1 ms.
- **Le pilote attend sur les textures modifiées après avoir été lues.** (Corrigé au run 43 : la durée suit la surface de la texture, et ne touche que les formats à un octet par pixel en puissances de 2.) Un `glTexSubImage2D` sur une texture qui a déjà servi à dessiner bloque 2,39 s, puis le dessin suivant 1,2 s. La même mise à jour faite juste après la création de la texture coûte 0,4 ms. Ce n'est pas le nombre de textures (K1 écarté au run 21).
- **Skia réécrit son atlas de glyphes à chaque image** dans la vue de PKForge (un nouveau morceau de 68x21 par image, même en statique, alors que le cache de glyphes CPU reste à 15 entrées). Le banc C, lui, ne le fait qu'à la première image. La source de ce morceau neuf n'est pas identifiée (texte qui change, ou masque rangé dans l'atlas).
- **Contournement partiel** : comme K8 de love-vita, l'hôte garde une copie CPU de chaque texture et transforme chaque mise à jour partielle en envoi complet (`PKPROBE_GL_SHADOW=1`). L'envoi passe de 2,39 s à 115 ms, mais le dessin suivant attend encore 1,2 s.
- **Même sans ces attentes, la vue C# resterait à environ 1 i/s** : la peinture managée coûte 700 à 930 ms par image sur l'interpréteur. Le GPU ne règle pas le coût du code managé, l'AOT reste nécessaire.
- **Mémoire** : le pilote prend 73 Mo à l'initialisation (104 Mo libres avant, 31 Mo après), comme K9 de love-vita. Le processus monte à 59 Mo, 83 Mo avec les copies.
- **Shaders** : la première image compile 24 shaders en 2,6 s (K13). Un cache de binaires de programmes le réglerait.

Ce que ça change : le plafond natif de U1 (plus de 300 ms par image) tombe au GPU, à condition que les textures ne changent plus après leur premier envoi. Skia sur Ganesh devient utilisable pour une UI qui garde ses textures fixes (planche d'icônes, atlas de texte rempli une fois), pas pour les peintres de PKForge tels quels.

### U3 sur console : la même vue en AOT et au GPU (runs 39 à 43)

La vue des boîtes de PKForge en C# passe de 0,4 à 21 i/s, en statique et en défilement, une fois les chevrons corrigés, les icônes dans une seule texture et le code en AOT (`PROGRESS.md`). C'est tout l'écran repeint à chaque image. Les repères sont 30 i/s en statique (raté) et 20 en défilement (atteint).

- Les conclusions d'U1 et d'U2 sur les peintres de `PKForge.Chrome` (« 20 à 100 fois trop lents ») ne tiennent donc plus : ils sont utilisables, surtout si l'on ne repeint que ce qui change.
- **Blocages réglés en défilement :** quand du texte neuf entre dans l'atlas de Skia, l'attente passe de 3,6 s (run 39) à 0,07 s (run 43, D31 et D32). Avec ce coût compris, le défilement fait 20,2 i/s avec la planche, 118 ms au pire.
- **Pas mesuré :** le coût de MAUI (mise en page, liaisons), dont dépend R1. Les recommandations plus bas datent d'avant ce run et sont à revoir avec Côme.

## 2. Inventaire de `PKForge.App` (6.4)

### Volume

| Projet | Fichiers `.cs` | Lignes | Dépend de MAUI |
|---|---|---|---|
| `PKForge.Chrome` (peintres) | 81 | 22 290 | non : `net10.0` + SkiaSharp + Domain |
| `PKForge.App` (pages, vues, services) | 229 | 65 680 | oui |
| dont `Views/` | 144 | 50 565 | |
| dont `Platforms/Android` | 19 | 4 666 | Android |
| `Engine`, `Domain`, `Infrastructure` | 321 | 75 755 | non (validés en G5) |

Pas de XAML : toute l'UI est écrite en C#.

**Trois constats changent la donne :**
- **L'app est déjà pensée pour la manette.** `GamepadRouter` route A, B, X, Y, Start, Select, L, R, la croix et les sticks vers l'écran du dessus (`IPadHandler`, 40 vues). Les menus (`PadMenu`, `EditorMenu`) se pilotent aux boutons. Sur une PCH-1000, seul R3 manque (bouton du cri).
- **Le gros du dessin est déjà en Skia** : 132 `SKCanvasView` dans 59 fichiers, et les 22 000 lignes de `PKForge.Chrome` ne connaissent pas MAUI.
- **Elle cible des écrans d'environ 1080p** (AYN Thor, double écran). `UiScale` existe, mais 960×544 sur 5 pouces demandera un vrai passage sur les tailles.

### Classement des vues

Classement automatique de `Views/*.cs` selon ce que chaque fichier construit :

| Classe | Fichiers | Lignes | Contenu |
|---|---|---|---|
| Skia pur | 16 | 3 095 | seulement des `SKCanvasView` |
| Logique sans contrôle direct | 65 | 10 207 | éditeurs qui passent par `Kit`, `PadMenu`, `EditorMenu` |
| Mise en page simple | 44 | 21 260 | `Grid`, stacks, `Border`, `Label`, `Image` |
| Contrôles interactifs | 19 | 16 003 | `Entry`, `Editor`, `Picker`, `CollectionView`, dont `BoxBrowserPage` (5 571 lignes) et `BankPage` (2 463) |

### Types MAUI utilisés (occurrences)

- **Mise en page** : `Grid` 192 (`RowDefinitions` 71, `ColumnDefinitions` 74, `Auto` 255, `Star` 121), `VerticalStackLayout` 41, `HorizontalStackLayout` 30, `FlexLayout` 3, `Border` 29 (`StrokeShape` 30, `Shadow` 59), `Frame` 13, `ScrollView` 14. Propriétés : `IsVisible` 131, `LineBreakMode` 115, `HeightRequest` 100, `Padding` 81, `VerticalOptions` 67, `InputTransparent` 55.
- **Contrôles** : `Label` 97, `Image` 12, `Button` 3, `Entry` 8, `Editor` 12, `Picker` 14, `CollectionView` 3, `TapGestureRecognizer` 38. Aucun `ListView`, `Switch`, `Slider`, `CheckBox` ni `DisplayAlert`.
- **Navigation** : `ContentPage` 12, `Navigation.PushAsync` 7, `Shell.` 23 (propriétés de page, pas de routes).
- **Liaisons** : `SetBinding`/`Bind` 32 dans 7 fichiers, `BindingContext` 15 : l'app est surtout impérative.
- **Animations** : `FadeTo`, `TranslateTo`, `ScaleTo`, `Animate` : 32.
- **Services plateforme** : `Application.Current.Services` 239 (injection de dépendances), `MainThread` 101, `Dispatcher` 67, `Preferences` 142, `FileSystem` 117 (`AppDataDirectory`, `CacheDirectory`, `OpenAppPackageFileAsync`), `FilePicker` 5, `#if ANDROID` 27.

### Ressources

- 57 Mo au total : `GameLogo` 14 Mo, `Showdown` 13 Mo, polices 11 Mo, `GameHero` 6,7 Mo, `GameArt` 6,4 Mo, `UI` 3,3 Mo, `BadApple` 2,9 Mo.
- 19 fichiers `.gz` (données du Pokédex) : il faudra `System.IO.Compression.Native` (hors probe).
- Les sprites des Pokémon viennent d'un **pack téléchargé** (~600 Mo) ou fichier par fichier, par `HttpClient`. Pas de réseau applicatif sur la Vita pour l'instant : il faudra préinstaller le pack sur `ux0:` (la place ne manque pas).
- Sur 192 Mo de tas, on ne peut pas tout décoder d'avance : les images doivent être chargées à la demande, avec un cache borné.

## 3. Options et estimations

Base commune aux trois options (≈ 8 à 12 jours) :
- `libSkiaSharp` pour la Vita (6.2) ;
- un hôte d'affichage (vita2d ou SDL2 : texture 960×544, vsync), la manette, le tactile, l'IME de la Vita (`sceImeDialog`) ;
- les polices, le chargement des ressources à la demande, `System.IO.Compression.Native` ;
- **et surtout l'AOT** : G4 montre que l'interpréteur est des milliers de fois plus lent que CoreCLR (225 s contre 82 ms pour la première analyse de légalité, 0,9 s contre 0,2 ms à chaud). Une UI de plusieurs milliers de lignes de mise en page ne sera pas utilisable sans l'option C.

Les jours sont des jours de travail de ma part, avec quelques runs console de Côme. Ce sont des ordres de grandeur, à revoir après U1.

| | R1 — MAUI sur Skia | R2 — Recomposition en Skia | R3 — UI Vita dédiée |
|---|---|---|---|
| Principe | Le vrai `Microsoft.Maui.Controls` (cible `net10.0`, layout et liaisons managés), avec des handlers dessinés en Skia pour la quinzaine de contrôles utilisés. Les vues restent intactes. | Les 144 vues sont réécrites directement en Skia, avec une petite bibliothèque de layout. Les peintres de `Chrome` sont repris. | Une UI neuve en 960×544, aux boutons, sur l'Engine : boîtes, éditeur, légalité, Bank, transferts. Une partie des peintres est reprise. |
| Jours | 25 à 40 | 45 à 70 | 20 à 30 pour le cœur |
| Fonctions perdues | Presque rien : le double écran, les widgets Android, le téléchargement de sprites | Rien d'obligé, mais tout est à refaire | Tout ce qui n'est pas dans le cœur : Poképark, succès, musée, Pokéwalker… |
| Suivi des versions de PKForge | Facile : les vues sont reprises telles quelles | Difficile : un fork de toute l'UI | Indépendant : seul l'Engine suit |
| Points durs | Le poids de MAUI sur l'interpréteur (propriétés liables, invalidations) ; le texte (`LineBreakMode`, `MaxLines`) ; `CollectionView` virtualisé ; `Entry`/`Editor` vers l'IME | Le volume ; les bugs de mise en page qu'on réintroduit | Concevoir une UI, et perdre la parité |

**Accélérateurs pour R1 :**
- [OpenMaui `maui-linux`](https://github.com/open-maui/maui-linux) (MIT, `net10.0`, SkiaSharp) implémente déjà des handlers MAUI dessinés en Skia pour une cinquantaine de contrôles, y compris `CollectionView`, `Entry`, `Picker` et `Shell`. Ses couches X11, Wayland, DBus et Harmony sont à remplacer par l'hôte Vita. Harmony (patch d'IL à l'exécution) ne marchera probablement pas sous AOT.
- [`Platform.Maui.Skia`](https://www.nuget.org/packages/Platform.Maui.Skia/) (MIT) fait la même chose avec un cœur sans plateforme, mais il vise `net11.0` et il est en bêta : à garder en tête si le probe passe à .NET 11.

### Recommandation (après U1 sur console)

**R3, une UI Vita dédiée, dessinée au GPU.** La première condition de R1 (au moins 20 i/s en plein écran) échoue largement : 1 i/s, et moins de 4 i/s même en C pur (voir U1 ci-dessus).

- R1 et R2 reposent sur les peintres de `PKForge.Chrome` et sur Skia, qui repeignent tout l'écran au CPU. Sur la Vita, c'est 20 à 100 fois trop lent, avec ou sans AOT.
- Les sauver demanderait un compositeur à calques (peinture incrémentale, rastérisation en textures, composition au GPU) sous MAUI ou sous les 144 vues. C'est un chantier de moteur de rendu, pas un portage, et il ajouterait au moins 15 à 25 jours aux estimations de R1, sans garantie sur le défilement des listes.
- R3 dessine avec vita2d ou GXM : sprites en textures, rectangles et dégradés au GPU, texte par atlas de glyphes. Skia peut servir à rastériser une fois des éléments complexes (cartes, icônes composées) et à reprendre une partie des peintres de `PKForge.Chrome`.
- Estimation de R3 : 20 à 30 jours pour le cœur (inchangée), plus 3 à 5 jours pour la couche de dessin GPU et l'atlas de texte, en plus de la base commune.

Leviers Skia non mesurés, notés pour mémoire (`PLAN.md` §9) : surface au format natif de Skia (`BGRA`, `SK_R32_SHIFT=16`, ce qui éviterait une conversion par pixel), pipeline `lowp`, et Ganesh sur vitaGL. Aucun ne peut raisonnablement donner le facteur 6 qui manque à un rendu plein écran au CPU.

**Après U2 (GPU par PVR_PSP2) :** R3 reste la recommandation, avec une précision. Sa couche de dessin peut être GLES2 sur PVR_PSP2, et Skia Ganesh peut y servir (scène en 19,5 ms), si l'UI garde ses textures fixes : planche d'icônes, atlas de texte rempli au chargement. Une « R1 tronquée » (les peintres de PKForge sans certains effets) demanderait l'AOT, plus de trouver et supprimer ce qui fait réécrire l'atlas de Skia à chaque image. C'est à tester, pas acquis.

La condition sur l'AOT reste, pour toutes les options : la logique de PKForge (225 s pour la première analyse de légalité) en a besoin.

## 4. Après le portage d'un écran complet (D33)

La vue des boîtes de PKForge tourne sur la console avec le vrai MAUI et ses sources d'origine (`managed/PkForgeApp`) : boîtes, panneau d'édition, Tools, menu d'un Pokémon, Save data, fiche du dresseur, prise et pose, écriture d'une copie de la save. Côme l'a pilotée aux runs 46 et 47.

**Vitesse (run 47, 444 MHz) :** 0,10 s du bouton à l'image pour le curseur, 0,12 s pour changer de boîte, animations à 28 i/s. Le défaut visible est la première fois : 1 à 3 s à la première ouverture d'un écran, en partie des shaders à compiler, et 17,5 s de `Main` à la première image. Pour un curseur, MAUI compte pour environ 40 ms (mise en page et positions), le dessin et l'affichage pour 55.

**Mémoire :** 132 Mo de tas à la fin du scénario, dont 48 de .dll. C'est la limite la plus proche : une écriture a échoué au run 47 avec 144 Mo de tas (corrigé à 168, confirmé au run 48).

**Ce que ça a coûté :** environ deux heures de travail de ma part, cinq runs console compris (44 à 47, dont 46 en deux lancements), et environ 2 000 lignes. La plus grande partie sert à toute l'app, pas à cet écran : les 223 fichiers de vues et de services se compilent déjà tous. Les 25 à 40 jours de R1 plus haut étaient donc très surestimés, parce qu'ils supposaient des handlers à écrire contrôle par contrôle. Les estimations de R2 et R3 datent du même calcul et sont sans doute trop hautes aussi.

**Ce qui manque pour le reste de l'app en R1 :**

| Chantier | Ampleur dans PKForge | Difficulté |
|---|---|---|
| Tactile | 38 `TapGestureRecognizer`, 44 fichiers avec toucher sur une toile | écrit (D36), vrai doigt à confirmer sur la console |
| Saisie de texte | 15 `Entry`, 1 `Editor` | faite avec `sceImeOpen` (D36), validée au run 49 |
| Listes et contrôles restants | 3 `CollectionView`, 2 `Switch`, 1 `RefreshView`, 3 `FlexLayout` | faible à moyenne, la virtualisation des listes surtout |
| Ouvrir et enregistrer des fichiers | 5 `FilePicker`, 12 partages | faible : un explorateur de `ux0:` |
| Images | petits sprites : faits (`assets.pak`, D35) ; pack de 600 Mo pour la Bank et le Poképark | faible : le préinstaller |
| Réseau : images des objets, communauté, météo | coupé (D39) | images à livrer avec l'app, le reste demande les sockets de la Vita |
| Sons, cris | `GameSound`, `CryService` | faible |
| Libellés des boutons, tailles en 5 pouces | tous les écrans | faible, mais demande l'œil de Côme |
| Mémoire | 132 Mo utilisés sur 168, environ 18 Mo libres hors du tas | **le vrai risque** : grosses saves, pack de sprites, longues sessions |
| Premières ouvertures et démarrage | shaders, JIT restant, 17,5 s de démarrage | moyenne : garder les shaders compilés, élargir le profil AOT |

### Recommandation après le run 47 : R1, l'UI d'origine

Elle remplace celle du §3, écrite avant l'AOT, le GPU et cet écran.

- **Ce qui écartait R1 est tombé :** elle s'affiche au GPU, répond en 0,1 s et n'a pas demandé de réécrire les vues.
- **R3 coûterait plus maintenant :** il faudrait concevoir et écrire une UI, et perdre ce qui n'est pas dans le cœur. Elle serait plus rapide et plus légère, et resterait le repli si la mémoire ne suffit pas.
- **R1 suit les versions de PKForge**, puisque les vues sont reprises telles quelles.
- **Estimation du reste :** cinq à dix séances comme celle-ci, avec un ou deux runs console chacune. C'est une extrapolation d'un seul écran, pas une mesure : les autres écrans se compilent, mais la plupart n'ont jamais été ouverts.
- **À faire en premier**, parce que ça peut encore faire changer d'avis : la mémoire avec le pack de sprites et une grosse save.

**Côme a choisi R1 le 22/12/2026 (D34).**
