#!/usr/bin/env bash
# Les images de PMDCollab/SpriteCollab pour le Poképark, regroupées dans
# external/pmd/pmd.pak pour la Vita, qui n'a pas de réseau (D50). PKForge les
# télécharge à la même adresse (PokeparkSpriteService.cs). On prend :
#   - les portraits, dans les humeurs dont se sert le parc (le portrait normal
#     seulement pour les chromatiques) ;
#   - les animations de ANIMS, avec leur ombre, qui dit où sont les pieds.
# Les AnimData.xml du paquet ne gardent que ces animations : PKForge ne demande
# pas les autres, et retombe sur « Idle » comme pour un Pokémon qui ne les a pas.
#
# Licence CC BY-NC 4.0 : les crédits de chaque image et les noms des artistes
# sont dans le paquet, et l'écran des crédits du parc les affiche.
# Rien de tout ça ne va dans git.
#
# Relancer le script ne télécharge que ce qui manque.
# PMD_URL, PMD_FORMES : une autre source, pour les essais.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
export DEST="$ROOT/external/pmd"
export URL="${PMD_URL:-https://raw.githubusercontent.com/PMDCollab/SpriteCollab/master}"
export FORMES="${PMD_FORMES:-$ROOT/external/PKForge/src/PKForge.Domain/Resources/pmdforms.tsv}"
export ANIMS="${PMD_ANIMS:-Walk Idle Sleep}"
log() { printf '[fetch-pmd] %s\n' "$*"; }
mkdir -p "$DEST/src"

# Les fichiers à avoir. « textes » : les crédits, qui disent quelles humeurs sont
# dessinées, et les AnimData.xml. « images » : ce que ces textes annoncent.
# Ce qui manque sort au format de curl -K. « paquet » : copie le tout dans pak/.
liste() { python3 -I - "$1" <<'PY'
import os, pathlib, shutil, sys
import xml.etree.ElementTree as ET
etape, dest, url = sys.argv[1], pathlib.Path(os.environ["DEST"]), os.environ["URL"]
src, pak, anims = dest / "src", dest / "pak", os.environ["ANIMS"].split()
# ParkLife.PortraitFor, et les dialogues du parc.
humeurs = "Normal Happy Joyous Inspired Determined Sigh Worried Sad Angry Surprised Pain".split()
cles = {}   # chemin sous portrait/ et sprite/ -> chromatique ; comme ParkSprites.Path
for ligne in open(os.environ["FORMES"], encoding="utf-8"):
    if ligne.startswith("#") or not ligne.strip(): continue
    forme, dossier, drapeaux = ligne.rstrip("\n").split("\t")
    base, drapeaux = f"{int(forme.split('-')[0]):04d}", int(drapeaux)
    for brillant in (False, True):
        if drapeaux & 4: cle = f"{base}/0000/{'0001' if brillant else '0000'}/0002"
        else: cle = base + (f"/{dossier}" if dossier != "0000" or brillant else "") + ("/0001" if brillant else "")
        # Le drapeau 2 dit si le sprite chromatique existe ; un portrait peut exister sans lui.
        cles[cle] = (brillant, not brillant or bool(drapeaux & 2))
def presente(rel):
    try:
        with open(src / rel, "rb") as f:
            if not rel.endswith(".png"): return bool(f.read(1))
            # Un PNG coupé en route garde un bon en-tête, mais perd sa fin (que six images de
            # PMDCollab font suivre de quelques octets).
            return b"\0\0\0\0IEND\xaeB\x60\x82" in f.read()
    except OSError: return False
voulus, coupes = [], {}
def veut(rel): voulus.append(rel)
veut("credit_names.txt")
for cle, (brillant, sprite) in cles.items():
    p, s = f"portrait/{cle}", f"sprite/{cle}"
    if etape == "textes":
        veut(f"{p}/credits.txt")
        if sprite: veut(f"{s}/credits.txt"); veut(f"{s}/AnimData.xml")
        continue
    if presente(f"{p}/credits.txt"):
        dessinees = set()
        for l in (src / p / "credits.txt").read_text(encoding="utf-8").splitlines():
            c = l.split("\t")
            if len(c) > 4: dessinees |= set(c[4].split(","))
        retenues = [h for h in (humeurs[:1] if brillant else humeurs) if h in dessinees]
        for h in retenues: veut(f"{p}/{h}.png")
        if retenues: veut(f"{p}/credits.txt")
    if sprite and presente(f"{s}/credits.txt") and presente(f"{s}/AnimData.xml"):
        arbre = ET.parse(src / s / "AnimData.xml").getroot()
        liste_anims = arbre.find("Anims")
        par_nom = {a.findtext("Name"): a for a in liste_anims}
        gardees = set()
        for nom in anims:
            vus = set()
            while nom in par_nom and nom not in vus:   # CopyOf : la planche d'une autre
                vus.add(nom); gardees.add(nom)
                copie = par_nom[nom].findtext("CopyOf")
                if copie is None:
                    veut(f"{s}/{nom}-Anim.png"); veut(f"{s}/{nom}-Shadow.png")
                    break
                nom = copie
        for a in list(liste_anims):
            if a.findtext("Name") not in gardees: liste_anims.remove(a)
        coupes[f"{s}/AnimData.xml"] = ET.tostring(arbre)
        veut(f"{s}/credits.txt")
voulus = list(dict.fromkeys(voulus))
if etape != "paquet":
    for rel in voulus:
        if presente(rel): continue
        (src / rel).parent.mkdir(parents=True, exist_ok=True)
        print(f'url = "{url}/{rel}"\noutput = "{src / rel}"')
    sys.exit()
if pak.exists(): shutil.rmtree(pak)
total = {}
for rel in voulus:
    if not presente(rel): continue
    octets = (src / rel).read_bytes()
    # Une page d'erreur enregistrée comme image est refusée ici.
    if rel.endswith(".png") and octets[:8] != b"\x89PNG\r\n\x1a\n": sys.exit(f"ERREUR : {rel} n'est pas un PNG")
    coupes[rel] = octets
for rel, octets in coupes.items():
    (pak / rel).parent.mkdir(parents=True, exist_ok=True)
    (pak / rel).write_bytes(octets)
    genre = rel.split("/")[0] + " " + (rel.rsplit("/")[-1] if rel.startswith("sprite") else rel[-3:])
    n, o = total.get(genre, (0, 0)); total[genre] = (n + 1, o + len(octets))
for genre, (n, o) in sorted(total.items()): print(f"[fetch-pmd]   {genre} : {n} fichiers, {o / 1e6:.1f} Mo")
PY
}
telecharge() { # étape
  local config n; config="$DEST/telechargements.txt"
  liste "$1" > "$config"
  n=$(grep -c '^url' "$config" || true)
  if [ "$n" -gt 0 ]; then
    log "$1 : $n fichiers à télécharger"
    # Une erreur 404 est normale : tous les Pokémon n'ont pas de portrait. Toute autre
    # laisserait un Pokémon hors du paquet sans rien dire.
    curl -fsL --retry 3 --parallel --parallel-max 24 -w '%{http_code} %{url}\n' -K "$config" > "$DEST/reponses.txt" || true
    grep -v '^200 \|^404 ' "$DEST/reponses.txt" > "$DEST/echecs.txt" || true
    log "$1 : $(grep -c '^200 ' "$DEST/reponses.txt" || true) reçus, $(grep -c '^404 ' "$DEST/reponses.txt" || true) inexistants"
    [ ! -s "$DEST/echecs.txt" ] && [ "$(wc -l < "$DEST/reponses.txt")" -eq "$n" ] \
      || { echo "ERREUR : $1, des téléchargements ont échoué (external/pmd/echecs.txt, reponses.txt), relance le script" >&2; exit 1; }
  fi
  rm -f "$config"
}
telecharge textes
telecharge images
[ -s "$DEST/src/credit_names.txt" ] || { echo "ERREUR : credit_names.txt absent" >&2; exit 1; }
liste images | grep '^url' > "$DEST/manquants.txt" || true
manquants=$(wc -l < "$DEST/manquants.txt")
# Quelques images annoncées n'existent pas chez PMDCollab ; au-delà, c'est le réseau.
[ "$manquants" -le 100 ] || { echo "ERREUR : $manquants images manquent encore (external/pmd/manquants.txt), relance le script" >&2; exit 1; }
[ "$manquants" -eq 0 ] || log "ATTENTION : $manquants images annoncées mais absentes (external/pmd/manquants.txt)"
liste paquet
python3 "$ROOT/tools/pack-assets.py" "$DEST/pak" "$DEST/pmd.pak"
rm -rf "$DEST/pak"
log "external/pmd/pmd.pak prêt"
