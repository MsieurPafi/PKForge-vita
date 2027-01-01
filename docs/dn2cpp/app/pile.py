#!/usr/bin/env python3
"""Met les noms sur les piles de exceptions.cpp. Usage : pile.py <exécutable> <err.txt> [lignes par pile]"""
import bisect, re, subprocess, sys
exe, err, n = sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 14
adresses, noms, base = [], [], 0
for l in subprocess.run(["nm", "-C", "-n", exe], capture_output=True, text=True).stdout.splitlines():
    m = re.match(r"([0-9a-f]+) (\w) (.*)", l)
    if not m: continue
    if m[3] == "__wrap___cxa_throw": base = int(m[1], 16) & ~1
    if m[2] in "tTwW": adresses.append(int(m[1], 16) & ~1); noms.append(re.sub(r"\(.*", "", m[3]))
vues = {}
for l in open(err, errors="replace"):
    if l.startswith("[exception] "):
        tete, pile = l[12:].rsplit(" :", 1)
        vues[(tete, pile)] = vues.get((tete, pile), 0) + 1
for (tete, pile), fois in vues.items():
    print(f"{tete} ({fois} fois)")
    suite = [noms[max(0, bisect.bisect_right(adresses, int(a) + base - 2) - 1)] for a in pile.split()]
    for s in [s for s in suite if "cxa_throw" not in s and s != "dn2cpp_throw"][:n]: print("   ", s)
