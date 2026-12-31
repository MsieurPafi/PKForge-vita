#!/usr/bin/env python3
"""Les images de la bulle (vita/host/sce_sys), faites avec le logo de PKForge. À relancer si le logo change.

La Vita refuse d'installer un .vpk dont un PNG n'a pas la bonne taille ou n'est pas en
palette de 256 couleurs, sans transparence. Demande Pillow. Usage : tools/bulle.py
"""
import pathlib
from PIL import Image

racine = pathlib.Path(__file__).resolve().parent.parent
logo = Image.open(racine / "external/PKForge/src/PKForge.App/Resources/AppIcon/pkforge.png").convert("RGBA")
sortie = racine / "vita/host/sce_sys"
FOND = logo.getpixel((90, 8))[:3]  # celui du logo
for nom, taille, cote in (("icon0.png", (128, 128), 112), ("livearea/contents/bg.png", (840, 500), 180),
                          ("livearea/contents/startup.png", (280, 158), 120)):
    image = Image.new("RGB", taille, FOND)
    petit = logo.resize((cote, cote), Image.LANCZOS)
    # Sur le fond de la page, le logo est à gauche : la Vita pose son bouton au milieu.
    image.paste(petit, (60 if taille[0] == 840 else (taille[0] - cote) // 2, (taille[1] - cote) // 2), petit)
    image = image.quantize(256)
    # Palette complétée à 256 couleurs : sinon Pillow écrit moins de 8 bits par pixel.
    image.putpalette((image.getpalette() + [0] * 768)[:768])
    image.save(sortie / nom)
    if (sortie / nom).read_bytes()[24:26] != b"\x08\x03":
        raise SystemExit(f"ERREUR : {nom} n'est pas en palette de 8 bits")
    print(f"[bulle] {nom} {taille[0]}x{taille[1]}")
