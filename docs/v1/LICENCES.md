# Licences et crédits de ce que contient le paquet (brouillon)

Relevé du 31/12/2026, fait dans les sources aux versions épinglées et dans les paquets des runs 61 à 78. **Ce n'est pas un avis juridique.**

## Ce qui bloque une diffusion publique

### 1. Le pilote graphique PVR_PSP2 : aucune licence trouvée

- **Ce qu'on livre :** les cinq `.suprx` de `module/`, pris tels quels dans la release v3.9 de GrapheneCt.
- **Le problème :** le dépôt n'a pas de fichier de licence. Au tag v3.9, une partie des sources porte « Imagination Technologies, Strictly Confidential », et six fichiers « SCE CONFIDENTIAL ». Rien ne nous donne le droit de les redistribuer.
- **Pour la GPL aussi :** l'app, sous GPL-3.0, s'appuie sur ces modules. Ne pas les livrer réduit le problème sans le faire disparaître. Il faut en parler aux auteurs de PKForge et de PKHeX, ou à un juriste.
- **Ce qu'on peut faire :** ne pas les mettre dans le paquet, et demander au joueur de les prendre dans la release de GrapheneCt. L'hôte les cherche déjà dans `ux0:data/pkprobe/module/`, donc sans changer de code.

### 2. Les cris : `cris.pak`

Les 2 024 sons sont à The Pokémon Company, et la licence du dépôt PokeAPI le dit en première ligne. `tools/fetch-cris.sh` prévoit déjà qu'ils n'aillent pas dans une release. Sans ce fichier, l'app marche, les fiches sont muettes.

### 3. Une partie de `pmd.pak` n'est pas sous CC BY-NC

D50 note tout le paquet en CC BY-NC 4.0. Les fichiers `credits.txt` disent autre chose :

| Licence indiquée | Lignes de crédit en cours |
|---|---|
| `PMDCollab_1` | 3 818 |
| `CC_BY-NC_4` | 2 500 |
| `PMDCollab_2` | 1 257 |
| `Unspecified` | 1 057 |

- **Images officielles :** 535 dossiers de portraits et 535 de sprites, sur 4 831, citent CHUNSOFT, le studio des jeux. Pour 480 d'entre eux, c'est le seul auteur. Leur licence est surtout `Unspecified` : PMDCollab ne peut pas les donner sous CC BY-NC.
- **`PMDCollab_1` et `PMDCollab_2` :** je n'ai pas trouvé leur texte. À demander à PMDCollab.
- **Le reste :** usage non commercial et auteurs cités. L'écran des crédits du parc les cite. L'app doit rester gratuite.
- **Ce qu'on peut faire :** ne pas livrer `pmd.pak`. Le parc marche sans lui, avec un cadre vide et des sprites fixes. PKForge, lui, ne le livre pas non plus : il télécharge ces images.

## Risque déjà pris par PKForge

Ces éléments sont dans l'APK public de PKForge. Les reprendre n'ajoute rien de nouveau, mais ne les rend pas libres pour autant : le titulaire des droits peut demander leur retrait.

| Élément | Origine | À savoir |
|---|---|---|
| Sprites, objets, rubans, Balls, fonds de boîtes | PKHeX (GPL-3), pokesprite (MIT), Pokémon Showdown, PokeAPI | Dessins © Nintendo, Creatures, GAME FREAK ; la licence du dépôt ne couvre pas ces droits |
| Fanfares de badge et d'évolution | Pokémon Cristal, d'après pret/pokecrystal | Musique © Nintendo, GAME FREAK, The Pokémon Company |
| 74 cartouches et 69 logos de jeux | SteamGridDB, et images fournies par l'auteur de PKForge | Beaucoup n'ont ni auteur ni licence indiqués |
| Police `NDS12.ttf` | Caveras, d'après la police de la Nintendo DS | CC BY-NC-SA 3.0 : non commercial, et son texte doit accompagner la police |
| Carte du Poképark | spritedmistery, tuiles d'AlchemyBats | Auteurs cités, licence des tuiles non indiquée |

## Libre, à condition de joindre les textes

| Élément | Licence |
|---|---|
| PKForge, PKHeX.Core, ce portage | GPL-3.0-or-later (PKHeX : GPL-3.0) |
| Images d'interface PKSM (FlagBrew) | GPL-3.0 |
| PKHeX-Plugins (Auto Legality Mod) | MIT |
| Mono et .NET 10.0.16, MAUI, Microsoft.Extensions, CommunityToolkit.Mvvm, SkiaSharp | MIT ; le pack de .NET a aussi un `THIRD-PARTY-NOTICES.TXT` |
| ZXing.Net | Apache-2.0 |
| Skia | BSD à 3 clauses |
| Polices M PLUS Rounded 1c | SIL OFL 1.1 |
| Icônes de game-icons.net (Lorc, Delapouite, Guard13007, Carl Olsen…) | CC BY 3.0, auteurs à citer |
| Icônes Phosphor | MIT |
| Données de combat (Pokémon Showdown, pkmn/randbats) | MIT |
| Données d'évolution de PokeAPI | BSD à 3 clauses |
| miniaudio, stb_vorbis | domaine public ou MIT-0 |
| LZ4 (bibliothèque) | BSD à 2 clauses |
| libvita2d | MIT |
| FreeType, libpng, zlib-ng, bzip2, expat, newlib et le reste de VitaSDK | licences libres ; textes exacts à relever dans l'image épinglée |

## À faire avant de publier

- [ ] **Compléter les textes de licence.** `tools/build-release.sh` joint la GPL, ceux de .NET, de Skia, de PKHeX-Plugins et de NDS12, et les `ATTRIBUTION.md` de PKForge. Il manque l'OFL, Apache-2.0, LZ4, libvita2d et les bibliothèques de VitaSDK.
- [ ] **Donner les sources.** La GPL demande celles de la version exacte : un tag sur ce dépôt public, qui contient les patchs et les commits épinglés, avec un lien dans la release.
- [ ] **Dire que c'est une version modifiée et non officielle.** L'écran « About » renvoie vers PKForge et n'indique ni le portage ni son auteur.
- [ ] **Prévenir sofianeelhor.** Rien ne l'impose, mais son README met en garde contre les faux sites, et l'app porte le nom et le logo de PKForge.
- [ ] **Rester gratuit**, à cause des images et de la police non commerciales.
