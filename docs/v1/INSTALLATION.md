# Installer PKForge sur PS Vita (brouillon)

> **Brouillon, rien n'est publié.** Ce guide décrit le paquet que fait `tools/build-release.sh`, pas encore essayé sur console : voir [`PREPARATION.md`](PREPARATION.md).

## Ce qu'il faut

- **Une PS Vita avec HENkaku** (ou équivalent) et les homebrews « unsafe » activés : HENkaku Settings, « Enable Unsafe Homebrew ».
- **Un firmware 3.60 ou 3.65.** Les autres n'ont pas été essayés.
- **VitaShell** pour copier et installer les fichiers.
- **Environ 230 Mo libres sur `ux0:`**, plus la place du fichier `.vpk` pendant l'installation (34 Mo). L'app ne sait pas vivre sur un autre volume.

Aucun plugin n'est demandé, ni connexion à internet.

## Première installation

1. Sur l'ordinateur, décompresse l'archive. Elle contient `PKForge.vpk`, un dossier `pkprobe` et un dossier `LICENCES`.
2. Dans VitaShell, appuie sur SELECT pour ouvrir la connexion USB ou FTP.
3. Copie le dossier `pkprobe` dans `ux0:data/`. Tu dois obtenir `ux0:data/pkprobe/app.txt`, et pas `ux0:data/pkprobe/pkprobe/app.txt`.
4. Copie `PKForge.vpk` où tu veux sur `ux0:`, puis ouvre-le dans VitaShell pour l'installer. Accepte la demande de permissions étendues.
5. Lance la bulle « PKForge ». L'écran reste noir une dizaine de secondes, et l'app répond au bout d'une quinzaine.
6. Au premier lancement, le professeur se présente, puis l'app crée `ux0:data/pkprobe/saves/`.

**Un message en anglais s'affiche ?** Des fichiers manquent, sont incomplets ou viennent d'une autre version. L'écran dit quoi recopier. Tes saves ne sont pas touchées.

## Ouvrir une save

Copie la save dans `ux0:data/pkprobe/saves/` et relance l'app. Tu peux aussi, sur l'accueil, relier un autre dossier avec Triangle, ou ouvrir un seul fichier avec Carré.

### Où vont les modifications

**L'app ne réécrit jamais ta save.** Elle écrit à côté :

| Save ouverte | Save modifiée |
|---|---|
| `emeraude.sav` | `emeraude.out.sav` |
| `emeraude.srm` | `emeraude.srm.out.sav` |

PKForge relit ensuite la version modifiée, mais **l'émulateur, lui, ne la voit pas**. Pour jouer avec :

1. Ferme l'émulateur et PKForge.
2. Garde une copie de la save d'origine ailleurs.
3. Donne à la save modifiée le nom exact de la save d'origine, à sa place.

Si tu continues ta partie sans faire ça, la save d'origine devient la plus récente. PKForge la reprend, et range l'ancienne version modifiée dans un fichier caché en `.old` au prochain enregistrement.

## Les boutons

PKForge affiche les noms A, B, X, Y : A est Croix, B est Rond, X est Carré, Y est Triangle.

| Bouton | Dans les boîtes |
|---|---|
| Croix | prendre ou poser un Pokémon |
| START | menu du Pokémon, dont « Edit » |
| Rond | retour |
| Carré | outils (Tools) |
| Triangle | données de la save (Save data) |
| L / R | boîte précédente ou suivante |

L'écran tactile marche aussi. **START et SELECT ensemble quittent l'app** ; appuie ensuite sur un bouton, ou attends 30 secondes.

## Mettre à jour

1. Quitte l'app.
2. Remplace **tous** les fichiers fournis dans `ux0:data/pkprobe/`, et installe le nouveau `.vpk`. Les deux vont ensemble : sinon, l'app affiche un message au lieu de démarrer.
3. Ne touche pas à `data/`, `cache/` et `saves/`. Ils contiennent ta Bank, tes réglages et tes saves.

## Désinstaller

Supprimer la bulle ne supprime pas `ux0:data/pkprobe/`. Mets de côté `saves/` et `data/` si tu y tiens, puis efface ce dossier avec VitaShell.

## Signaler un problème

Joins `ux0:data/pkprobe/log.txt`, copié **avant** de relancer l'app, qui l'efface. S'il y a eu un plantage, joins aussi le fichier `.psp2dmp` de `ux0:data/`. Relis le journal avant de l'envoyer : il contient les noms de tes dossiers et de tes saves.
