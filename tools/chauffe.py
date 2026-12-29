#!/usr/bin/env python3
"""Fabrique build/vita/app/chauffe.txt (D47), la liste des méthodes à préparer au lancement.

Usage : tools/chauffe.py <chauffe.txt de G0-ARM>...

La console apprend sa liste toute seule ; celle-ci évite un premier lancement sans elle.
Les numéros viennent de l'AOT de G0-ARM : on vérifie que celui de la Vita range ses méthodes
dans le même ordre (mêmes .dll, mêmes profils), sinon la liste est refusée.
"""
import pathlib, subprocess, sys

racine = pathlib.Path(__file__).resolve().parent.parent
arm, vita = racine / "build/g0arm/aotobj", racine / "build/vita/aot"


def symboles(objet):
    sortie = subprocess.run(["arm-linux-gnueabihf-nm", "-n", objet], capture_output=True, text=True, check=True).stdout
    return [p[2] for p in (l.split() for l in sortie.splitlines()) if len(p) == 3 and p[1] in "tT" and p[2][0] != "$"]


if not sys.argv[1:]:
    sys.exit(__doc__)
cle_arm = (arm / ".stamp").read_text().strip()
modules = {}
for chemin in sys.argv[1:]:
    lignes = pathlib.Path(chemin).read_text().split()
    if lignes[0] != cle_arm:
        sys.exit(f"ERREUR : {chemin} vient d'un autre build ({lignes[0]}, attendu {cle_arm})")
    for ligne in lignes[1:]:
        if ligne[0] == "=":
            module = modules.setdefault(ligne[1:], set())
        else:
            module.add(int(ligne))
for nom in modules:
    if symboles(arm / f"{nom}.o") != symboles(vita / f"{nom}.o"):
        sys.exit(f"ERREUR : {nom} n'a pas les mêmes méthodes sur la Vita : refaire les deux builds")
sortie = racine / "build/vita/app/chauffe.txt"
with open(sortie, "w") as f:
    print((vita / ".stamp").read_text().strip(), file=f)
    for nom, numeros in modules.items():
        print(f"={nom}", *sorted(numeros), sep="\n", file=f)
print(f"[chauffe] {sortie.relative_to(racine)} : {sum(map(len, modules.values()))} méthodes, {len(modules)} modules")
