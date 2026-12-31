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

`tools/build-release.sh <version>` refait tout et assemble ce paquet, avec les licences. Les paquets des runs, eux, ne contiennent souvent que ce qui change.

## La première installation est-elle simple ?

**Mieux, mais encore en deux étapes :** installer `PKForge.vpk`, puis copier le dossier `pkprobe`. L'app contrôle ses fichiers au premier lancement et dit quoi recopier (D62). Rien de tout ça n'a encore été vu sur la console.

Pour plus tard : tout mettre dans le `.vpk`. L'hôte lit ses fichiers et écrit les siens dans le même dossier, il faudrait séparer les deux.

## Avant de figer

- [ ] L'avis de Côme en jouant avec la version du run 78.
- [ ] Un essai de cette version sur la PCH-1000 en 3.65. Le dernier essai sur cette console est le run 60, qui s'est figé ; la correction n'a tourné que sur la PCH-2000 en 3.60.
- [ ] Une première installation complète, en suivant [`INSTALLATION.md`](INSTALLATION.md) à la lettre.
- [ ] Les points de [`LICENCES.md`](LICENCES.md), si la v1 est publique.
