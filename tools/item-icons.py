#!/usr/bin/env python3
"""Les icônes des objets, rangées comme PKForge les cherche.

PKForge télécharge ses icônes d'objets, nommées d'après le nom anglais (« poke-ball.png »).
La Vita n'a pas de réseau : on prend celles de PKHeX, nommées par numéro, déjà dans
external/. Le nom suit SpritePack.ItemSlug (PKForge.Domain).

Usage : tools/item-icons.py <dossier PKHeX> <dossier de sortie>
"""
import pathlib
import shutil
import sys
import unicodedata

if len(sys.argv) != 3:
    sys.exit(__doc__)
pkhex, sortie = map(pathlib.Path, sys.argv[1:])


def slug(nom):
    s = ""
    for c in unicodedata.normalize("NFD", nom.lower()):
        if c.isascii() and c.isalnum():
            s += c
        elif unicodedata.category(c) != "Mn":
            s += "-"
    return s.replace("--", "-").strip("-")


images = pkhex / "PKHeX.Drawing.PokeSprite/Resources/img"
noms = (pkhex / "PKHeX.Core/Resources/text/items/text_Items_en.txt").read_text("utf-8-sig").splitlines()
sortie.mkdir(parents=True, exist_ok=True)
faites = set()
for i, nom in enumerate(noms):
    s = slug(nom)
    # Deux objets du même nom : le premier garde la place. Sinon, le dessin des jeux récents.
    for source in (images / f"Big Items/bitem_{i}.png", images / f"Artwork Items/aitem_{i}.png"):
        if i and s and s not in faites and source.is_file():
            shutil.copyfile(source, sortie / f"{s}.png")
            faites.add(s)
for s in ("tm", "tr"):
    shutil.copyfile(images / f"Big Items/bitem_{s}.png", sortie / f"{s}.png")
if len(faites) < 500:
    sys.exit(f"ERREUR : {len(faites)} icônes d'objets seulement, PKHeX a changé ?")
print(f"[item-icons] {len(faites)} objets sur {len({slug(n) for n in noms[1:]} - {''})} noms")
