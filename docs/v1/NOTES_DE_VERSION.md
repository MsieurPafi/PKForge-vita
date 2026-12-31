# PKForge Vita v1 — notes de version (brouillon)

> **Brouillon, rien n'est publié.** La version `bacac61` est candidate. Il manque l'avis de Côme en jouant.

PKForge, l'éditeur de saves Pokémon et sa Bank, tourne sur PS Vita avec son interface d'origine. C'est un portage non officiel de [PKForge 3.2.4](https://github.com/sofianeelhor/PKForge), de sofianeelhor.

## Ce qui marche

- **Les saves :** ouvrir, modifier et déplacer des Pokémon, créer, faire évoluer, changer le dresseur et le sac.
- **La Bank, l'écran Saves et le Poképark**, avec les portraits et trois animations par Pokémon (marche, repos, sommeil).
- **Tout se joue aux boutons ou au doigt**, avec le clavier de la Vita pour les noms.
- **Les sons :** fanfares, cris et musique (MP3, FLAC, WAV, Ogg).
- **La save d'origine n'est jamais réécrite.** Les modifications vont dans un fichier `.out.sav`, à côté.

## Ce qui a été vérifié sur console

| Save | Ouvrir | Déplacer un Pokémon et enregistrer |
|---|---|---|
| Écarlate | 1,6 à 1,8 s (run 73) | 6,1 à 6,5 s (run 73) |
| Ultra-Lune | 0,5 s (run 71) | 2,2 s (run 71) |
| Perle | 0,4 s (run 71) | 1,6 s (run 71) |

Émeraude sert aussi à tous les essais depuis le début. Pour ces saves, l'essai automatique passe neuf fois sur neuf, et les fichiers écrits au run 73 sont identiques à ceux d'un ordinateur.

**Les autres jeux** que PKForge connaît devraient s'ouvrir, puisque le code est le même, mais ils n'ont pas été essayés sur la console.

## Limites connues

- **Pour jouer avec une save modifiée, il faut la renommer soi-même** (voir le guide d'installation).
- **Démarrage :** environ 15 secondes avant de pouvoir appuyer.
- **Écarlate et Violet :** environ 6 secondes par enregistrement.
- **Petites attentes :** jusqu'à une seconde à la première ouverture d'une fenêtre, ou si on appuie juste après un retour à l'accueil.
- **Pas de réseau :** ni météo réelle du parc, ni boîtes de la communauté, ni rendus HOME, ni mise à jour depuis l'app.
- **Absents de la Vita :** second écran, widgets, vibrations, transfert des données vers un autre appareil.
- **Poképark :** les Pokémon n'ont pas leurs autres animations (saut, danse…) et montrent le repos à la place.
- **Fonds de boîtes :** seuls ceux d'Émeraude sont livrés.
- **Musique en `.m4a` (AAC) :** non lue, l'app passe à la suivante.
- **Recherche :** un texte avec accents peut ne rien trouver.
- **Changement d'heure :** pris en compte au lancement suivant.
- **Interface en anglais**, avec les noms A, B, X, Y au lieu des symboles de la Vita.
- **Veille :** la console ne s'endort pas tant que l'app est ouverte.
- **Consoles :** la version candidate a tourné sur une PCH-2000 en 3.60. La PCH-1000 en 3.65 n'a pas été réessayée depuis le run 60.

## Crédits

PKForge est de sofianeelhor (@22sh), avec le design de spritedmistery. Il repose sur PKHeX, de Kaphotics et ses contributeurs. La liste complète est dans [`LICENCES.md`](LICENCES.md).

Projet de fans, gratuit, sans lien avec Nintendo, Creatures Inc., GAME FREAK, The Pokémon Company ni Sony. Licence du code : GPL-3.0-or-later.
