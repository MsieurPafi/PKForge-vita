# Préparer la sortie de la v1

État au 31/12/2026, d'après les scripts, les paquets des runs et le code. Rien n'a été relancé sur la console pour ce relevé.

## Le paquet

| Partie | Va dans | Taille |
|---|---|---|
| `eboot.bin` (code natif et AOT) | le `.vpk` | 33 Mo |
| .NET, PKForge, PKHeX (`lib/` et `.dll`) | `ux0:data/pkprobe/` | environ 25 Mo |
| `assets.pak` (sprites, icônes, interface) | idem | 32 Mo |
| `pmd.pak` (images du Poképark) | idem, facultatif | 93 Mo |
| `cris.pak` | idem, facultatif | environ 29 Mo |
| Polices, sons, `shaders.bin`, réglages de lancement | idem | environ 12 Mo |
| Pilote PVR_PSP2 (`module/`) | idem | 4 Mo |

En tout : environ 230 Mo, ou 105 Mo sans `pmd.pak` ni `cris.pak`.

**Aucun paquet complet de la version candidate n'existe.** `run78.tar.gz` ne contient que ce qui change. L'installation complète la plus récente est `run61`, complétée ensuite par les runs 63, 74 et 78, plus les cris construits sur le Mac. Pour la v1, il faut tout reconstruire d'un coup, puis l'installer sur une Vita où l'app n'est pas.

## La première installation est-elle simple ?

**Pas encore.** Il faut installer un `.vpk` et copier à la main un dossier de plus de 200 fichiers. Si on oublie le dossier, l'app s'arrête sans rien afficher : `host/main.c` cherche alors `Hello.dll`, ne trouve pas `lib/` et quitte.

À corriger, du plus utile au moins utile :

1. **Un script de release** qui assemble l'archive complète, avec les licences, et vérifie qu'aucun fichier ne manque.
2. **Un message à l'écran** si les données manquent, au lieu d'une fermeture muette.
3. **Le nom et l'icône.** La bulle s'appelle « PKProbe », sans image, en version 00.02. Changer l'identifiant `PKFP00001` en ferait une autre app ; le garder évite de réinstaller.
4. **Tout dans le `.vpk`**, pour une installation en une étape. L'hôte lit aujourd'hui ses fichiers et écrit les siens dans le même dossier : il faudrait séparer les deux. C'est plus de travail, et je le garderais pour après la v1.

## Avant de figer

- [ ] L'avis de Côme en jouant avec la version du run 78.
- [ ] Un essai de cette version sur la PCH-1000 en 3.65. Le dernier essai sur cette console est le run 60, qui s'est figé ; la correction n'a tourné que sur la PCH-2000 en 3.60.
- [ ] Une première installation complète, en suivant [`INSTALLATION.md`](INSTALLATION.md) à la lettre.
- [ ] Les points de [`LICENCES.md`](LICENCES.md), si la v1 est publique.
