#!/usr/bin/env python3
"""Classe les échantillons de host/echantillons.c par fonction.

Usage : tools/echantillons.py <pkprobe> <échantillons> [début_ms] [fin_ms]
Temps du log. SANS=<regex> écarte des fonctions (le rendu de Skia au CPU, par exemple). NM=arm-linux-gnueabihf-nm pour un exécutable ARM.
"""
import bisect, collections, os, re, struct, subprocess, sys

exe, chemin = sys.argv[1:3]
debut, fin = (float(a) for a in (sys.argv[3:5] + ["0", "1e12"][len(sys.argv) - 3:]))
sans = os.environ.get("SANS")
sym = []
for ligne in subprocess.run([os.environ.get("NM", "nm"), "-C", exe], capture_output=True, text=True).stdout.splitlines():
    p = ligne.split(" ", 2)
    if len(p) == 3 and p[0] and p[1] in "tTwW" and not p[2].startswith("$"):
        sym.append((int(p[0], 16) & ~1, p[2]))
sym.sort()
adresses = [a for a, _ in sym]
cartes = []
for l in open(chemin + ".maps"):
    c = l.split()
    a, b = (int(x, 16) for x in c[0].split("-"))
    cartes.append((a, b, int(c[2], 16), c[5] if len(c) > 5 else "?"))
base = min((a for a, _, _, nom in cartes if nom.endswith("/pkprobe")), default=0)
taille = max((b for _, b, _, nom in cartes if nom.endswith("/pkprobe")), default=0)

def nom(pc):
    if base <= pc < taille:
        i = bisect.bisect_right(adresses, pc - base) - 1
        return sym[i][1] if i >= 0 else "?"
    for a, b, _, n in cartes:
        if a <= pc < b:
            return f"[{os.path.basename(n)}]"
    return "[JIT ou bibliothèque chargée plus tard]"

ici, vers = collections.Counter(), collections.Counter()
for ms, _, pc, lr in struct.iter_unpack("<IIQQ", open(chemin, "rb").read()):
    if debut <= ms <= fin:
        n = nom(pc)
        if sans and re.search(sans, n):
            continue
        ici[n] += 1
        vers[(n, nom(lr & ~1))] += 1
total = sum(ici.values()) or 1
print(f"{total} echantillons")
for n, k in ici.most_common(45):
    print(f"{100 * k / total:5.1f} %  {n[:110]}")
print("\navec l'appelant (lr)")
for (n, d), k in vers.most_common(40):
    print(f"{100 * k / total:5.1f} %  {n[:70]}  <-  {d[:80]}")
