#!/usr/bin/env python3
"""Regroupe un dossier de ressources dans un seul fichier, lu par FileSystem (Plateforme.cs).

Des milliers de petits fichiers figent le FTP de la Vita (run 44) et coûtent une
ouverture chacun. Format : « PKFA1 <octets de l'index> » et une fin de ligne, l'index
(« nom<TAB>position<TAB>taille » par ligne, triée), puis les fichiers bout à bout.
La position se compte depuis la fin de l'index.

Usage : tools/pack-assets.py <dossier> <sortie.pak>
"""
import pathlib
import sys

if len(sys.argv) != 3:
    sys.exit(__doc__)
source, sortie = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
fichiers = sorted((f.relative_to(source).as_posix(), f) for f in source.rglob("*") if f.is_file())
if not fichiers:
    sys.exit(f"ERREUR : {source} est vide")
lignes, position = [], 0
for nom, f in fichiers:
    taille = f.stat().st_size
    lignes.append(f"{nom}\t{position}\t{taille}\n")
    position += taille
index = "".join(lignes).encode()
with open(sortie, "wb") as s:
    s.write(f"PKFA1 {len(index)}\n".encode() + index)
    for _, f in fichiers:
        s.write(f.read_bytes())
print(f"[pack-assets] {sortie.name} : {len(fichiers)} fichiers, {sortie.stat().st_size // 1024} Ko")
