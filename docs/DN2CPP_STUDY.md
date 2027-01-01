# dn2cpp à la place de Mono : étude

29/12/2026, à la demande de Côme. Le runtime actuel n'a pas changé. **PkProbe a tourné sur la console** (dernière section) ; l'app complète, jamais.

[dn2cpp](https://github.com/takuma-komatsu/dn2cpp) traduit les .dll en C++, comme IL2CPP chez Unity. L'eboot ne contient alors plus ni Mono, ni JIT, ni .dll. [Radical](https://github.com/xob0t/radical) y ajoute l'ARM 32 bits et une couche Vita.

Branche `dn2cpp` : à la demande de Côme, l'étude, les correctifs et la suite vivent ici, hors de `main`. L'essai de PkProbe sur la console est réussi ; la suite est à choisir avec Côme.

## Verdict

**Pas de remplacement maintenant, mais la piste est validée sur la console pour le cœur de PKForge.** Très bon sur PkProbe, dn2cpp gagnerait beaucoup moins sur l'app complète. Aucune des trois étapes n'a échoué, au prix de quelques modifications des sources.

| | Mono + AOT | dn2cpp |
|---|---|---|
| PkProbe, oracle CoreCLR | identique | identique (PC et ARM émulé) |
| PkProbe sur la console, même save, mêmes résultats | 15,1 s depuis le lancement (run 36) | **3,4 s** |
| PkProbe, mémoire totale sur la console | environ 135 Mo (run 36) | **environ 70 Mo** |
| Vue des boîtes (Skia) | validée sur console | mêmes pixels que CoreCLR, sur PC |
| App complète | tourne sur console | parcours complet identique à .NET sur PC, réussi sous `qemu-arm`, dessine au GPU sur console, `R1: OK` sur console au huitième essai (boîtes, édition, création, évolution, sac) |
| App complète, taille chargée | 84,1 Mo (run 53) | **117 Mo** (programme lié) |

Ce qui retient :

1. **Une différence silencieuse trouvée, et corrigeable** : `$"{valeur:F1}"` ignore le format quand la valeur est de type `object`. Pas d'exception, juste un mauvais texte. dn2cpp l'a déjà corrigé, mais pas la version que Radical utilise (voir l'étape 1). La comparaison plus dure en a trouvé cinq autres, dont une qui faussait la signature des saves Soleil et Lune en 32 bits. Toutes sont contournées, mais il peut en rester là où aucun test ne passe.
2. **PKForge doit être modifié** (JSON par réflexion, `GetAlternateLookup`), contre D34 qui veut ses sources telles quelles.
3. **Treize méthodes de l'app ne se traduisent pas**, et MAUI fait planter le convertisseur dans son mode normal.
4. **L'eboot de l'app grossirait**, de 84 à 117 Mo, ce qui mange une bonne partie de la mémoire gagnée.
5. **L'outil est jeune** : premier commit en août 2026, presque un seul auteur. Il demande .NET 11 (nous sommes figés sur 10.0.16), et l'ARM 32 bits n'existe que dans le patch de Radical.

## Ce qui a été utilisé

| | Version |
|---|---|
| dn2cpp | `8c1bb5a` (base de Radical) avec `dn2cpp-radical.patch` ; `7994faf` (dernier commit) pour vérifier les défauts |
| Radical | `d1161c5` |
| .NET | SDK 11.0.101 (image Docker de Microsoft) ; oracle en .NET 10 |
| VitaSDK | GCC 15.2.0, celui du projet |

La save est une Émeraude **synthétique et légale** (six Pokémon dans l'équipe, faits à partir de `box1.pk3`), pas la save de Côme.

## Étape 1 : PkProbe et PKHeX.Core sur PC — réussie

- `compare-oracle.sh` : IDENTIQUE, 83 lignes. Les deux saves écrites sont identiques à l'octet près à celles de CoreCLR. G3 et G5 passent, ainsi que la boîte de G4.
- 69 014 méthodes traduites, sans aucun trou. Conversion en 90 s, compilation en 100 s sur 4 cœurs.
- 79 ms au total, contre environ 430 pour CoreCLR, qui compile au vol. Processus : 64 Mo contre 74.

**Corrections nécessaires** (`docs/dn2cpp/pkhex.patch` et `pkforge.patch`) :

| Problème | Contournement |
|---|---|
| `PIDIV` : `[StructLayout(Explicit, Size = 10)]` refusé | enlever `Size = 10` |
| `GetAlternateLookup<ReadOnlySpan<char>>()` lève une exception avec le comparateur par défaut. Défaut de dn2cpp, reproduit dans un programme minimal, aussi sur son dernier commit | passer `StringComparer.Ordinal`, à cinq endroits |
| `System.Text.Json` par réflexion : constructeurs supprimés | contextes générés à la compilation |

La conversion entre générations est vérifiée plus loin (« Comparaison plus dure »).

**La différence silencieuse**, que `compare-oracle.sh` n'a pas vue :

```
object o = 0.0206514285;   $"{o:F1}"      CoreCLR : 0.0      dn2cpp : 0.0206514285
object i = 1234;           $"{i:N0}"      CoreCLR : 1,234    dn2cpp : 1234
```

**Correctif :** dn2cpp a réglé ce défaut le 26/12/2026 (`e9cc0d8c`), deux jours après la version figée par Radical. Reporté sur la version avec les ajouts Vita (`docs/dn2cpp/format.patch`, neuf fichiers, un seul conflit dans le code), il donne la même sortie que CoreCLR sur `docs/dn2cpp/Formats.cs` : nombres, dates, enums, `Guid`, types maison, alignements. PkProbe, reconverti avec, donne aussi la même sortie que CoreCLR sous `qemu-arm`. L'app n'a pas été reconvertie.

`string.Format` et les valeurs typées (`double`) sont justes. Le tri de chaînes, `ToUpper` et les comparaisons de culture aussi, sur quelques cas.

## Étape 2 : MAUI et SkiaSharp — réussie avec des réserves

Programme de 12 tests (`docs/dn2cpp/MauiSkia.cs`), comparé à CoreCLR sur PC.

- **SkiaSharp : rien à signaler.** La vue d'ensemble des boîtes de `PKForge.Chrome`, en 960×544, donne exactement les mêmes pixels, en 4,6 à 5,7 ms par image contre 5,1.
- **MAUI :** mise en page identique (`Grid`, `Border`, `FlexLayout`, piles). Injection de dépendances, styles, commandes, gestes et liaisons typées fonctionnent.
- **Réflexion :** 10 tests sur 12 avec le réglage normal. Avec `--reflection-trim-level none`, 11 sur 12, mais l'exécutable PC passe de 36,9 à 65,4 Mo. Le dernier échec vient des convertisseurs `TypeDescriptor` (`GridLength`).
- **Génériques partagés :** le convertisseur plante sur MAUI (`body uses rgctx but the planning pass did not record it`), y compris au dernier commit. `--no-shared-generics` passe, avec plus de code.
- **App complète :** 221 481 méthodes sur 221 494 passent l'analyse. Les 13 autres :

| Où | Effet si on les neutralise |
|---|---|
| `StatusToast.RunAsync` | plus de messages courts |
| `CryService.DownloadAllAsync` | plus de téléchargement des cris (déjà hors ligne, D39) |
| `AppLog.Install` | exceptions non observées non loguées |
| `BatchMods.ParseDate`, `BatchEditingBase` (`int.CreateChecked`) | édition par lot à adapter |
| `StringUtil` (`DecodeChar`) | décodage hexadécimal à adapter |
| MAUI : `HybridWebView` (2), mesures de diagnostic (2), `VisualTypeConverter`, `CommandCanExecuteSubscription` | corrigé dans dn2cpp pour le dernier, sans doute sans effet pour les autres |
| .NET : `GCFrameRegistration` | propre au GC de CoreCLR |

Environ 97 appels à `JsonSerializer` restent à examiner dans PKForge : ceux sans contexte généré échoueraient.

## Étape 3 : ARMv7 avec les ajouts de Radical — réussie pour PkProbe, l'app complète reste à prouver

### PkProbe

*Ces chiffres datent d'avant l'essai sur la console. Les mesures réelles sont à la fin du document.*

L'eboot Vita se compile et se lie. Il ne manquait que quatre fonctions système (dans `docs/dn2cpp/lanceur.cpp`). Il n'a pas encore été lancé.

| Mémoire | Mono + AOT, run 36 | dn2cpp |
|---|---|---|
| Eboot chargé | 51,6 Mo, dont 42,9 de code | 30,8 Mo, dont **7,4 de code** |
| Tas, et .dll pour Mono | 77 Mo | 23,9 Mo (GC) + 8,8 Mo (malloc) |
| Zone du JIT | 8 Mo | aucune |
| **Total** | **environ 137 Mo** | **environ 64 Mo** |

À lire avec prudence :

- le tas de dn2cpp est mesuré dans un binaire ARM **Linux** sous `qemu-arm`, pas sur la Vita ;
- l'eboot de Mono contient aussi Hello, Battery et toute la BCL en AOT, donc l'écart sur le code est en partie injuste ;
- 16,4 Mo des 30,8 sont les ressources de PKHeX.Core.

Sous `qemu-arm`, la sortie est aussi IDENTIQUE à l'oracle et les saves identiques à l'octet près :

| `qemu-arm` | Mono AOT (`PROGRESS.md`) | dn2cpp |
|---|---|---|
| Première légalité | 1 316 ms | 486 ms |
| `SaveEngine.Open` | 1 271 ms | 236 ms |
| Total | 4 361 ms | environ 1 000 ms |

Les deux colonnes viennent de sessions différentes : c'est un ordre de grandeur. Plus longue pause du GC : 19,6 ms.

### App complète

La conversion pour la Vita aboutit, avec ces méthodes neutralisées et `--no-shared-generics` : 329 824 méthodes, 1,6 Go de C++, 1 066 fichiers.

Tout compiler aurait pris environ 1 h 30. La taille vient donc d'un échantillon : toutes les données (95 fichiers), et 152 des 973 fichiers de code, le reste étant extrapolé d'après la taille du C++.

- **Environ 103 Mo de code et de données générés** (100 à 107, intervalle à 95 %). La méthode est crédible : sur PkProbe, la somme des objets dépasse l'eboot lié de 3 % seulement. Avec quelques Mo pour Skia et l'hôte, l'eboot ferait donc environ 105 Mo. L'app n'a pas été liée.
- C'est **plus que l'eboot actuel**, 84,1 Mo, Mono et Skia compris (`arm-vita-eabi-size` sur l'ELF du run 53 : `text` 81 039 080 + `data` 1 473 518 + `bss` 1 564 060 octets). Notre AOT ne compile que les méthodes des profils, alors que dn2cpp traduit tout, et sans partager les génériques.
- Ce chiffre est pris avec le réglage normal de la réflexion, celui qui casse deux tests MAUI sur douze. Garder toute la réflexion coûterait plus.

**Et la mémoire totale ?** Avec Mono : 84 Mo d'eboot, jusqu'à 133 Mo de tas et 24 Mo de .dll hors du tas (run 51, après D40), soit environ 241 Mo. Avec dn2cpp, les 48 Mo de .dll partent et l'eboot grossit d'une vingtaine : **gain possible d'environ 27 Mo**, si le reste du tas ne change pas. C'est un calcul, pas une mesure. Le gain peut être plus grand (les structures internes de Mono partent aussi) ou disparaître (réflexion, fragmentation). Il est en tout cas bien plus faible, en proportion, que sur PkProbe.

## Comparaison plus dure (29/12/2026)

Les propres tests de PKForge et de PKHeX, exécutés sous .NET puis sous dn2cpp, avec la même sortie attendue ligne à ligne. `docs/dn2cpp/comparaison/comparer.sh` refait tout. Xunit repose sur la réflexion : un petit lanceur généré le remplace.

| Suite | Cas | PC | `qemu-arm` |
|---|---|---|---|
| `PKHeX.Core.Tests` | 605 | identique | identique |
| `PKForge.Engine.Tests` | 2 214 | identique | identique |
| `PKForge.Domain.Tests` | 1 926 | identique | identique |
| Corpus, octet par octet | 5 104 lignes | identique | identique |

- 14 cas échouent aussi sous .NET dans ce montage (sans ICU, entre autres). Ils échouent de la même façon. Un quinzième cas, `AForeignSession…`, utilise `DispatchProxy` et a été retiré.
- Le corpus : 209 Pokémon de toutes les générations lus, rapport de légalité en trois langues, texte Showdown, conversion vers 18 formats, puis une save vierge de chaque jeu remplie, écrite et relue. Hasard à graine fixe. Les saves Let's Go enregistrent l'heure : six octets et la somme de contrôle changent aussi entre deux passages .NET.
- **Limite :** les saves vierges des générations 3 et 4 n'ont pas de fichier, PKHeX ne peut donc pas les écrire. Seules leurs boîtes sont comparées. L'écriture d'une vraie save Émeraude est couverte par PkProbe, sur la console. Aucune vraie save des générations 4 à 9 n'a été essayée.

**Défauts de dn2cpp trouvés.** Seul le premier type d'erreur se voit ; les autres sont silencieux ou trompeurs.

| Défaut | Effet | Correction |
|---|---|---|
| `System.Text.Json` par réflexion | exception | `PKForge.JsonSerializer` prend la place de celui de .NET et passe par des contextes générés (`pkforge.patch`). Même format sur disque |
| Membres non gardés pour la réflexion | exception | `link.xml` pour les `PKM`, `--reflection-root` pour les saves et `System.Enum` |
| **CoreLib x64 utilisée pour une cible 32 bits** : `BitOperations.LeadingZeroCount(nuint)` compte sur 64 bits | `BigInteger.ModPow` et `ToByteArray` faux, donc **signature fausse dans les saves Soleil, Lune, Ultra-Soleil et Ultra-Lune** | convertir avec une CoreLib 32 bits (`linux-arm` pour qemu, `win-x86` pour la Vita) |
| Horloge virtuelle : une attente bloquante saute à la prochaine échéance | `Task.WaitAsync(délai)` expire aussitôt, `Task.Delay` n'attend pas | `temps-reel.patch`, une ligne |
| `typeof(uint).GetInterfaces()` ne contient pas `INumber<>` | l'édition par lot refuse les opérations sur les nombres | liste de types explicite (`pkhex.patch`) |
| `new UTF8Encoding(false, throwOnInvalidBytes: true)` ne lève rien | un QR code abîmé est accepté | vérification explicite (`pkforge.patch`) |

`char.IsAsciiHexDigitUpper/Lower` et `DateOnly.ParseExact` n'ont pas de traduction (échec à la conversion) : écrits autrement dans `pkhex.patch`.

**Vitesse sur PC :** de l'ordre de .NET, sauf un test de résistance du Poképark, environ six fois plus lent. Une dizaine d'échantillons de pile y tombent dans `snprintf` (des `float` convertis en texte pour les messages), sans mesure plus fine.

## L'app complète sur PC (29/12/2026) : `R1: OK`

`PkForgeApp` entier (MAUI, SkiaSharp, vues de PKForge, 98 assemblies, 341 073 méthodes) converti, compilé et lancé sur PC, avec Skia au processeur. Le scénario automatique passe en entier : boîtes, éditeur, Tools, menus, déplacement d'un Pokémon, fiche du dresseur, création, évolution, sac.

- **16 captures sur 17 sont identiques au pixel près** à celles de .NET. La 17e (évolution) ne diffère que par les statistiques : la nature du Pokémon créé est tirée au sort. Pour la même raison, `boites.out.sav` n'est pas identique.
- De `Main` à la première image : 178 ms, contre 1 079 ms sous .NET (JIT). Mémoire du processus en fin de scénario : 268 Mo contre 351.

Ce qu'il a fallu en plus des tests :

| Problème | Effet | Correction |
|---|---|---|
| Une suite d'`await` posée sur le fil de l'interface attend que ce fil se bloque sur une tâche ; notre boucle ne le fait jamais | les écritures de save ne finissaient pas, l'app se redessinait sans arrêt | `dn2cpp_sched_pump()` à chaque tour de boucle (`app/app.patch`, `Native.Pomper`) |
| `Environment.GetEnvironmentVariables()` | exception au démarrage de MAUI | méthode coupée (`app/coupures.txt`), il n'y a rien à lire sur la Vita |

## L'app complète pour la Vita : préparation

- **CoreLib `linux-arm`** au lieu de l'imitation de Windows de Radical : la conversion est la même que sous `qemu-arm`, où tous les tests passent. Il faut environ 60 fonctions système. dn2cpp les fournit (`dn2cpp_system_native.cpp`) et `vita/shim`, déjà éprouvé avec Mono, corrige les chemins et les sémaphores. `coreclr32.patch` permet à dn2cpp de lire cette CoreLib.
- `docs/dn2cpp/app/hote.cpp` remplace l'hôte Mono. L'écran, les entrées et le cache de shaders de `host/` servent sans changement.
- **clang pour le code produit :** 15 minutes au lieu de 2 heures avec GCC, parce que l'en-tête fait 230 Mo. Il faut `-fshort-enums -fsigned-char`, comme GCC de VitaSDK.
- **lld pour le lien :** 20 secondes. Le `ld` de GNU n'avait pas fini après 7 minutes. `--target2=rel` est indispensable, sinon la première exception C++ plante.
- **Sous `qemu-arm`**, cette conversion joue le scénario en entier (`R1: OK`). Les captures ne s'écartent de .NET x64 que d'arrondis de Skia (4 sur 255 au plus), du tirage au sort et du défilement sur son élan.
- **Eboot :** 37 Mo à envoyer (32,8 pour l'app Mono), 117 Mo en mémoire : 58 de code, 46 de constantes, 8 de tables d'exceptions, 4 de données. Les constantes contiennent les ressources de PKHeX, que Mono compte à part dans ses `.dll`.
- **Premier essai console (29/12/2026, PCH-2000 en 3.60) : ÉCHEC au démarrage**, sans image ni mesure. L'app s'installe, son eboot de 37 Mo se charge, puis `pthread_create` rend 11. Cause : je l'avais construite `UNSAFE`, comme l'app Mono. Le noyau refuse alors l'attribut VM aux fils (0x8002000E), et le GC de dn2cpp en a besoin pour les arrêter. PkProbe-dn2cpp, lui, était « safe ». Corrigé, confirmé au deuxième essai.
- **Deuxième essai console (29/12/2026, même Vita, un lancement) : l'app tourne, `R1: ECHEC`.** Le scénario va au bout en 401 s, sans plantage ni dump, et les 17 écrans sont là. Première image 4,7 s après le lancement, `SaveEngine` ouvert en 0,7 s. Mémoire de l'app : 68 Mo après un tour de boîtes comme après deux, 69 à la fin (dont GC 44), 30 Mo libres au plus bas.
  - **Pas de GPU.** Une app « safe » ne peut pas ouvrir `vs0:` (0x80010002) : la libc de Sony ne se charge pas, or `libGLESv2` et `libGLESv1_CM` en importent 32 et 27 fonctions. EGL n'a alors aucun mode à proposer. L'affichage de secours a servi : 100 à 230 ms du bouton à l'écran, dont environ 115 ms de dessin par image. **Ces temps ne se comparent pas à ceux de l'app Mono, qui dessine au GPU.** Correctif : l'eboot importe une fonction de `SceLibc`, ce qui la fait précharger par le noyau avant `main`. Confirmé au troisième essai.
  - **Aucune écriture de save.** PKForge dit « The file could not be read or written » (une `IOException`). `File.WriteAllBytes` marche (captures, `ui.json`) ; j'ai soupçonné `fsync`, à tort : la cause est dans les chemins (troisième essai). L'échec de l'évolution semble en découler : le scénario n'était plus dans l'état prévu.
- **Troisième essai console (29/12/2026, même Vita, un lancement) : le GPU marche, l'app se fige après 17,7 s.**
  - **GPU :** EGL 1.4, PowerVR SGX 543MP. Curseur : 51 ms du bouton à l'écran (pire 255), puis 21 ms par image en moyenne sur 172 images, contre environ 130 au processeur. Première image à 6,4 s, dont 1,5 s pour un seul shader : le cache de shaders était vide. 49 Mo libres, GC 50 Mo.
  - **Saves : cause trouvée.** Création exclusive, `fsync` et renommage passent tous. L'échec vient d'avant : `MkDir(/ux0:/data/pkdnapp/\ux0:\data\pkdnapp\data\bank) : errno 22`. Pour la Vita, dn2cpp suppose un CoreLib Windows et réécrit les chemins avec `\`. Le nôtre est celui de Linux, où `\` est un caractère ordinaire. Correctif : `vita-chemins.patch` et `DN2CPP_WINDOWS_PATH_SYNTAX=0`. Compilé, pas encore essayé sur console.
  - **Gel : cause inconnue.** Écran des boîtes affiché, plus rien dans le journal pendant plus de 4 minutes, ni dump ni erreur ; Côme a fermé l'app. Il survient à l'entrée de l'étape « curseur, tout redessine », que le deuxième essai passait sans GPU. `app/veille.cpp` écrira au prochain essai l'état, les registres et la pile de chaque fil après 20 s sans image, puis forcera un dump à 60 s.
- **Quatrième essai console (29/12/2026, même Vita, un lancement) : même gel, au même endroit.** Première image et curseur comme au troisième essai.
  - **Chemins corrigés :** plus aucun `errno 22`, les dossiers `national-dex` et `achievements` se créent. L'écriture d'une save n'a pas été atteinte.
  - **Où l'app s'arrête :** le fil de l'écran est dans `glTexSubImage2D`, appelé par Skia pour envoyer une image neuve (`GrGpu::writePixels`). Son `pc` est dans SceLibKernel. Le système l'a suspendu (état 256), le verrou du GC est libre et le temps de calcul n'avance plus.
  - **Lecture, pas encore prouvée :** une faute mémoire dans le pilote ou dans une fonction du système qu'il appelle. La veille a provoqué une faute exprès à 60 s, et aucun dump n'est apparu : une faute semble figer cette app au lieu de la fermer. Le run 44 de l'app Mono avait déjà planté dans une copie de texture du pilote.
  - **Préparé :** la veille donne les registres, ce à quoi pointe chacun, les modules et la pile brute dès 3 s. L'étape qui fige l'app passe à la fin du scénario, pour essayer le reste avant.
- **Cinquième essai console (31/12/2026, même Vita, un lancement) : même gel, situé dans le pilote.** Déplacer l'étape « tout redessine » n'y change rien : c'est la prochaine petite image envoyée au pilote qui fige l'app.
  - **La faute :** `sceClibMspaceMalloc` reçoit un tas nul (`r0 = 0`, `r1 = 4800`, soit une image de 40×30), appelée par `libGLESv2+163800` sous `glTexSubImage2D`.
  - **La cause, lue dans le code du pilote :** son tas de textures en RAM fait 4 Ko (`ui32UNCTexHeapSize`, valeur de `PVRSRVInitializeAppHint`). Plein, il s'agrandit d'un bloc de cette taille, ou juste de quoi loger l'image, ici 8 Ko. `sceClibMspaceCreate` refuse un bloc si petit, et le pilote range et utilise le tas nul sans regarder.
  - **Correctif essayé :** 1 Mo au lieu de 4 Ko, posé dans `app/hote.cpp`. Insuffisant, voir la suite.
- **Sixième essai console (31/12/2026, un lancement) : plus loin, même faute.** « changement de boite » passe (17,9 ms), puis l'app se fige sur une image de 960×544 : cette fois le pilote ne peut pas ajouter un bloc de 2 Mo, alors que 47 Mo sont libres. La taille du bloc n'était donc pas la cause.
- **Septième essai console (31/12/2026, un lancement) : l'app va au bout et se ferme seule, code 0.** Tas de textures de 16 Mo en RAM et 32 Mo en CDRAM dès le départ, le pilote n'a plus à les agrandir.
  - **Première save écrite sur console :** `boites.out.sav`, 131 072 octets, original intact. Le Pokémon est bien déplacé (capture).
  - **Cause du gel, trouvée : l'app épuise les objets noyau.** Un essai régulier (`essai_tas`) crée puis détruit un LwMutex, un mutex, un sémaphore et un mspace. Tout passe jusqu'à 15,3 s. À 18,0 s, tout est refusé, avec `0x8002450d` pour les trois premiers. Le pilote, qui a besoin d'un mspace pour agrandir son tas, ne teste pas ce refus.
  - **D'où viennent ces objets :** dans VitaSDK, un `std::mutex` crée un sémaphore noyau à son premier verrouillage et ne le rend jamais (décrit dans `runtime/core/mutex.h` de Radical). Or dn2cpp garde un `std::mutex` par objet verrouillé avec `lock` et un par `Task`.
  - **Correctif, pas encore essayé sur console :** `docs/dn2cpp/vita-verrous.sh` remplace ces verrous par ceux de Radical, qui n'ont pas d'objet noyau. Le journal compte maintenant les sémaphores et les mutex vivants.
  - **Reste ouvert :** le clavier système a refusé de s'ouvrir (`sceImeOpen 0x80100750`), sans doute pour la même raison. Le scénario s'est alors décalé d'une fenêtre : **la création et l'évolution ne sont pas testées**, et la ligne « creation : faite » de cet essai est fausse. Le scénario ferme maintenant cette fenêtre et vérifie mieux la création (`R1: OK` avec .NET sur PC).
  - **À savoir :** dn2cpp ne libère jamais le moniteur d'un objet mort. Avec le correctif ce n'est plus que de la mémoire, quelques dizaines d'octets par objet verrouillé, mais elle monte.
- **Huitième essai console (31/12/2026, un lancement) : `R1: OK`, code 0.** Avec `vita-verrous.sh`, plus aucun refus du noyau en 168 s : 38 à 44 sémaphores vivants, 7 mutex. Clavier, création, évolution, sac et trois écritures de save passent. 32 Mo libres à la fin.
  - **Gel de 20,9 s à l'ouverture de la création, cause lue dans la pile du fil de l'écran :** FreeType lit la police par `pread`, deux octets à la fois. Skia ouvre une police par mmap, que notre shim refuse, puis garde un flux sur le fichier. Correctif dans `app/systeme.cpp` : le fichier est lu une fois en mémoire. L'app Mono a le même code.
  - **Liste des espèces prête environ 17 s après ce gel :** `PokedexPicker` liste le dossier des icônes, et .NET interroge chaque fichier parce que dn2cpp ne donne pas leur type. Correctif : `vita-dossiers.patch`, comme `patches/runtime/0027` pour Mono.
  - **La minute affichée pour le choix de l'espèce est surtout un défaut du scénario** : il rappuyait jusqu'à sa limite de 60 s, y compris sous .NET sur PC. Corrigé dans `app/app.patch`, 0,6 s sur PC.
- **Neuvième essai console (31/12/2026, un lancement) : `R1: OK`, code 0, corrections confirmées.** Ouverture de la création : 0,08 s puis une image de 0,38 s (20,9 s avant). Espèce choisie en 1,1 s. Scénario en 83 s, 24 Mo libres à la fin (32 avant : les polices occupent environ 18 Mo, dont un fichier chargé trois fois).
  - **Reste lent :** premier déplacement du curseur 1,4 s, ajout d'un objet 0,7 s, première ouverture de Tools 0,7 s. Première image 0,4 s plus tard qu'avant, le temps de lire les polices.
- **Paquet :** titre `PKDN00002`, données dans `ux0:data/pkdnapp/`, `app/deployer.sh`.
- **Relocations :** 6,8 millions, soit 78 Mo dans l'eboot. `relpack.py` de Radical les ramène à 13 Mo.

## À quoi cet outil pourrait servir

**Ce qu'il apporterait à l'app**

- **Un peu de mémoire**, environ 27 Mo d'après le calcul de l'étape 3. C'est notre limite la plus proche : 12 Mo libres au plus bas au run 53.
- **Des premières ouvertures plus courtes.** Il n'y a plus de JIT, donc plus de méthodes compilées à la première ouverture d'une fenêtre. Le premier dessin et les shaders resteraient.
- **Un démarrage plus court.** Pas de Mono à lancer ni de .dll à ouvrir. Gain non mesuré.

**Ce qu'il ne réglerait pas**

- Le temps du pilote graphique, le remplissage de l'écran et le premier dessin de Skia sont les mêmes.
- Le GC (Boehm) est prudent et ne déplace pas les objets : sur une longue session, le tas pourrait se morceler. À mesurer avant tout engagement.

**Pistes, de la plus sûre à la plus ambitieuse**

1. **Reprendre l'idée sans l'outil.** 16,4 Mo de ressources de PKHeX sont en mémoire, dans PKHeX.Core.dll côté Mono. Les lire dans un fichier, seulement quand elles servent, profiterait à l'app actuelle. Les contextes JSON générés à la compilation aussi : ils évitent de la réflexion au démarrage.
2. **Un run console de PkProbe en dn2cpp.** Fait, et réussi (voir la fin).
3. **Un oracle plus dur.** Fait sur PC et sous `qemu-arm`, voir « Comparaison plus dure ».
4. **Alléger le code généré**, la condition pour que l'app y gagne vraiment. `-Os` sur les fichiers froids, génériques partagés une fois le plantage corrigé, réflexion gardée seulement pour les types utiles (`link.xml`).
5. **Porter l'app entière.** À n'envisager qu'après 2 et 3. Il faudrait rebrancher Skia, le GPU, le son et les entrées de `host/`, et accepter des patchs sur PKForge, donc revoir D34.

Un mélange des deux dans la même app (dn2cpp pour PKHeX, Mono pour MAUI) ne me paraît pas utile : il faudrait deux GC, deux jeux de types et une frontière entre les deux.

**Pour changer d'avis**, je regarderais : une version de Radical basée sur un dn2cpp plus récent (qui contient le correctif des formats), MAUI avec les génériques partagés (donc un eboot plus petit) et l'ARM 32 bits repris dans dn2cpp lui-même. Le run console de PkProbe, lui, est conforme aux estimations.

## L'examen, épreuve 2 : les mêmes saves que .NET (31/12/2026)

`docs/dn2cpp/examen/Examen.cs` rejoue 35 à 45 actions sur chaque save par le moteur de PKForge : réécrire, lire tous les Pokémon, créer (jusqu'à 8), évoluer, déplacer, échanger, dupliquer, libérer, passer par le format de la Banque, éditer, chromatique, attaques, nature, Pokérus, rubans, rencontre, rendre légal, par lot, dresseur, temps de jeu, sac, Pokédex, boîtes, tri. L'empreinte de la save est notée après chaque action, et la save finale est comparée. Le hasard et l'heure sont fixés (`examen.patch`, `comparaison/graine.patch`).

- **PC, 5 saves** (générations 1, 2, 3, 5 et 8, dont 4 vierges fabriquées par PKHeX) : journal et saves identiques entre .NET et dn2cpp, avec l'ancienne version comme avec le fork. 3 actions sont refusées par PKForge, les mêmes des deux côtés.
- **PC, avec une fausse Écarlate de 4,4 Mo et 361 Pokémon** (`pkforge-saves.patch`) : 6 saves, 229 lignes de journal, identiques.
- **Console, dixième essai** (31/12/2026) : Ultra-Lune identique à .NET, puis arrêt par manque de mémoire sur Écarlate.
- **Console, douzième essai : réussie.** Ultra-Lune, deux Écarlate et Perle, 164 actions, identiques à .NET à l'octet près. 80 s pour une Écarlate, 20 s pour Ultra-Lune, 13 s pour Perle. Mono reste à passer avec le même code.
- **Sur PC :** `examen.sh <dossier>`. **Sur console :** la même épreuve est dans l'app (`PkForgeApp examen/ --examen`), `console.sh` la joue sous .NET sur le Mac puis sur la Vita, et compare. .NET sert d'arbitre ; Mono reste à passer avec le même code.

### Écarlate et la mémoire

Une save Écarlate pèse 3 à 4 Mo, et chaque ouverture ou réécriture en crée plusieurs copies. Les dixième et onzième essais se sont arrêtés là. Les causes, par ordre d'importance :

- **`ALL_INTERIOR_POINTERS`.** La couche Vita de Radical compile le ramasse-miettes avec ce réglage : tout nombre du tas qui ressemble à une adresse au milieu d'un objet le garde en vie. Les vieilles copies restaient toutes. dn2cpp n'en a pas besoin, et ne l'a pas sur PC : c'est pour cela que l'arrêt n'apparaissait que sur console. `hote.cpp` le coupe au démarrage.
- **Des copies inutiles.** `SaveParser.HackRoute` recopie toute la save à chaque recherche d'un jeu modifié. Au-dessus de 2 Mo, elle répond maintenant « non » tout de suite (`pkforge-saves.patch`) : les jeux modifiés sont tous sur GBA ou DS.
- **Pas de nettoyage avant d'agrandir** en mode incrémental, et des grands trous pris par de petits objets. `GC_LARGE_REGIONS=262144` (fork) donne aux objets de 256 Ko et plus leurs propres blocs, et nettoie avant d'agrandir.

Pour reproduire sur PC, il faut imiter la Vita de près (`examen/memvita.c`) : budget, taille des blocs, adresses qui se suivent, mode incrémental, et les mêmes définitions du GC. Avec quatre saves d'affilée, dont deux fausses Écarlate de 3,3 Mo (`examen/FausseSV.cs.txt`), l'épreuve passe à 84 et 74 Mo plus 20 contigus, et manque de mémoire à 68. La console en a donné 84. À la dernière vérification, deux saves sont ouvertes et environ 58 Mo servent vraiment.

Au treizième essai, l'épreuve repasse avec 17 Mo libres au plus bas (0 au douzième), et l'app avec son écran finit avec 15 Mo libres sur une petite save. VitaSDK réservait 128 Mo pour malloc dès le démarrage ; l'app en prend 27 au plus. Avec 64 Mo réservés, le quatorzième essai finit avec 79 Mo libres pour l'app et 87 pour l'épreuve. Le Mono de la v1, sur la même Vita et les mêmes quatre vraies saves, écrit les mêmes fichiers à l'octet près (`examen/console-mono.sh`), et de même sur PC avec dix saves de test. Ouvrir une vraie Écarlate avec l'écran reste à essayer.

## L'examen, épreuve 4 : la durée, préparée sur PC (01/01/2027)

`docs/dn2cpp/app/Epreuve4.cs` joue seul, avec une graine fixe : parcourir, menus, outils, déplacer, chromatique, dresseur, créer puis évoluer, déplacer et relâcher en groupe, sac, tactile, pauses, save rouverte. À chaque tour, la save écrite est relue par PKHeX et comparée à l'écran. Il s'arrête sur `E4: OK` ou `E4: ECHEC, raisons`.

- **PC :** `VITA_USER_MO=110 examen/duree.sh <PkForgeApp ARM> <donnees> <minutes> <sortie>`. Le thread du portage a mesuré 116 Mo libres après le contexte graphique à l'essai 14 : 110 est un peu plus sévère.
- **Console :** `--epreuve 60` à la fin de `donnees/app.txt`, `ATTENTE=80 deployer.sh`. Pas encore fait.

| `qemu-arm`, 110 Mo + 20 contigus | Minutes | Échecs / gels | Libre à 10 min | Libre à la fin | Verdict |
|---|---|---|---|---|---|
| Petite save (génération 3) | 60 | 0 / 0 | 74,8 Mo | 70,8 Mo | ECHEC : 4 Mo perdus, malloc +5 Mo |
| Fausse Écarlate, 361 Pokémon | 60 | 0 / 0 | 14,7 Mo | 1,4 Mo | ECHEC : mémoire presque épuisée |
| Fausse Écarlate, tas du GC plafonné à 100 Mo | 20 | 0 / 0 | 30,3 Mo (7 min) | 30,3 Mo | OK |
| Fausse Écarlate, tas plafonné à 80 Mo | 2 | arrêt : `OutOfMemoryException` | | | ECHEC |

Ces chiffres sont obtenus avec les deux correctifs ci-dessous. Les saves d'origine sont intactes.

- **Corrigé, déplacer et relâcher en groupe.** dn2cpp refuse `TaskScheduler.FromCurrentSynchronizationContext` : la save était écrite, l'écran pas rafraîchi. Trois appels passés en `await` (`pkforge.patch`). Le troisième, l'aperçu des sets de combat, n'est pas joué par l'épreuve.
- **Corrigé, l'arène de Radical.** Une demande de 64 Ko entre deux demandes de 2 Mo faisait jeter la fin du bloc de 4 Mo. `app/radical-arene.patch` : 32 Mo pris au lieu de 52,5 pour un tas de 47 Mo. Pas encore vu sur la Vita.
- **Corrigé, une fuite dans dn2cpp.** Un moniteur par objet verrouillé n'était jamais rendu. Fork 329a5dcd.

### Écarlate : ce qui remplissait la mémoire

Le tableau ci-dessus est celui de l'app d'avant l'accueil. Partie de l'accueil (`--accueil --epreuve 60`), l'app s'arrêtait entre la 2e et la 4e minute avec un tas plafonné à 100 ou 110 Mo. `examen/retenue.cpp` relève tous les objets vivants et le chemin qui garde les gros.

- **La cause principale :** chaque page de boîtes fermée gardait la session de sa save, 14 Mo pour une Écarlate : au moins six après 4 minutes. `_wallpaperKey` tenait la session, et la page restait tenue par des liens que .NET sait lâcher. `ConditionalWeakTable` de dn2cpp garde la paire pour toujours quand la valeur pointe vers la clé (signalé au fil de l'outil).
- **Corrigé dans `pkforge-saves.patch` :** la page fermée lâche la session et ses liens. La file des succès ne garde plus les octets de la save. Objets vivants à 4 minutes : 42 Mo au lieu de 78.
- **Moins de copies par modification :** la save chiffrée n'est plus recopiée, les deux saves du contrôle de structure sont lues l'une après l'autre, et la copie de secours comme l'écriture évitent un tableau. Sous .NET, une demi-minute d'épreuve passe avec 64 Mo de tas, pas avec 48.
- **Contrôle :** sous .NET, même journal et mêmes saves avant et après sur 6 saves d'essai, et les 2 215 tests du moteur passent. Sous `qemu-arm`, 34 saves identiques à .NET (thread du portage).
- **Le GC ramasse plus tôt :** diviseur 10 au lieu de 3 (`app/tas.cpp`, `PKDN_TAS_DIVISEUR`).
- **Pourquoi la mémoire baissait encore, par paliers de 4 à 16 Mo :** les objets vivants ne grandissent pas pendant l'heure. Mais le GC s'étend dès qu'il manque une place d'un seul tenant pour une copie de la save (3,2 Mo), et il ne rend jamais rien.
- **Un plafond aggravait le défaut :** au premier refus, le GC ouvrait pour toujours aux petits objets les sections gardées pour les gros. Ils s'installaient entre les copies. Corrigé dans le fork, c29d3bc1.
- **Le tas est pris au lancement (`app/tas.cpp`) :** `PKDN_TAS_MO`, 96 Mo par défaut, dont `PKDN_TAS_RESERVE`, 40 Mo d'un seul tenant, pour les copies. S'il manque quand même une place, le plafond monte par pas de 4 Mo au lieu d'arrêter l'app. Un bloc refusé au lancement se lit dans le journal : avec 76 Mo au lieu de 96, une Écarlate joue encore, une minute essayée.
- **À savoir :** la mémoire libre est alors plate par construction. Une fuite se lit dans « vivant » et « plafond monte », pas dans « libre ».

Une heure depuis l'accueil, fausse Écarlate, 110 Mo, `qemu-arm`, diviseur 10 ; 0 échec et 0 gel partout. La limite de l'épreuve (2 Mo perdus après la 10e minute) n'a pas changé. Un essai par ligne sauf mention :

| Réglage | Fork | Libre à 10 min | Libre à la fin | Verdict |
|---|---|---|---|---|
| sans plafond | 329a5dcd | 29 Mo | 25 Mo | ECHEC, 4 Mo perdus |
| sans plafond | ad8e8aac | 33 Mo | 23 Mo | ECHEC, 10 perdus |
| plafond 92, 32 gardés, rien de pris au lancement | ad8e8aac | 40 Mo | 27 Mo | ECHEC, 12 perdus |
| plafond 100, 32 gardés, pris au lancement | ad8e8aac | 30 Mo | 21 Mo, arrêté à 39 min | 9 perdus |
| plafond 96, 32 gardés, pris au lancement | ad8e8aac | 34 Mo | 11 Mo, arrêté à 39 min | 23 perdus |
| **plafond 96, 40 gardés, pris au lancement (retenu)**, quatre essais | c29d3bc1 | 30 Mo | 30 Mo | **quatre OK**, 0 perdu |
| plafond 100, 40 gardés, deux essais | c29d3bc1 | 26 Mo | 26 et 18 Mo | un OK, un ECHEC, 8 perdus |
| plafond 96, 32 gardés, deux essais entiers | c29d3bc1 + patch local de la liste noire | 30 Mo | 30 Mo | OK, OK ; deux autres arrêtés à 29 min sans perte |
| plafond 96, 32 gardés, trois essais | 1402cc3d | 30 Mo | 30 Mo pour le seul essai entier | un OK ; deux arrêtés à 29 et 43 min, 9 et 6 perdus |
| le même, place gardée aux blocs de plus de 1,5 Mo (`GC_LARGE_REGIONS`), deux essais | 1402cc3d | 30 Mo | 24 et 11 Mo, arrêtés vers 50 min | 6 et 19 perdus |

- **Second défaut du GC :** il refusait un bloc libre de 4 804 Ko pour une demande de 3 188 Ko, à cause d'une page sur sa liste noire. Corrigé dans le fork, fd60b7ac. Le réglage retenu ne l'a pas : il n'a pas été mesuré ensemble.
- **Ce qui reste :** même quand la place gardée ne contient que des copies de la save, un essai en a vu neuf ou dix encore tenues après un ramassage complet (1,1 Mo libre sur 32). Deux hypothèses, non départagées : PKForge en garde autant pendant une modification, ou de faux pointeurs les gardent en vie. Le relevé des objets vivants, tas libre, en compte 2 à 6 de la 5e à la 29e minute, sans hausse. Arrêt ici après trois approches ; la mesure sur la Vita dira s'il faut continuer.

Saves et parcours revus avec c29d3bc1 et ce réglage : 6 saves d'essai identiques à .NET, journal compris ; `--accueil --banque` : `ACCUEIL: OK`, Poképark compris.

`qemu-arm` ne montre ni le GPU, ni la CDRAM, ni les objets noyau, ni le malloc de newlib : rien de ceci ne valide l'épreuve.

## Refaire l'étude

Les fichiers sont dans `docs/dn2cpp/` : les correctifs de PKHeX, de PKForge et de dn2cpp, le programme MAUI et Skia, les adaptations de PkProbe, le `CMakeLists.txt` et la glu Vita. Aucun script de build du projet ne les utilise.

```
# https://github.com/MsieurPafi/dn2cpp, branche vita, commit c29d3bc1 (contient le patch de Radical et tous nos correctifs), .NET 11
dotnet dn2cpp.dll PkProbe.dll -r PKHeX.Core.dll -r PKForge.Engine.dll -r PKForge.Domain.dll \
  -r PKHeX.Core.AutoMod.dll --auto-ref -o gen
# Vita : même commande avec la CoreLib win-x64 de .NET 11 (Radical imite kernel32 et ntdll). À remplacer
# par une CoreLib 32 bits, voir « Comparaison plus dure ». Puis
cmake -S docs/dn2cpp -B build-vita -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release -DRADICAL=<radical> -DDN2CPP_ROOT=<dn2cpp> -DGENERATED=<gen>
```

- PkProbe : copier `managed/PkProbe/Program.cs` avec `pkprobe.patch`, `PkProbeNative.cs` (sans appels internes à Mono) et `PkProbeReportJson.cs` (contexte JSON du rapport) à côté de `PkProbe.csproj.txt`, avec `Entree.cs` et `Formats.cs` (les trois essais du run console).
- Les correctifs de l'outil cités plus haut (`dn2cpp.patch`, `format.patch`, `temps-reel.patch`, `coreclr32.patch`, `vita-chemins.patch`, `vita-dossiers.patch`, `vita-verrous.sh`) ont servi jusqu'au neuvième essai console. Ils sont devenus des commits du fork, ou ont été réglés par l'auteur ; les fichiers restent dans l'historique de git.
- Avant de compiler pour la Vita : renommer `main` en `dn2cpp_app_main` dans `generated.cpp`, et mettre `etude.sav` et `box1.pk3` à côté de `CMakeLists.txt`.
- `verifier.sh` compare le log de la console à l'oracle.
- Les deux `.csproj.txt` sont à renommer en `.csproj`, dans un dossier à deux niveaux sous la racine du dépôt (pour `Out.cs`), et à compiler avec `-p:PKForge=<copie de PKForge corrigée>`.
- Sur PC : ajouter `dn2cpp_openssl_aes.cpp` de Radical à l'édition de liens, et `-DDN2CPP_GC_BACKEND=upstream`.
- Pour `qemu-arm` : `-DDN2CPP_USE_HIGHWAY=OFF`. La ligne sur les pointeurs de 64 bits dans `dn2cpp.patch` ne sert qu'à cet essai.
- MAUI : `--no-shared-generics`, et `--cut Type::Méthode` pour chaque méthode du tableau de l'étape 2.

## Run console préparé : PkProbe en dn2cpp

Après le run 59, un seul lancement. App à part, titre `PKDN00001` ; elle n'écrit que dans `ux0:data/pkdn/`, et lit la save de Côme une fois pour en faire une copie.

- **À lancer :** `./deployer.sh` dans le paquet `pkdn1` (installe, lance, récupère le log, vérifie, et contrôle le sha256 de la save d'origine). Écran noir, l'app se ferme seule.
- **À voir dans `log.txt` :** `PKDN: OK`, puis `[hote] memoire a la fin`. `verifier.sh` doit dire IDENTIQUE pour `etude.sav`, les formats et les saves écrites.
- **À comparer au run 36** (Mono + AOT, 333 MHz) : 15,1 s au total, première légalité 3,8 s, `SaveEngine.Open` 3,6 s, environ 137 Mo. Attendu ici : 31,8 Mo d'eboot, et une trentaine de Mo de tas.
- **Échec :** un `.psp2dmp`, pas de fin de log en 200 s, une ligne `EXCEPTION` ou `non implemente`, ou une différence avec l'oracle.

### Premier lancement, 29/12/2026 : les saves sont bonnes, plantage à la sortie

Paquet `pkdn1`. L'app a traité les deux saves, puis planté ; `log.txt` est resté vide. La save d'origine n'a pas changé (sha256).

- **Juste sur la console :** `etude.out.sav` et `etude.edit.out.sav` identiques à CoreCLR ; les deux saves écrites à partir d'Émeraude identiques à l'original et à celle produite sous Mono. Légalité : 6/6 et 30/30.
- **Temps :** la seconde save commence 3,1 s après le début du programme, à comparer aux 9,9 s que Mono + AOT met pour la même Émeraude (run 36). À confirmer avec un log complet.
- **Plantage :** `pthread_detach`, appelé par le `pthread_join` du lanceur. dn2cpp sort par `_Exit`, et celui de VitaSDK libère le tas pendant que le fil principal tourne encore. C'est donc à la sortie, après le travail. Corrigé dans `lanceur.cpp` (`--wrap=_exit`).
- **Log vide :** la couche de Radical envoie la console managée vers `sceClibPrintf`, et `_Exit` ne vide pas `stdout`. Le log passe maintenant par `sceIoWrite`, ligne par ligne.
- **Mémoire :** pas mesurée. Le lanceur note maintenant aussi le plus bas de mémoire libre.

### Second lancement, 29/12/2026 : `PKDN: OK`

Paquet `pkdn2`. Un seul lancement, code de sortie 0, aucun dump, save d'origine inchangée.

- **Résultats :** Émeraude identique au run 36 (73 lignes), `etude.sav` identique à CoreCLR (83 lignes, saves à l'octet près), formats identiques à CoreCLR.
- **Temps**, même save, 333 MHz, un seul run de chaque côté :

| | Mono + AOT, run 36 | dn2cpp | Rapport |
|---|---|---|---|
| Du lancement à `PkProbe : OK` | 15,05 s | 3,4 s | 4,5 |
| De `debut` à `OK` | 10,55 s | 3,14 s | 3,4 |
| Première légalité, à froid | 3 761 ms | 1 602 ms | 2,3 |
| `SaveEngine.Open` | 3 567 ms | 680 ms | 5,2 |
| Légalité à chaud, moyenne | 6,0 ms | 2,9 ms, dont une analyse à 67 ms ; les autres 0,6 à 1,0 | 2,1 |

- **Mémoire : environ 70 Mo**, contre environ 135 au run 36 (49 d'eboot, 77 de processus, 8 de JIT). Pour dn2cpp : 30 Mo d'eboot (taille de l'ELF) et 40 Mo pris pendant l'essai (mémoire libre au lancement moins mémoire libre à la fin, dont 28 de tas GC). Les deux totaux ne sont pas faits de la même façon, et l'eboot de Mono contient aussi Hello, Battery et toute la BCL : à lire comme « à peu près la moitié ». Le lanceur réserve en plus 32 Mo pour `malloc`, dont 0,5 sert ; à réduire.
- Les 6 Mo de mémoire contiguë qui restent sont une réserve voulue par la couche de Radical, pas un manque.
- **Ce que ça ne dit pas :** rien sur l'app complète (MAUI, Skia, GPU, longues sessions).

```
[   3122.5] legalite : 31 analyses, premiere (a froid) 1602.3 ms, moyenne a chaud 2.9 ms
PKDN: OK
[hote] sortie 0 en 4197 ms, libre user au plus bas 171008 Ko
[hote] memoire a la fin : libre user 171008 Ko, phycont 6144 Ko ; tas GC 28488 Ko dont 7756 libres ; malloc 500 Ko
```
