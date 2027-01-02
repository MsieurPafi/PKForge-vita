# Journal

## 02/01/2027 — dn2cpp : seizième essai console (pkdnapp16, chemins corrigés), l'accueil bute sur File.Copy (branche `dn2cpp`)

Deuxième Vita, neuvième essai sur les dix de l'examen. Eboot 758460cb, `REGLAGES=PKDN_TAS_MO=96`.

- **Accueil : échec à 4,7 s.** `chemins.cpp` a bien corrigé l'arrêt du quinzième essai (aucune ligne `[chemins]`), puis :
  `[4665.9] [systeme] CopyFile() : errno 22`, et `IOException: Invalid argument`. Sans doute la copie de l'index de la
  Banque en `.bak` (`FileBankService.SaveIndex`), juste après la création de `data/bank`.
- **Boîtes : `R1: OK`**, 83,4 s, 45 Mo libres à la fin, curseur à 45,5 ms en moyenne.
- **Épreuve 2 : OK**, 4 saves identiques à .NET, 123,3 s, 121 Mo libres.
- **Une heure sur Écarlate** : lancée depuis les boîtes (`epreuve.sav --epreuve 60`, sans l'accueil). Résultat à venir.

Cause la plus probable : le `CopyFile` de dn2cpp finit par `fchmod`, et un échec y est fatal. Mono fait le même appel et
passe, mais son eboot est « unsafe », le nôtre « safe » : hypothèse, pas vérifiée. Corrigé dans `systeme.cpp` : le contenu
seul décide du résultat, les dates sont copiées si possible, et un refus est logué. `utimensat`, qui répondait ENOSYS,
passe par `utimes` : l'étape `saves gardees` de l'accueil s'en sert. **Pas encore vu sur la console.** Nouvel eboot : 0ceac13f.

## 02/01/2027 — dn2cpp : quinzième essai console (paquet pkdnapp16), deux étapes sur quatre (branche `dn2cpp`)

Deuxième Vita, quatre lancements par `examen/sequence.sh`. Huit essais de l'examen utilisés sur dix.

- **Boîtes :** `R1: OK`, 77,8 s. Mémoire libre : 178 Mo au démarrage, 44 à la fin (le tas du GC prend 93 Mo d'avance, dont 64 libres à la fin). malloc 8,9 Mo au plus, et 18,4 en gros blocs.
- **Épreuve 2 :** journal et 4 vraies saves identiques à .NET, 121 s (195 au quatorzième essai, 250 sous Mono), 121 Mo libres à la fin.
- **Heure de gestes et accueil :** arrêt à 3,2 s, avant le premier écran. Rien de mesuré.
- **Cause (lue dans le code) :** le PAL de Radical donne les chemins tels quels à `sceIoOpen`, sans la normalisation de `vita/shim/fs.c`. L'accueil est le premier à écrire les préférences (`File.WriteAllText`) ; le chemin commençait par « /ux0:/ ». De plus, `Path.GetFullPath` utilisait un dossier courant sans « / » en tête et collait le chemin deux fois. `qemu-arm` ne peut pas montrer ce défaut.
- **Correctif, pas encore essayé sur console :** `app/chemins.cpp` enveloppe les appels `sceIo` à chemin, et les deux dossiers courants sont les mêmes. La séquence commence maintenant par l'accueil.

```
[  3181.2] [systeme] MkDir(/ux0:/data/pkdnapp/ux0:data/pkdnapp/saves) : errno 17
[  3195.7] ECHEC : System.IO.IOException: I/O error occurred.
[ 75896.2] R1: OK
```

## 01/01/2027 — dn2cpp : une heure sur une fausse Écarlate (branche `dn2cpp-endurance`)

- **Rien sur console.** PC et `qemu-arm` seulement, 110 Mo.
- **Résultat :** partie de l'accueil, quatre heures sur quatre à `E4: OK` avec le réglage retenu (fork c29d3bc1, tas de 96 Mo dont 40 gardés pour les copies de la save) : 30 Mo libres, 0 perdu, 0 échec, 0 gel.
- **Corrigé dans PKForge (`pkforge-saves.patch`) :** chaque page de boîtes fermée gardait la session de sa save, 14 Mo pour une Écarlate ; moins de copies de la save à chaque modification.
- **Corrigé dans le fork (c29d3bc1) :** au premier refus dû au plafond, le GC ouvrait pour toujours aux petits objets la place gardée pour les gros. `ConditionalWeakTable` ne fuit plus (ad8e8aac) : une seule session vivante après 4 et 9 minutes, même sans le contournement des pages.
- **Le tas est pris au lancement (`app/tas.cpp`) :** 96 Mo, dont 40 d'un seul tenant. `PKDN_TAS_MO=0` dans `app.txt` revient au tas qui grandit, sans refaire l'eboot.
- **Essayé et écarté :** sans plafond (4 et 10 Mo perdus), plafond seul ou pris sans la correction du GC (9 à 23 perdus), tas de 100 Mo (un OK sur deux, 18 Mo libres dans l'autre), 32 Mo gardés avec le fork 1402cc3d (un OK, deux arrêtés avec 6 et 9 perdus), place gardée aux blocs de plus de 1,5 Mo (jusqu'à 19 perdus).
- **Hypothèse qui reste :** neuf ou dix copies de la save encore tenues en même temps dans un essai, par PKForge ou par de faux pointeurs. Le réglage retenu a donc une marge, pas une garantie.
- **À lire sur la console :** « vivant », « plafond monte » et « Large sections opened ». La mémoire libre est plate par construction, elle ne montre plus une fuite. Tableau et détail dans `docs/DN2CPP_STUDY.md`.

```
[3632002.7] E4: OK
[3632465.6] E4: OK
[3633299.0] E4: OK
[3630435.9] E4 derive depuis le repere : libre 0 Ko, tas GC 512 Ko, vivant 4004 Ko, plus haut de malloc 1595 Ko, semaphores 0
[3630480.5] E4: OK
```

## 01/01/2027 — dn2cpp : le paquet pkdnapp16 (quinzième essai), prêt mais pas lancé (branche `dn2cpp`)

- **Rien sur console.** La deuxième Vita ne répond plus depuis 1 h 55 UTC (ports et ping), cause inconnue. Il reste trois essais sur les dix de l'examen.
- **Paquet `pkdnapp16` :** dépôt 5af3f68, C++ de 2957f4a, fork ad8e8aac. L'accueil, la Banque et le Poképark y sont pour la première fois. Eboot lié, relocations vérifiées (`verify: PASS`).
- **`examen/sequence.sh` :** enchaîne boîtes, épreuve des saves, une heure de gestes depuis l'accueil, puis accueil et Poképark. Essayé seulement contre une fausse Vita.
- **Saves, sous `qemu-arm` (C++ de 591c509) :** 34 saves, de Rouge à Z-A, même journal et mêmes fichiers que .NET.
- **Mémoire sur une heure, `qemu-arm`, 110 Mo, fausse Écarlate :** 0 échec, 0 gel, 23 à 25 Mo libres à la fin, mais 4 à 10 Mo perdus par paliers (limite 2) : verdict ECHEC. Les objets vivants ne grandissent pas. Un plafond du tas du GC, dur, souple ou pris au lancement, fait moins bien : `PKDN_TAS_MO=0` pour l'essai.
- **Ensuite (fork c29d3bc1, `tas.cpp` de 1585693) :** un refus dû au plafond n'ouvre plus les grandes sections aux petits objets. Trois heures sur trois à `E4: OK`, 26 à 30 Mo libres, 0 perdu ; une quatrième, à 100 Mo de tas, est descendue à 22. Le paquet sur le Mac contient cette version, avec `PKDN_TAS_MO=96` ; 0 reste le secours.
- **À voir sur la console :** mémoire libre réelle avec l'accueil, lignes « E4 vivant », ouverture du parc.

## 01/01/2027 — dn2cpp : l'app avec le fork au commit ad8e8aac (branche `dn2cpp-accueil`)

- **Rien sur console.** `qemu-arm`, app reconvertie avec tout `dn2cpp` à ce jour, dont 4adc5da (une page de boîtes fermée ne garde plus la save).
- **Tables faibles :** le fork rend la valeur d'une `ConditionalWeakTable` avec sa clé. Le contournement de `SpriteImages` est retiré de `pkforge-parc.patch` : la planche d'icônes (7,9 Mo) part quand même, environ 6 s après son chargement, avant l'ouverture du parc.
- **Résultats :** `ACCUEIL: OK` trois fois (110 et 84 Mo de budget), `R1: OK`, 17 saves identiques à .NET. malloc 39 à 40 Mo au plus, tas du GC 82 et 73 Mo. Temps du parcours seul sur la machine : 81 s, contre 79 avec a3a29bc.
- **Épreuve 4 :** 15 minutes `OK` ; 8 minutes `ECHEC, memoire instable (8 Mo perdus)`. Le tas monte par paliers jusqu'à 51 Mo environ, puis ne bouge plus : mémoire libre constante de la cinquième à la quinzième minute. Le repère d'une épreuve courte tombe avant le dernier palier. Compter 15 minutes au moins.
- **malloc :** la montée ralentit, 21,8 Mo à la première minute, 24,0 à la huitième, 25,1 à la quinzième.

```
[  80941.0] ACCUEIL: OK
[  86996.8] R1: OK
[ 905254.5] E4: OK
```

## 01/01/2027 — dn2cpp : l'app avec le fork au commit a3a29bc (branche `dn2cpp-accueil`)

- **Rien sur console.** `qemu-arm`, app reconvertie et recompilée en entier. Les correctifs des minuteurs et des sémaphores sont maintenant des commits du fork (47949e9 et a3a29bc) : plus aucun patch d'outil à part. Hôte d'avant la fusion de `gros_malloc.cpp`.
- **Résultats :** `ACCUEIL: OK` à 110 et 84 Mo de budget, décor du parc et premier succès présents, `R1: OK`, 17 saves (générations 1 à 9) identiques à .NET. Mémoire inchangée : malloc 36 à 40 Mo au plus, tas du GC 78 et 74 Mo.
- **Épreuve 4 :** 8 minutes `OK`. En 2 minutes, un `OK` et deux `ECHEC, memoire instable (4 Mo perdus)`. Le GC prend la mémoire par blocs de 4 Mo et un seul, pris après le repère, suffit à échouer. Sur 8 minutes la mémoire libre ne bouge plus dès la troisième, et le vivant ne gagne que 0,7 Mo. Une épreuve de 2 minutes est donc trop courte pour juger la mémoire.
- **Pas encore rejoué :** le correctif 4adc5da (une page de boîtes fermée ne garde plus la save), fusionné après ces essais. Les patchs s'appliquent et l'app se construit sous .NET ; il reste à reconvertir.
- **À surveiller :** malloc monte lentement, de 21,9 à 23,9 Mo en 7 minutes. Non expliqué ; la même pente se voyait sur 2 minutes avant ce commit.

```
[  79191.7] ACCUEIL: OK
[  68227.4] R1: OK
[ 487705.5] E4: OK
```

## 01/01/2027 — dn2cpp : le Poképark allégé (branche `dn2cpp-accueil`)

- **Rien sur console.** PC et `qemu-arm` seulement.
- **Ce qui pesait à l'ouverture :** quatre copies du décor de 5,5 Mo (le sol et les objets, sans et avec la lumière du jour), une cinquième faite par Skia en dessinant une image encore modifiable, et `Showdown/icons.png` (7,9 Mo). C'est le même code que la v1. Sous Mono la planche d'icônes n'est retenue que tant qu'on s'en sert ; sous dn2cpp elle ne partait jamais.
- **Corrigé dans `pkforge-parc.patch` :**
  - le décor n'a qu'une centaine de couleurs : il est gardé en un octet par pixel, et la lumière ne teinte que ses couleurs ;
  - les trois couches sont lues l'une après l'autre, sans copie ; plus de limite franchissable en silence : au-delà de 256 couleurs, une erreur ;
  - la planche d'icônes est rendue en entrant au parc, et relue au besoin (elle réapparaît alors avec un léger retard) ;
  - l'image d'un sprite évincé du cache est lâchée. dn2cpp garde les valeurs d'une `ConditionalWeakTable` après la mort de la clé : signalé au fil du fork.
- **À l'écran :** objets identiques au pixel dans dix lumières ; sol à 1/255 près dans les ombres. 344 tests du parc passent.
- **Mémoire, parcours `--accueil --banque` :** malloc 37 à 40 Mo au plus (64 avant), dont 6 de surfaces d'écran qui n'existent pas sur la Vita ; tas du GC 78 Mo (89 avant) à 110 Mo de budget, 73 à 84, sans bloc refusé.
- **Scénario des boîtes :** il attend l'évolution avant de la juger. `R1: OK` sous .NET et sous `qemu-arm`.
- **Saves :** 5 saves (générations 7 et 8) rejouées, identiques à .NET.
- **Reste à l'écran de test :** une fois sur deux sous `qemu-arm`, `GameIdentityArt.Paint` échoue au premier dessin ; vu avant ce changement, propre à la bibliothèque Skia de Linux ARM.

```
[  80450.2] ACCUEIL: OK
malloc : 36613 Ko utilises au plus, 37788 Ko pris
[  69032.9] R1: OK
```

## 01/01/2027 — dn2cpp : épreuve de durée préparée sur PC (branche `dn2cpp-endurance`)

- **Fait :** scénario automatique d'une heure (`docs/dn2cpp/app/Epreuve4.cs`), joué sous `qemu-arm` avec 110 Mo, sur l'app d'avant l'accueil. Rien sur la Vita.
- **Résultat :** deux fois 60 minutes sans échec d'action, gel ni plantage, originaux intacts. Le verdict est pourtant ECHEC les deux fois, sur la mémoire : 4 Mo perdus et malloc +5 Mo sur la petite save, 1,4 Mo libres sur une fausse Écarlate.
- **Corrigé :** déplacer et relâcher en groupe (`pkforge.patch`), 20 Mo gaspillés par l'arène de Radical (`radical-arene.patch`).
- **Reste avant l'essai console :** relire le patch de l'arène, choisir un plafond pour le tas, régler ou accepter la fuite des moniteurs. Détail dans `docs/DN2CPP_STUDY.md`.

```
[3608592.1] E4 minute 60 : 67 tours, 7823 gestes ; libre 72448 Ko ; tas GC 55220 Ko dont 24588 libres ; malloc 28774 Ko sur 30576 ; 0 echecs, 0 gels, 0 erreurs
[3604599.1] E4 minute 60 : 62 tours, 7218 gestes ; libre 1404 Ko ; tas GC 128056 Ko dont 71556 libres ; malloc 24225 Ko sur 24632 ; 0 echecs, 0 gels, 0 erreurs
```

## 01/01/2027 — dn2cpp : l'accueil, la Banque, les Saves et le Poképark de la v1 (branche `dn2cpp-accueil`)

- **Rien sur console.** Tout est joué sur PC : .NET 10 (x64) comme référence, dn2cpp sous `qemu-arm` avec la mémoire de la Vita imitée (`examen/memvita.c`). L'eboot n'a pas été lié ici ; `hote.cpp` compile avec VitaSDK.
- **Contenu :** la branche réunit `main` (v1, non gelée), `dn2cpp` et `dn2cpp-endurance`. `app/preparer.sh` refait les sources, `app/convertir.sh` la conversion : rien à reprendre à la main tant que les patchs s'appliquent.
- **Parcours `--accueil --banque` :** `ACCUEIL: OK`, 78 s. Écrans comparés à .NET : accueil, cartouche, boîtes et retour identiques ; les autres ne diffèrent que par l'animation, le texte tiré au hasard ou le nom du dossier. Le Poképark a son décor et ses Pokémon.
- **Épreuve 2 dans cette app :** 17 saves fabriquées (générations 1 à 9, de Rouge à Z-A, dont une Violet de 4,4 Mo), journaux et saves identiques à .NET, originaux intacts. Les vraies saves ne sont que sur le Mac : pas rejouées.
- **Épreuve 4 courte (2 minutes) :** `E4: OK`, 234 gestes, 0 échec.
- **Scénario des boîtes :** `R1: OK` au second lancement, `R1: ECHEC, evolution` au premier. `Calmer` a rendu la main 0 ms après l'appui, avant que l'évolution ne démarre (le son part 0,8 s après le verdict). Défaut du scénario quand l'app est lente, pas corrigé.
- **Corrigé dans l'app :** ce que les liaisons MAUI lisent par nom (`app/link.xml`), l'heure locale (`TZ` posé par `hote.cpp`), le service du parc et deux types JSON, `Chronometrer` quand `Delegate.Method` est vide.
- **Corrigé dans dn2cpp, à passer en commits dans le fork :** sans ces deux patchs (`/mnt/project-files/vita/dn2cpp-app/`), les succès ne se calculent pas et le parc reste sans décor.
  - `minuteur/` : une suite attendue depuis un `Timer` ne reprenait jamais.
  - `semaphore/` : chaque `SemaphoreSlim.WaitAsync` en attente bloquait un des quatre fils du pool.
- **Mémoire, à régler avant la console :** le parc est le pire moment.
  - Tas du GC : 89 Mo au plus, contre 45 pour les boîtes seules. À 84 Mo de budget, le parcours passe encore, avec un refus de bloc de 5,5 Mo.
  - malloc : 64 Mo au plus, dont 6 pour les surfaces d'écran qui sont en CDRAM sur la Vita. Restent environ 58 Mo, pour 64 réservés (`_newlib_heap_size_user`). Le décor (trois images de 5,5 Mo, en double pendant l'ouverture) et `Showdown/icons.png` (7,9 Mo) en font l'essentiel. Les boîtes seules : 30 Mo ici, 26,5 sur la console.
  - Estimation : 79 Mo libres à l'essai 14, moins 44 de GC, il en resterait environ 35. Porter malloc à 96 Mo n'en laisserait que 3, sous les 15 à 20 demandés. Il faut donc alléger le décor, pas seulement agrandir malloc.

```
[  64637.1] ouvrir Pokepark : OK (page PokeparkPage)
[  78417.6] ACCUEIL: OK
[ 124299.7] E4: OK
```

## 01/01/2027 — dn2cpp : 26 saves, un jeu par save, identiques sous Mono, .NET et dn2cpp (branche `dn2cpp`, hors console)

- **Saves :** les 26 fabriquées avec PKHeX pour éprouver la v1, de Rouge à Légendes Z-A. Liste de l'épreuve 2, sur PC, fork au commit 3329dbcb : journaux et saves identiques à l'octet près, zéro échec.
- **32 bits :** Violet (4,4 Mo) et Z-A, sous `qemu-arm` avec la mémoire de la Vita imitée à 110 Mo : identiques à .NET.
- **Piège :** la veille de l'hôte Mono arrête l'app après 90 s sans image. Sous l'interpréteur, une création de Z-A dure plus longtemps : `PKPROBE_VEILLE_S=3000` pour une épreuve sans écran.
- **Rubans :** dn2cpp redécodait les métadonnées de chaque propriété un nombre de fois au carré de leur nombre. 161 ms avant, 35 après sur PC ; gain sur la Vita pas encore mesuré.

## 01/01/2027 — dn2cpp : la liste de l'épreuve 2 sous Mono, sur la Vita (branche `dn2cpp`)

- **Console :** deuxième Vita, même accord. App Mono à part (`pkmono1`, PKMX00001, `ux0:data/pkmonox/`), un lancement ; l'app v1 et ses données intactes. Ce n'est pas un essai dn2cpp : il ne compte pas dans les dix.
- **Résultat :** quatre vraies saves, 164 actions, journal et saves identiques à .NET et au quatorzième essai dn2cpp, octet pour octet. Code 0, originaux intacts.
- **Temps :** 249,8 s sous Mono (JIT, sans AOT, 10 566 méthodes compilées), 195,4 s sous dn2cpp. Une fois le code compilé, Mono est au niveau de dn2cpp, et plus rapide sur les rubans : 0,9 à 2,5 s contre 4,7 à 6,7. À regarder avant l'épreuve 5.
- **Ligne `ERREUR : veille` à 60,8 s :** fausse alerte, l'épreuve n'affiche rien.

```
[ 249745.7] logcat[4/DOTNET] EXAMEN : 4 saves, 0 echecs, 4 actions refusees
[ 249758.1] memoire : libre principale 109.0 Mo, CDRAM 112.0 Mo, PHYCONT 26.0 Mo (fin de Main)
[ 249761.6] fin : code 0
```

## 01/01/2027 — dn2cpp : quatorzième essai console, 79 Mo libres (branche `dn2cpp`)

- **Console :** deuxième Vita (PCH-2000, 3.60), accord de Côme pour son absence. Paquet `pkdnapp15` : fork au commit 6ab5907a, et tas newlib de 64 Mo au lieu de 128 (VitaSDK réserve tout ce tas au démarrage).
- **App avec écran :** `R1: OK`, code 0, 80,7 s, aucune erreur. 166 Mo libres au départ (102 avant), 79 à la fin (15 avant). malloc : 26,5 Mo au plus sur 64. Curseur 45 ms en moyenne.
- **Épreuve 2 :** OK, 195,4 s, quatre saves identiques à .NET, 87 Mo libres à la fin, originaux intacts.
- **Mono, sur PC :** le Mono de la v1 (G0, x64) donne les mêmes journaux et les mêmes saves que .NET et dn2cpp sur 10 saves de test, avec les sources de PKForge de l'étude comme avec celles de la v1. Les 10 saves obtenues, rejouées une seconde fois par chacun, restent identiques.
- **Reste :** la même liste sous Mono avec les vraies saves (`examen/console-mono.sh`, app à part PKMX00001). Sept essais comptés sur dix.

```
[     14.2] memoire : libre principale 166.0 Mo, CDRAM 112.0 Mo, PHYCONT 26.0 Mo ; tas GC 0.0 Mo dont 0.0 libres ; malloc 0.0 Mo, 0.0 au plus sur 64 (demarrage)
[  80655.9] memoire : libre principale 79.0 Mo, CDRAM 57.0 Mo, PHYCONT 6.0 Mo ; tas GC 45.6 Mo dont 18.8 libres ; malloc 22.4 Mo, 26.5 au plus sur 64 (a la fin)
[ 195422.8] memoire : libre principale 87.0 Mo, CDRAM 112.0 Mo, PHYCONT 6.0 Mo ; tas GC 69.3 Mo dont 37.1 libres ; malloc 1.0 Mo, 4.1 au plus sur 64 (a la fin)
```

## 31/12/2026 — dn2cpp : treizième essai console, l'app et l'épreuve 2 avec le nouveau ménage (branche `dn2cpp`)

- **Console :** deuxième Vita (PCH-2000, 3.60), accord de Côme pour la soirée. Paquet `pkdnapp14`, deux lancements.
- **App avec écran :** `R1: OK`, code 0, 80,9 s, aucune erreur, captures normales. Première version faite avec le fork à tourner avec son écran. Première image à 4,6 s, curseur 46 ms en moyenne, 1,2 s la première fois. 15 Mo libres au plus bas : l'épreuve 4 en demande 20.
- **Épreuve 2 :** OK de nouveau, 194,6 s, saves identiques à .NET, originaux intacts. 17 Mo libres au plus bas, contre 0 au douzième essai.
- **Ménage :** dans le fork, commits 29013a16 et 6ab5907a. 6ab5907a corrige un cas de plus que le paquet essayé (mémoire refusée pour un en-tête) : vérifié sous `qemu-arm` à 84 et 74 Mo, pas encore sur console.
- **Reste :** la même épreuve sous Mono, puis la conversion de la v1 figée. Six essais comptés sur les dix que permet l'examen (depuis le huitième).

```
[  79038.8] R1: OK
[  80927.7] fin : code 0
[  80928.0] memoire : libre principale 15.0 Mo, CDRAM 57.0 Mo, PHYCONT 6.0 Mo ; tas GC 47.6 Mo dont 20.9 libres ; malloc 22.3 Mo (a la fin)
[ 194559.9] memoire : libre principale 17.0 Mo, CDRAM 112.0 Mo, PHYCONT 6.0 Mo ; tas GC 74.6 Mo dont 45.4 libres ; malloc 1.0 Mo (a la fin)
```

## 31/12/2026 — dn2cpp : douzième essai console, épreuve 2 réussie (branche `dn2cpp`)

- **Console :** deuxième Vita (PCH-2000, 3.60), accord de Côme pour la soirée. Un lancement par paquet, `pkdnapp12` puis `pkdnapp13`.
- **Onzième (`pkdnapp12`) : échec.** Ultra-Lune identique en 18,4 s (34,6 avant), rubans 5,1 s (23,7 avant). Arrêt par manque de mémoire à l'ouverture d'Écarlate, 77 Mo libres sur 104.
- **Douzième (`pkdnapp13`) : EPREUVE 2 : OK.** Ultra-Lune, Écarlate (deux fois) et Perle : 164 actions, journal et saves identiques à .NET à l'octet près, originaux intacts, 3 min 14 s.
- **Cause :** `ALL_INTERIOR_POINTERS` dans la couche Vita de Radical gardait en vie les vieilles copies des saves. Reproduit sous `qemu-arm` au même endroit, puis corrigé (`GC_set_all_interior_pointers(0)`).
- **Reste :** la mémoire principale est tombée à 0 à la fin d'une Écarlate. Corrigé hors console (paquet `pkdnapp14`) : un petit objet ne voyait pas les blocs libres et agrandissait le tas huit fois de suite.

```
[  21136.5] Moon-main fin : 75A26D98D3F7F1A9, valide True, relue a l'identique True, original intact True
[  97711.0] vita_platform: GC heap +4096 KiB (user, total 77824 KiB); kernel free: user 0 KiB, phycont 6144 KiB
[ 101717.8] Scarlett-backup fin : 9CE07114EDB6F456, valide True, relue a l'identique True, original intact True
[ 180148.7] Scarlett-main fin : C3773540626D9C81, valide True, relue a l'identique True, original intact True
[ 193731.2] saves-Pokemon_Pearl_Version.sav fin : AFE8A2B7EE937742, valide True, relue a l'identique True, original intact True
[ 193741.9] EXAMEN : 4 saves, 0 echecs, 4 actions refusees
[ 193749.6] fin : code 0
```

## 31/12/2026 — dn2cpp : dixième essai console, l'épreuve des saves s'arrête sur Écarlate (branche `dn2cpp`)

- **Console :** deuxième Vita (PCH-2000, 3.60), accord de Côme, un lancement, paquet `pkdnapp10` (premier essai du fork).
- **Résultat : épreuve pas réussie.** Ultra-Lune : 40 actions sur 40, journal et save identiques à .NET, en 36,7 s. Écarlate (copie de secours) : arrêt par manque de mémoire à l'action 2. Écarlate et Perle pas jouées. Les 44 lignes de journal écrites sont identiques à .NET, originaux intacts.
- **Cause :** `SaveParser.HackRoute` garde une dizaine de copies de la save, et le ramasse-miettes agrandit son tas sans jamais nettoyer avant quand il travaille par petits pas. Tas à 111 Mo, plus rien de libre.
- **Corrigé hors console :** `docs/dn2cpp/pkforge-saves.patch` et des blocs à part pour les objets de 256 Ko et plus (`GC_LARGE_REGIONS`). Détail et mesures : `docs/DN2CPP_STUDY.md`.
- **Lenteur trouvée au passage :** « rubans » prenait 23,7 s, la liste des propriétés était refaite pour chaque ruban. Corrigé dans le même patch.

## 31/12/2026 — dn2cpp : neuvième essai console, plus de gel (branche `dn2cpp`)

- **Console :** deuxième Vita (PCH-2000, 3.60), accord de Côme, un lancement, paquet `pkdnapp9`.
- **Résultat :** `R1: OK`, code 0, 83 s, aucune erreur ni refus du noyau. Polices en mémoire et types des dossiers confirmés.
- **Reste :** premier curseur 1,4 s, ajout d'un objet 0,7 s. 24 Mo libres à la fin.

```
[  58992.1]   1 images ensuite, moyenne : 377.8 ms = mise en page 0.8 + positions 3.5 + toiles 23.7 + dessin 340.8 + affichage 9.0
[  60616.4] Pokedex : espece choisie apres 1133 ms
[  74589.4] evolution : faite (Bulbasaur evolved into Ivysaur!)
[  81612.9] R1: OK
[  83395.8] fin : code 0
[  83400.1] memoire : libre principale 24.0 Mo, CDRAM 57.0 Mo, PHYCONT 6.0 Mo ; tas GC 57.8 Mo dont 14.2 libres ; malloc 22.7 Mo (a la fin)
```

## 31/12/2026 — dn2cpp : huitième essai console, `R1: OK` (branche `dn2cpp`)

- **Console :** deuxième Vita (PCH-2000, 3.60), accord de Côme, un lancement, paquet `pkdnapp8`.
- **Résultat :** scénario complet, code 0. Les objets noyau ne s'épuisent plus. Trois saves de travail écrites, original intact.
- **Reste :** un gel de 20,9 s à l'ouverture de la création (police relue par petits `pread`), puis environ 17 s avant que la liste des espèces réponde (chaque icône interrogée). Corrigés hors console : `app/systeme.cpp`, `vita-dossiers.patch`.
- **À lire au prochain run :** `[systeme] fichier lu en memoire`, `Pokedex : espece choisie` sous 5 s, aucune ligne `veille` après le démarrage, `R1: OK`.
- **Saves pour l'examen :** Perle, Ultra-Lune et Écarlate, trouvées par Côme. PKHeX les lit et les réécrit à l'identique sous .NET sur le Mac.

```
[  28041.3] save ecrite dans boites.out.sav (131072 octets), original intact
[  88445.8]   1 images ensuite, moyenne : 20913.4 ms = mise en page 0.7 + positions 3.4 + toiles 1040.3 + dessin 16757.7 + affichage 3111.3
[ 151369.2] creation : faite (CARRYING - place with A, cancel with B)
[ 159130.8] evolution : faite (Bulbasaur evolved into Ivysaur!)
[ 165678.7] R1: OK
[ 168190.3] essai tas (mesure) : LwMutex 0x0, mutex 0x40090263, semaphore 0x4009026f ; vivants 44 semaphores, 7 mutex
```

## 31/12/2026 — dn2cpp : sixième et septième essais console, plus de gel, première save écrite (branche `dn2cpp`)

- **Console :** deuxième Vita (PCH-2000, 3.60), accord de Côme, un lancement par paquet (`pkdnapp6`, `pkdnapp7`).
- **Sixième :** avec 1 Mo de tas de textures, même faute un peu plus tard, sur une image de 960×544.
- **Septième :** avec 16 et 32 Mo, scénario fini, code 0, save de travail écrite, original intact. `R1: ECHEC, evolution` : le clavier ne s'est pas ouvert et le scénario s'est décalé, création et évolution non testées.
- **Cause :** plus aucun objet noyau disponible après 15 à 18 s, à cause des `std::mutex` de VitaSDK (un par objet verrouillé et par `Task` dans dn2cpp). Correctif : `docs/dn2cpp/vita-verrous.sh`, pas encore essayé sur console.
- **Prêt, pas encore lancé :** paquet `pkdnapp8` (sha256 `e23094da…`), avec ce correctif. Il faut l'accord de Côme.
- **À lire au prochain run :** `essai tas` sans refus jusqu'à la fin et un nombre de sémaphores stable, `clavier ouvert`, puis `R1: OK`.

```
[  15346.3] essai tas (mesure) : LwMutex 0x0, mutex 0x40011139, semaphore 0x4001113b, mspace 0x95f00020
[  18025.5] essai tas (mesure) : LwMutex 0x8002450d, mutex 0x8002450d, semaphore 0x8002450d, mspace 0x0
[  27986.9] save ecrite dans boites.out.sav (131072 octets), original intact
[  35538.7] ERREUR : sceImeOpen 0x80100750
[  59963.9] R1: ECHEC, evolution
[  60806.7] fin : code 0
```

## 31/12/2026 — dn2cpp : cinquième essai console, cause du gel trouvée dans le pilote PVR (branche `dn2cpp`)

- **Console :** deuxième Vita (PCH-2000, 3.60), accord de Côme, un lancement, paquet `pkdnapp5`.
- **Résultat :** même gel, 18 s après le lancement, avant « changement de boite ». L'app s'est fermée seule après le relevé.
- **Cause :** tas de textures en RAM du pilote (4 Ko) agrandi par un bloc trop petit, puis utilisé alors qu'il est nul. Détail : `docs/DN2CPP_STUDY.md`.
- **Correctif essayé :** `ui32UNCTexHeapSize` à 1 Mo (`docs/dn2cpp/app/hote.cpp`). Insuffisant, voir l'entrée au-dessus.

```
[  18018.4] ERREUR : faute, le fil de l'ecran est suspendu par le systeme (485 tours faits, 18 ramassages)
[  18234.6] faute :   r0 00000000 = aucun bloc (0x80022007)
[  18239.4] faute :   r1 000012c0 = aucun bloc (0x80022007)
[  18312.1] faute :   lr 92d646a5 = libGLESv2+163805
[  18317.8] faute :   pc e00037d8 = SceLibKernel+34a8
[  19461.8] ERREUR : veille, arret force
```

## 29/12/2026 — dn2cpp : quatrième essai console, même gel, situé dans `glTexSubImage2D` (branche `dn2cpp`)

- **Console :** deuxième Vita (PCH-2000, 3.60), accord de Côme, un lancement, commit « chemins en « / » sur Vita ». Aucun dump, même après la faute voulue de la veille.
- **Résultat :** chemins corrigés (plus d'`errno 22`). Gel après « curseur x24 », comme au troisième essai. Le scénario n'atteint pas l'écriture d'une save.
- **Cause :** pas encore connue. Le fil de l'écran est suspendu par le système pendant un envoi de texture. Lecture et limites : `docs/DN2CPP_STUDY.md`.
- **Préparé pour le prochain run, pas encore lancé :** relevé complet de la faute (`app/veille.cpp`), étape « tout redessine » à la fin (`app/app.patch`).
- **À lire :** `apres la pose : save de travail ecrite`, `R1: OK`, puis, si l'app se fige, les lignes `faute :` (registres, modules, pile).

```
[  15161.2] curseur x24 : bouton a l'ecran 51.8 ms (pire 279.8)
[  36024.1] ERREUR : veille, plus d'image depuis 20 s (476 tours faits), 18 ramassages, verrou du GC libre
[  36042.7] veille : fil 40010291 pthread, etat 256, attente 0 sur ffffffff, priorite 159, coeur 2, 11509 ms de calcul
[  36048.2] veille :   pc e0003548 lr 92d643f5 sp 917fdf08 (code+0, code+0)
```

## 29/12/2026 — dn2cpp : troisième essai console, GPU OK, gel après 18 s (branche `dn2cpp`)

- **Console :** deuxième Vita (PCH-2000, 3.60), accord de Côme, un lancement, commit « libc de Sony pour le pilote GPU ». Aucun dump.
- **Résultat :** le pilote GPU s'ouvre, 21 ms par image quand le curseur bouge. L'app se fige à 17,7 s sur l'écran des boîtes, Côme l'a fermée. Le scénario n'est pas allé jusqu'à l'écriture d'une save.
- **Saves :** `fsync` n'y est pour rien (ligne `fichiers :`). dn2cpp fabrique des chemins en `\` sur Vita. Corrigé par `docs/dn2cpp/vita-chemins.patch`, pas encore relancé.
- **Gel :** cause inconnue. Ajouté : `docs/dn2cpp/app/veille.cpp`, et les messages du GC dans le journal.
- **À lire au prochain run :** aucune ligne `MkDir … errno 22`, puis `apres la pose : save de travail ecrite` et `R1: OK`. Si l'app se fige : `ERREUR : veille`, la pile de chaque fil en `code+…` (à passer à `arm-vita-eabi-addr2line -e pkdnapp.elf`, en ajoutant 0x81000000), puis un `.psp2dmp`.

```
[     47.4] fichiers : creation 0x40010283, ecriture 0x5, sync 0x0 et 0x0, fermeture 0x0, sync ux0 0x0, renommage sur un fichier 0x80010011, suppression 0x0, renommage 0x0
[   2102.0] gpu : EGL 1.4, OpenGL ES 2.0 build 1.8@869593, PowerVR SGX 543MP
[   2590.8] [systeme] MkDir(/ux0:/data/pkdnapp/\ux0:\data\pkdnapp\data\bank) : errno 22
[  17692.7] curseur x24 : bouton a l'ecran 51.3 ms (pire 255.3)
[  17726.0]     toile HorizontalStackLayout/20x20 : 24 fois, 0.4 ms      <- dernière ligne
```

## 29/12/2026 — dn2cpp : deuxième essai console, PKForge s'affiche, `R1: ECHEC` (branche `dn2cpp`)

- **Console :** deuxième Vita (PCH-2000, 3.60), accord de Côme, un lancement, commit « eboot safe ». Aucun dump.
- **Résultat :** le scénario va au bout, mais sans GPU (la libc de Sony manque au pilote) et sans qu'aucune save soit écrite. Causes, chiffres et limites : `docs/DN2CPP_STUDY.md`.
- **Corrigé, pas encore relancé :** libc de Sony préchargée par le noyau, repli de `fsync`, journal de chaque appel de fichier qui échoue.
- **À lire au prochain run :** `gpu : EGL 1.4` (pilote ouvert) et la ligne `fichiers :` (0x0 ou positif partout, sauf « renommage sur un fichier », dont l'échec est normal). Puis `save ecrite dans` et `R1: OK`. Un échec : `ERREUR : pilote refuse`, ou `[systeme] … errno`.

```
[   4654.4] premiere_image : 783.8 ms, memoire 41 Mo
[   2468.6] gpu : ERREUR, aucune config EGL RGBA8 + stencil 8 (0x3000)
[  72670.2] apres la pose : ECHEC, rien d'ecrit (Not moved. The file could not be read or written. Check the storage, then try again.)
[ 401233.9] R1: ECHEC, Pokemon non pose
[ 401267.5] fin : code 0
```

## 29/12/2026 — dn2cpp : premier essai console de l'app complète, ÉCHEC au démarrage (branche `dn2cpp`)

- **Console :** deuxième Vita (PCH-2000, 3.60), accord de Côme, un lancement.
- **Résultat :** l'app s'arrête en 54 ms, avant Main. Aucune image, aucune mesure. Son fil principal est refusé.
- **Cause :** eboot construit `UNSAFE`. Le noyau refuse alors `SCE_KERNEL_THREAD_ATTR_VM`, que le GC demande pour chaque fil. Trouvée dans les sources de Radical, qui a mesuré ce refus ; le code 0x8002000E n'est pas dans notre journal.
- **Corrigé :** eboot « safe », erreur de fil explicite, affichage par le processeur si le pilote GPU refuse. Pas encore relancé.
- La console n'a plus répondu au réseau quelques minutes après la fin de l'app. Côme confirme qu'elle va bien.

```
[      9.9] memoire : libre principale 119.0 Mo, CDRAM 112.0 Mo, PHYCONT 26.0 Mo ; tas GC 0.0 Mo dont 0.0 libres ; malloc 0.0 Mo (demarrage)
[     52.7] cpu : 444 MHz (demande 444, retour 0x0)
[     54.0] ECHEC : pthread_create 11
```

## 29/12/2026 — dn2cpp : comparaison plus dure et app complète, hors console (branche `dn2cpp`)

- **Fait :** les 4 745 tests de PKForge et de PKHeX, et 5 104 lignes de comparaison octet par octet, donnent les mêmes résultats que .NET sur PC et sous `qemu-arm`. L'app complète joue son scénario sur PC et sous `qemu-arm` (`R1: OK`). Le paquet Vita est construit (`docs/dn2cpp/app/`), pas encore lancé.
- **Détails, défauts trouvés et tailles :** `docs/DN2CPP_STUDY.md`.
- **Prochain run, à demander à Côme :** `VITA_IP=… ./deployer.sh`, titre `PKDN00002`. On doit voir `premiere_image`, puis `R1: OK` et `fin : code 0`. Un échec : `ERREUR`, `ECHEC`, `PINVOKE REFUSE`, ou pas de fin en 15 minutes.

```
[ 122117.2] PkForgeApp : scenario fini, memoire 294 Mo, GC 28 Mo     (qemu-arm)
[ 122117.4] R1: OK
```

## 29/12/2026 — dn2cpp : étude, puis PkProbe sur la console (branche `dn2cpp`)

Étude de dn2cpp à la place de Mono, demandée par Côme : `docs/DN2CPP_STUDY.md`. Le runtime actuel n'a pas changé.

- **Premier lancement (`pkdn1`) :** saves justes, puis plantage à la sortie et log vide. Corrigés dans `docs/dn2cpp/lanceur.cpp`.
- **Second lancement (`pkdn2`) : `PKDN: OK`.** Mêmes résultats que Mono et CoreCLR, 3,4 s depuis le lancement au lieu de 15,1, environ 70 Mo au lieu de 135.
- **Reste à savoir :** l'app complète, seulement convertie, ferait un eboot plus gros (environ 105 Mo, contre 84).

```
PKDN: OK
[hote] sortie 0 en 4197 ms, libre user au plus bas 171008 Ko
```

## 31/12/2026 — Run console 78 : candidate pour la v1, tout passe

Version `bacac61`, trois lancements sur la deuxième Vita, sans Côme. Aucune erreur, aucun plantage, saves d'origine intactes. Le run 77 (`989a83d`) avait passé le même parcours par boutons.

- **Parcours par boutons (code 0, 91 s) :** Écarlate, liste des Balls 0,92 s, objets tenus 0,98 s puis 0,64 (4,6 au run 76), enregistrement, sac 0,75 s avec ses icônes, puis Perle.
- **`FIABILITE: OK` :** 249 s, 27 Mo de mémoire principale libres et plus grand bloc 38,7 Mo à la fin.
- **Démarrage normal :** la main à 15,1 s.
- **Reste à avoir :** l'avis de Côme en jouant, avant de figer la v1.

## 31/12/2026 — Run console 76 : images et polices ouvertes, liste des Balls en 0,8 s

Trois lancements sur la deuxième Vita, aucune erreur, saves d'origine intactes.

- **`fopen` corrigé :** « image par chemin : lue ». Les listes, les fenêtres et Save data ont enfin la police en pixels de PKForge ; jusqu'au run 75, c'était la police de secours.
- **Liste des Balls :** 0,84 s avec toutes ses icônes (16,8 s sans icônes au run 74).
- **`FIABILITE: OK`**, code 0, 247 s ; 23 Mo de mémoire principale libres à la fin. Démarrage normal : la main à 15,1 s.
- **À corriger :** objets tenus sur Écarlate en 4,6 s. `ItemArt.Ready` contrôlait un fichier par objet (`patches/pkforge/0024` lit le dossier une fois), et PKForge refaisait la liste des noms pour chaque objet (`0025`).
- **Sac non atteint :** un appui à droite de moins que prévu.

## 31/12/2026 — Run console 75 : l'essai de lecture d'image plante, et montre la cause

Le lancement par boutons plante à 22,8 s dans `sk_stream_read` : mon essai lisait un flux de Skia sans vérifier qu'il s'était ouvert. Aucune save touchée.

- **Cause des icônes absentes :** le `fopen` de newlib appelle `_open_r`, pas `open`. Il recevait donc les chemins venus du code managé (« /ux0:/… ») sans la normalisation de `fs.c`, et échouait. Skia ne pouvait ouvrir par leur chemin ni les images du cache, ni les deux polices de `PixelFont` (remplacées en silence par celle par défaut).
- **Correction :** `fopen` est enveloppé comme `open` (`vita/shim/fs.c`). L'essai de `--boutons` ne lit plus de flux fermé.

## 31/12/2026 — Run console 74 : saves et démarrage normal bons, liste des Balls à refaire

Trois lancements sur la deuxième Vita, sans Côme (« tu peux [utiliser] la Vita autant que tu veux »). Saves d'origine intactes.

- **Démarrage normal (`--jouer`) :** la main à 16,5 s, aucune erreur.
- **`FIABILITE: OK` :** 9 passages sur 9 en 247 s, 127 Mo pris et 26 Mo de mémoire principale libres à la fin.
- **Boutons :** objets tenus avec leurs icônes (0,7 s). Le sac n'a pas été atteint : la première cartouche était Émeraude, pas Écarlate.
- **Échec, liste des Balls :** 16,8 s cache vidé, et sans icônes. Copier les icônes à part coûtait 0,37 s par fichier (ouverture, puis renommage). Skia ne semble pas lire une image par son chemin sur la console : `--boutons` le vérifie maintenant dans le log.

## 31/12/2026 — Côme rejoue la version 73 : le manque de mémoire ne revient pas

Même version que le run 73, deuxième lancement, code 0. 122 appuis, 0 erreur d'écran. Côme : « Ça tient ! » et « on se contente des 6 s » (enregistrement d'Écarlate).

- **Saves :** Écarlate enregistrée deux fois (3,3 Mo) puis rouverte, Lune, Perle et Émeraude ouvertes entre-temps. `pkforge.log` : aucune erreur, contre deux `OutOfMemoryException` au run 72.
- **Save écrite relue sur le Mac avec PKHeX :** hash interne valide, 365 Pokémon valides, un seul bloc changé sur 6 264 (l'équipe, 2 octets : une Ball et des PP Plus).
- **Mémoire à la fin :** tas 147 Mo pris et 11 libres, plus grand bloc 25 Mo, 14,7 Mo de gros objets hors du tas, 36 Mo de mémoire principale libre.
- **Vu en jouant :** 7,4 s à la première ouverture de la liste des Balls (37 icônes copiées une par une, 0,19 s chacune).

Corrigé ensuite :
- `patches/pkforge/0021`, `tools/item-icons.py` : les icônes d'objets viennent de PKHeX et partent dans `assets.pak` (735 objets, 0,5 Mo). Un objet sans icône montre la tuile « ? » de PKForge, dont le PNG était invalide ;
- `patches/pkforge/0022` : sans ICU, `Normalize` ne sépare pas les accents, et « Poké Ball » restait sans icône. Les recherches avec accent ailleurs dans PKForge ont la même limite ;
- `patches/pkforge/0023` : les icônes des Balls se lisent dans l'app, sans copie ;
- `--jouer` : l'app sans parcours de test ni fermeture automatique.

## 31/12/2026 — Run console 73 : neuf passages sur neuf, tas morcelé compris

Un lancement sur la deuxième Vita, `FIABILITE: OK`, aucun plantage ni manque de mémoire. Saves écrites au même sha256 que sur la machine de dev.

- **Gros objets hors du tas (D61) :** jusqu'à 29 Mo, puis ça redescend. 41 Mo de mémoire principale libres à la fin de l'essai.
- **Tour morcelé :** 10 blocs de 3 Mo gardés, plus grand trou 4 480 Ko. C'est moins sévère que voulu (Écarlate demande 3 188 Ko), donc l'essai ne remplace pas une partie.
- **Mémoire sans les déchets, à l'accueil :** 121 à 124 Mo au tour 1, 124 à 132 au tour 3. Aucune save fermée retenue, sur 8.
- **Écarlate :** ouverture 1,6 à 1,8 s, déplacer et écrire 6,1 à 6,5 s (13,0 au run 71, 8,1 au run 72).
- **Pas de partie :** l'app s'est fermée seule après dix minutes sans appui. Le défaut du run 72 reste à vérifier en jouant.

## 31/12/2026 — Run console 72 : Écarlate plus rapide, mais la mémoire morcelée arrête une vraie partie

Un lancement sur la deuxième Vita. L'essai automatique passe (`FIABILITE: OK`, saves au bon sha256), puis Côme joue 4 minutes (49 appuis).

- **Vitesse (D60) :** modifier Écarlate s'enregistre en 8,1 s au lieu de 13,0 ; ouverture 2,0 s au lieu de 2,7.
- **Échec en jouant :** « mémoire insuffisante » en modifiant une attaque dans Écarlate, puis en rouvrant la save. `OutOfMemoryException` en copiant la save (3 188 Ko). Le tas a 47 Mo libres, mais son plus grand trou fait 3 136 Ko. Rien n'est écrit, toutes les saves gardent leur sha256.
- **Corrigé ensuite, hors console (D61) :** gros objets du GC hors du tas, et contrôles de PKForge sans copie du fichier (`patches/pkforge/0019`, 2 215 essais de PKForge avec le même résultat avant et après). `--fiabilite` fait maintenant trois tours, dont un avec le tas morcelé exprès en trous de 3 Mo. Sous qemu-arm, l'écriture d'Écarlate passe à environ 540 ms aux tours 2 et 3.

```
17:17:28 Edit aborted (EditMon) : OutOfMemoryException, QuetzalFormat.LooksLike
17:17:49 Opening Pokémon Scarlet failed : OutOfMemoryException, SaveEngineSession..ctor
memoire : tas de l'app 152 Mo utilises, 47 Mo libres en morceaux, plus grand bloc 3136 Ko
```

## 31/12/2026 — Run console 71 : les trois saves passent, Perle comprise

Un lancement sur la deuxième Vita, `FIABILITE: OK`, aucun plantage, saves d'origine intactes. Les trois saves écrites ont le même sha256 que sur la machine de dev.

| Save | Ouverture | Déplacer et écrire | Mémoire sans les déchets, au retour à l'accueil |
|---|---|---|---|
| Écarlate | 2,7 s | 13,0 s | 121 Mo |
| Ultra-Lune | 0,5 s | 2,2 s | 122 Mo |
| Perle | 0,4 s | 1,6 s | 123 Mo |

- **Mémoire (D56, D57) :** 121 à 123 Mo d'une save à l'autre, contre 132 à 148 au run 70b. Aucune save fermée retenue.
- **Écarlate :** hash 638 ms, écrire les blocs 1 576, relire une save 1 833, contrôle avant écriture 4 732. Traité ensuite hors console (D60).
- **Ligne `ERREUR : veille` à 128 s :** elle vient des mesures finales, 21 s de calcul d'affilée sans image, pas de l'app.
- **Sonde du plus grand bloc fausse :** GCC avait retiré le `malloc` et le `free`. Corrigé.

## 31/12/2026 — Runs console 69 et 70b : trois vraies saves, et la mémoire qui manque à la troisième

Essai `--fiabilite` : pour chaque save `essai-*` (Écarlate, Ultra-Lune, Perle, trouvées par Côme), ouvrir, parcourir neuf boîtes, déplacer un Pokémon d'une boîte vers l'équipe aux boutons, écrire, relire le fichier écrit. Un lancement par run, sur la deuxième Vita. Aucun plantage, les saves d'origine gardent leur sha256.

| Save | Ouverture | Déplacer et écrire | Run 69 | Run 70b |
|---|---|---|---|---|
| Écarlate (3,2 Mo) | 2,7 s | 13,2 s | OK | OK |
| Ultra-Lune | 0,6 s | 2,5 s | OK | OK |
| Perle | 0,4 s | refusé | ÉCHEC | ÉCHEC |

- **Perle :** `OutOfMemoryException` sur une copie de 512 Ko pendant le contrôle avant écriture, avec 146 Mo utilisés. Rien n'est écrit. Porter le tas de 200 à 220 Mo (run 70b) n'a rien changé : retour à 200.
- **Saves écrites :** identiques à l'octet près à celles de la machine de dev, relues par PKHeX sous .NET.

```
[  57025.6] fiabilite, essai-ecarlate.sav : OK (page BoxBrowserPage)
[  82760.6] fiabilite, essai-lune.sav : OK (page BoxBrowserPage)
[  96083.9]   equipe vers boite, pose et ecriture en 640 ms : Not moved. Insufficient memory to continue the execution of the program.
```

Trouvé et corrigé ensuite, hors console :

- **Chaque save fermée restait en mémoire** (D56), avec sa page : environ 16 Mo par Écarlate. En G0, 5 saves retenues sur 5 avant, au plus une après, et pas toujours. `Fuites.cs` a donné le chemin (`PKPROBE_FUITES=1`).
- **Le tas morcelé** (D57) : patch runtime 0034. Vérifié sous qemu-arm avec un échec provoqué toutes les 40 allocations de grands objets.
- **Saves de 7e génération :** elles ne s'écrivaient pas du tout, faute de SHA-1, MD5 et AES (D58).
- **Polices :** lues d'un coup en mémoire (D59).
- **Relevé dans PKHeX, pas chez nous :** une save de 1re génération dont les boîtes n'ont jamais été rangées par le jeu garde un double du Pokémon quand on sort le seul occupant de la boîte courante.

## 31/12/2026 — Run console 68 : les boîtes s'ouvrent deux fois plus vite

Un lancement sur la deuxième Vita, au commit 0568d53, par-dessus le run 67b. `ACCUEIL: OK` à 88 s, aucune ligne `ERREUR`, `ECHEC` ni `veille`, saves au même sha256. Personne n'a joué (0 appui) : l'app a été fermée de l'extérieur après 10 minutes, donc sans code de sortie. Le ressenti reste à demander à Côme.

- **Ouvrir une save (D55) :** première fois 1 225 ms (2 039 au run 67), deuxième fois 539 ms (1 219 au run 67).
- **Page faite d'avance :** 1 037 + 536 ms la première fois, environ 820 + 270 ms ensuite. Au retour à l'accueil, un appui qui tombe pendant ce travail attend environ 1,1 s.
- **Menu d'un Pokémon :** 832 ms à la première ouverture (716 au run 67), 438 à la deuxième.
- **Pas de recul ailleurs :** la fiche défile à 16,2 ms par image, le parc dézoomé à 36 images par seconde. Mémoire : 126 à 127 Mo, stable pendant 8 minutes.

```
[  28206.4] ouvrir la save, tour 1 x1 : bouton a l'ecran 1225.3 ms (pire 1225.3)
[  32077.9] avance : page des boites gardee, construite en 822 ms, mise en page en 266 ms
[  32622.7] toucher la cartouche : 539.4 ms
```

## 31/12/2026 — Hors console : ouvrir les boîtes plus vite (D55)

- **Page des boîtes gardée d'avance :** en G0, la première image des boîtes passe de 72 à 23 mesures, et la construction de la page ne se fait plus à l'ouverture.
- **Premier curseur :** 47 mesures au lieu de 280, mise en page de 12,5 à 1,6 ms en G0 (217 ms au run 67 pour le même travail).
- **La fenêtre à 685 ms du run 67** est la carte d'un Pokémon du parc, d'après les 23 méthodes compilées à ce moment-là. Son premier dessin coûte 320 ms de toiles. Pas traité.
- **La fenêtre à 958 ms** n'est pas identifiée. Les lignes `tour lent` nomment maintenant la page ou la fenêtre qui a la manette.

## 31/12/2026 — Run console 67 : la fiche défile à 60 images par seconde

Un lancement sur la deuxième Vita (nouvelle adresse), avec le paquet run67b, par-dessus le run 66. 245,9 s, 32 appuis, code 0, `ACCUEIL: OK`, aucune ligne `ERREUR` ni `veille`, saves au même sha256.

- **Côme :** « C'est effectivement mieux ! », pour le défilement rapide et le menu START.
- **D54 est validé :** 16,0 ms par image sur les vingt dernières images d'un geste, 27,3 sur le geste entier, copie du fond comprise (37,2 au run 66). Une seule copie du fond.
- **Menu d'un Pokémon :** première ouverture en 716 ms, dont 147 de préparation (389 au run 66) ; deuxième en 441. Répété d'avance en 438 ms.
- **Reste lent :** sept tours de plus de 200 ms en 32 appuis. Ouvrir les boîtes : 1 147 ms, dont 1 015 de code de PKForge. Une fenêtre jamais ouverte : 958 ms, dont 410 de préparation.
- **JIT :** 175 méthodes. **Mémoire :** 35 Mo libres à la fin.

```
[  47008.1] fiche au doigt : les 20 dernieres, 1 copies du fond, 0 images verifiees, moyenne : 16.0 ms = mise en page 0.0 + positions 1.2 + toiles 0.6 + dessin 8.2 + affichage 6.0
[  47604.9] entree d'une fenetre : 147 ms de preparation (peindre 33, flush 43, envoi et copie 71, 0 methodes compilees), puis 6 images en 164 ms
[  86183.3] parc, dezoome : 35 images par seconde, mediane 27.0 ms
```

**Point ouvert, machine de dev seulement :** un lancement en JIT (x64) s'est arrêté sur un SIGSEGV à 0,9 s, avant l'accueil. Il n'est pas revenu en 20 lancements. Rien de tel sur la console, qui tourne en AOT.

## 29/12/2026 — Run console 66 : défilement à 27 images par seconde

Un lancement sur la deuxième Vita, par-dessus le run 65. 175,6 s, 6 appuis, code 0, `ACCUEIL: OK`, aucune ligne `ERREUR` ni `veille`, saves au même sha256.

- **Côme :** défilement « infiniment mieux », mais « ça saccade un poil quand je vais vite ». Le menu START ne s'ouvre « pas vraiment plus vite ».
- **Défilement :** 37,2 ms par image au lieu de 50,6. Positions 1,3 ms (14,4). Suite : D54.
- **Premier menu :** le travail en file passe de 661 à 68 ms, mais l'image prend 958 ms : première mise en page de la fiche (227), toiles (122), préparation de l'entrée (389 : lettres et icônes jamais dessinées), puis l'entrée elle-même (169). `Avance` dessine maintenant ce menu une fois au GPU, sans l'afficher. Le scénario l'ouvre deux fois et note les durées.
- **JIT :** 110 méthodes. **Mémoire :** 36 Mo libres à la fin.

```
fiche au doigt : 39 images, moyenne 37.2 ms = mise en page 0.0 + positions 1.3 + toiles 2.5 + dessin 16.7 + affichage 16.6
[  96412.9] entree d'une fenetre : 389 ms de preparation (peindre 158, flush 157, envoi et copie 70, 0 methodes compilees), puis 5 images en 169 ms
[  96447.2]   tour lent de 1069 ms (1 appuis, 111 ms de code de PKForge, 68 ms de travail en file, 0 methodes compilees), dont l'image : 958.3 ms
```

## 29/12/2026 — Run console 65 : la fiche défile encore lentement

Un lancement sur la deuxième Vita, au commit fbbe2e2. 354,8 s, 31 appuis, code 0, `ACCUEIL: OK`, aucune ligne `ERREUR` ni `veille`, saves au même sha256.

- **Côme :** le défilement au doigt « était comme avant, je dirais ». Aux boutons (START, « Edit », flèches), tout s'atteint. La consigne disait Croix par erreur : Croix prend le Pokémon.
- **Défilement (D53) :** 50,6 ms par image, environ 20 images par seconde. Il n'y a pas de mesure identique d'avant. Causes et correction : D53, « Suite ». Sous `qemu-arm`, « positions » passe de 3,9 à 0,7 ms.
- **Premier menu d'un Pokémon :** 1,3 s, dont 661 ms à préparer ses icônes (`PadMenu.IconOf` : PNG teinté, encodé, relu, bord cherché pixel par pixel). `Avance` les prépare maintenant sur son fil à part. Sous `qemu-arm`, les 260 ms correspondantes disparaissent.
- **JIT :** 110 méthodes en 291 ms (251 au run 64, sans appui).
- **Mémoire :** 36 Mo libres à la fin.

```
fiche au doigt : 39 images, moyenne : 50.6 ms = mise en page 0.0 + positions 14.4 + toiles 2.6 + dessin 17.0 + affichage 16.7 ; 0 mesures, 0 placements, 0 toiles, 29 noeuds dessines
[  78092.5] parc, dezoome : 36 images par seconde, mediane 26.7 ms
[ 292245.9]   tour lent de 1302 ms (1 appuis, 696 ms de code de PKForge, 661 ms de travail en file, 0 methodes compilees), dont l'image : 604.9 ms
```

## 29/12/2026 — Hors console : ce que coûte l'ouverture des boîtes

Un run `qemu-arm` échantillonné (cartouche ouverte puis quittée, cinq fois), piles rangées par `tools/piles.py` sous `HomePage.OpenSaveAsync`. 229 échantillons, piles bruitées : des ordres de grandeur, pas des mesures.

- **Environ 80 % :** la construction de `BoxBrowserPage`, surtout le panneau d'édition (`BuildEditor`, 42 %), presque tout dans MAUI. L'ouverture de la save elle-même : environ 10 %.
- **Garder la page préparée par `Avance` : écarté pour l'instant.** Son constructeur lit la save ouverte (nom, génération, réglages comme Hardcore) ; une page construite avant afficherait les choix d'une autre save. Il faudrait un patch de PKForge qui remet ces choix à jour. À reprendre si Côme trouve cette ouverture trop longue.

## 29/12/2026 — Run console 64b : la même app, jouée par Côme

Relance du build du run 64, sans rien installer. 354 s, 133 appuis, code 0, `ACCUEIL: OK`, aucune ligne `ERREUR` ni `veille`. `emerald.sav` intact, `emerald.out.sav` réécrit pendant la partie.

- **Côme :** l'ouverture des fenêtres « a l'air bien ». Il remarque deux choses sur la fiche d'un Pokémon : elle ne défile qu'au doigt, et peu d'images par seconde.
- **Ouverture des fenêtres :** 11 ouvertures, 91 à 408 ms de préparation, 0 méthode compilée pendant celle-ci. L'objectif de 160 ms n'est pas tenu : le JIT n'était pas la seule cause. Restent la première peinture (peindre 14 à 179 ms, flush 9 à 163) et la copie de l'écran, 63 à 71 ms quelle que soit la fenêtre.
- **JIT :** 487 méthodes pour 133 appuis (1 141 pour 49 au run 63).
- **Défilement :** pendant la tranche de 30 s où la fiche a sans doute défilé (positions à 3,3 ms par image, contre 0,2 ailleurs), 42,9 ms par image en moyenne, une sur dix au-delà de 69. Corrigé hors console (D53).
- **Seulement au doigt :** c'est PKForge. Aux boutons, on entre dans la fiche par le menu du Pokémon (« Edit »), et le défilement suit le curseur.
- **Reste :** trois appuis à 1,1-1,2 s de code de PKForge, sans méthode compilée (la page des boîtes, 90 mesures ensuite).

```
[ 137358.8]   244 images, mediane 28 ms, une sur dix au-dela de 69, 15 methodes compilees ; moyenne : 42.9 ms
[ 146304.6] entree d'une fenetre : 408 ms de preparation (peindre 179, flush 163, envoi et copie 66, 0 methodes compilees), puis 10 images en 161 ms
[ 354226.2] memoire : libre principale 37.0 Mo, CDRAM 63.0 Mo, PHYCONT 2.0 Mo (fin de Main)
```

## 29/12/2026 — Run console 64 : heure locale et parc dézoomé validés, fenêtres pas encore mesurées

Un lancement sur la deuxième Vita, par-dessus le run 63, au commit c0de706. 680 s, code 0, aucune ligne `ERREUR` ni `veille`, saves au même sha256. Personne n'a appuyé : l'app s'est fermée au bout de dix minutes, donc aucune fenêtre ne s'est ouverte à la main.

- **D51 est validé :** `heure : locale = UTC +60 minutes`.
- **Parc dézoomé :** 36 images par seconde (24 au run 61, 36 au run 59).
- **D52 :** 251 méthodes compilées par le JIT en 756 ms. Le run 63 en avait 1 141, mais avec 49 appuis en plus.
- **Mémoire :** 39 Mo libres à la fin.
- **`ACCUEIL: ECHEC, son du badge` :** fausse alerte. La fanfare a duré 3 797 ms, le contrôle en exigeait 3 800 (3 813 et 3 800 aux runs 62 et 63). Il accepte maintenant dès 3 600.
- **Fin du mode libre :** elle vient maintenant après dix minutes sans appui, au lieu de dix minutes en tout.
- **Fenêtres :** voir le run 64b, la relance à la main du même build.

```
[   3342.6] heure de l'app : 19:33, UTC 18:33
[  10785.8] premiere_image : 4442.6 ms, memoire 55 Mo
[  71749.1] parc, dezoome : 36 images par seconde, mediane 26.5 ms
[ 107041.4] jit : 251 methodes hors AOT, 756 ms de compilation
[ 679866.6] memoire : libre principale 39.0 Mo, CDRAM 68.0 Mo, PHYCONT 2.0 Mo (fin de Main)
```

## 29/12/2026 — Hors console : moins de code compilé pendant le jeu

- **Fenêtres (D52) :** quatre à cinq fois moins de méthodes compilées par le JIT, sur des suites de boutons jamais capturées.
- **Heure locale (D51) :** vérifiée en G0.
- **Crédits du parc :** l'auteur du portrait est cité même quand le sprite a le sien (relecture, point 12).
- **`tools/fetch-pmd.sh`** distingue les 404 des autres échecs et refuse un PNG coupé (point 13). Relancé sur le paquet du run 63 : il était complet, le nouveau est identique.

## 29/12/2026 — Run console 63 : portraits et animations du parc

Un lancement sur la deuxième Vita (PCH-2000, 3.60), par-dessus le run 62. 593 s, dont environ 50 s de jeu dans le parc (49 appuis). Code 0, `ACCUEIL: OK`, aucune ligne `ERREUR` ni `veille`. Les deux saves ont gardé leur sha256.

- **D50 est validé.** Côme voit la vraie animation et le portrait. `pmd.pak` est lu, aucun accès au réseau n'est signalé.
- **Mémoire :** 128 Mo pour l'app au lieu de 125, 38 Mo libres à la fin.
- **Tas de la libc de Sony :** 1,7 Mo utilisés sur les 8 du départ. Il n'a jamais grandi : 4 Mo suffiraient.
- **Vitesse du parc :** 812 images dans les 30 dernières secondes de jeu, soit 27 par seconde. Côme : aussi fluide qu'avant, semble-t-il.
- **La mesure automatique ne vaut rien cette fois :** le message « While you were away » était ouvert, et il a pris le zoom pour lui. Le scénario ferme maintenant ces messages avant de mesurer, et signale une mesure faussée.
- **« Il n'a pas vraiment voulu bouger » (Côme) :** c'est le rythme de PKForge. Un Pokémon marche vers une activité puis s'y arrête, jusqu'à 35 s pour une sieste. `ParkLife` avance au temps réel, quelle que soit la vitesse d'affichage.
- **Non vérifié :** l'horloge de l'app est en UTC (`TZ=UTC` dans `host/main.c`). Le matin, le soir et la nuit du parc arrivent donc une heure trop tard en France, deux en été.

```
[  54475.8] pmd.pak : 33030 fichiers
[ 590072.6]   812 images, mediane 29 ms, une sur dix au-dela de 69, 20 methodes compilees
[ 592849.1] memoire : tas de la libc de Sony, forme 0, en Ko : 8192 8192 1679 1679 0 0
```

## 29/12/2026 — Run console 62 : 38 Mo de mémoire libre, plus de blocage de 3 à 4 s

Un lancement sur la deuxième Vita (PCH-2000, 3.60), par-dessus le run 61. 281 s, 46 appuis, code 0, `ACCUEIL: OK`, aucune ligne `ERREUR` ni `veille`. `emerald.sav` a gardé son sha256. Commit 108f29e.

| | Run 61 | Run 62 |
|---|---|---|
| Première image, depuis le lancement | 11,8 s | 11,3 s |
| Mémoire principale libre à la fin | 6 Mo | 38 Mo |
| Mémoire de l'app, au plus haut | 146 Mo (558 s) | 125 Mo (281 s) |
| Croix sur un Pokémon du parc | un blocage de 3,8 s | aucun tour lent autour du cri |
| Save écrite | un tour de 4,1 s ensuite | 0,46 s |
| Tour le plus lent | 4,1 s | 1,15 s |

- **D49 est validé.** Le tas de la libc de Sony grandit à la demande et le pilote s'en contente.
- **Les blocages ne sont pas revenus**, donc leur cause reste inconnue. La partie était deux fois plus courte et moins chargée : ce n'est pas une preuve qu'ils ont disparu.
- **Les tours de 0,3 à 1 s** restants viennent surtout du premier dessin d'une fenêtre (« dessin » 300 à 500 ms).
- **Retour de Côme :** Croix dans le parc « fonctionne bien ». Un carré vide en bas à gauche : le portrait du Pokémon, que PKForge télécharge chez PMDCollab. Sans réseau, il manque.
- **Save :** les attaques changées sur un Pokémon de l'équipe sont dans `emerald.out.sav`.

```
[    131.3] gpu : tas de la libc de Sony, 64 Mo au plus, 8 Mo au depart
[    193.3] gpu : module vs0:sys/external/libc.suprx -> 0x8002d013 (status 0)
[ 253262.3] save ecrite dans emerald.out.sav (131072 octets), original intact
[ 281308.2] memoire : libre principale 38.0 Mo, CDRAM 66.0 Mo, PHYCONT 2.0 Mo (fin de Main)
```

### Fait ensuite, hors console seulement

- **Seuils du ramassage à la main :** 167 et 182 Mo, au lieu de 135 et 150, pour suivre le tas de 200 Mo.
- **Images du parc (D50) :** portraits et animations de marche, de repos et de sommeil, dans `pmd.pak`. Vus en G0 : la fiche montre le portrait selon l'humeur, et le Pokémon marche.

## 29/12/2026 — Run console 61 : plus d'app figée, première fois en 3.60

Un lancement, sur la deuxième Vita de Côme (PCH-2000, 3.60, 10.0.0.22), en installation complète. 558 s, 191 appuis, code 0, `ACCUEIL: OK`, aucun dump, aucune ligne `veille`. `emerald.sav` a gardé son sha256. Commit 35296bb.

Cette Vita est sur le Wi-Fi local mais volontairement coupée d'internet : ne rien changer à son réseau.

| | Run 59 (3.65) | Run 61 (3.60, autre console, premier lancement) |
|---|---|---|
| Première image, depuis le lancement | 11,8 s (run 57) | 11,8 s |
| Équipe, carte soulevée | 225 ms par image | 28 |
| Ramassages à la main | 19, de 1,1 s | 2, de 0,5 s |
| Parc, vue normale | 28 ms par image (run 57) | 32 |
| Parc dézoomé | 36 images par seconde | 24 |

- **D48 est validé** sur un lancement : le blocage était intermittent, il faudra d'autres runs pour en être sûr.
- **Le parc dézoomé est plus lent** qu'au run 59, sans cause connue. Ce n'est pas la même console, et les images de Pokémon n'y étaient pas encore en cache.
- **Retours de Côme :** parc dézoomé « pas parfait mais ça tient », « encore un petit freeze » au cri sans en être sûr, déplacement dans l'équipe « ok » avec un peu moins de fluidité.

### Ce qui reste, d'après le log

- **La mémoire monte** de 117 à 146 Mo en 6 minutes de jeu. L'animation d'arrivée au parc a alors échoué (`OutOfMemoryException` dans `Ressources.Lire`, vue dans `pkforge.log` seulement). `LoadGateAsync` décode trois cartes entières de 5,5 Mo pour n'en garder qu'un coin.
- **Le premier cri** était bien chargé d'avance, mais le même appui a pris 3,3 s de code de PKForge.
- **Un tour de 4,1 s** après une save écrite, dont 3,5 s hors de l'image et hors d'un appui : du travail envoyé au fil de l'écran, que le log ne nomme pas.

```
[ 379468.0]   tour lent de 4063 ms (0 appuis, 0 ms de code de PKForge, 7 methodes compilees), dont l'image : 525.6 ms
[ 496171.5] ramassage a la main : 146 -> 141 Mo en 528 ms
[ 507033.2]   tour lent de 3817 ms (1 appuis, 3262 ms de code de PKForge, 39 methodes compilees), dont l'image : 553.1 ms
```

### Fait ensuite, hors console seulement

- **Le même appui sur Croix** prend 0,18 s sous `qemu-arm`, contre 3,3 s sur la Vita : le calcul ne l'explique pas. Un accès aux fichiers est probable, sans preuve.
- **Le log nomme ce qui bloque :** `acces lent` pour un appel aux fichiers de plus de 100 ms (`vita/shim/fs.c`), `travail en file` pour un travail de plus de 200 ms sur le fil de l'écran, avec la méthode de PKForge.
- **Arrivée au parc (patch 0015) :** chaque couche de la carte est réduite à la scène dès sa lecture, au lieu de trois couches entières en même temps. Image identique au pixel près en G0.
- **Ressource refusée faute de mémoire :** un ramassage, une ligne `ERREUR`, et un second essai.
- **Mémoire :** en G0, ouvrir et fermer cinq fois le parc, ou les menus d'une save, reste stable (94 et 92 Mo). Pas de fuite trouvée. La hausse du run 61 vient d'autre chose, encore inconnu. Il restait 62 Mo de CDRAM libres.
- **Vérifié :** `ACCUEIL: OK` en G0 avec le GPU, compilation Vita.

## 29/12/2026 — Run console 60 : app figée avant la première image, cause trouvée

Un lancement. Écran noir, rien dans le log après 11,0 s, pas de dump. Le bouton PS répondait, Côme a quitté l'app. Les trois saves ont gardé leur sha256. Rien de ce que ce run devait mesurer n'a été mesuré.

```
[  10796.1] mono[-:message] vita-jit : alloc 0x97240000 + 64 Ko (decalage 0x40000)
[  11024.2] accueil_construit : 3360.4 ms, memoire 52 Mo
```

### La cause : deux verrous de Mono pris dans l'ordre inverse (D48)

- Écrire du code sur la Vita passe par un verrou unique, ajouté par le patch 0014. `mono_codegen` le gardait pendant qu'il prenait les verrous du chargeur, des images et du gestionnaire mémoire.
- Un autre fil, qui tient le verrou du gestionnaire mémoire, demande le verrou d'écriture quand il lui faut un nouveau bloc. C'est la ligne `alloc` ci-dessus. Chacun attend l'autre, puis le fil de l'écran s'arrête à sa prochaine compilation.
- **Reproduit sous `qemu-arm`**, en y activant ce verrou, qui n'existe que sur la Vita : 2 lancements sur 3 figés juste après `accueil_construit`, dont un sans aucun délai ajouté. C'est la cause très probable du run 60. Sans dump, ce n'est pas une preuve directe.
- Le défaut date du patch 0014. Les fils de D46 et D47 compilent pendant le démarrage, ce qui rend la rencontre plus fréquente.

### Corrigé, validé au run 61

- **`patches/runtime/0031` :** le verrou d'écriture est toujours pris en dernier. Avec un contrôle temporaire qui signale tout verrou pris pendant une écriture : 10 endroits avant, aucun après. 4 lancements sur 4 vont jusqu'à `ACCUEIL: OK`, dont 2 avec des écritures ralenties de 2 ms.
- **`host/veille.c` :** si l'écran n'avance plus pendant 20 s, l'état de tous les fils va dans le log. À 90 s sans avancer ni calculer, l'app s'arrête d'elle-même et laisse un dump.
  Essayé en G0 avec un blocage provoqué : signalé, puis arrêté. Aucun signalement sur un parcours normal. La partie propre à la Vita (état des fils, dump) n'est que compilée.

## 29/12/2026 — Run console 59 : parc dézoomé fluide, et trois lenteurs trouvées

Un lancement de 613 s, dont 512 s de jeu (179 appuis). Code 0, pas de plantage ni d'erreur d'écran. Les trois saves ont gardé leur sha256.

| | Run 57 | Run 59 |
|---|---|---|
| Première image, depuis `Main` | 5,0 s | 4,9 s |
| Cartouches prêtes, même départ | 8,5 s | **9,9 s** |
| Parc dézoomé | 4 images par seconde | 36 |
| Choisir la save, 1er puis 2e tour | 0,73 puis 0,29 s | 0,69 puis 0,17 s |
| Ouvrir Bank | 1,08 s | 0,90 s |
| Ouvrir Saves | 1,38 s | 1,17 s |

- **D47 :** 13 756 méthodes préparées en 1,8 s, première save ouverte à part en 0,4 s. Le gain sur les fenêtres est petit (0,2 s), et les pages construites pendant la lecture des saves ont retardé les cartouches de 1,5 s.
- **`ACCUEIL: ECHEC`, à cause du scénario :** trois appuis sur Rond n'ont pas suffi à fermer les messages du parc. Côme en sort bien avec Rond.
- **Validés par Côme :** la fanfare, les cris, l'explorateur de dossiers, la sortie du parc.
- **Lenteurs vues par Côme :** la caméra du parc dézoomé, le premier cri, un Pokémon déplacé dans l'équipe.

### Les causes, dans le log

- **Un gel de 1,1 s, 19 fois.** `Programme.Suivre` ramassait la mémoire au-dessus de 135 Mo. Elle est restée au-dessus : deux ramassages complets, jusqu'à toutes les 20 s, pour rien. Un de ces gels tombe pendant la visite du parc. C'est la cause probable du gel de la caméra, pas une certitude.
- **La ligne « suivi »** fige aussi l'écran 150 ms toutes les 30 s : `GC.GetTotalMemory` parcourt le tas.
- **Équipe : 225 ms par image**, tant qu'une carte est soulevée, au lieu de 31. Sa taille change à chaque image, donc ses textes et ses contours étaient refaits.
- **Premier cri : 2,5 s**, dont 2,0 à lire la liste de `cris.pak` et à compiler 154 méthodes sur le fil de l'écran.

```
[ 209657.2]   tour lent de 227 ms […] toiles 59.8 + dessin 126.5 + affichage 40.2
[ 425752.7]   tour lent de 2518 ms (1 appuis, 1979 ms de code de PKForge, 154 methodes compilees)
[ 507049.1] memoire apres ramassage a la main : 145 Mo, 145 Mo sans les dechets
```

### Corrigé ensuite, hors console seulement

- **Mémoire :** un seul ramassage, et seulement 12 Mo au-dessus du plus bas atteint depuis le dernier. Au-dessus de 150 Mo, un toutes les 2 minutes au plus. Le suivi ne parcourt plus le tas.
- **Équipe (patchs 0013 et 0014) :** la carte soulevée est peinte une fois puis agrandie, et le tracé du fond garde son chemin. En G0, une texture part au GPU 0 à 7 fois en 10 s, au lieu d'environ 200.
- **Cri :** la réponse passe par un autre fil, et un cri est chargé d'avance sans être joué. Sous `qemu-arm`, le premier ne fige plus l'écran (0,54 s avant).
- **Cartouches :** les pages se préparent après elles, quand rien ne bouge depuis 0,4 s.
- **Vérifié :** `ACCUEIL: OK` et `R1: OK` en G0, `ACCUEIL: OK` sous `qemu-arm` en AOT.

## 29/12/2026 (suite) — Les fenêtres s'ouvrent plus vite, hors console

- **Outil :** `PKPROBE_SAMPLE_PILES=1` et `tools/piles.py` disent quel code de PKForge appelle ce qui coûte.
- **D47 :** classes, première save et pages préparées d'avance. Sous `qemu-arm`, les boîtes s'ouvrent en 0,77 s au lieu de 1,16.
- **Fond des boîtes (patch 0012) :** 85 ms par image au lieu de 280 sous `qemu-arm`. Changer de boîte en profite aussi.
- **Vérifié :** `ACCUEIL: OK` et `R1: OK` en G0, `ACCUEIL: OK` sous `qemu-arm` en AOT, compilation Vita. La capture des boîtes ne diffère que de 1 sur 255 au plus.
- **Pas mesuré sur la Vita.** Le gain peut y être différent.

## 29/12/2026 — Run console 57 : plus rapide partout, sauf à l'ouverture des fenêtres

Un lancement de 229 s, dont 138 s de jeu (61 appuis). Pas de plantage, de dump ni de ligne `ERREUR`. Les trois saves ont gardé leur sha256.

| | Run 54 | Run 57 |
|---|---|---|
| Première image | 14,6 s | 11,8 s |
| Cartouches prêtes | 22,8 s | 15,3 s |
| Ouvrir le Poképark | 6,5 s | 3,5 s |
| Image du parc, vue normale (médiane) | 60 ms | 28 à 31 ms |
| Image du parc, dézoomé | pas mesurée | environ 230 ms |
| Ouvrir Bank | 1,07 s | 1,08 s |
| Ouvrir Saves | 1,45 s | 1,38 s |
| Méthodes compilées au JIT | 2 642 | 896 |

- **D46 validé :** le pilote s'ouvre en 2,8 s à côté, et l'app ne l'attend pas (0 ms). `Main` commence à 2,0 s au lieu de 3,7.
- **D43 et D44 :** pas d'erreur, mais les premières ouvertures de fenêtres ne sont pas plus rapides. À la main, 0,3 à 1 s par fenêtre.
- **`ACCUEIL: ECHEC`, deux fois à cause du scénario :**
  - la fanfare a duré 3,83 s (de 20,09 à 23,93), la bonne durée. Le scénario comptait aussi 1,2 s de préparation ;
  - le Poképark affichait « While you were away », et le premier Rond ne ferme que ce message. Côme est bien sorti du parc.
- **Son (D45) :** pas encore entendu, Côme avait ses AirPods. Pas de cris : `fetch-cris.sh` refusait 116 fichiers `.ogg` de PokeAPI qui sont des MP3 ou des WAV. Il les accepte maintenant, et le lecteur les ouvre.
- **Pas essayé :** l'explorateur de dossiers (Triangle sur l'accueil), la musique.
- **Côme :** « ça marche bien, forcément dès qu'on dézoome le framerate s'effondre », et « j'ai l'impression que ce n'est pas encore parfait ».

```
[   6441.1] gpu : pilote attendu 0 ms
[  11834.4] premiere_image : 4972.0 ms, memoire 56 Mo
[ 118814.7]   994 images, mediane 28 ms, une sur dix au-dela de 30
[ 163123.2]   tour lent de 230 ms […] toiles 189.7 + dessin 35.2
```

### Corrigé ensuite, hors console seulement

- **Poképark dézoomé (patch 0011) :** le monde fait alors 962x546 pixels, peints au CPU à chaque image. Il est maintenant dessiné droit sur la toile, par la carte graphique, avec tout le décor dans une seule texture. En G0, la peinture passe de 5,8 à 1,0 ms, et l'image est la même au pixel près, à un Pokémon qui marche près. `ACCUEIL: OK` et `R1: OK`.
- **Scénario :** il ferme le message du parc, mesure la fanfare depuis son départ, et mesure les images par seconde du parc de près et dézoomé (`parc, dezoome`).

### Prochain run (59)

Le run 58 n'a pas eu lieu : Côme a préféré attendre l'ouverture des fenêtres, pour un seul essai.

- **À voir dans le log :**
  - `chauffe : … methodes preparees`, puis quatre lignes `avance : …`, sans exception ;
  - `choisir la save` et l'ouverture de Bank et Saves, plus courtes qu'au run 57 (2,7 s entre la fenêtre et les boîtes, 1,08 s, 1,38 s) ;
  - `parc, dezoome`, au moins 15 images par seconde (4 au run 57) ;
  - `ACCUEIL: OK`.
- **À écouter :** la fanfare du badge, un cri en ouvrant une fiche. **À essayer :** Triangle sur l'accueil, pour relier un dossier.
- **Échec :** un décor abîmé une fois dézoomé (bords de sprites, morceaux manquants), un accueil qui se fige après l'arrivée des cartouches, un dump.

## 28/12/2026 (suite) — Les sons et le démarrage, hors console

La Vita est prise par un autre projet. Rien n'a tourné sur la console.

- **Sons (D45) :** fanfares, cris et musique passent par le code de PKForge. En G0, l'enregistrement du mélange contient la fanfare du badge, les musiques MP3 et FLAC à la suite, et un cri à l'ouverture d'une fiche. Un fichier illisible est sauté. Celle de l'évolution est jouée dans le scénario des boîtes.
- **Démarrage (D46) :** pilote graphique ouvert à part, 55 .dll ouvertes au lieu de 72, 183 méthodes au JIT au lieu de 285.
- **Vérifié :** `ACCUEIL: OK` et `R1: OK` en G0, compilation Vita (71,8 Mo de code).
- **Pas de gain mesuré au démarrage :** `qemu-arm` n'a ni disque lent ni pilote de la Vita. Gain attendu sur la console : 3 à 4 s sur 14,6.
- **Cris :** les cris rétro et modernes partent dans `cris.pak` (`tools/fetch-cris.sh`, à lancer sur le Mac avant de préparer le paquet). Vérifié en G0 avec des cris factices ; le script n'a téléchargé aucun vrai cri.

## 28/12/2026 — Fenêtres plus rapides à la première ouverture, hors console

Le run 55 (Poképark plus fluide) est préparé mais pas lancé : Côme préfère un essai groupé. Rien n'a tourné sur la Vita dans cette session.

- **Constat (log du run 54) :** une fenêtre déjà vue prend 90 ms, plus les 160 ms d'animation voulues. À la première ouverture, 230 à 820 ms, avec des dizaines de méthodes compilées sur place.
- **D43 :** 1 654 méthodes au JIT, puis 331, dans le même scénario sous `qemu-arm`. L'accueil est prêt en 4,0 s au lieu de 4,8.
- **D44 :** `log.txt` est écrit par un fil à part. Gain attendu : 15 à 20 ms par ouverture de fenêtre.
- **Vérifié en G0 :** `ACCUEIL: OK` et `R1: OK`, sans erreur, `log.txt` identique à la sortie standard. Compilation Vita : 72,1 Mo de code (71,0 avant).
- **Pas de gain mesuré :** la première ouverture des boîtes, environ 1,3 s sous `qemu-arm` avant comme après.
- **Deuxième visite d'un écran :** Bank passe de 417 ms à 154 ms à la quatrième ouverture, Saves de 531 à 237 ms à la troisième. Le profil n'a plus de point chaud : la suite demande des mesures sur la console.
- **Relecture de la PR 15 :** quatre défauts corrigés. Une save plus récente que sa sortie `.out.sav` est maintenant lue à sa place ; une liste qui s'allonge défile jusqu'au bon endroit ; toute ligne d'erreur attend d'être écrite ; une save que PKForge veut effacer est renommée. Le scénario de l'accueil vérifie les deux premiers et le dernier.
- **La Vita est prise par un autre projet :** le paquet du run 56 est à refaire avec ces corrections avant de le lancer.
- **Prochain run (56), un seul lancement :** les correctifs du Poképark et ceux-ci. À voir dans le log : `ACCUEIL: OK`, `methodes :` avec moins de 1 000 au JIT (2 642 au run 54), des premières ouvertures plus courtes, et le Poképark prêt en moins de 5 s. Échec : un dump, une ligne `ERREUR`, moins de 8 Mo libres, ou un log coupé.

## 23/12/2026 — Run console 54 : `ACCUEIL: OK`, l'accueil de PKForge marche sur la Vita

Un lancement de 343 s, dont 4 min 20 de jeu (184 appuis), sans plantage, dump ni erreur. Les saves présentes ont gardé leur sha256.

- **Validé (D42) :** bienvenue, cartouche aux boutons et au doigt, boîtes, Bank, Saves, Poképark, et les sticks.
- **Mémoire :** 136 Mo au plus, 12 Mo libres au plus bas.
- **Poképark, ouverture :** 6,5 s avant la première image, puis une image de 4,6 s. Le décor n'était pas encore là 10 s après l'ouverture (capture du scénario). Côme l'a bien vu ensuite.
- **Poképark, caméra :** image médiane de 60 ms, dont 44 pour peindre le parc. Côme : « moyen fluide ».
- **Second écran :** PKForge affiche le réglage, mais l'hôte répond toujours qu'il n'y en a pas (`UnSeulEcran`). L'éteindre ne change rien.
- **Pas essayé :** relier un dossier, ouvrir un fichier.
- **Côme :** « Ouah ça me semble très propre !! »

```
[  81425.7] ACCUEIL: OK
[ 139869.1]   160 images, mediane 60 ms, une sur dix au-dela de 67 ; moyenne : 56.4 ms = […] toiles 44.1 + dessin 8.0 + affichage 4.1
```

### Corrigé ensuite, hors console seulement

- **Caméra (patch 0009) :** SkiaSharp recopie une image encore modifiable à chaque dessin, soit 5,5 Mo par image pour le sol. Le sol et les objets sont figés. Peindre le parc : 2,2 -> 1,1 ms sur la machine de dev.
- **Ouverture (patch 0010) :** l'écran attendait le calcul des chemins de toute la carte. Même résultat, 148 -> 20 ms sur la machine de dev pour le premier calcul ; l'image longue passe de 3,7 à 1,1 s sous `qemu-arm`.
- **Décor :** la première version du patch 0009 lisait une propriété native à chaque pixel. Décor prêt en 2,3 s sous `qemu-arm`, contre plus de 3,5 s.

## 23/12/2026 — L'accueil de PKForge, hors console

`--accueil` ouvre la `HomePage` d'origine (D42). Rien n'est encore validé sur la console.

- **Ce qui passe sur la machine de dev :** bienvenue, choix d'une cartouche (boutons et tactile), boîtes, retour, Bank, Saves, Poképark. L'explorateur relie un dossier et trouve ses saves. Un Pokémon envoyé depuis une boîte apparaît dans la Bank et dans le parc.
- **Saves :** après des écritures depuis l'accueil, `emerald.sav` et `pleine.srm` ont gardé leur sha256. L'écriture est dans `pleine.srm.out.sav`.
- **Mémoire (Skia au CPU, JIT) :** 70 Mo à l'accueil, 94 à 96 avec la Bank, 94 à 102 au Poképark avec le patch 0009 (122 sans).
- **`assets.pak` :** 31 Mo au lieu de 9,6 (parc, œufs, jaquettes et logos des jeux).
- **Commandes :** les sticks sont lus par `host/entrees.c`. Le stick gauche sert de croix, sauf dans le Poképark.
- **Limites :** pas de réseau (D39), donc pas de portrait dans la fiche du parc. Les fonds de boîtes des autres jeux qu'Émeraude ne sont pas livrés.

### Run 54, à préparer pour Côme

- **Lancer :** `PkForgeApp.dll --accueil --libre`, un lancement.
- **À voir dans le log :** `ACCUEIL: OK`, puis `a toi :`. Les lignes `memoire` et `suivi :` donnent la place libre.
- **Échec :** `ACCUEIL: ECHEC, …` avec l'étape en cause, un écran noir, un `.psp2dmp`, ou une save d'origine modifiée.

## 23/12/2026 — Run console 53 : `R1: OK`, et l'app nettement plus rapide

Un lancement de 7 minutes, dont 5 de jeu, sans plantage, dump ni erreur, `emerald.sav` inchangée. Le scénario passe en entier en 115 s. Le run 52 (Mono en `-O0`) n'est pas repris dans la comparaison.

| | Run 51 | Run 53 |
|---|---|---|
| Déplacement du curseur (médiane) | 99 ms | 73 ms |
| Déplacement dans le menu | 130 ms | 67 ms |
| Ouvrir le menu du Pokémon | 1 132 ms | 941 ms |
| Ouvrir le Pokédex pour créer | 13 219 ms | 907 ms |
| Démarrage (`total_depuis_main`) | 14,5 s | 14,2 s |

- **D41 et `patches/skia/0003`, validés.** Pendant la partie, l'image médiane est entre 31 et 57 ms.
- **D37, validé :** 100 à 490 ms de préparation, puis 6 à 10 images en 160 à 180 ms.
- **Mémoire :** 12 Mo libres au plus bas.
- **Ce qui reste lent :** 81 tours de plus de 200 ms. Souvent le premier dessin d'une fenêtre (400 à 770 ms), parfois le code de PKForge (jusqu'à 2,3 s) ou le JIT (165 méthodes dans un tour de 1,6 s ; 2 102 en tout).
- **Côme :** « C'est pas parfait mais c'est déjà énormément mieux !!!! »

```
[ 115028.7] R1: OK
[  29783.7] curseur x24 : bouton a l'ecran 73.2 ms (pire 250.3)
[  88808.7] creer un Pokemon x1 : bouton a l'ecran 906.7 ms (pire 906.7)
```

## 23/12/2026 — Run console 52 : création et Pokédex réparés, mais Mono en -O0 par erreur

Un lancement de 9 min 30 (153 appuis), sans plantage, dump ni erreur, `emerald.sav` inchangée. `R1: ECHEC, Pokemon non pose` : faux échec, la save de travail est écrite 340 ms après la vérification du scénario. Côme a bien déplacé un Pokémon à la main.

- **Erreur de build :** `tools/build-runtime.sh`, relancé pour le patch 0027, compile en Debug par défaut. Le runtime du run 52 est en `-O0` (`mono_method_to_ir` fait 0x4b0b8 octets au lieu de 0x17438). Le démarrage passe de 14,5 à 22,8 s, et une toile identique de 4,5 à 7,0 ms. **Les durées de ce run ne se comparent pas à celles du run 51.** `tools/build-host.sh` refuse maintenant un Mono d'une autre configuration.
- **Patch 0027, validé :** `creer un Pokemon` 13 219 -> 1 452 ms, espèce choisie après 3,2 s, création et évolution faites.
- **D41, validé pour l'affichage** (Côme ne voit rien de mal placé) : positions 14 -> 1,5 ms, 9 mesures au lieu de 24. Curseur 99 -> 87 ms malgré le `-O0`.
- **D37 :** redessiner la fenêtre à chaque taille refait tous ses textes : 2 images en 160 à 660 ms. À refaire.
- **Mémoire :** 121 Mo au plus, 11 Mo libres au plus bas.
- **Côme :** « Tout semble un peu plus rapide mais y a encore quand même un ralentissement général. »

### Run 53 préparé

- Mono de nouveau en Release.
- Entrée des fenêtres : la fenêtre est peinte et copiée une fois, puis posée sur la page redessinée.
- `patches/skia/0003` : pages de 512x768 pour le texte et les petits chemins, que le pilote ne réarrange pas (D32). Chaque texte nouveau coûtait environ 70 ms.
- Le scénario attend jusqu'à 30 s l'écriture de la save de travail.

**Attendu :** `texture neuve pour … (512x768)`, `curseur dans le menu` avec un affichage sous 15 ms (57 au run 52), `total_depuis_main` vers 14 s, `R1: OK`, `curseur x24` vers 60 ms, `entree d'une fenetre` avec au moins 4 images en 160 à 200 ms.

**Échec :** fenêtre transparente ou absente, erreur de mémoire, dump.

## 23/12/2026 — Run console 51 : plus d'erreur de mémoire, mais l'app est lente partout

Un lancement de 12 minutes, dont 10 de jeu (179 appuis), sans plantage ni dump, `emerald.sav` inchangée. `R1: ECHEC, creation`.

- **D40, validé :** 24 572 Ko de .dll hors du tas, aucune erreur de mémoire, de 103 à 133 Mo pendant la partie.
- **Fiche « Summary », validée :** Côme la voit complète. Aucune ligne `texture(s) de rendu`.
- **Première ouverture du Pokédex : 13,2 s, puis 6,6 s pour le menu suivant.** Tout est 10 à 30 fois plus lent pendant 27 s, même le dessin et l'affichage, puis redevient normal. Le GPU n'y est pour rien (0,1 s d'appels GL). C'est la durée du listage des 900 icônes en cache. newlib ne donne pas le type d'une entrée de dossier, donc .NET interroge chaque fichier. Déduit du log et du code. La création a raté parce que l'appui est arrivé avant la liste.
- **Un simple déplacement du curseur : 99 ms** (médiane), dont 30 de mise en page, 14 de positions, 16 de toiles, 28 de dessin et 27 d'affichage.
- 2 328 méthodes compilées par le JIT pendant ce lancement.
- **Côme :** « En fait elle est lente tout le temps ahaha ».

### Run 52 préparé

- `patches/runtime/0027` : `readdir` donne le type des entrées, lu dans le `SceIoStat` de `sceIoDread`.
- Mise en page partielle : un texte qui change ne fait plus remesurer que les parents dont la taille bouge (9 mesures au lieu de 24 par appui, 6 placements au lieu de 19), et `Positionner` saute les branches qui n'ont pas bougé. `PKPROBE_UI_VERIFIER=n` compare avec la mise en page complète : aucune différence sur le scénario et trois suites de 70 boutons au hasard. Une erreur introduite exprès est bien vue.
- Entrée des fenêtres : une seule copie de la page au lieu de deux, et la fenêtre se voit dès la première image.
- Trois profils AOT de plus, relevés sur des boutons au hasard (`managed/PkForgeApp/parcours*.aotprofile`).
- Pendant la partie, le log détaille chaque tour de plus de 200 ms (300 lignes au plus), et résume les images toutes les 30 s.
- Le scénario attend que la liste du Pokédex soit remplie.

**Attendu :** `R1: OK`, `Pokedex : espece choisie apres` quelques secondes au plus, `creer un Pokemon` sous 2 s, `curseur x24` vers 60 ms, mises en page du curseur sous 15 ms, moins de 1 000 méthodes compilées, des lignes `entree d'une fenetre : copie de la page …`.

**Échec :** un texte ou un bouton mal placé ou coupé (mise en page partielle), une fenêtre transparente, `texture(s) de rendu demandee(s)`, une erreur de mémoire, un dump.

## 23/12/2026 — Run console 50 : le sac marche, le cache des effets aussi ; le Pokédex et la mémoire non

Deux lancements, sans plantage ni dump, `emerald.sav` inchangée. Le premier rend `R1: OK`. Le second rend `R1: ECHEC, creation`, puis Côme a joué 6 minutes (200 appuis).

- **D38 (programmes GL), validé :** 25 programmes relus au second lancement, aucune compilation dans le scénario. Le pire appui du tour 1 des boîtes passe de 5 792 à 413 ms, le menu du Pokémon de 2 197 à 135 ms.
- **D39 (réseau), validé :** l'ajout d'un objet s'ouvre.
- **D37 (entrée des fenêtres) :** `glCopyTexImage2D` marche, mais la première préparation (650 et 1 010 ms) a coupé l'animation pour le reste du lancement.
- **Tactile, validé** avec un vrai doigt.
- **Création ratée au second lancement :** le log se tait 50 s à l'ouverture du Pokédex, puis sa liste reste vide. `PokedexPicker` fait un `File.Exists` par espèce, deux fois, dans le dossier d'icônes que le premier lancement avait rempli (869 fichiers). Cela fait environ 49 ms par question. Déduit du log et du code.
- **Mémoire :** `OutOfMemoryException` à l'enregistrement d'une modification, à 131 Mo utilisés sur 168. Côme ne pouvait plus rien faire ensuite.
- **Lenteur :** 117 ms par nouvelle forme dessinée (`TexSubImage2D`, atlas 2048x2048 des petits chemins de Skia, renvoyé en entier). 2 137 méthodes compilées par le JIT pendant la partie.
- **Côme :** « tout s'accumule et ça devient de plus en plus lent ». En G0, 11 tours des mêmes gestes ne font monter ni la mémoire ni les durées. Pas de mesure sur la console pendant la partie : le run 51 en a une.

### Run 51 préparé (D40)

- `patches/pkforge/0007` : la vérification de la save sort du thread d'interface. `0008` : les icônes du Pokédex sont listées une fois.
- `patches/skia/0001` : atlas des petits chemins en 512x512. `0002` : sans texture de rendu, les flous passent par le CPU. La fiche « Summary » s'affichait vide en G0 sans FBO ; elle est complète maintenant.
- Jusqu'à 24 Mo de .dll décompressées vont en mémoire contiguë, hors du tas. L'app ramasse aussi ses déchets au-dessus de 135 Mo.
- Les minuteries décoratives laissent les deux tiers du temps aux boutons. Le curseur de l'équipe redessinait l'écran toutes les 45 ms.
- L'entrée des fenêtres ne se coupe qu'après trois préparations de plus de 400 ms de suite.
- `shaders.bin` du run 50 reste sur la console et sert encore.

**Attendu :** `.dll compressees : … (environ 24000 Ko hors du tas)`, `R1: OK` même avec les icônes déjà en cache, `case vide` suivi de moins de 5 s, plusieurs `entree d'une fenetre` sans `coupee`, une ligne `suivi :` toutes les 30 s pendant la partie, dont la mémoire et la durée d'image ne montent pas.

**Échec :** `ERREUR : memoire contigue refusee`, `texture(s) de rendu demandee(s)`, une erreur de mémoire, un dump.

## 22/12/2026 — Run console 49 : clavier et tactile marchent, l'app se bloque à l'ajout d'un objet

Un seul lancement. Scénario complet : `R1: OK`, 0 peinture au CPU, 129 Mo après le second tour des boîtes, au moins 13 Mo libres en mémoire principale, `emerald.sav` inchangée (sha256). Puis l'app s'est figée pendant que Côme jouait (315 s) et a été fermée à distance. Aucun dump, aucune erreur au log.

- **Clavier (D36), validé sur la console :** `sceImeOpen` s'ouvre à côté de PVR_PSP2, zone 0,297 960x247. Côme a changé son nom, accent compris.
- **Tactile :** le toucher simulé du scénario marche. Pas de trace d'un vrai doigt dans le log.
- **Blocage :** dernière ligne au démarrage d'un thread, juste après Triangle dans le sac. PKForge y télécharge les images des objets (PokéAPI). En G0, le même geste plante dans `System.Net.Sockets`. Les fonctions réseau de la Vita ne sont pas compilées. Lien déduit de la reproduction, pas d'un dump.
- **Gels de plusieurs secondes**, vus par Côme à la création et à l'évolution. Deux causes trouvées :
  - `glCompileShader` : 112 ms par image en moyenne sur le tour 1, et l'appui de 6 011 ms (5 978 au run 48) passe 5 753 ms à l'affichage. Le tour 2, sans compilation, ne dépasse pas 253 ms.
  - `SKBitmap.SetPixel` ouvre un canevas par point, et `EvolutionMon` en écrit des dizaines de milliers : 3,2 s de gel sous qemu-arm.
- **Popups :** plus rapides, mais « l'animation a globalement disparu » (Côme). C'était le choix de D36.

### Run 50 préparé (D37, D38, D39)

Le scénario crée maintenant un Pokémon, le fait évoluer et ouvre l'ajout d'objet. G0 (Mesa) et qemu-arm en AOT : `R1: OK`. Sous qemu-arm, plus aucun gel de plus de 300 ms à la création (1 567 avant) ni à l'évolution (3 162 avant). Méthodes compilées par le JIT : 1 459, contre 1 937 avec l'ancien profil.

Deux lancements : le premier (scénario seul) remplit `shaders.bin`, le second (scénario puis écran à la main) doit le relire.

Attendu au premier : `shaders : relecture d'un programme … OK`, `entree d'une fenetre : … ms de preparation, … images`, `creation : faite`, `evolution : faite`, `non disponible sur la Vita : reseau`, dix-sept captures, `R1: OK`. Au second : `shaders : N programmes dans shaders.bin` avec N > 0, et l'appui de 6 s du tour 1 disparu.

**Échec :** `ERREUR : glGetProgramBinaryOES`, `programme du cache refuse`, `ERREUR : glCopyTexImage2D`, `trop lente, coupee`, un dump. En cas de plantage, un lancement de secours avec `PKPROBE_GL_NO_SHADER_CACHE=1 PKPROBE_UI_TRANSITION=0`.

## 22/12/2026 — Run console 48 : mémoire stable, trois défauts vus à la main

Un seul lancement. Scénario complet : `R1: OK`, dix captures allumées, aucune ressource absente, aucun P/Invoke refusé, aucun dump, `emerald.sav` inchangée (sha256).

- **Mémoire (D35), confirmée sur la console :** 134 Mo après le premier tour des 14 boîtes, 132 après le second. Pas d'`OutOfMemoryException`. Au moins 14 Mo libres en mémoire principale, 50 Mo en CDRAM.
- **Fiche du dresseur :** modifiée (`Trainer switched.`), l'échec du run 47 est corrigé.
- **À la main**, deux écritures : l'évolution de Poussifeu et la fiche du dresseur.

| Étape | Du bouton à l'image, médiane | Pire |
|---|---|---|
| Curseur | 101 ms | 321 ms |
| Changement de boîte | 142 ms | |
| Menu du Pokémon | 681 ms | |
| Prendre, poser | 296 ms, 253 ms | |
| Save data | 916 ms | |
| Tour 1 des boîtes | 220 ms | **5 977 ms, non expliqué** |
| Tour 2 des boîtes | 130 ms | 272 ms |

Ce que Côme a vu à la main, et la cause trouvée dans le code :

1. **Des boutons sans effet.** La manette était lue une fois par image : un appui plus court qu'une image lente se perdait.
2. **Des lenteurs sur les animations** (popup de validation, sprite). Un fondu demande un calque, donc un aplat de toute la fenêtre au CPU à chaque image, 200 à 450 ms.
3. **Un écran de saisie sans retour.** `TextPopup` demande `IsSoftInputShowing`, que MAUI ne connaît pas sans plateforme : `NotSupportedException`, et l'app s'est fermée (code 1).

### Run 49 préparé : manette, clavier, tactile, animations (D36)

G0 (Mesa) et qemu-arm en AOT : `R1: OK`, 0 peinture au CPU. Huit des dix captures d'avant sont identiques au pixel près ; les deux autres diffèrent par l'animation du curseur et par le panneau, que le scénario fait maintenant défiler. Nom changé avec un clavier simulé, appui et glissement du doigt vérifiés sur captures. **Rien de tout ça n'est encore prouvé sur la console**, surtout `sceImeOpen` à côté de PVR_PSP2.

Un seul lancement, scénario puis écran à la main. Le clavier s'ouvre et se referme tout seul pendant le scénario.

Attendu : `clavier : evenement 0` avec sa zone, `saisie du nom : clavier ouvert, page haute de …` (moins de 544), `saisie du nom : fermee`, treize captures, `entrees : thread demarre`, `R1: OK`, `peintures au CPU (calques) : 0`. Les appuis de plus de 500 ms sont détaillés.

**Échec :** `ERREUR : sceImeOpen`, `ERREUR (…)` suivie d'une exception (l'app continue maintenant), un dump, moins de 10 Mo libres.

## 22/12/2026 — Run console 47 : prise, pose et sauvegarde marchent, une modification échoue faute de mémoire

Un seul lancement, code 0, aucun nouveau dump, `emerald.sav` inchangée (sha256). Scénario complet : `R1: OK`, huit captures allumées, `save de travail ecrite (Moved.)`, 0 P/Invoke refusé. Puis environ 77 s à la main. Avis de Côme : « pour une première mouture sans trop de polish c'est très bien ». Validés sur la console : SHA-256 et l'aplatissement du fantôme (`patches/pkforge/0003`). Le patch `runtime/0026` n'a pas eu à servir (aucun P/Invoke absent), il n'est donc pas prouvé.

| Étape | Du bouton à l'image, médiane | Pire |
|---|---|---|
| Curseur (24) | 99 ms | 321 ms |
| Images d'animation | 36 ms (28 i/s) | |
| Changement de boîte (8) | 124 ms | 296 ms |
| Prendre un Pokémon, puis le déplacer | 293 ms, puis 181 ms | 217 ms |
| Images avec un Pokémon pris | 41 ms, contre environ 165 au run 46 | |
| Poser (écrit la save) | 256 ms | |
| Tools, 1re ouverture comprise | 567 ms | 1 754 ms |
| Menu du Pokémon, 1re ouverture | 701 ms, puis une image à 1,9 s | |
| Save data, 1re ouverture | 993 ms, puis une image à 0,75 s | |
| Tout premier curseur | 3 122 ms, dont 1,5 s de shaders par image | |
| De `Main` à la première image | 17,5 s | |

**Une modification de la fiche du dresseur a échoué** (Côme : « une erreur comme quoi je manquais de mémoire »). Elle n'est que dans `data/logs/pkforge.log` :

```
ERROR [edit] Edit aborted (EditTrainer)
System.OutOfMemoryException … at PKForge.Engine.Expansion.ExpansionFormat.ReadBlock(…) … at PKForge.Engine.WriteSafety.CheckWriteSafety(…)
```

- PKForge a refusé l'écriture et l'app a continué.
- **Cause : le tas de 144 Mo est presque plein.** Il est à 132 Mo à la fin du scénario, dont 48 de .dll décompressées et 37 de tas managé. L'écriture demande un tableau de quelques dizaines de Ko ; sgen réclame alors une section de 1 Mo alignée sur 1 Mo (`LOS_SECTION_SIZE`), introuvable dans ce qui reste. Déduit du code et des chiffres, pas observé directement.
- **Pas de fuite trouvée :** sous qemu-arm, ouvrir la fiche, la modifier et la fermer trois fois laisse la mémoire à 82 Mo (sans les .dll, projetées du disque).
- **Correction :** le tas passe à 168 Mo. La console gardait 42 Mo libres hors du tas pendant tout le run, il en resterait 18. Le scénario modifie maintenant la fiche du dresseur. OK en G0 et sous qemu-arm, **pas encore vérifié sur la console**.

À la main, le log signale aussi des sprites absents (le pack n'est pas installé) et « dessin de ProgressBar » non fait. Les textures vivantes montent de 106 à 262 et la CDRAM libre descend à 60 Mo : à surveiller sur une longue partie.

## 22/12/2026 — UI d'origine choisie ; mémoire bornée avec tous les sprites (hors console)

Côme choisit l'UI d'origine (D34) et accepte la mise à jour de `CLAUDE.md`. Première étape : la mémoire (D35).

Le scénario remplit maintenant 12 boîtes avec 360 espèces différentes et fait deux fois le tour des 14 boîtes. Sous qemu-arm (AOT, dessin au CPU, .dll non comptées) : 84 Mo après le premier tour, 84 après le second, donc rien ne s'accumule. Aucune ressource absente dans tout le scénario. G0 (Mesa) et qemu-arm : `R1: OK`.

**Pas mesuré :** une grosse save (Écarlate et Violet font plus de 4 Mo, contre 128 Ko). Une save vide fabriquée avec PKHeX ne s'ouvre pas dans PKForge ; il en faudra une vraie.

### Run 48 préparé

Fichiers à remplacer ou ajouter : voir `SHA256` dans le paquet (eboot, des .dll, et `assets.pak`, nouveau). L'ancien dossier `assets/` de la console n'est plus lu. Un seul lancement, scénario puis écran à la main.

Attendu : `assets.pak : 6620 fichiers`, `fiche du dresseur : modifiee (Trainer switched.)`, deux lignes `memoire apres le tour … des boites` presque égales et sous 150 Mo, dix captures, `R1: OK`, au moins 10 Mo libres en mémoire principale et en CDRAM. **Échec :** `ERREUR` à l'ouverture du GPU, `ressource absente`, un dump, `OutOfMemoryException` dans `data/logs/pkforge.log`.

## 22/12/2026 — Run console 46 : l'écran des boîtes s'affiche sur la Vita

Eboot d232d60c…, commit 035806d. **Côme voit l'écran et le pilote.** 46.1 : scénario complet, `R1: OK`, cinq captures à 100 % de pixels allumés, 0 passe hors écran, des `DrawArrays` dans tous les compteurs. Save inchangée (sha256). Côme trouve le scénario rapide.

| Étape | Du bouton à l'image |
|---|---|
| Curseur | 101,5 ms (pire 321) ; images d'animation à 36 ms en moyenne |
| Changement de boîte | 116 ms |
| Menu du Pokémon, ouverture | 674 ms |
| Tout premier curseur | 3,2 s, avec environ 1,5 s de shaders compilés par image |
| Pokémon pris (Croix), à la main | environ 165 ms par image |

**Ralentissement avec un Pokémon pris :** son fantôme demande un calque (`SaveLayer`), et la toile entière était alors peinte au CPU à chaque image. `patches/pkforge/0003` aplatit seulement le fantôme et le contour de sélection. En G0, la toile passe de 1,8 à 0,3 ms.

**Plantage pendant l'essai à la main** (Côme : en appuyant sur Triangle). Dernière ligne : `PINVOKE REFUSE : libSystem.Security.Cryptography.Native.Android!CryptoNative_GetMaxMdSize`. Dump : lecture à l'adresse 8, dans `native_handle_lookup_wrapper` de Mono.
- `internal_module` est nul sur la Vita (pas de `dlopen` de soi-même) et Mono le lisait. Tout P/Invoke absent aurait donc planté au lieu de lever une exception. Corrigé : `patches/runtime/0026`.
- En G0, cette empreinte SHA-256 est demandée quand on **pose** un Pokémon (écriture de la save de travail), pas quand on ouvre Save data. Elle est maintenant fournie par `host/empreinte.c`, vérifiée contre `sha256sum` sur 203 longueurs.

**46.2, textures de rendu :** acceptées avec 0, 8, 16 et 24 textures chargées ; refusées à partir de 32 (état 0x8cdd, erreur 0x505), et toujours refusées après suppression de textures. C'est ce que prévoyait l'hypothèse du stock de synchros. Le dessin direct est donc le bon choix : l'app a jusqu'à 85 textures vivantes.

### Run 47 préparé

10 fichiers à remplacer par rapport au run 46 (eboot, huit fichiers de l'app, app.txt). Un seul lancement : le scénario joue en plus la prise, le déplacement et la pose d'un Pokémon, puis Save data ; ensuite l'écran à la main.

Attendu : `apres la pose : save de travail ecrite (Moved.)`, huit captures, `R1: OK`, « curseur, Pokemon pris » proche du curseur simple. **Échec :** un dump, `R1: ECHEC`, ou `PINVOKE REFUSE`.

## 22/12/2026 — Run console 45 : le scénario va au bout, mais l'écran est noir

Eboot b7b97ed1…, un seul lancement (45.1), code 0, aucun nouveau dump, save inchangée (sha256). Le plantage du run 44 n'est pas revenu, ce qui ne prouve pas encore que sa cause est corrigée.

**Côme a vu un écran noir du début à la fin.** Les cinq captures sont vides (tous les octets à 0), et les compteurs disent pourquoi :

```
[  39690.5] gl [managé] par image : TexImage2D 1.0 (27.23 ms) BindTexture 2.0 (0.02 ms) BindFramebuffer 1.0 (0.01 ms) ; textures 0.0 Ko
```

- **Pas un `glDrawArrays`, pas un shader compilé de tout le run.** À chaque image, Skia crée une texture, essaie d'en faire une cible de rendu, échoue, et jette toute l'image sans le dire. Cette app est la première à demander des textures de rendu sur la console (« 0 passes hors ecran » aux runs précédents).
- **Reproduit en G0** en refusant toute cible de rendu (`PKPROBE_GL_NO_FBO=1`) : mêmes symptômes, écran noir et code 0.
- **Les temps des runs 44 et 45 ne comptent aucun dessin.** Seules restent valables les parts faites au CPU : mise en page (32 à 37 ms par déplacement du curseur) et démarrage.
- Pourquoi le pilote refuse n'est pas prouvé. Hypothèse, lue dans la source de PVR_PSP2 : `KEGL_SGXCreateRenderSurface` échoue si `PVRSRVAllocSyncInfo` échoue, et chaque texture chargée prend une synchro d'un stock d'une trentaine (K1 de love-vita). Le test 46.2 la vérifie.

**Correction :** plus aucune texture de rendu. La peinture de chaque toile est enregistrée (`SKPicture`, `host/enregistre.c`) et rejouée droit sur l'écran, redessiné en entier à chaque image. Ce qui demande un calque (`SaveLayer`, opacité) est peint au CPU puis envoyé comme une image. `PKPROBE_UI_FBO=1` garde l'ancien chemin.

**Contrôles ajoutés :** chaque capture compte ses pixels allumés et le scénario finit sur `R1: ECHEC, ecran noir` si l'une est vide ; une cible de rendu refusée est loguée ; les passes hors écran sont comptées.

**En G0 :** Mesa avec les cibles refusées, JIT, CPU, et AOT sous qemu-arm, tous à code 0, captures allumées, 0 passe hors écran. Les captures des deux chemins diffèrent de moins de 0,2 % des pixels.

### Run 46 préparé

6 fichiers à remplacer par rapport au run 45 (eboot, quatre .dll, app.txt).

1. **46.1 :** le scénario, puis l'écran à la main. Attendu : la boîte visible, « sans textures de rendu », cinq lignes « … % de pixels allumes », des `DrawArrays` et « passes hors ecran 0.0 » dans les compteurs, `R1: OK`.
2. **46.2 :** `PKPROBE_GL_FBOTEST=1`, quelques secondes, sans Mono, écran noir normal. Attendu : « gl test cible : OK, fini », et l'état de la cible après 0, 8, 16… 64 textures.

**Échec :** écran noir, « cible de rendu refusee » en 46.1, `R1: ECHEC`, ou un dump.

## 22/12/2026 — Run console 44 : le code de l'écran tourne sur la Vita, puis le pilote plante

> **Corrigé après le run 45 :** rien ne s'est affiché à ce run non plus, très probablement. `ReadPixels` y échouait déjà et les compteurs du run 45 montrent qu'aucun dessin ne part. Les temps ci-dessous ne comptent pas le dessin et ne valent rien pour comparer des UI, « 21 i/s » compris.

Eboot 5f37806b…, AOT, GPU, 444 MHz, `PkForgeApp`. Le premier envoi s'était figé (FTP de la Vita, arrêt forcé de la console). Un seul lancement. Save inchangée (sha256).

| Étape | Du bouton à l'image, médiane | Pire |
|---|---|---|
| Curseur (24) | 101 ms | 439 ms |
| Curseur, tout redessiné (6) | 120 ms | 122 ms |
| Changement de boîte (8) | 71 ms | 278 ms |
| Ouvrir et fermer Tools (4) | 114 ms | 1 569 ms |
| Premier Pokémon choisi | 2 266 ms | |

```
[  15931.8 ms depuis Main] maui_build 3461, app 303, ecran 2410, save_ouverte 3765, page_construite 3373, noeuds 518, premiere_image 2332
[  32040.6]   1re image, moyenne : 124.7 ms = mise en page 37.3 + positions 11.2 + toiles 34.9 + dessin 19.2 + affichage 22.2 ; 24 mesures, 19 placements, 4 toiles, 85 noeuds dessines, 68 % de l'ecran
[  32045.9]   99 images ensuite, moyenne : 46.7 ms = mise en page 0.0 + positions 0.0 + toiles 13.6 + dessin 1.4 + affichage 31.6 ; 1 toiles, 10 noeuds dessines, 39 % de l'ecran
[  33962.8]   18 images ensuite, moyenne : 60.4 ms = mise en page 0.0 + positions 0.0 + toiles 34.7 + dessin 14.4 + affichage 11.3 ; 16 toiles, 119 noeuds dessines, 100 % de l'ecran
```

- **Les animations tournent à 21 i/s** (46,7 ms par image), contre 16,6 i/s en redessinant tout.
- **Le coût de MAUI est mesuré** : 37 ms de mise en page par déplacement du curseur, quand le panneau change de Pokémon.
- **16 s entre `Main` et la première image**, répartis sur presque toutes les étapes. Les premières fois (Tools, premier Pokémon) coûtent 1,5 à 2,3 s ; la part des shaders et celle du JIT ne sont pas séparées.
- **Mémoire :** 26 Mo libres après le contexte GLES2 ; le tas utilise 96 Mo sur 160 à la première image.
- **Plantage à 38,8 s**, après Tools : thread `OGLES2UltRuntime` du pilote, dans une copie de la libc de Sony, en écriture sur une adresse de CDRAM non mappée (DFAR 0x628fdf30). Le dump est incomplet, sans la pile de ce thread. Hypothèse, pas prouvée : une copie de texture en arrière-plan vers une texture déjà supprimée.
- **Aucune capture** : le pilote refuse de relire une texture (`ReadPixels` de la scène).
- Le menu du Pokémon, le repos et le pilotage à la main n'ont pas été atteints.

### Run 45 préparé

6 fichiers à remplacer par rapport au run 44. Tas à 144 Mo, capture par le tampon de l'écran, appels GL et mémoire libre logués à chaque étape.

1. **45.1 :** copies de textures en arrière-plan coupées (`bDisableAsyncTextureOp`). Attendu : « copies de textures en arriere-plan coupees », `R1: OK`, cinq captures, puis l'écran à la main.
2. **45.2, seulement si 45.1 plante :** la même chose avec `PKPROBE_GL_DEFER_DELETE=1`, les textures supprimées quatre images plus tard.

**Échec :** un dump, un blocage, ou des étapes nettement plus lentes qu'au run 44.

## 22/12/2026 — L'écran des boîtes de PKForge en G0, et le run 44 préparé

Décision : D33. Demande de Côme : porter un écran complet pour mesurer l'effort avant de choisir l'UI. App : `managed/PkForgeApp`.

**En G0** (machine de dev, 960x544, copie de travail de la save avec 420 Pokémon) : la vraie `BoxBrowserPage`, mise en page MAUI comprise, s'affiche et se pilote aux boutons. Boîte, panneau d'édition, Tools et menu du Pokémon. Scénario complet à code 0 en interpréteur, en JIT, et avec Ganesh sur Mesa ; les captures CPU et GPU ne diffèrent que par des arrondis de bord.

| G0, JIT, CPU | Du bouton à l'image |
|---|---|
| Curseur | 7,8 ms |
| Changement de boîte | 3,9 ms |
| Tools, premier affichage | 117 ms, puis 6 ms |
| Au repos | 0 image redessinée |

Ces temps ne disent rien de la console. Ce qu'ils montrent : un déplacement du curseur ne remesure que 24 vues et ne redessine que 68 % de l'écran, et les images d'animation 38 %.

**Trouvé en route :**
- Sans cache de plusieurs mesures par vue, le coût de la mise en page double à chaque niveau d'imbrication (la première image ne finissait pas). Android a le même cache.
- Lire une image sur le thread de l'interface bloque : MAUI y attend la suite de sa tâche.
- Les traits fins de PKForge autour de « PKMN Info » disparaissent en 960x544 : moins d'un pixel de haut. C'est dans `EditorPaint.Rail`, pas dans le portage.
- **Pas encore là :** le tactile, le clavier de la Vita pour les champs de texte, les libellés des boutons de la Vita (l'écran montre A, B, X, Y), le bouton du cri (R3).

### Run 44 : l'écran sur la console

À envoyer : l'eboot et tout `build/vita/app/`. VPK à réinstaller seulement si l'app installée n'a pas `ATTRIBUTE2=12` (D29).

1. **44.1, mesures :** AOT, GPU, 444 MHz, scénario joué seul. Attendu : une ligne par action (« curseur x24 : bouton a l'ecran … ms »), `R1: OK`, code 0, `ui.json` et cinq captures `ui-*.png`.
2. **44.2, à la main :** `--libre`, le même scénario puis l'écran piloté par Côme. Croix valide, rond revient, START + SELECT quitte.

**Échec :** `ECHEC : …` dans le log, un écran noir ou des zones qui gardent une ancienne image (le dessin partiel dans une texture n'a jamais tourné sur PVR_PSP2), des « DrawArrays lent » à chaque image, moins de 20 Mo libres, ou un dump.

**À comparer :** la peinture C# de la vue des boîtes seule (37 ms par image, 20,2 i/s, run 43) et le premier affichage (plus de 4 s).

## 22/12/2026 — Run console 43 : plus aucune image de plus de 200 ms en défilement

Eboot a7f4d886… (D32). Deux tests, code 0, aucun dump, saves inchangées (sha256). SkiaProbe en AOT, GPU, 444 MHz, atlas de 512x512.

| Par ajout de texte | Envoi | Dessin suivant | Total |
|---|---|---|---|
| 43.1, texture neuve | 7,6 ms | 64 ms | 0,07 s |
| 43.2, témoin sans texture neuve | 118 ms | 64 ms | 0,18 s |

| Passe (43.1) | i/s | Pire image | Plus de 200 ms |
|---|---|---|---|
| Statique | 13,6 | 91 ms | 0 |
| Défilement | 11,9 | 184 ms | 0 |
| Défilement, icônes en textures | 13,8 | 167 ms | 0 |
| Statique, image enregistrée | 31,7 | 55 ms | 0 |
| Statique, planche unique | 20,8 | 77 ms | 0 |
| Défilement, planche unique | 20,2 | 118 ms | 0 |

```
[   1866.9] gl banc dessin ALPHA      512x512  : envoi 7.0, dessin 1 1.0 + 68.2, dessin 2 0.0 + 0.1, partiel 64 118.1, dessin 3 0.2 + 67.9, dessin 4 0.0 + 0.1 ms
[   2957.5] gl banc dessin ALPHA     1024x1024 : envoi 26.7, dessin 1 1.8 + 278.7, dessin 2 0.0 + 0.1, partiel 64 501.0, dessin 3 0.2 + 278.4, dessin 4 0.0 + 0.1 ms
[   7883.3] gl banc dessin ALPHA      512x500  : envoi 7.1, dessin 1 1.0 + 2.9, dessin 2 0.0 + 0.1, partiel 64 9.5, dessin 3 0.2 + 3.2, dessin 4 0.0 + 0.1 ms
[   9280.6] gl banc dessin RGBA       512x512  : envoi 20.5, dessin 1 1.8 + 0.1, dessin 2 0.0 + 0.1, partiel 64 74.5, dessin 3 0.1 + 0.1, dessin 4 0.0 + 0.1 ms
[  88181.3] defilement (planche) : 240 images en 11920 ms, 20.2 i/s (peinture 37.4 ms, affichage 12.2 ms par image ; pire image 118 ms, 0 de plus de 200 ms)
```

- **Le coût suit bien la surface**, de 256x256 (16 ms) à 2048x2048 (1,2 s). Il ne touche que les textures à un octet par pixel dont les deux côtés sont des puissances de 2 : 68 ms en 512x512, 3 ms en 512x500, 0,1 ms en RGBA 512x512. Le banc sans Skia le reproduit seul.
- **D31 reste utile** : 0,07 s au lieu de 0,18 s avec le même atlas. Les deux sont maintenant actifs par défaut (`PKPROBE_GL_FRESH=0` coupe D31). Ces défauts sont vérifiés en G0, le run 43 les avait mis à la main.
- **La passe « texte neuf » garde 20 images de plus de 200 ms**, sur 200, et 8,3 i/s. Elle mêle le premier affichage de la vue (4,4 s, dont les shaders) et des noms jamais vus à chaque ajout. Non détaillé.
- `texte.png` identique à l'octet près entre 43.1, 43.2 et 41.1.

## 22/12/2026 — Run 43 préparé : un atlas de 512x512, et le banc du premier dessin

Décision : D32. Le numéro 42 est au fil du démarrage. Pas de VPK à réinstaller, tout `build/vita/app/` est à envoyer.

- G0 : image identique au pixel près entre l'atlas de 512x512 avec textures neuves et le rendu sans elles, en ES 2.0 simulé. Le banc va au bout sans erreur GL. Rien de tout ça ne dit les temps de la console.

1. **43.1 :** `PKPROBE_GL_DRAWBENCH=1` (11 lignes « gl banc dessin » avant Mono), puis `PKPROBE_GL_FRESH=1`, `PKPROBE_GLYPH_ATLAS_KB=256` (512x512), texte neuf et toutes les passes. Si le coût suit la surface, on attend environ 7 ms d'envoi et 70 ms de dessin par ajout, et 0 image de plus de 200 ms en défilement.
2. **43.2, témoin :** le même atlas sans `PKPROBE_GL_FRESH`, texte neuf seulement. On attend environ 125 + 70 ms : dit si D31 reste utile.

**Échec :** des « DrawArrays lent » toujours vers 275 ms (le coût ne suit pas la surface), du texte abîmé dans `texte.png`, ou un dump.

## 22/12/2026 — Run console 42 : `Main` à 2,5 s grâce à `lib.txt`

Commit 6e6543a, eboot sha256 f9ad3fd6…, `-O2`, 333 MHz, un passage par test, aucun dump, aucune ligne `ERREUR`.

- **42.1, PkProbe en AOT** : `Main` commence à 2 464 ms (2 766 ms au run 40, 4 618 ms au run 37), 13,3 s au total, G3 et G5 OK, légalité à froid 4,0 s, à chaud 6,2 ms, 77 Mo.
- **42.2, Battery en AOT** : 40 PASS, 1 FAIL (`exceptions.cctor`, D25).
- `lib.txt` fait gagner 0,3 s et non 1,2 s : la liste est prête à 277 ms au lieu de 1 220 ms, mais l'init de Mono et l'ouverture de l'app se font alors pendant que les .dll arrivent encore, et prennent plus de temps.
- 33 .dll sur 34 viennent du préchargement : Mono a demandé la dernière avant que le thread de lecture l'ait commencée, et l'a lue lui-même (42 ms). C'est le comportement prévu.

```
[    276.5] TPA : 172 assemblies dans lib/ (lib.txt) + PkProbe.dll
[    913.6] G1a: mono_jit_init_version ok en 585.7 ms
[   2463.9] PkProbe : debut (mono), memoire 50 Mo
[  13325.1] .dll compressees : 34 lues, dont 33 prechargees (0 en trop), 13103 Ko -> 34658 Ko, en 42 ms
```

**Suite :** le plus long est maintenant la première analyse de légalité (4,0 s) et `SaveEngine.Open` (3,6 s).

## 22/12/2026 — Run console 41 : les blocages passent de 3,6 s à 0,3 s

Eboot 63df7ca2… (D31). Trois tests, code 0, aucun dump, saves inchangées (sha256). SkiaProbe en AOT, GPU, 444 MHz.

| Par ajout de texte dans l'atlas | Envoi | Dessin suivant | Total |
|---|---|---|---|
| Run 39, atlas 2048x2048 | 2 390 ms | 1 205 ms | 3,6 s |
| 41.2, texture neuve, 2048x2048 | 117 ms | 1 203 ms | 1,3 s |
| 41.3, témoin sans texture neuve, 1024x1024 | 501 ms | 276 ms | 0,8 s |
| 41.1, texture neuve, 1024x1024 | 29 à 38 ms | 276 ms | 0,3 s |

```
[  11189.7] gl : texture neuve pour 268 (1024x1024), 29.0 ms
[  11483.2] gl : DrawArrays lent, 274.92 ms : mode 5, 4 sommets, textures liees 1879048268 0, FBO 0, 296 vivantes, 0 passes hors ecran
[  36665.2] texte neuf : 200 images en 31481 ms, 6.4 i/s (peinture 62.4 ms, affichage 94.8 ms par image ; pire image 4701 ms, 30 de plus de 200 ms)
[  55495.0] defilement : 120 images en 12256 ms, 9.8 i/s (peinture 51.7 ms, affichage 50.2 ms par image ; pire image 421 ms, 9 de plus de 200 ms)
[  93681.3] defilement (planche) : 240 images en 14040 ms, 17.1 i/s (peinture 37.6 ms, affichage 20.8 ms par image ; pire image 353 ms, 9 de plus de 200 ms)
```

- **L'objectif « 0 image de plus de 200 ms » n'est pas atteint** : 9 par défilement, 0,42 s au pire. Le défilement passe quand même de 1,4 à 9,8 i/s.
- **Correction des runs 19 à 22 :** l'attente n'est pas « fixe ». Elle est environ 4,4 fois plus longue dans une texture 4 fois plus grande, pour l'envoi comme pour le dessin. Ça ressemble à une conversion de toute la texture par le CPU, pas à un délai qui expire. Hypothèse, à vérifier avec le banc du run 43.
- La texture nommée par « DrawArrays lent » est une icône, pas l'atlas : le pilote fait ce travail au premier dessin venu après l'envoi.
- **La planche se fige aussi** (9 images de plus de 200 ms). Au run 39 elle passait en dernier, sur un atlas déjà rempli : ses 21,6 i/s en défilement ne comptaient pas ce coût.
- Texte lisible dans `texte.png`, 0 pixel de différence entre les trois tests. La planche diffère toujours de la vue normale sur 356 pixels, non expliqué.
- La pire image du texte neuf (4,7 s) comprend la compilation des shaders à la première peinture.

## 22/12/2026 — Run 41 préparé : du texte neuf sans figer l'écran

Décision : D31. Le numéro 40 est au fil du démarrage. Pas de VPK à réinstaller. Tout `build/vita/app/` est à envoyer.

1. **41.1 :** `PKPROBE_GL_FRESH=1`, atlas de 1024x1024, texte neuf puis toutes les passes du run 39. On attend « texture neuve … », aucun « TexSubImage2D lent » de 2,4 s, et 0 image de plus de 200 ms en défilement.
2. **41.2 :** pareil avec l'atlas par défaut (2048x2048), texte neuf seulement : le prix d'un atlas plus grand.
3. **41.3, témoin :** sans `PKPROBE_GL_FRESH`, atlas de 1024x1024. S'il ne se fige pas non plus, c'est la taille de l'atlas qui compte.

**Échec :** des « DrawArrays lent » d'environ 1,2 s après « texture neuve », un « DeleteTextures lent », du texte abîmé dans `texte.png`, ou un dump.

## 22/12/2026 — Run console 40 : `Main` à 2,8 s, registres d8 à d15 corrigés

Commit 278529a, eboot sha256 c291bbf4…, `-O2`, 333 MHz, param.sfo à 365 Mo (run 39), un passage par test, aucun dump, aucune ligne `ERREUR`.

| PkProbe en AOT | Run 37 | Run 38 (compression) | Run 40 (préchargement) |
|---|---|---|---|
| Début de `Main` | 4 618 ms | 3 743 ms | 2 766 ms |
| Total | 15,3 s | 14,4 s | 13,7 s |

- **40.1, PkProbe en AOT** : G3 et G5 OK, légalité à froid 4,0 s, à chaud 6,2 ms, 77 Mo. Mono n'attend plus ses .dll : 1 ms en tout, contre 2,7 s au run 38.
- **40.2, carte et LZ4** : la boucle rapide de LZ4 ne gagne rien (372 ms contre 376 ms pour PKHeX.Core, 51 Mo/s). Elle est retirée.
- **40.3 et 40.4, Battery en AOT puis en JIT** : 40 PASS, 1 FAIL (`exceptions.cctor`, D25) dans les deux modes. `temps total` est de nouveau cohérent et les registres d8 à d15 sont intacts après la batterie : D30 est validée.
- **Reste** : 1,2 s passe à lister les 172 fichiers de `lib/`, pendant que le préchargement lit la même carte. `tools/build-host.sh` écrit maintenant la liste dans `lib.txt` ; sans ce fichier, l'hôte liste le dossier comme avant. Vérifié sous qemu (Battery 40/41, PkProbe G3 et G5 OK), pas encore sur la console.

```
[     53.5] getcwd = /ux0:/data/pkprobe
[   1220.0] TPA : 172 assemblies dans lib/ + PkProbe.dll
[   2766.4] PkProbe : debut (mono), memoire 50 Mo
[  13684.2] .dll compressees : 34 lues, dont 34 prechargees (0 en trop), 13103 Ko -> 34658 Ko, en 1 ms
```

**Prochain run, PkProbe en AOT :** on attend `TPA : 172 assemblies dans lib/ (lib.txt)` dans les premières 100 ms et `Main` avant 2,5 s. Échec : une ligne `ERREUR`, ou un début toujours vers 2,8 s, qui voudrait dire que la lecture des .dll prend le relais.

## 22/12/2026 — Démarrage : préchargement en parallèle, registres d8 à d15 corrigés (à mesurer au run 40)

- D28 complétée : un thread lit les .dll, deux les décompressent, pendant que Mono s'initialise. La liste vient de `managed/<App>/<App>.preload`, écrite par `tools/g0-arm.sh profile`. `PKPROBE_NO_PRELOAD=1` coupe le préchargement.
- LZ4 est essayé avec sa boucle rapide (retirée après le run 40, aucun gain), désactivée par défaut sur ARM 32 bits. Sous qemu : 21 à 26 ms au lieu de 27 à 32 ms pour PKHeX.Core. `PKPROBE_IO_BENCH` compare les deux sur la console.
- Registres d8 à d15 : D30, patch 0025. L'hôte vérifie ces registres après `Main` à chaque lancement.
- G0-ARM avec les .dll compressées : Battery 40/41 en AOT et en JIT (`exceptions.cctor`, D25), PkProbe G3 et G5 OK en AOT, aucune ligne `ERREUR`. Les 34 .dll de PkProbe arrivent toutes par le préchargement. Une .dll tronquée donne toujours une ligne `ERREUR`. G0 x64 en interpréteur : 41/41.

**Run 40 (AOT, sauf 40.4) :** PkProbe, Hello avec `PKPROBE_IO_BENCH`, Battery, Battery en JIT. On attend `Main` nettement avant 3,7 s, `34 lues, dont 34 prechargees`, un `temps total` cohérent partout et 40 PASS. Échec : une ligne `ERREUR` (registres ou .dll), un blocage au démarrage, ou un début toujours vers 3,7 s.

## 22/12/2026 — Run console 39 : l'AOT et le GPU ensemble, la vue des boîtes de 0,4 à 21 i/s

Commit 1be3d23, eboot 12820d7a… VPK réinstallé par `promote` (`ATTRIBUTE2` 0 -> 12). Trois tests, tous au bout, aucun dump, saves inchangées.

**Mémoire (D29 confirmée).** Avec tout PKForge en AOT dans l'eboot, 164 Mo libres au démarrage et 82 Mo une fois Mono et le GPU chargés. La libc de Sony prend 65 Mo (le tas de 64 Mo que fixe l'hôte), le pilote lui-même environ 8 Mo de mémoire principale et 21 Mo de CDRAM. `sceAppMgrGetBudgetInfo` échoue (0x8080201c) : le budget de 365 Mo se déduit (59 d'eboot + 128 de tas + 164 libres = 351), il n'est pas lu.

**39.1, SkiaProbe, AOT, GPU, 444 MHz** (12 boîtes, 360 icônes, tout l'écran repeint à chaque image) :

| Passe, dans l'ordre | i/s | Peinture C# | Affichage |
|---|---|---|---|
| Statique | 13,9 | 49,4 ms | 22,6 ms |
| Défilement | 1,4 | 53,3 ms | 685,7 ms |
| Statique, icônes en textures | 14,8 | 47,3 ms | 20,2 ms |
| Défilement, icônes en textures | 10,3 | 44,7 ms | 52,0 ms |
| Statique, image enregistrée | 32,3 | 12,7 ms | 18,2 ms |
| Statique, planche unique | 21,2 | 37,3 ms | 9,8 ms |
| Défilement, planche unique | 21,6 | 36,8 ms | 9,5 ms |

```
[  16207.1] statique : 60 images en 4332 ms, 13.9 i/s (peinture 49.4 ms, affichage 22.6 ms par image)
[  19158.4] gl : TexSubImage2D lent, 2389.1 ms : tex 18830269 (2048x2048, 296 vivantes) fmt 0x1906 type 0x1401 rect 196,11 312x12
[  20390.1] gl : DrawArrays lent, 1205.15 ms : mode 5, 4 sommets, textures liees 5390077 0, FBO 0, 296 vivantes, 0 passes hors ecran
[  84320.2] defilement (planche) : 240 images en 11121 ms, 21.6 i/s (peinture 36.8 ms, affichage 9.5 ms par image)
[  86042.2] memoire : libre principale 82.0 Mo, CDRAM 73.0 Mo, PHYCONT 26.0 Mo (fin de Main)
```

- **Chevrons corrigés :** la vue statique n'a plus aucune attente du pilote (0,4 -> 13,9 i/s). La planche fait passer `glDrawArrays` de 276 à 12 par image et divise l'affichage par deux.
- **Restent des blocages de 3,6 s**, 8 au premier défilement et 1 au second : Skia ajoute un morceau neuf à son atlas A8 déjà utilisé, sans doute des glyphes jamais dessinés à cette position. **La planche n'y est pour rien** : ses passes viennent en dernier, l'atlas est alors déjà rempli. Dans une vraie app, chaque texte nouveau pourrait figer l'écran.
- **Le reste du temps est au CPU :** 37 ms de peinture par image, contre 13 ms pour rejouer la même image enregistrée. L'écart, environ 25 ms, est surtout du code managé.
- La planche diffère de la vue normale sur 356 pixels (0,07 %), contre 0 en G0. Non expliqué.
- La première peinture prend 5,5 s, dont 2,7 s à compiler 24 shaders.

**39.2, PkProbe, AOT, pilote GPU chargé, 333 MHz :** G3 et G5 OK, légalité à froid 3 870 ms, à chaud 6,0 ms, `SaveEngine.Open` 3 603 ms, 77 Mo. **39.3, Battery, AOT :** 40 PASS, 1 FAIL (`exceptions.cctor`, D25).

**Piste suivante pour les blocages :** une mise à jour coûte 0,4 ms dans une texture neuve. L'hôte peut garder une copie de l'atlas et, au lieu de modifier la texture en service, en créer une neuve sous un autre nom GL. Ce n'est pas ce que fait `PKPROBE_GL_SHADOW`, qui renvoie tout dans la même texture. À combiner avec un atlas plus petit.

## 22/12/2026 — Run 39 préparé : la vue des boîtes en AOT et au GPU, avec 365 Mo

Décision : D29. Rien n'a tourné sur la console pour cette entrée.

- Un seul eboot avec toute la BCL utile, PKHeX, PKForge, SkiaProbe, PkProbe et Battery en AOT, plus Skia Ganesh et PVR_PSP2 : 59 Mo de code et de données.
- G0-ARM (raster, `qemu-arm`) : SkiaProbe en AOT va au bout, 1 924 méthodes prises dans l'AOT, 407 en JIT, image à 3 niveaux près de celle de G0.
- G0 (x64, GLES2 par Mesa, JIT) : U2 OK, aucun envoi de texture par image en statique une fois la vue chargée. La planche unique fait passer `glDrawArrays` de 273 à 9 par image, avec 0 pixel différent de la vue normale. Mesa n'est pas le pilote de la Vita : ça ne dit rien des temps.

**À déployer :** le VPK réinstallé une fois (`param.sfo` change), puis tout `build/vita/app/`, `lib/` comprise (le run 38 a laissé des .dll compressées).

1. **39.1, SkiaProbe** en AOT, au GPU, à 444 MHz (environ 2 min). On attend `budget … principale 365 Mo`, puis aucun « TexSubImage2D lent » pendant « statique (textures) » et « statique (planche) ». Repères : 30 i/s en statique, 20 en défilement.
2. **39.2, PkProbe** en AOT avec le pilote GPU chargé avant Mono, à 333 MHz. On attend G3 et G5 OK et les temps du run 37 (15 s).
3. **39.3, Battery** en AOT : 40 PASS et 1 FAIL (`exceptions.cctor`).

**Échec :** un budget à 256 Mo (VPK pas réinstallé : s'arrêter là), une erreur EGL, un dump, ou des envois de texture encore lents (les morceaux sont alors dans `ux0:data/pkprobe/atlas/`).

## 22/12/2026 — Run console 38 : .dll compressées, `Main` à 3,7 s au lieu de 4,6 s

Eboot sha256 f80b9960…, `-O2`, 333 MHz, un passage par test, aucun dump.

- **PkProbe en AOT** : `Main` commence à 3 743 ms (4 618 ms au run 37), 14,4 s au total, G3 et G5 OK, légalité à froid 3,8 s, à chaud 6,1 ms, 77 Mo.
- **Lecture de la carte** (5,9 Mo) : 11,6 Mo/s dans un tampon de `malloc`, 15,1 Mo/s dans un tampon aligné sur 64 octets. Lire et décompresser PKHeX.Core prend 0,9 s, soit environ 45 Mo/s pour LZ4 seul : la décompression compte autant que la lecture.
- **Battery en AOT** : 40 PASS, 1 FAIL (`exceptions.cctor`).
- **Anomalie** : `temps total` faux dans deux tests (547 683 ms et `nan`). Cause : D30.

```
.dll compressees : 34 lues, 12897 Ko -> 34658 Ko, en 2719 ms
```

## 22/12/2026 — Démarrage : .dll compressées (à mesurer sur la console)

- D'après les logs du run 37, 3,4 s des 4,6 s de démarrage passent entre l'ouverture de `PkProbe.dll` et la première ligne de `Main`. Sous qemu, `strace` montre que 27 Mo de .dll sont lus dans cet intervalle.
- Correctif : D28, patch 0024. Le dossier `build/vita/app` passe de 48 à 20 Mo.
- G0-ARM avec les .dll compressées : Battery 40/41 en AOT, PkProbe G3 et G5 OK en AOT et en JIT ; LZ4 rend PKHeX.Core en 40 ms (qemu). G0 x64 : 41/41 et 40/41, comme avant. Un fichier tronqué est signalé par une ligne `ERREUR`.
- Nouveau : `PKPROBE_IO_BENCH=<.dll>` mesure le débit de la carte mémoire selon la taille et l'alignement des lectures. L'hôte logue le nombre de .dll décompressées et le temps passé.

**Run 38 :** PkProbe en AOT (on espère un début vers 2 à 2,5 s au lieu de 4,6 s), Hello avec la mesure de la carte, Battery en AOT (40 PASS attendus). Échec : une ligne `ERREUR : .dll compressee`, ou un début toujours vers 4,5 s, qui voudrait dire que la lecture n'est pas le vrai coût.

## 22/12/2026 — Run console 37 : `threadpool.gc` corrigé, batterie complète en JIT et en AOT

Même build que l'entrée suivante (D27), `-O2`, 333 MHz, eboot sha256 2f361ec4…, un passage par test, aucun dump.

- **37.1, Battery en AOT** : 40 PASS, 1 FAIL, 8,0 s. **37.2, Battery en JIT** : 40 PASS, 1 FAIL, 17,9 s. Le seul FAIL est `exceptions.cctor`, l'écart connu de D25 (l'app affiche donc « G2: ECHEC »).
- **37.3, PkProbe en AOT** : G3 et G5 OK, 15,3 s au total, légalité à froid 3,8 s, à chaud 6,1 ms, 77 Mo. Comme au run 36.
- La cause est confirmée : sur la console, le `sem_post` de VitaSDK laisse un signal en trop, le nôtre non.

```
semaphores (1 = ok, 0 = signal en trop) : shim 1, VitaSDK 0
PASS threadpool.gc (53.3 ms)
PASS threadpool.gc-stress (255.5 ms)
Battery : 40 PASS, 1 FAIL
```

## 22/12/2026 — `threadpool.gc` : cause trouvée, `sem_post` de VitaSDK (confirmé au run 37)

- Cause et correctif : D27. Le code machine de `sem_post` dans l'eboot du run 36 signale le noyau sans regarder s'il y a un thread en attente.
- Nouveau test `threadpool.gc-stress` : 100 GC pendant que 3 workers allouent et se disputent un verrou. La batterie a donc 41 tests.
- G0-ARM : 41/41 en interpréteur, 40/41 en JIT et en AOT (`exceptions.cctor`, D25). G0 x64 : tests gc, thread et threadpool OK dans les deux modes. Ces machines n'ont pas le `sem_post` de VitaSDK : elles ne prouvent pas le correctif.

**Prochain run (37), Battery en AOT puis en JIT, puis PkProbe en AOT :** on attend `shim 1, VitaSDK 0` au démarrage, puis 40 PASS et 1 FAIL (`exceptions.cctor`), et PkProbe aussi rapide qu'au run 36. Échec : « Cannot read suspend state », ou `VitaSDK 1`, qui voudrait dire que la cause est ailleurs.

## 22/12/2026 — Run console 36 : l'AOT tourne sur la Vita, PkProbe en 15 s

Commit c27cd25, un seul eboot (`AOT=1 CONFIG=Release`, sha256 53a03aa0…), 333 MHz, arène de 8 Mo. Un passage par mode.

| PkProbe | JIT `-O0` (35b) | JIT `-O2` (36.3) | AOT `-O2` (36.4) |
|---|---|---|---|
| Légalité à froid | 17 702 ms | 8 510 ms | 3 761 ms |
| `SaveEngine.Open` | 17 681 ms | 7 993 ms | 3 567 ms |
| Légalité à chaud, moyenne | 28,8 ms | 14,3 ms | 6,0 ms |
| Début de PkProbe | 7 207 ms | 4 256 ms | 4 501 ms |
| Total | 64 951 ms | 30 190 ms | 15 055 ms |
| Mémoire du processus | 75 Mo | 75 Mo | 77 Mo |

Le code AOT de l'eboot n'est pas forcément compté dans la mémoire du processus.

- **36.1, Hello en AOT** : les images AOT sont trouvées, aucune refusée ; 270 méthodes AOT, 57 JIT.
- **36.2, Battery en AOT** : 38 PASS et 1 FAIL (`exceptions.cctor`, D25), puis arrêt dans `threadpool.gc`, le dernier test. G2 n'est donc pas validé en AOT. Même assertion et même pile qu'au run 35a (`sgen_stop_world` → `unified_suspend_stop_world` → `mono_thread_info_get_suspend_state`).
- **36.3 et 36.4, PkProbe en JIT puis en AOT** : G3 et G5 OK, 31 Pokémon légaux sur 31.
- Le démarrage (4,5 s avant `Main`) ne profite pas de l'AOT.

```
[  14054.5] legalite : 31 analyses, premiere (a froid) 3760.7 ms, moyenne a chaud 6.0 ms
[  15058.8] methodes : 3670 prises dans l'AOT, 372 compilees par le JIT
[  15062.5] arene de code : 384 Ko occupes, pic 384 Ko, sur 8192 Ko
[   7638.3] mono[-:error] Cannot read suspend state when target 0x86506888 is in the ASYNC_SUSPEND_REQUESTED state   (Battery)
```

**Suite :** `threadpool.gc` est le dernier bug connu du runtime, commun au JIT et à l'AOT. Ensuite, le démarrage.

## 22/12/2026 — AOT : le code compilé d'avance tourne en émulateur ARM, eboot Vita lié (pas encore de run console)

Décision et détails : D26. Rien n'a tourné sur la console dans cette session.

- **G0-ARM** (qemu-arm, runtime `-O2`) :
  - Batterie : interpréteur 40/40, JIT 39/40, AOT 39/40. Le seul FAIL est `exceptions.cctor`, l'écart connu (D25).
  - PkProbe avec une copie de la save et `box1.pk3` : G3 et G5 OK en JIT et en AOT.
  - Temps sous qemu, à prendre comme des ordres de grandeur :

| | JIT | AOT |
|---|---|---|
| Légalité à froid | 3 432 ms | 1 316 ms |
| `SaveEngine.Open` | 3 598 ms | 1 271 ms |
| Total PkProbe | 11 974 ms | 4 361 ms |
| Méthodes compilées sur place | 4 288 | 372 |

- **G0 (x64)** avec les patchs 0022 et 0023 : 40/40 en interpréteur, 39/40 en JIT, comme avant.
- **Eboot Vita** (`AOT=1 CONFIG=Release`) : 21 modules, 45,3 Mo de code, `vita-elf-create` accepte les relocations, eboot de 18 Mo.
- **À savoir :** les runs console 1 à 35 utilisaient un runtime en Debug (`-O0`). Le prochain run mesure d'abord le JIT en Release, sans quoi le gain de l'AOT serait surestimé.
- Corrigé au passage : `vita/empty` ne se liait plus (place des données SCE, comme `vita/host`), et l'hôte Vita ne compilait pas sans Skia (`tls_probe`).

**Prochain run (36), à 333 MHz comme le 35b, même eboot, arène de 8 Mo :**

1. `Hello` en AOT avec `PKPROBE_AOT_LOG=1` : on attend « Found statically linked AOT module » et « image … found », puis `Hello` qui rend 0. Échec : « is unusable », ou une ligne `methodes : 0 prises dans l'AOT`.
2. `Battery` en AOT : 39/40 attendu, avec un arrêt possible dans `threadpool.gc` (bug connu du run 35a).
3. `PkProbe` en JIT puis en AOT : G3 et G5 OK. À comparer : légalité à froid, `SaveEngine.Open`, mémoire du processus, ligne `methodes`.

Un crash avant la première ligne de log voudrait dire que l'eboot ne se charge pas (taille ou relocations).

## 22/12/2026 — Runs console 35b et 35c : mesures en JIT

Build 3944a7d (patches 0020, 0021). Les deux runs vont au bout, code 0, sans dump. Save : copie du run 10 (sha256 5e9ee9da…), sorties en `*.out.sav`.

- **35b, PkProbe** : G3, G4, G5 OK. Légalité à froid 17,7 s (interpréteur 224,9 s, ×12,7), `SaveEngine.Open` 17,7 s (174,8 s, ×9,9), à chaud 28,8 ms (897 ms, ×31), Main 65 s (548 s). Mémoire GC 24 Mo, processus 75 Mo. `arene de code : 2536 Ko occupes, pic 2536 Ko, sur 8192 Ko`.
- **35c, SkiaProbe au GPU** (config du run 25) : peinture managée 63–70 ms par image au lieu de 760–1016 ms (×12 à ×15) ; affichage inchangé (≈ 3,6 s, envois d'atlas des chevrons) ; scène enregistrée 11,1 i/s.

```
[  40693.0]   legalite equipe 1 : legal en 17701.7 ms
[  58934.4] PKForge : SaveEngine.Open -> Gen3, Gen 3, 420 slots, 0 occupes, en 17680.7 ms
[  61559.7] legalite : 31 analyses, premiere (a froid) 17701.7 ms, moyenne a chaud 28.8 ms
```

## 22/12/2026 — Runs console 33 à 35a : cause du crash du JIT trouvée et corrigée, 38 tests sur 39 en JIT

- **Run 33** (patch 0019, traces copiées dans `mono_codegen`) : le second thread du JIT n'ouvre jamais le domaine. Son `write_begin` voit une profondeur de 1, celle du thread principal, et saute le verrou et `sceKernelOpenVMDomain`. Les variables `__thread` (emutls) de `mono-mmap-vita.c` sont **partagées entre threads** sur la Vita.
- **Run 34a** (patch 0020 : propriétaire de la fenêtre identifié par `sceKernelGetThreadId`, plus de `__thread`) : le test emutls de l'hôte confirme, `tls : FAIL, __thread partage (… adresses 0x8191a4a4 / 0x8191a4a4)`. La batterie passe `delegates.closures`, le second thread logue sa première ouverture. Nouveau crash dans `gc.finalizer` : `_free_r` sur un pointeur intérieur, appelé par `major_free_swept_blocks` → `mono_vfree`. sgen libère le milieu d'un lot memalign.
- **Run 35a** (patch 0021 : `HOST_VITA` rejoint Windows et PS4 dans `major_free_swept_blocks`, les blocs vides restent en réserve) : les gc.* passent, **38 tests sur 39** en JIT (seul FAIL attendu : exceptions.cctor). Arrêt au dernier test, `threadpool.gc`, sur `Cannot read suspend state when target … is in the ASYNC_SUSPEND_REQUESTED state` pendant le stop-the-world coopératif (`unified_suspend_stop_world`). `mono_threads_wait_pending_operations` est revenu avant qu'un thread du pool ait atteint son safepoint. Ce test passe en interpréteur.

À retenir : sur la Vita, ne pas se fier à `__thread` (emutls partagé) ; Mono lui-même ne l'utilise pas (`MONO_KEYWORD_THREAD` non défini). Skia utilise `thread_local` : à vérifier si on l'emploie en multithread.

## 22/12/2026 — Run console 32 : le domaine VM reste ouvert sur le mauvais thread (point d'étape)

Commit a77e2a6 (patch 0018 : réouverture avant chaque correction, traces copiées sur la pile), arène de 8 Mo, `MONO_VITA_JIT_REOPEN=1`. `tools/coredump-regs.py` (649d8cc, 689130b) décode maintenant DFSR, DFAR, le DACR de chaque thread et les traces TRCE.

- Le thread principal passe cette fois toute la zone de l'ancien crash (0x160bc8 à 0x160d04). Le crash se déplace sur l'autre thread (0x400101cf), dans le `memset (cfg->thunks)` de `mono_codegen`, juste après `mono_codeman_enable_write ()` (comme au 27a). Faute de permission en écriture, domaine 2, décalage 0x160e5c.
- **DACR** : le thread fautif a le domaine 2 fermé (0x15455551), le thread principal, qui n'écrit pas, l'a ouvert (0x15455571). Au run 31, relu, c'était l'inverse : le principal écrivait, fermé, et 0x400101cf, qui n'écrivait pas, l'avait ouvert. Tous les autres threads sont fermés.
- Chaque réouverture (Open alors que le domaine est déjà ouvert par ce thread) renvoie 0x80010058 et n'a aucun effet. Les open et close sont appariés et renvoient 0.
- Aucune ligne « premiere ouverture » pour 0x400101cf, ni au 31 ni au 32 : soit la ligne se perd au crash, soit ce thread écrit sans passer par l'ouverture matérielle.

Lecture : l'ouverture du domaine VM ne s'applique pas au thread qui écrit, mais reste sur un seul thread, qui n'est pas forcément le bon. Ce qui est écarté depuis le run 26 : la mémoire (30), les courses entre écritures (0014, 0015), un compteur déséquilibré (0017), une ouverture perdue en route qu'on pourrait refaire (0018).

Hypothèses restantes : le noyau ne bascule le DACR que sur la transition fermé → ouvert du processus et ne le retire pas du thread qui l'a eu, ou 0x400101cf compile sans ouvrir. Correctifs possibles : tout le JIT sur un seul thread (verrou global et compilation déléguée), ou pas de JIT hors du thread principal (interpréteur ailleurs). Les deux sont des chantiers, hors du périmètre du probe.

## 22/12/2026 — Run console 31 : le domaine VM est fermé au moment de l'écriture

Commit 68f4960 (patch 0017, traces), arène de 8 Mo. Même crash, même décalage (0x160c28), aucune ligne « hors fenetre d'ecriture » : pour Mono, la fenêtre d'écriture est ouverte.

Le tampon de traces n'est pas dans le dump : le `.psp2dmp` ne garde que les piles et quelques pages pointées par les registres, pas le segment de données de l'eboot. Mais le dump donne le type de faute (fin de `THREAD_REG_INFO`, non affichée par vita-parse-core) :

- DFSR = 0x0000082d : écriture, **faute de permission** (section), domaine 2 ; DFAR = 0x8e460c28.
- Mot lu comme le DACR du thread : 0x15455551, domaine 2 en « client » (01). Ouvert, il serait en « manager » (11).

Lecture : au moment du `str`, le domaine VM est fermé côté matériel pour ce thread, alors que le compteur logiciel le dit ouvert. Quelque chose le referme entre `sceKernelOpenVMDomain` et l'écriture, sans passer par `write_end` : un changement de contexte, un appel noyau, ou une durée de validité de l'ouverture. Ce n'est ni la mémoire (run 30), ni une course entre écritures (0014, 0015), ni un compteur déséquilibré (0017).

Test suivant possible : rouvrir le domaine juste avant chaque écriture de `arm_patch_general` et relire le DACR, ou copier le tampon de traces sur la pile pour qu'il soit dans le dump.

## 22/12/2026 — Runs console 29 et 30 : le JIT plante toujours au même décalage

**Run 29a (b15834d, patch 0015, Sync sous le verrou).** Même data abort, même octet : `arm_patch_general`, 0x8e460c28, valeur 0xeb00000a. Un seul thread a ouvert le domaine, tous les Sync rendent 0.

**Run 30 (fa7229b, patch 0016, arène de 8 Mo, sonde des pages).**

```
[    282.5] vita-jit : sonde terminee, 2048 pages, 0 relectures fausses
[  33135.2] vita-jit : alloc 0x8e360000 + 64 Ko (decalage 0x160000)
[  33146.6] PASS delegates.closures (88.2 ms)
```

- Toute l'arène est inscriptible au démarrage.
- Le crash tombe à 0x8e360c28, soit au décalage 0x160c28 : le même qu'avec l'arène de 16 Mo, alors que la base a changé. L'adresse est dans la dernière allocation de 64 Ko, faite et mise à zéro 11 ms plus tôt par le même thread.
- Pile : `mono_magic_trampoline` → `common_call_trampoline` → `mono_arch_patch_callsite` → `arm_patch` → `arm_patch_general`, chemin encadré par `MINI_BEGIN_CODEGEN`.
- La faute suit le code (la même méthode, corrigée au même endroit), pas la mémoire ni les threads.

### Point d'étape (règle 10)

Cinq runs sur ce plantage (26a à 30) : compteur par thread, écritures sérialisées, Sync sous le verrou, sonde des pages. Aucune ne l'a levé. Hypothèses restantes, non prouvées : l'état du domaine à ce moment n'est pas celui qu'on croit (fermé par le noyau, ou profondeur déséquilibrée par une exception levée pendant une compilation) ; ou la réécriture d'un code déjà exécuté dans un bloc tout juste synchronisé échoue. Prochain test possible : un tampon des 50 dernières ouvertures et fermetures, avec la profondeur, et le type exact de la faute (DFSR) dans le dump.

## 22/12/2026 — Runs console 24 à 28 : les chevrons de l'atlas, et le JIT complet sur la Vita

**Atlas (runs 24 et 25, commits c51289e et 9f1bc60).** Le vidage en PGM des envois lents montre que le morceau ajouté à chaque image est le double chevron « << >> » de l'en-tête. `StoragePaint.Chevron` (PKForge.Chrome) crée un `SKPath` neuf à chaque image : Ganesh rate son cache de masques, rastérise et envoie le masque dans l'atlas, et le pilote fait payer 2,4 s chaque envoi. La scène enregistrée une fois dans une `SKPicture`, puis rejouée, passe de 0,2 à 10,8 i/s :

```
[ 161112.7]   statique (image enregistree) : flush 78.0 ms, attente du GPU 0.5 ms par image
[ 161173.7] statique (image enregistree) : 60 images en 5605 ms, 10.8 i/s (peinture 13.1 ms, affichage 78.9 ms par image)
```

Correctif côté PKForge (le fork, pas `external/`) : construire les chevrons une fois. Règle pour la Vita : ne jamais recréer à chaque image un chemin dessiné avec antialiasing.

**JIT complet (D25).** En G0, réparé (SIMD gardé) : batterie 39/40, PkProbe et SkiaProbe passent. Sur la console, le JIT démarre (G1a en 1,7 s) et passe 30 tests, mais plante toujours juste après `delegates.closures`, sur une écriture dans l'arène de code (data abort) :

| Run | Correctif | Thread planté | Adresse |
|---|---|---|---|
| 26a (0383f56) | aucun (domaine ouvert avec un compteur global) | `arm_patch_general` | 0x8e460c28, BL |
| 27a (b0f29f8) | 0013 : domaine ouvert par thread | l'autre thread, memset des thunks (`mono_codegen`) | 0x8e460d6c |
| 28a (cac6af0) | 0014 : écritures sérialisées | `arm_patch_general` | 0x8e460c28, BL |

```
[    127.5] mono[-:message] vita-jit : thread 0x40010101, premiere ouverture du domaine : 0x00000000
[  32770.4] PASS delegates.closures (82.6 ms)
```

Au 28a, un seul thread a jamais ouvert le domaine, et un autre thread est dans `sceKernelSyncVMDomain` au moment du crash.

### Point d'étape (règle 10)

Trois approches sur le domaine VM, sans succès. Hypothèses restantes :
1. `sceKernelSyncVMDomain`, appelé par `mono_arch_flush_icache` après `mono_codeman_disable_write`, donc hors du verrou et domaine fermé, rendrait la région non inscriptible pendant qu'un autre thread y écrit. À tester : flush sous le verrou, domaine encore ouvert, et chaque Sync logué.
2. Une page de l'arène vers 1,4 Mo serait inutilisable en écriture. À tester : décaler l'arène et voir si l'adresse fautive suit.

## 22/12/2026 — Run console 23 et conclusion d'U2

Commit 53aede1, eboot 096c526b… Fin : code 0 en 169 s, aucun dump, frame.png identique. Côme a choisi ce dernier run de diagnostic avant de conclure.

```
[  60192.6]   statique : cache de glyphes CPU 26 Ko sur 8192 Ko, 15 entrees
[  40773.7] gl : TexSubImage2D lent, 113.9 ms : tex 21630309 (2048x2048, 298 vivantes) fmt 0x1906 type 0x1401 rect 64,0 68x21, envoi complet
[  41990.3] gl : DrawArrays lent, 1206.45 ms : mode 5, 4 sommets, textures liees 8190117 0, FBO 0, 298 vivantes, 0 passes hors ecran
[  41994.3] gl :   texture 8190117 : 40x30 fmt 0x80e1, 2 envois, dernier il y a 9764.9 ms, copie
[ 169063.7] U2: LENT (statique 0.4 i/s, defilement 0.4 i/s ; reperes 30 et 20)
```

- Le cache de glyphes CPU n'est pas en cause : 15 entrées, 27 Ko, stable.
- Le dessin lent dessine une icône 40x30 envoyée il y a des secondes, qui change d'une image à l'autre. Ce qui ne change pas, c'est sa place : le premier dessin après la réécriture de l'atlas. L'icône subit l'attente, elle ne la cause pas.
- L'atlas A8 reçoit un morceau neuf à chaque image (68x21, à une position qui avance), source non identifiée.
- **Conclusion d'U2 :** voir `UI_STUDY.md` (U2) et `PROBE_REPORT.md`. Le GPU rend la scène en C en 19,5 ms ; la vue de PKForge en C# reste à 0,4 à 0,5 i/s, à cause des attentes du pilote sur l'atlas, puis de la peinture managée (0,7 à 0,9 s par image). R3 reste recommandée, avec GLES2 par PVR_PSP2 comme couche de dessin possible.

## 22/12/2026 — Runs console 22a et 22b, et point d'étape (timebox)

Commit 7f30ebb, eboot af027363… Les deux runs finissent (code 0, 168 s), aucun dump, frame.png identique.

```
[  11063.3] gl : TexSubImage2D lent, 113.3 ms : tex 280004 (2048x2048, 28 vivantes) fmt 0x1906 type 0x1401 rect 0,0 324x21, envoi complet
[  42052.2] gl : DrawArrays lent, 1201.63 ms : mode 5, 4 sommets, textures liees 8190117 0, FBO 0, 298 vivantes, 0 passes hors ecran
[  60108.2]   statique : flush 1354.0 ms, attente du GPU 0.8 ms par image
[  60172.5] statique : 9 images en 20534 ms, 0.4 i/s (peinture 921.7 ms, affichage 1354.9 ms par image)
[ 167710.3] memoire : GC 4 Mo, processus 83 Mo
```

- `glFlush` ou `glFinish` en sortie de FBO ne changent rien : les 30 dessins lents ont lieu sur l'écran (FBO 0), sans aucune passe hors écran.
- Avec les copies, plus aucune attente de 2,4 s dans `glTexSubImage2D` : chaque envoi complet coûte 59 à 124 ms. La première image de texte en C passe de 3,58 à 1,32 s.
- Il reste, par image de la vue C#, un `glDrawArrays` d'environ 1,2 s : un quad de 4 sommets à l'écran, avec toujours la même texture (8190117), créée à la première peinture, et juste après l'envoi complet de l'atlas. Ce peut être l'attente déplacée de l'atlas.
- Le C# réécrit l'atlas 4 fois par image, même en statique : environ 4 Mo par image avec les copies, et 83 Mo pour le processus.

### Point d'étape (règle 10)

Sur la lenteur de la vue C# au GPU, cinq approches ont été tentées : préchauffage des atlas (20), peu de textures vivantes (21), copies et envoi complet (20b, 22), synchro en sortie de FBO (22a, 22b). Seules les copies ont porté (0,2 à 0,4–0,5 i/s).

- **Observé :** le pilote attend environ 1,2 s (ou 2 × 1,2 s) quand une texture déjà lue par le GPU est modifiée, puis relue. Le GPU, lui, a fini (0,5 ms d'attente au flush). Une texture qui ne change pas après son premier envoi ne coûte rien : la scène en C tient en 19 ms.
- **Hypothèses restantes :** (1) la texture 8190117 partage le stockage de l'atlas, ou en est une autre page, et l'attente se déplace vers le premier dessin qui la lit ; (2) Skia ajoute des glyphes à chaque image parce que son cache de glyphes CPU (2 Mo par défaut) est purgé, ou parce que les positions changent au sous-pixel ; s'il ne réécrivait plus l'atlas, l'attente disparaîtrait.
- **À décider avec Côme :** un dernier run de diagnostic (taille, format et date de modification de la texture du dessin lent, cache de glyphes CPU agrandi), ou conclure U2 avec ces chiffres.

## 22/12/2026 — Run console 21, et 20 rejoué : l'attente suit le passé de la texture

Le gel du run 20 venait de l'écran verrouillé (Côme l'a trouvé sur un écran noir). 20a et 20b, rejoués en gardant l'écran allumé, finissent tous les deux. L'hôte empêche désormais la veille (5c35f6a).

Run 21 (5c35f6a, eboot 0fe173e7…), fin : code 0, aucun dump, frame.png identique.

```
333 : [   6603.7] gl [premiere] par image : TexImage2D 1.0 (71.66 ms) TexSubImage2D 1.0 (0.42 ms) ... ; textures 26.6 Ko
444 : [  14389.9] gl [premiere] par image : TexSubImage2D 1.0 (2374.27 ms) ... ; textures 26.6 Ko
[  13185.7] gl : TexSubImage2D lent, 2374.3 ms : tex 280004 (2048x2048, 28 vivantes) fmt 0x1906 type 0x1401 rect 0,0 324x21
[  59788.3] gl : DrawArrays lent, 961.48 ms : mode 5, 4 sommets, textures liees 8330119 0, 298 vivantes
[  54595.3]   statique (sans icones ni fond) : flush 2456.3 ms, attente du GPU 1308.8 ms par image
```

- **K1 écarté** : l'attente de 2,38 s arrive dès 28 textures vivantes.
- **Ce qui compte, c'est le passé de la texture.** Le même envoi de 26,6 Ko dans l'atlas coûte 0,42 ms juste après sa création (passe à 333 MHz) et 2 374 ms une fois que l'atlas a servi à dessiner (passe à 444 MHz). Le GPU, lui, a fini (0,5 ms d'attente au flush).
- Le délai a une unité d'environ 1,2 s : un `glDrawArrays` lent en coûte une, un `glTexSubImage2D` deux, et le `glFinish` de la passe sans icônes une.
- Les `glDrawArrays` lents dessinent une texture que Skia vient de rendre hors écran (bande de 4 sommets : masque ou calque).
- **20b rejoué (copies actives)** : chaque mise à jour partielle devient un envoi complet en environ 110 ms au lieu de 2,39 s. Flush statique 1,35 s au lieu de 3,6 s, vue C# à 0,4 à 0,5 i/s. Restent les dessins lents.

## 22/12/2026 — Run 22 préparé : synchro en sortie de FBO

- `PKPROBE_FBO_SYNC=flush` ou `finish` : `glFlush` ou `glFinish` en quittant un FBO hors écran, avant que Skia ne lise la texture rendue. Les dessins lents décrivent aussi le FBO lié et le nombre de passes hors écran.
- 22a : copies et `flush`. 22b : copies et `finish`.

## 22/12/2026 — Run console 20 : le préchauffage ne suffit pas, et la console se fige

Commit cf06323. 20a (préchauffage) se fige au bout de 161,6 s pendant la passe « statique » de la vue C#, sans dump. Fermé par `quit PKFP00001`. 20b (préchauffage et copies), lancé juste après, se fige au bout de 13,2 s dans le banc CPU, ce qui n'était jamais arrivé : le processus de 20a est sans doute resté coincé dans le pilote. Hypothèse non prouvée. Console à remettre en état par Côme.

```
[  59602.4] gl : DrawArrays lent, 1338.95 ms : mode 4, 156 sommets, textures liees 910013 0, 13 vivantes
[  66887.2] gl : TexSubImage2D lent, 3218.0 ms : tex 910013 (2048x2048, 376 vivantes) fmt 0x1906 type 0x1401 rect 0,0 324x21
[ 143610.8] gl : TexSubImage2D lent, 2416.3 ms : tex 28280404 (2048x2048, 658 vivantes) fmt 0x1906 type 0x1401 rect 64,0 68x21
[ 144816.3] gl : DrawArrays lent, 964.84 ms : mode 5, 4 sommets, textures liees 30100430 0, 658 vivantes
[ 144890.9] premiere peinture : 5295.0 ms
```

- L'atlas de glyphes du banc C (tex 910013), créé parmi les 13 premières textures par le préchauffage, est rapide pendant le préchauffage, puis lent (3,2 s) une fois les 360 icônes séparées créées (376 vivantes). La lenteur suit donc le nombre de textures vivantes, pas la date de création de l'atlas.
- Les `glDrawArrays` lents (environ 1,2 s, bandes de 4 sommets) suivent chaque mise à jour lente et dessinent une texture tout juste créée.
- La première peinture C# passe de 8,3 à 5,3 s (shaders compilés au préchauffage).

## 22/12/2026 — Run 21 préparé : peu de textures vivantes

- `PKPROBE_NO_SEP_ICONS=1` : le banc C ne crée pas les 360 icônes séparées (moins de 20 textures vivantes).
- `PKPROBE_BARE_FIRST=1` : la vue C# tourne d'abord sans icônes ni fond, avant toute texture d'image.
- `PKPROBE_GPU_ONLY=1` : sans le banc CPU, déjà mesuré.
- Si ces passes sont rapides, une planche d'icônes unique (2 textures) remplacera les 270 textures d'icônes de PKForge.Chrome.

## 22/12/2026 — Runs console 19a et 19b : 2,39 s fixes par appel lent, piste K1

Commit 781a984, eboot 01598933… Les deux runs finissent (code 0), aucun dump nouveau, frame.png identique.

```
[ 115907.6] gl banc ALPHA     2048 : alloc 52.80, partiel 64 0.37 puis 0.34, partiel 16 0.30, complet 53.37, apres flush 0.40 ms
[ 116330.1] gl banc RGBA      1024 : alloc 52.80, partiel 64 0.38 puis 0.32, partiel 16 0.30, complet 39.24, apres flush 0.48 ms
[ 112749.1] gl : TexSubImage2D lent, 2378.8 ms : tex 25480364 (-1x-1) fmt 0x1906 type 0x1401 rect 0,0 324x21
[ 144413.9] gl : TexSubImage2D lent, 2391.1 ms : tex 46830669 (-1x-1) fmt 0x1906 type 0x1401 rect 64,0 68x21
[ 171891.3] gl : TexSubImage2D lent, 2396.5 ms : tex 46830669 (-1x-1) fmt 0x1906 type 0x1401 rect 0,0 496x42
```

- Le banc isolé est rapide partout (envoi partiel 0,3 ms en ALPHA, LUMINANCE ou RGBA, même après un flush). Ni le format A8 ni l'envoi partiel ne sont lents en soi.
- Les 28 appels lents durent tous 2,37 à 2,40 s, de 68x21 à 496x42 : une durée fixe, donc un délai d'attente qui expire, pas un travail. Tous visent des textures GL_ALPHA (atlas de Skia) créées tard.
- `PKPROBE_GL_SHADOW=1` (19b) n'a rien changé, mais il n'a pas été exercé : les noms de texture du pilote sont grands (46830669), au-delà de la table de 4 096 cases (d'où « -1x-1 »).
- Hypothèse : K1 de love-vita. Le pilote n'a qu'environ 31 synchros pour les textures, et une texture créée après n'en a pas. L'atlas de Skia naît après des centaines de textures (270 icônes à la première peinture, 360 dans le banc C), et chaque mise à jour pendant qu'il est référencé attendrait jusqu'au délai maximal.

## 22/12/2026 — Run 20 préparé : atlas créés avant les images

- `PKPROBE_GPU_WARMUP=1` : le banc C dessine texte et primitives juste après la création du contexte, et la vue C# peint une fois sans icônes ni fond, avant toute texture d'image.
- Table des textures en hachage (les grands noms du pilote), avec le nombre de textures vivantes dans chaque appel lent.
- Chaque `glDrawArrays` de plus de 2 ms est décrit (textures liées, textures vivantes).
- 20a : préchauffage seul. 20b : préchauffage et `PKPROBE_GL_SHADOW=1`.

## 22/12/2026 — Run console 18 : glTexSubImage2D coûte environ 600 ms

Commit 91ae2fa, eboot a5270eac… (5 681 024 octets). `deploy.sh --no-lib`, fin : code 0 en 4 min 36, aucun dump nouveau (106 avant, 106 après), frame.png identique (sha256 2c8a527f…).

```
[ 113717.4] gl [premiere] par image : TexSubImage2D 1.0 (2379.24 ms) DrawElements 2.0 (2.96 ms) ... ; textures 26.6 Ko
[ 113917.6] skia natif [GPU 444 MHz] texte      :    6.53 ms par image (premiere 3581.4 ms)
[ 139919.1] gl [managé] par image : TexImage2D 270.0 (358.99 ms) TexSubImage2D 270.0 (99.02 ms) CompileShader 24.0 (2586.21 ms) ... DrawArrays 276.0 (1526.26 ms) ...
[ 163085.1]   statique : flush 3619.3 ms, attente du GPU 1.0 ms par image
[ 163087.3] gl [managé] par image : TexSubImage2D 4.0 (2395.32 ms) DrawArrays 276.0 (1210.43 ms) DrawElements 45.0 (2.98 ms) UseProgram 68.0 (0.27 ms) BindTexture 288.0 (1.24 ms) Finish 1.0 (0.09 ms) ; textures 55.9 Ko
[ 200054.9] gl [managé] par image : TexImage2D 361.0 (413.65 ms) TexSubImage2D 361.0 (131.12 ms) BindTexture 722.0 (6.21 ms) ; textures 1943.5 Ko
[ 276155.7] U2: LENT (statique 0.2 i/s, defilement 0.2 i/s ; reperes 30 et 20)
```

- **Coupable : `glTexSubImage2D`.** En cours de rendu, chaque appel coûte environ 600 ms (2 379 ms pour 26,6 Ko à la première image de texte en C ; 4 appels et 2,4 s par image dans la vue C#). Pour les 361 icônes, il ne coûte que 0,36 ms. La première image de texte en C touche un atlas tout neuf : ce n'est donc pas seulement une texture « en cours d'usage ». Le format (atlas A8 contre icônes RGBA) ou la taille de la texture sont les suspects.
- La vue C# réécrit 4 fois par image environ 56 Ko de texture, même en statique : atlas de glyphes qui déborde, ou masques logiciels. En G0, la même vue n'en fait aucun par image.
- Les 276 `glDrawArrays` de la vue coûtent 4,4 ms chacun (contre 0,025 ms dans le banc C), sans doute à cause de la même texture. Hypothèse non prouvée.
- La première peinture compile 24 shaders en 2,6 s (K13).

## 22/12/2026 — Run 19 préparé : banc des envois de texture et contournements

- `gpu_texbench` : envois partiels (64x64, 16x16) et complets dans des textures ALPHA, LUMINANCE et RGBA de 256 à 2048, avec les fonctions réelles du pilote.
- Chaque `glTexSubImage2D` de plus de 20 ms est décrit (texture, taille, format, rectangle).
- `PKPROBE_GL_SHADOW=1` : l'hôte garde une copie CPU de chaque texture 2D et transforme chaque mise à jour partielle en `glTexImage2D` complet, comme love-vita (K8). `GL_EXT_texture_storage` est retiré de la liste des extensions pour que G0 passe aussi par `glTexImage2D` (sans effet en G0 : Mesa alloue quand même par `glTexStorage2D`, le chemin n'y est donc pas exercé).
- `PKPROBE_GLYPH_ATLAS_KB` règle la taille max de l'atlas de glyphes (banc C et vue C#).
- 19a sans copies, 19b avec. G0 : U2 OK.

## 22/12/2026 — Run console 17 : les 3,6 s sont dans gr.Flush(), au CPU

**Commit** `dcf816f`, eboot sha256 `b4b21c43…`. Lancé sans nouvel accord : Côme a dit que la console était libre « pour le moment ». Pas de crash, aucun nouveau dump, `frame.png` identique aux runs 15 et 16. Le démarrage du banc ne prend plus 388 s.

| ms par image (première image) | 444 CPU | 444 GPU |
|---|---|---|
| texte | 26,7 (31) | 6,6 (**3 582**) |
| scène | 413,8 | 19,5 (19,8) |
| rrect (60 rectangles arrondis) | 86,7 | 6,1 |
| rrect-grad | 96,8 | 4,6 |
| clip arrondi + image | 144,1 | 3,1 |
| chemin courbe | 9,0 | 4,0 |
| pointillés | 16,4 | 7,3 |
| contour | 13,9 | 1,8 |

```
statique : flush 3619.2 ms, attente du GPU 1.1 ms par image
defilement : flush 4133.6 ms, attente du GPU 0.5 ms par image
raster seul : flush 2.4 ms, attente du GPU 0.5 ms par image
```

- **Le GPU attend 1 ms par image : les 3,6 s sont du CPU, dans `gr.Flush()`**, donc pendant que Ganesh prépare et envoie ses commandes au pilote.
- Chaque primitive des peintres, seule, est rapide au GPU (moins de 8 ms pour 12 cartes).
- La première image de texte au GPU coûte 3,6 s à 444 MHz (contre 1,7 s à 333 MHz, où d'autres shaders ont été compilés avant). Les premières images coûtent 50 à 300 ms à 333 MHz, le temps de compiler les shaders (K13).

## 22/12/2026 — Run 18 préparé : compteurs des appels GL

- `host/gpu.c` enveloppe (`--wrap`) les appels GL de Skia : `glTexImage2D`, `glTexSubImage2D`, `glCompileShader`, `glLinkProgram`, `glBufferData`, `glBufferSubData`, `glDrawArrays`, `glDrawElements`, `glReadPixels`, `glUseProgram`, `glBindTexture`, `glFlush` et `glFinish`. Pour chacun, le nombre d'appels et le temps CPU. Une ligne `gl [mesure] par image : …` suit chaque mesure du banc, et chaque passe de SkiaProbe (`Native.GpuStats`).
- En G0 (Mesa), la vue de PKForge fait 273 `glDrawArrays` et 69 changements de programme par image, et 13 programmes à la première image. Le run 18 dira lequel de ces appels coûte sur le pilote de la Vita.

## 22/12/2026 — Run console 16 : la scène en C tient en 19 ms au GPU, le C# reste à 0,2 i/s

**Commit** `7186413`, eboot sha256 `32525b21…`. Pas de crash, aucun nouveau dump, `frame.png` identique au run 15 (juste). Le run a duré 10 min 48 (voir plus bas).

```
gpu : memoire utilisateur libre 104 Mo avant le pilote, 31 Mo apres le contexte
skia GPU : fond et planche (2 moities) en textures en 381.2 ms
skia GPU : 360 icones en textures separees en 14694.7 ms
statique (textures) : 5 images en 21934 ms, 0.2 i/s (peinture 773.4 ms, affichage 3611.7 ms par image)
defilement (textures) : 7 images en 30669 ms, 0.2 i/s (peinture 772.1 ms, affichage 3608.1 ms par image)
memoire : GC 4 Mo, processus 60 Mo
U2: LENT
```

| ms par image | 333 CPU | 333 GPU | 444 CPU | 444 GPU |
|---|---|---|---|---|
| clear | 2,44 | 2,02 | 1,81 | 1,49 |
| dégradé | 95,8 | 3,95 | 70,5 | 2,12 |
| image bilinéaire | 225,9 | 2,29 | 166,7 | 1,65 |
| image plus proche voisin | 58,0 | 2,29 | 43,0 | 1,65 |
| 360 icônes (planche en 2 textures) | 155,0 | 16,8 | 120,3 | 12,4 |
| 360 icônes en textures séparées | 148,6 | 53,7 | 114,6 | 38,1 |
| 30 lignes de texte | 36,3 | 8,3 | 26,8 | 6,6 |
| **scène** | 552,2 | 25,2 | 416,7 | **19,2** |

- **En C, le GPU tient le repère** : la scène complète (fond, voile, 360 icônes, texte) en 19,2 ms à 444 MHz, environ 52 i/s, et 25 ms à 333 MHz.
- Un atlas (une planche) vaut trois fois mieux que des textures séparées : 12 ms contre 38 ms.
- **Mémoire** : le pilote prend 73 Mo (104 Mo libres avant, 31 Mo après), comme dans love-vita (K9).
- **En C#, l'« affichage » (flush et swap) reste à 3,6 s par image**, même avec les icônes en textures : l'hypothèse du run 15 est réfutée. Quelque chose dans ce que dessinent `BankOverviewPaint` et `StoragePaint` coûte très cher au GPU. Suspects : clip arrondi antialiasé, chemins courbes, pointillés, rectangles arrondis à dégradé.
- 388 s sans log au démarrage du banc : chaque sous-image de la planche redécodait le PNG entier (`sk_image_new_from_encoded` décode à la demande). Corrigé.

## 22/12/2026 — Run 17 préparé : quelle primitive coûte au GPU

- Banc C : six mesures de plus, avec les primitives des peintres, pour 12 cartes : `rrect` (60 rectangles arrondis antialiasés), `rrect-grad` (dégradé à 3 arrêts), `clip` (clip arrondi antialiasé et image), `chemin` (bannière courbe), `pointilles` et `contour`. Le premier passage de chaque mesure est chronométré à part, pour voir la compilation des shaders (K13 de love-vita).
- La planche est décodée une seule fois.
- SkiaProbe découpe l'affichage GPU en flush (travail de Ganesh au CPU) et attente du GPU (submit synchrone).

## 22/12/2026 — Run console 15 : Skia dessine au GPU sur la Vita

**Commit** `87b742d`, eboot sha256 `a80553c5…` (5 676 585 octets). Pas de crash, aucun nouveau dump. Avec l'accord de Côme, `skia.json` et `frame.png` (périmés, du run 12) ont été effacés avant le run.

```
gpu : glGetStringi introuvable (eglGetProcAddress et table)
gpu : glGetFloatv absent d'eglGetProcAddress, pris dans la table statique
skia GPU : interface GL valide
skia GPU : GrDirectContext en 1.1 ms, texture max 4096
skia GPU : ERREUR, sk_image_make_texture_image a echoue, images envoyees a chaque dessin
rendu : GPU (Ganesh GLES2), contexte en 49.3 ms
premiere peinture : 8319.4 ms
statique : 5 images en 23153 ms, 0.2 i/s (peinture 1014.4 ms, affichage 3614.6 ms par image)
defilement : 7 images en 34751 ms, 0.2 i/s (peinture 832.7 ms, affichage 4130.3 ms par image)
raster seul : 60 images en 335 ms, 181.0 i/s (peinture 0.8 ms, affichage 4.0 ms par image)
memoire : GC 4 Mo, processus 58 Mo
U2: LENT
```

Banc en C, ms par image :

| | 333 CPU | 333 GPU | 444 CPU | 444 GPU |
|---|---|---|---|---|
| clear | 2,44 | 2,01 | 1,83 | 3,44 |
| dégradé | 95,7 | 3,9 | 70,6 | 3,5 |
| image bilinéaire | 225,7 | 2,3 | 166,7 | 3,5 |
| image plus proche voisin | 58,0 | 2,3 | 43,0 | 3,5 |
| 360 icônes | 153,2 | 184,2 | 119,5 | 59,4 |
| 30 lignes de texte | 36,4 | 8,4 | 27,0 | 6,6 |
| **scène** | 549,8 | 91,0 | 414,6 | **67,5** |

- **Le correctif marche** : `glGetFloatv` manquait dans l'EGL d'IMG, et la table le fournit. `glGetStringi` (ES 3) est absent partout, ce qui est normal en ES 2.
- **Le GPU divise la scène par 6** : 67,5 ms à 444 MHz, soit environ 15 i/s, en C. Le dégradé et l'image plein écran tombent à 3,5 ms.
- **`frame.png`, relue au GPU, est juste** : texte complet, sans glyphe perdu (le K8 de love-vita ne se montre pas). Seuls 0,8 % des pixels diffèrent du rendu CPU, sur des filets d'un pixel (antialiasing).
- **Les icônes restent lentes** : la planche fait 480×4110, au-delà de la texture maximale du SGX (4096). Elle ne devient pas une texture et repart au GPU à chaque dessin.
- **SkiaProbe** : environ 1 s de peinture interprétée, plus 3,6 à 4,1 s d'« affichage » (flush et swap). Hypothèse : les 360 icônes de la vue sont des images raster, renvoyées au GPU à chaque image. « Raster seul », sans icônes, tient 181 i/s.

## 22/12/2026 — Run 16 préparé : icônes en textures

- Banc C : la planche est coupée en deux textures (sous 4096), et une nouvelle mesure `icones-sep` dessine 360 icônes qui ont chacune leur texture, comme dans PKForge.Chrome. Les jeux d'images raster et GPU sont séparés : chaque backend dessine les siennes.
- SkiaProbe : deux passes de plus au GPU, `statique (textures)` et `defilement (textures)`, avec les icônes et le fond envoyés une fois au GPU (`ToTextureImage`).
- `gpu : memoire utilisateur libre … avant le pilote, … apres le contexte` (`sceKernelGetFreeMemorySize`), pour la question K9.
- G0 (Mesa) : tout passe, `U2: OK`.
- Lecture du run 16 :
  - si `icones-sep` reste lent sur la console, c'est le coût par texture du pilote (le stock de synchros de love-vita) : il faudra alors un atlas ;
  - si `statique (textures)` reste à 1 i/s, c'est l'interpréteur seul, et l'AOT est la suite.

## 22/12/2026 — Run console 14 : PVR_PSP2 démarre, Ganesh refuse le contexte

**Commit** `841ba3b`, eboot sha256 `826aa48c…` (5 672 627 octets). Pas de crash, aucun nouveau dump. Les modules sont identiques à ceux de love-vita.

```
gpu : module vs0:sys/external/libfios2.suprx -> 0x40010109 (status 0)
gpu : module vs0:sys/external/libc.suprx -> 0x40010123 (status 0)
gpu : module ux0:data/pkprobe/module/libgpu_es4_ext.suprx -> 0x40010153 (status 0)
gpu : module ux0:data/pkprobe/module/libIMGEGL.suprx -> 0x4001015f (status 0)
gpu : apphints -> 1
gpu : EGL 1.4, OpenGL ES 2.0 build 1.8@869593, PowerVR SGX 543MP
skia natif [333 MHz] scene      :  550.25 ms par image
skia GPU : ERREUR, gr_direct_context_make_gl a echoue (extensions GLES2 ?)
cpu : 333 MHz -> 444 MHz (demande 444, retour 0x0)
skia natif [444 MHz] scene      :  414.83 ms par image
U2: ECHEC, GRContext.CreateGl a echoue
```

- Le pilote se charge depuis `ux0:data/pkprobe/module`, et la fenêtre EGL 960×544 et le contexte GLES2 sont créés avec les tas de 128 et 64 Mo.
- **La scène complète en C, au CPU, coûte 415 ms à 444 MHz** (2,4 i/s) : la confirmation d'U1.
- Cause probable de l'échec : `GrGLInterface::validate()` exige les fonctions de chaque extension annoncée (`GL_OES_vertex_array_object`, `GL_OES_mapbuffer`, `GL_IMG_multisampled_render_to_texture`…). Skia les demande à `eglGetProcAddress`, et l'EGL 1.4 d'IMG n'en rend qu'une partie (love-vita, patch 03). Le stub de PVR_PSP2 les exporte toutes.
- **Correctif (`34e59c9`) :** `eglGetProcAddress` est enveloppé à l'édition de liens (`--wrap`). Le wrapper prend d'abord une table statique des 158 fonctions du stub (`tools/gen-gl-table.sh`), et logue chaque nom qu'IMGEGL ne rend pas. Le banc logue aussi le résultat de `gr_glinterface_validate`.

## 21/12/2026 (nuit) — U2 : Skia au GPU par PVR_PSP2, prêt pour la console

**Contexte :** U1 conclut que Skia au CPU plafonne sous 4 i/s sur la Vita. Côme fait tourner LÖVE sur la Vita avec PVR_PSP2 (GLES2, dépôt `MsieurPafi/love-vita`). Go de Côme pour un probe GPU, **sans rien envoyer à la console avant son accord**. Décision D24.

**Fait :**
- `tools/fetch-pvr.sh` : PVR_PSP2 v3.9 dans `external/pvr` (modules, stubs, en-têtes), vérifié par empreinte, comme love-vita.
- `GPU=1 tools/build-skia.sh` : Skia avec Ganesh GLES2 par EGL, dans `build/<cible>/skia-gl`. Le build Vita passe à la première approche, sans patch de Skia.
- `host/gpu.c` : chargement du pilote et contexte EGL (Vita : `Psp2NativeWindow` 960×544 comme SDL2 ; G0 : Mesa sans fenêtre). Le banc en C tourne aussi au GPU (`skia natif [GPU …]`), avec une nouvelle mesure `scene` (fond, voile dégradé, 360 icônes, 30 lignes de texte : l'équivalent de la vue des boîtes en C). SkiaProbe dessine au GPU si l'hôte a un contexte (`Native.GpuInit`, `Native.GpuSwap`), et le gate s'appelle alors U2.
- Avec le build GPU : tas newlib 128 Mo et `sceLibcHeapSize` 64 Mo (valeurs de love-vita).
- `GPU=1 tools/build-host.sh` : hôte lié au build GPU, modules dans `app/module/` (→ `ux0:data/pkprobe/module`). L'eboot fait 5,7 Mo.

**G0 (Mesa llvmpipe, donc sans valeur de performance) :** le chemin complet marche, et l'image produite au GPU est identique à celle du raster.

```
gpu : EGL 1.5, OpenGL ES 3.2 Mesa 25.2.8, llvmpipe (LLVM 20.1.2, 256 bits)
skia natif [G0] scene      :    8.79 ms par image
skia GPU : GrDirectContext en 0.2 ms, texture max 16384
skia GPU : images en textures en 4.0 ms
skia natif [GPU G0] scene      :    7.87 ms par image
rendu : GPU (Ganesh GLES2), contexte en 1.2 ms
statique : 60 images en 1310 ms, 45.8 i/s (peinture 6.1 ms, affichage 15.7 ms par image)
U2: OK
```

**Run console 14 (à lancer seulement avec l'accord de Côme) :**
- Mac : `git pull`, `tools/fetch-pvr.sh`, `VITASDK=~/vitasdk-2026 GPU=1 tools/build-skia.sh` (environ 15 min la première fois), puis `VITASDK=~/vitasdk-2026 GPU=1 APP_ENV="PKPROBE_SKIA_BENCH=1 PKPROBE_GPU=1 PKPROBE_CPU_MHZ=444" tools/build-host.sh SkiaProbe PkProbe Battery Hello` et `tools/deploy.sh --no-lib` (qui envoie aussi `module/`).
- Attendu : cinq lignes `gpu : module … -> 0x…` positives, `gpu : apphints`, `gpu : EGL 1.4, OpenGL ES 2.0 build 1.8@869593, …`. Puis le banc au CPU et au GPU, à 333 puis à 444 MHz (`skia natif [GPU 444 MHz] scene`), et SkiaProbe : `rendu : GPU`, les lignes `statique` et `defilement`, puis `U2: OK` ou `U2: LENT`. Récupérer `log.txt`, `skia.json` et `frame.png`.
- Lecture : le critère est `scene` au GPU à 444 MHz sous 50 ms (20 i/s). Si SkiaProbe reste lent alors que `scene` passe, le reste vient du code managé, que l'AOT réglerait.
- Signes d'échec :
  - un module en erreur (`0x8…`) : chemin `ux0:data/pkprobe/module`, ou chargement refusé depuis ux0 ;
  - `eglCreateWindowSurface` en erreur : mémoire (tas de 128 + 64 Mo) ou apphints ;
  - `gr_direct_context_make_gl a echoue` : une extension GLES2 que Ganesh exige ;
  - du texte manquant sur `frame.png` : l'atlas de glyphes (K8 de love-vita) ;
  - un crash : lire le dump (règle 11).

## 21/12/2026 (nuit) — Run console 13 : Skia en C pur sur la Vita, U1 conclu

**Commit** `2ccc7f0`, eboot sha256 `9cfed585…` (4 636 577 octets). `app.txt` = `PKPROBE_SKIA_BENCH=1 PKPROBE_CPU_MHZ=444 Hello.dll`. Pas de crash, aucun nouveau dump, Hello `G1b: OK`.

```
skia natif [333 MHz] clear      :    2.42 ms par image
skia natif [333 MHz] degrade    :   95.42 ms par image
skia natif [333 MHz] image      :  225.65 ms par image
skia natif [333 MHz] image-nn   :   57.84 ms par image
skia natif [333 MHz] icones     :  153.67 ms par image
skia natif [333 MHz] texte      :   36.43 ms par image
cpu : 333 MHz -> 444 MHz (demande 444, retour 0x0)
skia natif [444 MHz] clear      :    1.81 ms par image
skia natif [444 MHz] degrade    :   70.35 ms par image
skia natif [444 MHz] image      :  166.51 ms par image
skia natif [444 MHz] image-nn   :   42.85 ms par image
skia natif [444 MHz] icones     :  119.57 ms par image
skia natif [444 MHz] texte      :   26.89 ms par image
```

**Conclusion U1 :** LENT, et pas seulement à cause de l'interpréteur. En C pur à 444 MHz, une scène de PKForge (fond, dégradé, icônes, texte) dépasse 300 ms par image. Repeindre l'écran au CPU avec Skia ne tient pas 20 i/s, même avec l'AOT. Recommandation mise à jour dans `UI_STUDY.md` (R3 au GPU) et dans `PROBE_REPORT.md`.

## 21/12/2026 (nuit) — Run console 12 : 444 MHz marche, le banc C avait deux bugs

**Commit** `09d0010`, eboot sha256 `785ea75b…` (4 636 991 octets). Pas de crash, aucun nouveau dump, `frame.png` identique au run 11.

```
skia natif : ERREUR, donnees manquantes (ui/wallpaper.png, ui/icons.png, fonts/)
cpu : 333 MHz -> 444 MHz (demande 444, retour 0x0)
skia natif [444 MHz] clear      :    1.80 ms par image
skia natif [444 MHz] degrade    :   70.45 ms par image
skia natif [444 MHz] image      :    0.00 ms par image   (non valable)
skia natif [444 MHz] icones     :    0.22 ms par image   (non valable)
skia natif [444 MHz] texte      :   26.94 ms par image
scene : 360 sous-images en 1520.2 ms, AverageColor 256x256 en 4577.1 ms
premiere peinture : 3757.9 ms
statique : 1.0 i/s (peinture 1033.2 ms, affichage 8.5 ms)
defilement : 1.1 i/s (peinture 925.2 ms)
raster seul : 4.0 i/s (peinture 240.2 ms)
U1: LENT
```

**Bugs du banc :**
- `sk_data_new_from_file` passe par `SkData::MakeFromFILE`, qui rend nullptr quand `mmap` échoue (stub ENOSYS sur la Vita), sans relire le fichier. La police passe, parce que `SkStream::MakeFromFile` retombe sur `SkFILEStream`. Corrigé : lecture par `fread` et `sk_data_new_with_copy`.
- Le contrôle des données n'était fait qu'au premier appel : à 444 MHz, `image` et `icones` ont dessiné des images nulles. Corrigé : l'échec est mémorisé et vérifié à chaque appel.
- Ajout de `image-nn` (même image, plus proche voisin) pour séparer le coût du filtrage bilinéaire.

**Ce qui vaut déjà :** 444 MHz donne environ 26 % (raster seul 326 → 240 ms), à peu près le rapport des fréquences. Un dégradé plein écran coûte 70 ms en C pur : le raster natif plein écran de la Vita est lent en soi, avant tout code managé.

## 21/12/2026 (nuit) — Run console 11 : Skia tourne sur la Vita, mais U1 est LENT

**Commit** `e5043a8`, eboot sha256 `93673fee…` (4 634 512 octets). Build sur le Mac de Côme.

**En route :** il manquait à `~/vitasdk-2026` FreeType, libpng, zlib, expat, bzip2, vita2d et libjpeg-turbo, installés par `vdpm` avec l'accord de Côme. Trois corrections de build Mac : FreeType sans `dlopen` (`2478923`), un `dlfcn.h` de déclarations (`c43b16d`), 16 Ko réservés pour les données SCE de `vita-elf-create` (`e5043a8`, « Cannot allocate 2892 bytes for SCE data »).

**Résultat :** pas de crash, `frame.png` identique à G0 (vue des boîtes correcte), mais tout est 100 à 200 fois plus lent qu'en G0.

```
SkiaSharp init 789 ms ; police 1452 ms ; PNG 1711 ms
scene : preparee en 62 915 ms
affichage : vita2d, texture 960x544
premiere peinture : 5061 ms
statique    : 0,7 i/s (peinture 1461 ms, affichage 10 ms par image)
defilement  : 0,8 i/s (peinture 1306 ms)
raster seul : 3,0 i/s (peinture 326 ms)
GC 4 Mo, processus 63 Mo
U1: LENT
Main a retourne 0 ; 112 P/Invoke, 0 refuses
```

`skia.json` : `{"skiasharp_init_ms":208.2,"font_ms":1168.8,"png_decode_ms":1670.7,"scene_ms":62863.1,"first_paint_ms":5060.6,"static_fps":0.679,"static_paint_ms":1461.2,"present_ms":10.1,"anim_fps":0.759,"anim_paint_ms":1305.6,"raster_fps":2.96,"raster_paint_ms":326.1,"gc_heap_mb":4,"process_mb":63,"total_ms":142870.5}`

**Analyse :**
- L'affichage vita2d ne coûte que 10 ms par image : ce n'est pas lui.
- « raster seul » (un dégradé plein écran et une image agrandie, deux appels) coûte 326 ms, contre 5,3 ms en G0. Le pipeline raster de Skia est bien compilé en NEON (`SkOpts.o` : plus de 4 000 opérations `.f32` sur registres q), donc ce n'est pas un repli scalaire. Restent la fréquence (333 MHz par défaut pour un homebrew ?) et le coût réel du Cortex-A9 (NEON en 64 bits) sur un filtrage bilinéaire plein écran.
- La vue des boîtes : environ 1,1 s de plus par image, soit l'interpréteur sur les peintres de `PKForge.Chrome` et le marshalling de SkiaSharp.
- La scène (63 s) : surtout `StoragePaint.AverageColor` appelé 12 fois sur 256×256 pixels, en interprété. Le probe le calcule désormais une fois, et le mesure à part.

## 21/12/2026 (nuit) — Run 12 préparé : Skia en C pur, et 444 MHz

**Fait :**
- `host/skia_bench.c` : banc d'essai de Skia par l'API C, sans Mono (`PKPROBE_SKIA_BENCH=1`). Cinq mesures plein écran de 30 images : `clear`, `degrade`, `image` (bilinéaire 256→960×544), `icones` (360 sous-images), `texte` (30 lignes).
- `PKPROBE_CPU_MHZ=444` : l'hôte monte le CPU par `scePowerSetArmClockFrequency` (bus et GPU à 222) avant Mono. Le banc tourne d'abord à la fréquence par défaut, puis à 444 MHz.
- `APP_ENV` dans `tools/build-host.sh` pour écrire ces variables dans `app.txt`.
- SkiaProbe : `AverageColor` calculé une fois et mesuré à part (`average_color_ms`, `subsets_ms`).

**G0 :**

```
skia natif [G0] clear      :    0.04 ms par image
skia natif [G0] degrade    :    1.23 ms par image
skia natif [G0] image      :    4.05 ms par image
skia natif [G0] icones     :    2.38 ms par image
skia natif [G0] texte      :    0.43 ms par image
scene : 360 sous-images en 9.2 ms, AverageColor 256x256 en 15.7 ms
statique : 139.1 i/s ; defilement : 145.0 i/s ; raster seul : 188.2 i/s
U1: OK
```

**Run console 12 :**
- Mac : `git pull`, `VITASDK=~/vitasdk-2026 APP_ENV="PKPROBE_SKIA_BENCH=1 PKPROBE_CPU_MHZ=444" tools/build-host.sh SkiaProbe PkProbe Battery Hello`, puis `tools/deploy.sh --no-lib`. Skia et le runtime n'ont pas à être rebuildés.
- Attendu dans le log, avant Mono : cinq lignes `skia natif [333 MHz]` (ou la fréquence réelle), une ligne `cpu : 333 MHz -> 444 MHz`, cinq lignes `skia natif [444 MHz]`. Puis SkiaProbe à 444 MHz, avec la ligne `AverageColor` à part.
- Lecture : si `degrade` + `image` en C font à peu près 326 ms à la fréquence par défaut, le natif est le vrai plafond et le plein écran bilinéaire est hors budget. S'ils sont bien plus bas, le surcoût de « raster seul » vient de SkiaSharp sous l'interpréteur.
- Signes d'échec : `skia natif : ERREUR` (fichiers `ui/` ou `fonts/` absents) ; crash dans le banc (ABI des structs de l'API C : `skia_bench.c` est compilé avec `-fno-short-enums`, lire le dump) ; `cpu : … retour 0x8…` (fréquence refusée).

## 21/12/2026 (soir) — Phase 6 : étude UI, Skia compilé pour la Vita, SkiaProbe en G0

**Fait :**
- `docs/UI_STUDY.md` : étude de Skia (6.1), inventaire de `PKForge.App` (6.4), estimations R1, R2 et R3, avec une recommandation provisoire (R1, repli R3).
- 6.2 : `libSkiaSharp` raster seul compile pour la Vita avec clang, à la première approche, sans patch de Skia (D23). Scripts `tools/fetch-skia.sh` et `tools/build-skia.sh` (`DEV=1` pour G0).
- L'hôte lie Skia s'il est buildé : seconde table P/Invoke (`libSkiaSharp`, 912 entrées), stubs bruyants pour le GPU et les encodeurs JPEG et WebP, et `Native.Present`, qui affiche par vita2d.
- `managed/SkiaProbe` (U1) : la vue d'ensemble des boîtes de `PKForge.Chrome` (12 boîtes, 360 icônes, police M PLUS Rounded), en statique, en défilement, puis en raster seul. Ses données (police, planche d'icônes, fond) viennent des ressources de PKForge par `managed/SkiaProbe/appdata.txt`.

**G0** (Linux x64, interpréteur) :

```
[     57.3] SkiaSharp 3.116.0.0, natif 116.0, en 11.3 ms
[    121.7] police : Rounded Mplus 1c Bold, en 64.3 ms
[    324.0] premiere peinture : 44.8 ms
[    793.0] statique : 60 images en 428 ms, 140.1 i/s (peinture 7.1 ms, affichage 0.0 ms par image)
[   1614.7] defilement : 120 images en 822 ms, 146.1 i/s (peinture 6.8 ms, affichage 0.0 ms par image)
[   1931.8] raster seul : 60 images en 317 ms, 189.3 i/s (peinture 5.3 ms, affichage 0.0 ms par image)
[   2102.4] U1: OK
[   2103.2] P/Invoke : 116 symboles resolus statiquement, 0 refuses
```

Hello et la batterie (39/39) passent toujours avec l'hôte qui lie Skia.

**Run console à faire (run 11, U1) :**
- Mac : `tools/fetch-skia.sh`, puis `VITASDK=~/vitasdk-2026 tools/build-skia.sh`. Si `gn` n'est pas dans le PATH, le script prend celui que Skia télécharge dans `external/skia/bin` (rien d'installé sur le système). Le compilateur est le clang d'Xcode.
- Puis `tools/build-runtime.sh`, `tools/build-host.sh SkiaProbe PkProbe Battery Hello` (`app.txt` = `SkiaProbe.dll`) et `tools/deploy.sh --no-lib`.
- Attendu : l'écran de la Vita montre la vue des boîtes, qui défile. Dans le log : `affichage : vita2d, texture 960x544`, la `premiere peinture`, les lignes `statique`, `defilement` et `raster seul` avec leurs i/s, puis `U1: OK` (≥ 30 i/s en statique et ≥ 20 en défilement) ou `U1: LENT` avec les chiffres. Récupérer `skia.json` et `frame.png`.
- Signes d'échec :
  - crash au premier appel de SkiaSharp : table P/Invoke ou ABI (enums, D23). Lire le dump (règle 11) ;
  - `police illisible` ou texte absent : FreeType de VitaSDK, ou les chemins `ux0:` ;
  - écran noir alors que le log avance : la texture vita2d (format ou stride) ;
  - `skia : … (stub)` dans le log : un chemin GPU ou JPEG appelé, à comprendre.


## 21/12/2026 (soir) — Run console 10 : G3, G4 et G5 passent sur la Vita

Eboot `96db9a74…` (commit `42d5a48`). Aucun crash, aucun nouveau dump (106 `.psp2dmp` avant comme après). La save de Côme est intacte (SHA-256 `5e9ee9da…f438` avant et après).

Lancement 1, `PkProbe.dll saves/emerald.sav --pk3 box1.pk3` (interpréteur) :

```
save : SAV3E, E, OT Come, 131072 octets, detectee en 2047.2 ms
round-trip : identique a l'octet pres (131072 octets) -> saves/emerald.out.sav
edition : Poussifeu copie en boite 1 slot 30, relu a l'identique -> saves/emerald.edit.out.sav
  legalite equipe 1 : legal en 224852.9 ms
PKForge : SaveEngine.Open -> Gen3, 420 slots, 0 occupes, en 174769.0 ms
PKForge : session.Serialize identique a l'original en 17007.9 ms
PKForge : save editee, boite 1 slot 30 = Poussifeu, legal
G3: OK
G5: OK
boite G4 : OK
legalite : 31 analyses, premiere (a froid) 224852.9 ms, moyenne a chaud 896.8 ms
memoire : GC 23 Mo, processus 80 Mo ; rapport ecrit
Main a retourne 0 (temps total 548472.4 ms)
P/Invoke : 21 symboles resolus statiquement, 0 refuses
```

- **G3 validé sur console** : save mGBA détectée, réécriture identique à l'octet près (`cmp` sur le Mac).
- **G5 validé sur console** : PKForge.Engine (avec ALM chargé) ouvre la save, la resérialise à l'identique et juge légal le Pokémon copié. `emerald.edit.out.sav` est identique octet par octet à celui de l'oracle.
- **Oracle** : mêmes Pokémon, PID et verdicts que CoreCLR (`compare-oracle.sh`, une fois les chemins de sortie ignorés : le script le fait désormais).
- **G4 (interpréteur)** :

| Mesure | Vita | CoreCLR (Mac) |
|---|---|---|
| Init jusqu'à `Main` | 5,2 s | — |
| Détection de la save | 1,5 s | 27 ms |
| Première `LegalityAnalysis` (tables à froid) | **225 s** | 82 ms |
| `LegalityAnalysis` à chaud (30 Pokémon) | 0,90 s | 0,2 ms |
| `SaveEngine.Open` (PKForge) | **175 s** | 84 ms |
| Mémoire en fin | GC 23 Mo, tas 80 Mo | GC 47 Mo, 102 Mo |
| Total | 9 min 8 s | 0,26 s |

  Repères de PLAN.md §1.1 : init < 15 s et pic < 200 Mo tenus, analyse à chaud < 1 s tout juste. Les deux démarrages à froid (225 s et 175 s) sont le vrai problème : ils viennent sans doute du chargement des tables de PKHeX (décompression et parsing des ressources) sous l'interpréteur. À mesurer finement avant de choisir entre JIT et AOT.

Lancement 2, `Battery.dll files` :

```
  files.readwrite, ms par etape : mkdir 179, random 12842, write1 58, write2 53, read1 72, read2 56, compare 376, open-close1 37, open-close2 36, filestream 72, text 351, fileinfo 145
PASS files.readwrite (14861.2 ms)
Battery : 3 PASS, 0 FAIL
```

- Réponse à la question de Côme : les 128 Ko s'écrivent en 55 ms et se relisent en 60 ms. **12,8 s sur 14,9 s viennent de `Random.NextBytes`**, qui tire 131 072 octets un par un dans du code managé, sous l'interpréteur. La carte mémoire n'y est pour rien.

**Notes :**
- `tools/coredump.sh` n'existe pas encore dans le dépôt : les dumps ont été comptés par FTP.
- JIT complet : toujours ouvert (entrée précédente).


## 21/12/2026 (soir) — Phase 5 : PkProbe prêt pour la console (G3, G4, G5)

**Fait :**
- `PkProbe <save> --pk3 box1.pk3` fait tout en **un seul lancement** (règle 2) : la save mGBA pour G3 et G5, puis les 30 Pokémon de `box1.pk3` pour G4. La save de Côme a les boîtes vides, d'où la boîte de référence (D22).
- `managed/PkProbe/box1.pk3` est versionné (30 × 100 octets, généré par `--synthetic` sous CoreCLR). `tools/build-host.sh` le copie dans le dossier d'app.
- `report.json` : `detect_ms`, `write_ms`, `roundtrip_identical`, `edit_roundtrip_*`, `pkforge_*`, `legality_first_ms` (à froid, tables comprises), `legality_warm_avg_ms`, `box_legality_avg_ms`, `gc_heap_mb`, `process_mb`, `total_ms`, `exec`.
- `tools/compare-oracle.sh <log mono> <log coreclr>` : compare emplacements, espèces, niveaux, PID, OT et verdicts, sans les temps.
- `files.readwrite` logue ses temps par étape (question de Côme sur les 14 s du run 9) : écriture et relecture faites deux fois, pour séparer le code froid de la carte mémoire, plus `open-close` seul.
- `app.txt` accepte des `NOM=valeur` avant l'assembly (variables d'environnement, que la Vita n'a pas). L'hôte passe `PKPROBE_EXEC` (`interp` ou `jit`) au code managé.
- `tools/deploy.sh --save <fichier>` copie la save vers `ux0:data/pkprobe/saves/emerald.sav`, et refuse d'écraser un fichier différent (règle 9).

**G0** (Linux x64, interpréteur) : `--pk3 box1.pk3` sous Mono est identique à CoreCLR sur les 30 Pokémon (`compare-oracle.sh` : 62 lignes, `IDENTIQUE`). Batterie `files` : 3/3.

**Toujours ouvert :** le JIT complet (`PKPROBE_JIT=1`) plante toujours en G0, même sur Hello, et même avec `MONO_DEBUG=explicit-null-checks` (`PHASE0.md`, découverte 6). Le run console se fait donc à l'interpréteur seul. Le deuxième point de mesure de G4 reste à faire.

**Run console à faire (run 10) :**
- Mac : oracle CoreCLR sur une **copie** de la save, puis `APP_ARGS="saves/emerald.sav --pk3 box1.pk3" tools/build-host.sh PkProbe Battery` et `tools/deploy.sh --save <copie de la save>`.
- Lancement 1, `PkProbe.dll saves/emerald.sav --pk3 box1.pk3`. Attendu :
  - `save : SAV3E, … OT Come`, l'équipe avec Poussifeu, et `round-trip : identique a l'octet pres (131072 octets)` ;
  - `edition : … relu a l'identique`, `PKForge : session.Serialize identique a l'original`, puis `G3: OK` et `G5: OK` ;
  - `boite G4 : OK` (30/30 légaux) et `PkProbe : OK` ;
  - `compare-oracle.sh` : `IDENTIQUE`.
- Lancement 2, `Battery.dll files` : la ligne `files.readwrite, ms par etape`, puis 3 PASS.
- Signes d'échec :
  - `G3: ECHEC, save non reconnue` : la save n'a pas été copiée entière ;
  - `round-trip : DIFFERENT` : un écart d'écriture (checksum ou secteur) ;
  - crash ou absence de `G5` : le chargement d'ALM ou de PKForge.Engine. Lire le dump avant tout (règle 11) ;
  - mémoire au-delà de 150 Mo dans `report.json`.


## 21/12/2026 (soir) — Run console 9 : G2 passe sur la Vita

Eboot `52574976…` (commit `52ab8a5`). Aucun crash ni nouveau dump.

```
[     45.0] getcwd = /ux0:/data/pkprobe
[    592.9] mono[-:message] mono-dl : dlopen("/ux0:/data/pkprobe/lib/System.Private.CoreLib.dll.so") refusé, pas de chargement dynamique sur la Vita (signalé une seule fois)
[   1575.8] G1a: mono_jit_init_version ok en 1455.6 ms
[  53296.6] PASS files.readwrite (13985.5 ms)
[  55166.6] PASS files.list (1774.6 ms)
[  55415.8] PASS files.two-open (156.4 ms)
[  69542.8] PASS thread.lock (5946.4 ms)
[  73979.3] Battery : 39 PASS, 0 FAIL
[  74066.3] memoire en fin : GC 7 Mo, processus 41 Mo
[  74070.0] G2: OK
[  74083.1] P/Invoke : 37 symboles resolus statiquement, 0 refuses (liste dans pinvoke.txt)
```

**G2 validé sur console** : 39/39 en 74 s.
- D21 marche : `getcwd` renvoie `/ux0:/data/pkprobe`, et le préfixe de Mono n'est plus doublé.
- `thread.lock` est juste, mais lent : 5,9 s pour 20 000 `lock` sur 4 threads.
- Tests les plus lents :
  - `files.readwrite` : 14 s pour 128 Ko écrits et relus, plus un petit texte. À regarder pour G4 : écriture octet par octet ? ;
  - `text.json` : 13,4 s ;
  - `collections.dictionary` : 7,2 s ;
  - `text.linq-sort` : 7 s.
- Mémoire en fin : GC 7 Mo, tas newlib 41 Mo.


## 21/12/2026 (soir) — Phase 4 : chemins absolus pour .NET, batterie reprenable

**Fait :**
- `getcwd` du shim renvoie `/ux0:/data/pkprobe` (D21). Pour .NET et Mono, un chemin absolu commence par `/`. Le shim retire ce `/` à l'appel suivant.
- Batterie (PLAN.md, phase 4) : chaque résultat est ajouté et flushé dans `battery.txt`, avec une ligne `START` avant chaque test. Avec `Battery.dll --resume` dans `app.txt`, les tests déjà tentés sont sautés, et le bilan porte sur toute la batterie : un `START` sans résultat compte comme un crash.
- `files.two-open` : sur la Vita, la seconde ouverture réussit, comme attendu avec le verrou simulé (D19, bug 12). L'hôte passe `PKPROBE_PLATFORM` = `vita` ou `dev` au code managé.
- `thread.lock` : délai de 30 s, résultat exact exigé, durée loguée.
- G0 : 39/39. `--resume` et les filtres ont été vérifiés.

**Run console à faire :**
- `tools/build-runtime.sh`, `tools/build-host.sh Battery Hello` (`app.txt` = `Battery.dll`), puis `tools/deploy.sh --no-lib`.
- Attendu : `Battery : 39 PASS, 0 FAIL`, puis `G2: OK`, sans le dlopen à préfixe doublé. `files.two-open` doit indiquer `verrou=False (simulé)`, et `thread.lock` sa durée.
- Échecs possibles :
  - encore `IndexOutOfRangeException` dans `files.*` : la piste du chemin absolu est fausse ; relancer avec `Battery.dll files` pour isoler ;
  - `thread.lock` incomplet après 30 s : un vrai problème de verrou.


## 21/12/2026 (soir) — Run console 8 : G1a et G1b passent sur la Vita

Eboot `2244b68f…` (commit `6993746`). Aucun nouveau dump pendant les deux lancements.

```
[    119.0] monovm_initialize -> 0
[    592.9] mono[-:message] mono-dl : dlopen("ux0:/data/pkprobe/ux0:/data/pkprobe/lib/System.Private.CoreLib.dll.so") refusé, pas de chargement dynamique sur la Vita (signalé une seule fois)
[   1579.3] G1a: mono_jit_init_version ok en 1459.2 ms
[   1663.6] Hello depuis le code manage
[   4130.6] interpolation : 42 | 3.50 | 1970-01-01
[   4143.3] exception attrapee : exception de test
[   4308.9] memoire : GC 4117 Ko, processus 21 Mo
[   4312.5] G1b: OK
[   4316.0] Main a retourne 42 (temps total 4316.0 ms)
```

**G1a et G1b validés sur console.** L'init de Mono prend 1,5 s, et Hello 2,7 s de plus, dont 2,5 s pour la première interpolation.

**Bonus, la batterie (préfigure G2)** : elle va au bout sans crash, en 54 s, avec 35 PASS et 4 FAIL. Le log complet est dans `build/vita-runs/run8/battery.log` sur le Mac.

```
[  36743.1] FAIL files.readwrite (104.8 ms) : exception IndexOutOfRangeException : Index was outside the bounds of the array.
[  36790.1] FAIL files.list (26.1 ms) : exception IndexOutOfRangeException : Index was outside the bounds of the array.
[  36895.8] FAIL files.two-open (83.3 ms) : exception IndexOutOfRangeException : Index was outside the bounds of the array.
[  49711.2] FAIL thread.lock (5119.4 ms) : counter=17101
[  54023.9] Battery : 35 PASS, 4 FAIL
```

- Passent sur console : exceptions (frames, filtres, cctor, nullref, divzero, overflow), génériques, Span, LINQ, format, JSON (13,6 s), GC (alloc, finalizer, churn), threads, Interlocked, Task, Parallel.
- `files.*` : l'exception arrive avant tout P/Invoke de fichier (`pinvoke.txt` ne contient ni Open ni Stat). Piste : le répertoire courant vaut `ux0:/data/pkprobe`, qui ne commence pas par `/`. Pour .NET sous Unix, ce n'est donc pas un chemin absolu, et la normalisation de `Path.GetFullPath` déraille. Le dlopen ci-dessus montre que Mono fait la même erreur, avec un préfixe doublé. Idée pour la phase 4 : un `getcwd` du shim qui renvoie `/ux0:/data/pkprobe`, chemin que le shim ramène ensuite à `ux0:` (D8).
- `thread.lock` : `Join(5000)` a expiré à 17 101 sur 20 000. Il n'y a pas forcément d'erreur : 4 threads se disputent un verrou sous l'interpréteur. À mesurer en phase 4.


## 21/12/2026 (soir) — Run console 7 : Mono démarre, assert dans mini_init

Build sur le Mac avec dotnet 10.0.405 et `~/vitasdk-2026`. Eboot `36650951…` (commit `392b29d`), déployé par `tools/deploy.sh` tel quel (le FTP de vitacompanion accepte les chemins `ux0:/…`).

```
[     44.6] pkprobe : demarrage, app ux0:data/pkprobe/Hello.dll
[     45.5] getcwd = ux0:/data/pkprobe
[    117.5] TPA : 172 assemblies dans lib/ + Hello.dll
[    120.7] monovm_initialize -> 0
[    121.3] mode d'execution : interpreteur
[    122.9] mono[-:message] vita-jit : arène de 8192 Ko à 0x8df00000 (bloc 0x4001012b), domaine VM ouvert à chaque écriture
[    125.6] mono[-:error] * Assertion at .../mono/utils/mono-threads-posix-signals.c:319, condition `mono_threads_is_cooperative_suspension_enabled ()' not met
```

- Le `chdir`, le TPA (72 ms pour 172 assemblies), `monovm_initialize` et l'arène VM marchent sur la console.
- Dump `psp2core-1797871536…`, thread Mono de 8 Mo. Pile : `abort` ← `mono_log_cb` ← `assertion_message` ← `mono_threads_suspend_init_signals` ← `mini_init` ← `mono_jit_init_version`.
- Cause : `mini_init` appelle `mono_threads_suspend_init_signals` avant `mono_thread_info_init`, qui fixe la politique de suspension. Quand Mono est embarqué, rien ne l'a fixée plus tôt (driver.c ne le fait que pour `mono_main`), donc elle vaut encore 0. Le build coop n'est pas en cause.
- Correctif dans le patch 0002 : la branche Vita fixe la politique (`mono_threads_suspend_policy_init`) avant de la vérifier.


## 21/12/2026 (soir) — Phase 3 : hôte Vita prêt, run G1a/G1b à faire

**Fait :**
- `host/main.c` tourne aussi sur la Vita (D20). Eboot `vita/host/`, avec le même lien que l'eboot vide (`vita/mono-link.cmake`).
- `tools/build-host.sh [App...]` builde l'eboot et prépare `build/vita/app/` : `lib/` contient les 172 assemblies du pack android-arm, plus les apps et `app.txt`, soit 23 Mo.
- `tools/deploy.sh` envoie le tout par vitacompanion et lance l'app.
- G0 refait avec l'hôte modifié : Hello passe (`G1b: OK`, Main → 42).

**Run console à faire** (même app PKFP00001) :
- `tools/build-runtime.sh`, `tools/build-host.sh Hello Battery`, puis `tools/deploy.sh`. Lire `ux0:data/pkprobe/log.txt`.
- Si Hello passe, écrire `Battery.dll` dans `ux0:data/pkprobe/app.txt` et relancer (bonus, préfigure G2).
- Attendu pour Hello :

```
pkprobe : demarrage, app ux0:data/pkprobe/Hello.dll
getcwd = ux0:data/pkprobe
TPA : 172 assemblies dans lib/ + Hello.dll
monovm_initialize -> 0
mode d'execution : interpreteur
G1a: mono_jit_init_version ok en … ms
Hello depuis le code manage
interpolation : 42 | 3.50 | 1970-01-01
exception attrapee : exception de test
memoire : GC … Ko, processus … Mo
G1b: OK
Main a retourne 42
```

- Échecs possibles :
  - plus rien après `mode d'execution` : crash dans l'init de Mono, lire le dump ;
  - `impossible d'ouvrir lib` : chemin ou `chdir` ;
  - des `PINVOKE REFUSE` : un point d'entrée manquant ;
  - une exception à l'interpolation ou au `throw` : marshaling ou unwinding ARM.
- Pour Battery, `files.two-open` devrait échouer : le verrou est simulé (bug 12, PHASE0.md).


## 21/12/2026 (soir) — Run console 6 : P2 passe en entier

Eboot `5bf14b97…` (commit `4fe6f5d`). Pas de nouveau dump.

```
P2: horloges monotones OK : 100 ms attendus : hires 100 ms (fréq 1000000000), lowres 101 ms
P2: GetSystemTimeAsTicks OK : année ~2026
P2: aléa cryptographique (sceKernelGetRandomNumber) OK : retour 0, 100 octets non nuls sur 100
P2: SysConf OK : page 4096, clk_tck 1000000
P2: getrusage (bug 6, shim : zéros) OK : getrusage 0 errno 0, user 0.000000 s
P2: GetCpuUtilization OK : 0 %
P2: identifiant de thread OK : cpu -1, tid 1073807363 (noyau 0x40010003)
P2: stub réseau bruyant OK : retour -1, errno 88 (ENOSYS = 88)
P2: LowLevelMonitor_TimedWait (bug 9) OK : signalé 0, 101 ms (attendu 0 et ~100 ms)
P2: OK (0 échec)
```

**Livrable de la phase 2 atteint** : eboot lié sans aucun symbole manquant, et System.Native vérifié sur console (fichiers, dossiers, horloges, aléa, verrous de threads). Les bugs 6, 9 et 12 à 16 de §3.1 sont réglés ou absents.

À retenir pour la phase 3 :
- `getcwd` vaut `app0:` : l'hôte doit faire `chdir("ux0:data/pkprobe")` (D8).
- `HOME` n'est pas défini : l'hôte doit le fixer s'il faut un dossier personnel à la BCL.
- `SchedGetCpu` vaut -1 : la BCL le gère (pas de `sched_getcpu`).
- Build Mac : VitaSDK `sdk-snapshot-20260825.611.1` dans `~/vitasdk-2026` (`VITASDK=~/vitasdk-2026 tools/build-runtime.sh`).


## 21/12/2026 (soir) — Run console 5 : horloges et aléa OK, abort dans getrusage

Eboot `dd08d261…` (commit `6f99740`, patch 0012 inclus).

```
P2: horloges monotones OK : 100 ms attendus : hires 100 ms (fréq 1000000000), lowres 100 ms
P2: GetSystemTimeAsTicks ECHEC : année ~57
P2: aléa cryptographique (sceKernelGetRandomNumber) OK : retour 0, 99 octets non nuls sur 100
P2: aléa non cryptographique OK : 99 octets non nuls sur 100
P2: SysConf ECHEC : page -1, clk_tck 1000000
P2: GetEnv(HOME) = (null)
P2: getrusage (bug 6) ECHEC : getrusage -1 errno 22, user 0.000000 s
```

- Le patch 0012 marche : les deux horloges mesurent bien 100 ms.
- `GetSystemTimeAsTicks` : l'erreur venait du test. La fonction compte depuis 1970, pas depuis l'an 1, donc « ~57 » veut dire 2026 et l'heure est juste. Test corrigé.
- `sysconf(_SC_PAGESIZE)` vaut -1 avec newlib : le shim renvoie 4096 (`--wrap=sysconf`).
- Bug 6 confirmé sur console : `getrusage` renvoie EINVAL, et `GetCpuUtilization` fait `assert(false)`, d'où l'abort (dump `psp2core-1797870634…`, pile `abort` ← `__assert_func` ← `SystemNative_GetCpuUtilization`). Le shim renvoie maintenant des zéros (`--wrap=getrusage`), loggés une fois.
- `test_monitor` n'a pas tourné : ce sera le run 6.


## 21/12/2026 (fin d'après-midi) — Run console 4 : fichiers OK, abort dans les horloges

Build sur le Mac de Côme avec VitaSDK `sdk-snapshot-20260825.611.1` installé dans `~/vitasdk-2026` (gcc 15.2.0, mêmes newlib `64aa7aa` et pthread-embedded `11d2e57` que l'épinglage). Le VitaSDK de 2024 du Mac (gcc 10.3) ne compile pas `semaphore.h` seul : Mono partait dans sa branche Windows. Eboot `97077fe5…` (commit `65c6b46`).

```
P2: table P/Invoke OK : 253 entrées (attendu 253), Open trouvé
P2: chemins normalisés OK : 5 cas
P2: getcwd = [app0:]
P2: Open (chemin doublé) OK : fd 4, errno 0
P2: Write/LSeek/PRead OK : write 17, lseek 0, pread 17 [PKForge sur Vita]
P2: FLock OK : 0 (bug 12, verrou simulé)
P2: FTruncate/FStat OK : ftruncate 0, fstat 0, taille 4
P2: inodes distincts OK : a 61209 (fstat 61209), b 23006, stat 0/0
P2: OpenDir/ReadDir finit OK : 2 entrées, fin -1, a 1, b 1
P2: Rename/Unlink/RmDir OK : rename 0, unlink 0/0, rmdir 0
P2: Stat d'un absent -> ENOENT OK : stat -1, erreur PAL 0x1002d (ENOENT = 0x1002d)
```

- Bugs 12 à 16 réglés sur console. `readdir` de newlib se termine (bug 16 absent avec ce VitaSDK).
- `getcwd` vaut `app0:` : le répertoire courant n'est pas `ux0:data/pkprobe`. L'hôte de la phase 3 devra faire son `chdir` (D8).
- **Abort** juste après, dans le test des horloges. Dump `psp2core-1797870338…` : undefined instruction dans `_kill_r`. La pile remonte à `abort` ← `__assert_func` ← `minipal_lowres_ticks` (`time.c:123`). `CLOCK_MONOTONIC_COARSE` est défini par newlib mais refusé par `clock_gettime`, comme sur emscripten. Corrigé par le patch 0012, qui repasse par `CLOCK_MONOTONIC` comme emscripten. Mono utilise aussi minipal : sans ce patch, il aurait fait abort en phase 3.
- Les tests suivants (aléa, getrusage, LowLevelMonitor) n'ont pas tourné : ce sera le run 5.


## 21/12/2026 (soir) — Phase 2 : System.Native lié dans l'eboot

**Fait :**
- System.Native compilé pour la Vita avec un `pal_config.h` écrit à la main (D19), sans le réseau.
- 78 points d'entrée réseau remplacés par des stubs bruyants générés. L'eboot lie la table P/Invoke complète (253 entrées) **sans aucun symbole manquant**.
- Deux patchs runtime de plus (0010 minipal, 0011 System.Native), et un shim libc pour les chemins `ux0:` et les inodes (`vita/shim/fs.c`).
- Tests P2 dans l'eboot vide (`vita/empty/p2_native.c`), qui appellent System.Native depuis le C, sans Mono.
- G0 refait sur l'arbre patché : batterie 39/39, G2 OK.
- La normalisation des chemins est testée sur la machine de dev (6 cas, 0 échec).

**Run console à faire** (eboot `b2ff68e2…`, même app PKFP00001) :
- À déployer : remplacer `ux0:app/PKFP00001/eboot.bin`, lancer `PKFP00001`, attendre 15 s, lire `ux0:data/pkprobe/empty.log`. Le test écrit et supprime seulement `ux0:data/pkprobe/p2/`.
- Attendu : les lignes P1 du run 2, puis une ligne `P2: … OK` par test et `P2: OK (0 échec)`. Notamment :

```
P2: table P/Invoke OK : 253 entrées (attendu 253), Open trouvé
P2: chemins normalisés OK : 5 cas
P2: Open (chemin doublé) OK
P2: inodes distincts OK
P2: OpenDir/ReadDir finit OK
P2: horloges monotones OK
P2: aléa cryptographique (sceKernelGetRandomNumber) OK
P2: LowLevelMonitor_TimedWait (bug 9) OK
P2: OK (0 échec)
```

- Échecs possibles et ce qu'ils voudraient dire :
  - `ReadDir` sans fin (50 entrées) : bug 16, passer à `sceIoDread`.
  - `getrusage` en échec : bug 6, shim qui renvoie des zéros.
  - TimedWait à 0 ms ou très long : bug 9 pas réglé.
  - inodes égaux : le `--wrap` de `stat` n'agit pas.
  - un crash : lire le dump (`tools/coredump.sh`).

## 21/12/2026 (après-midi) — P1 : l'eboot vide passe sur console

Premiers runs sur la Vita de Côme (PCH-1000, FW 3.65), déployés par vitacompanion (FTP `10.0.0.140:1337`, commandes `1338`). L'app a été installée par `promote` d'un dossier `ux0:data/`, puis mise à jour en remplaçant `ux0:app/PKFP00001/eboot.bin`.

**Run 1** (eboot `e39ff16d…`, commit `9593544`) : data abort juste après la ligne de version de Mono. Dump `psp2core-1797860340-…psp2dmp` : PC dans `strlen`, appelé par `_svfprintf_r`. R2 pointe sur le format `vita-jit : arène de %zu Ko à %p (bloc 0x%08x), domaine VM %s`, R0 = `0x40010105` (l'UID du bloc VM). Le printf de newlib de VitaSDK ne connaît pas `%zu` : il n'en consomme pas l'argument, et le `%s` reçoit l'UID. Le bloc VM, lui, avait bien été alloué. Un relancement de cet eboot par Côme a donné le même dump.

**Run 2** (eboot `5c7c3a33…`, commit `6e14b94` : plus de `%zu` dans le code Vita, et un test des formats de printf) :

```
P1: eboot vide démarré
P1: Mono 6.0.0.0 (42.42.42.42424 @Commit: AAA)
P1: printf %zu=[zu] %llu=[12345678901] %lld=[-12345678901] %jd=[jd] (attendu 123, 12345678901, -12345678901, -42)
P1: code VM (domaine fermé) -> 42 OK
P1: code VM réécrit -> 7 OK
P1: arène 8192 Ko, occupée 4 Ko, pic 4 Ko
P1: OK
```

Aucun nouveau dump.

- Code écrit dans l'arène VM puis exécuté, domaine fermé : **OK sur console**. Réécrit puis réexécuté : la synchronisation d'I-cache par `sceKernelSyncVMDomain` fonctionne (bugs n°17 et 18).
- printf de newlib : `%llu` et `%lld` corrects, **`%zu` et `%jd` non gérés**. Mono utilise `%zu` à quelques endroits (sgen-gc.c, sgen-descriptor.c, mono-threads.c, interp-pgo.c…). Ce sont des chemins rares, mais à corriger avant qu'un message d'erreur ne fasse planter le process. Piste : remplacer les `%zu` de ces fichiers par un patch, ou faire passer eglib par son propre formatage.
- La version affichée de Mono est le placeholder du build CMake (`6.0.0.0 … @Commit: AAA`), comme en G0.
- Run 3 (même eboot, fichier `ux0:data/pkprobe/vm-open-test` créé puis supprimé) : le code de l'arène s'exécute **avec le domaine VM ouvert**, sans crash ni dump. Le mode `MONO_VITA_JIT_DOMAIN=open` est donc possible (D17).
  P1: appel domaine ouvert -> 7 : MONO_VITA_JIT_DOMAIN=open est possible


## 21/12/2026 — Phase 1 : Mono compilé pour la Vita, eboot vide lié

**Save mGBA de la Vita.** Côme a fourni `Pokemon - Version Emeraude (France) mgba.srm` (131 072 octets, SHA-256 `5e9ee9da…f438`), produite par mGBA sur sa Vita. Une copie a été passée dans PkProbe en G0 (l'original n'est jamais ouvert en écriture) :

```
[    102.2] save : SAV3E, E, OT Come, 131072 octets, detectee en 27.8 ms
[    195.4]   equipe 1 : Poussifeu    niv.   5  PID 6D1FB3E0  OT Come
[    207.7] round-trip : identique a l'octet pres (131072 octets)
[    209.9] edition : Poussifeu copie en boite 1 slot 30, relu a l'identique
[    863.9] legalite : 1/1 legaux, premier 653.2 ms, moyenne a chaud 653.2 ms
[   1289.9] PKForge : SaveEngine.Open -> Gen3, Gen 3, 420 slots, 0 occupes, en 424.0 ms
[   1307.2] PKForge : session.Serialize identique a l'original en 17.2 ms
[   1323.3] PKForge : save editee, boite 1 slot 30 = Poussifeu, legal
[   1477.4] G5: OK
[   1477.4] G3: OK
```

Le `.srm` de mGBA est une save brute de 128 Ko, détectée comme SAV3E sans conversion. Sorties `*.out.sav` et `*.edit.out.sav` identiques à l'octet près entre Mono et CoreCLR. C'est cette save qui ira sur la console pour G3.

**Phase 1** (commit de ce journal, branche `claude/project-thread-13ca83`) :

- VitaSDK installé dans l'environnement cloud par `tools/fetch-vitasdk.sh`, depuis l'image Docker officielle épinglée par digest (D14). GCC 15.2.0, canal 2026.08.
- `cmake/vita.toolchain.cmake` : la toolchain de VitaSDK, plus les réglages dont le CMake du runtime a besoin.
- `tools/prepare-runtime-src.sh` : copie propre de `eng/native`, `src/mono` et `src/native` au commit épinglé dans `build/vita/runtime-src`, dépôt git local, puis `git am` des patchs. `external/` n'est jamais touché.
- 9 patchs dans `patches/runtime/` :
  1. OS « vita » dans le CMake (D15) ;
  2. backend de threads POSIX sans signaux, `mono-threads-vita.c` (bornes de pile via `sceKernelGetThreadInfo`, bug n°2), pas de `pthread_kill` dans `abort_syscall` (bug n°7) ;
  3. compilation sans signaux ni `mmap` (contextes, dlmalloc, `DISABLE_SIMD` hors x86) ;
  4. ARMv7, Thumb-2 et VFP hard-float (bug n°1, D16) ;
  5. `BROKEN_CLOCK_SOURCE` : attentes minutées sur l'horloge murale (bug n°9) ;
  6. écritures de code ARM32 encadrées par `MINI_BEGIN/END_CODEGEN` (D17) ;
  7. `mono-mmap-vita.c` : `memalign`, arène de code VM, domaine VM, `sceKernelSyncVMDomain` (bugs n°11, 17, 18, 19 ; D17) ;
  8. pas de `-fPIC` (vita-elf-create refuse les relocations PIC) ;
  9. sources POSIX pour la Vita : `mono-dl-vita.c` (refus de `dlopen` signalé une fois), syslog vers stderr, barrière « process-wide » locale.
- `vita/shim` : `readlink` (pas de liens symboliques sur la Vita, EINVAL). C'est le seul symbole libc manquant au lien.
- `vita/empty` : eboot qui lie Mono en entier (`--whole-archive`) et teste l'arène de code. `tools/build-runtime.sh` builde le tout en 41 s : `build/vita/empty/eboot.bin` (1,9 Mo) et `pkprobe-empty.vpk`, titre `PKFP00001`.
- Builds Debug et Release passent. Relancer le script sans rien changer ne refait rien d'inutile.
- G0 builde désormais l'arbre patché (D18). Après les patchs : batterie 39/39 (`G2: OK`), PkProbe sur la save mGBA `G3: OK`, `G5: OK`, sorties identiques à CoreCLR.

**Pas encore validé :** rien de tout ça n'a tourné sur Vita3K ni sur console. Le premier lancement utile est celui de l'eboot vide. Ce qu'il doit logger dans `ux0:data/pkprobe/empty.log` (la ligne `vita-jit : arène de 8192 Ko…` de Mono va sur stderr) :

```
P1: eboot vide démarré
P1: Mono <version>
P1: code VM (domaine fermé) -> 42 OK
P1: code VM réécrit -> 7 OK
P1: arène 8192 Ko, occupée 4 Ko, pic 4 Ko
P1: OK
```

Échecs possibles : `sceKernelAllocMemBlockForVM` refusé (app pas en mode unsafe), crash à l'appel du code (domaine ou cache), `7` attendu mais `42` lu (I-cache pas synchronisée). Avec le fichier `ux0:data/pkprobe/vm-open-test`, une ligne de plus dit si le code s'exécute domaine ouvert (D17).

**Reste pour les phases suivantes :** System.Native pour la Vita (phase 2) ; `getrusage`, `flock`, chemins (bugs n°6, 12 à 16) ; hôte complet (phase 3).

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
