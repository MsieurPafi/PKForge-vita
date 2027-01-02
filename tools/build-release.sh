#!/usr/bin/env bash
# Assemble le paquet complet de PKForge pour la Vita, à installer sur une console où il
# n'est pas (docs/v1/INSTALLATION.md). Ne publie rien, n'envoie rien.
#
#   build/release/PKForge-Vita-<version>/
#     PKForge.vpk   l'app, avec la liste des fichiers attendus (host/complet.c)
#     pkprobe/      à copier dans ux0:data/
#     LICENCES/     textes à joindre au paquet
#   build/release/PKForge-Vita-<version>.zip, et son .sha256
#
# Tout est refait depuis les sources épinglées et les patchs du commit (10 à 15 minutes) : le
# paquet correspond ainsi vraiment au commit qu'il affiche, ce que demande la GPL. Prérequis :
# VITASDK, .NET 10, clang, gn (paquet generate-ninja d'Ubuntu), et tools/fetch-cris.sh et
# tools/fetch-pmd.sh, sauf avec PUBLIC=1.
#
# Usage : tools/build-release.sh <version>     ex. tools/build-release.sh 1.0
# Variables :
#   PUBLIC=1  sans le pilote graphique, les cris ni les images du parc, qu'on n'a pas le
#             droit de redistribuer. L'app dit au joueur où trouver le pilote.
#   SANS_BUILD=1  reprend build/vita/ tel quel (essai du script seulement).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VERSION="${1:?usage : tools/build-release.sh <version>}"
PUBLIC="${PUBLIC:-0}"
APP="$ROOT/build/vita/app"
VPK="$ROOT/build/vita/host/pkprobe.vpk"
log() { printf '[build-release] %s\n' "$*"; }
erreur() { echo "ERREUR : $*" >&2; exit 1; }

case "$VERSION" in *[!A-Za-z0-9._-]*) erreur "version « $VERSION » : lettres, chiffres, point et tiret seulement" ;; esac
[ -z "$(git -C "$ROOT" status --porcelain)" ] || [ -n "${SANS_BUILD:-}" ] \
  || erreur "des changements ne sont pas commités, le paquet ne correspondrait à aucune source"
COMMIT="$(git -C "$ROOT" rev-parse --short HEAD)"
if [ "$PUBLIC" != 1 ]; then
  [ -f "$ROOT/external/cris/cris.pak" ] || erreur "pas de cris, lance tools/fetch-cris.sh (ou PUBLIC=1)"
  [ -f "$ROOT/external/pmd/pmd.pak" ] || erreur "pas d'images du parc, lance tools/fetch-pmd.sh (ou PUBLIC=1)"
fi

if [ -z "${SANS_BUILD:-}" ]; then
  # tools/fetch-skia.sh jette ce qui n'est pas commité ; les autres scripts refusent d'eux-mêmes.
  if [ -d "$ROOT/external/skia/.git" ] && [ -n "$(git -C "$ROOT/external/skia" status --porcelain --untracked-files=no)" ]; then
    erreur "external/skia contient des modifications ; en faire un patch (patches/skia) ou les jeter"
  fi
  log "sources et patchs"
  "$ROOT/tools/fetch.sh"
  "$ROOT/tools/fetch-pvr.sh"
  "$ROOT/tools/fetch-skia.sh"
  # Un patch retiré rend au fichier son ancienne date, et ninja ne le recompilerait pas.
  log "compilation complète de Mono et de Skia"
  rm -rf "$ROOT/build/vita/mono" "$ROOT/build/vita/native" "$ROOT/build/vita/host" "$ROOT/build/vita/skia-gl" "$ROOT/build/aot/cross"
  CONFIG=Release "$ROOT/tools/build-runtime.sh"
  GPU=1 "$ROOT/tools/build-skia.sh"
  CONFIG=Release AOT=1 GPU=1 APP_ENV="PKPROBE_AOT=1 PKPROBE_GPU=1 PKPROBE_CPU_MHZ=444" \
    "$ROOT/tools/build-host.sh" PkForgeApp
fi

NOM="PKForge-Vita-$VERSION"; [ "$PUBLIC" != 1 ] || NOM="$NOM-public"
OUT="$ROOT/build/release/$NOM"
rm -rf "$OUT" "$OUT.zip" "$OUT.zip.sha256"
mkdir -p "$OUT/LICENCES"
cp -R "$APP" "$OUT/pkprobe"
cp "$VPK" "$OUT/PKForge.vpk"
# Appris par une console : ces deux fichiers, facultatifs, raccourcissent les premiers lancements.
appris="$ROOT/build/vita/appris"
if [ -f "$appris/shaders.bin" ]; then cp "$appris/shaders.bin" "$OUT/pkprobe/"
else log "ATTENTION : pas de build/vita/appris/shaders.bin, premier lancement plus long"; fi
# L'app refuse la liste d'un autre build (première ligne : la clé de l'AOT).
if [ "$(head -1 "$appris/chauffe.txt" 2>/dev/null || true)" = "$(cat "$ROOT/build/vita/aot/.stamp")" ]; then cp "$appris/chauffe.txt" "$OUT/pkprobe/"
else log "ATTENTION : build/vita/appris/chauffe.txt absent ou d'un autre build, premier lancement plus long (en prendre un sur la console)"; fi

log "licences"
PKF="$ROOT/external/PKForge"
cp "$ROOT/LICENSE" "$OUT/LICENCES/GPL-3.0.txt"
cp "$ROOT/docs/v1/LICENCES.md" "$OUT/LICENCES/LISEZ-MOI.md" 2>/dev/null || log "ATTENTION : docs/v1/LICENCES.md absent"
cp "$PKF/external/PKHeX-Plugins/LICENSE" "$OUT/LICENCES/PKHeX-Plugins.txt"
cp "$PKF/src/PKForge.Domain/Resources/ATTRIBUTION.md" "$OUT/LICENCES/PKForge-donnees.md"
for d in UI GameArt Showdown; do cp "$PKF/src/PKForge.App/Resources/$d/ATTRIBUTION.md" "$OUT/LICENCES/PKForge-$d.md"; done
cp "$PKF/src/PKForge.App/Resources/Fonts/NDS12-license.txt" "$OUT/LICENCES/"
cp "$ROOT/external/packs/android-arm/LICENSE.TXT" "$OUT/LICENCES/dotnet.txt"
cp "$ROOT/external/packs/android-arm/THIRD-PARTY-NOTICES.TXT" "$OUT/LICENCES/dotnet-tiers.txt"
cp "$ROOT/external/skia/LICENSE" "$OUT/LICENCES/Skia.txt"

python3 -I - "$OUT" "$VERSION ($COMMIT)" "$PUBLIC" <<'PY'
import pathlib, sys, zipfile
sortie, version, public = pathlib.Path(sys.argv[1]), sys.argv[2], sys.argv[3] == "1"
app = sortie / "pkprobe"
PILOTE = ["libgpu_es4_ext", "libIMGEGL", "libGLESv1_CM", "libGLESv2", "libpvrPSP2_WSEGL"]
FACULTATIFS = {"cris.pak", "pmd.pak"}
# Réécrits par l'app, ou faits pour être changés à la main : leur taille ne dit rien.
LIBRES = {"app.txt", "shaders.bin", "chauffe.txt"}
pilote = [f"module/{m}.suprx" for m in PILOTE]
if public:
    for nom in [*pilote, *FACULTATIFS]: (app / nom).unlink(missing_ok=True)
    (app / "module").mkdir(exist_ok=True)
(app / "version.txt").write_text(version + "\n")

noms = {p.relative_to(app).as_posix() for p in app.rglob("*") if p.is_file()}
attendus = {"app.txt", "lib.txt", "assets.pak", "PkForgeApp.dll", "PkForgeApp.preload", "PKForge.Engine.dll",
            "PKForge.Domain.dll", "PKForge.Chrome.dll", "PKForge.Infrastructure.dll", "PKHeX.Core.dll",
            "PKHeX.Core.AutoMod.dll", "lib/System.Private.CoreLib.dll", "fonts/NDS12.ttf",
            "sounds/gym-badge.m4a", "sounds/evolution.m4a"}
attendus |= {"lib/" + l for l in (app / "lib.txt").read_text().split()}
if not public: attendus |= {*pilote, *FACULTATIFS}
if manque := sorted(attendus - noms): sys.exit(f"ERREUR : absents du paquet : {', '.join(manque)}")
if intrus := [n for n in sorted(noms) if n.startswith(("saves/", "data/", "cache/")) or n.endswith((".sav", ".srm", ".log"))]:
    sys.exit(f"ERREUR : ne doivent pas partir : {', '.join(intrus)}")
reglages = (app / "app.txt").read_text()
if reglages.split() != "PKPROBE_AOT=1 PKPROBE_GPU=1 PKPROBE_CPU_MHZ=444 PkForgeApp.dll --accueil --jouer".split():
    sys.exit(f"ERREUR : app.txt n'est pas celui d'un joueur : {reglages}")

lignes = [version]
for n in sorted(noms - {"version.txt"} - {"shaders.bin", "chauffe.txt"}):
    taille = "-" if n in LIBRES else (app / n).stat().st_size
    lignes.append(f"{taille} {'?' if n in FACULTATIFS else ''}{n}")
if public: lignes += [f"- !{n}" for n in pilote]
with zipfile.ZipFile(sortie / "PKForge.vpk", "a", zipfile.ZIP_DEFLATED) as vpk:
    dedans = set(vpk.namelist())
    voulus = {"eboot.bin", "sce_sys/param.sfo", "sce_sys/icon0.png", "sce_sys/livearea/contents/template.xml"}
    if voulus - dedans: sys.exit(f"ERREUR : absents du .vpk : {', '.join(sorted(voulus - dedans))}")
    if "fichiers.txt" in dedans: sys.exit("ERREUR : le .vpk a déjà une liste, refais-le avec tools/build-host.sh")
    vpk.writestr("fichiers.txt", "\n".join(lignes) + "\n")
print(f"[build-release] {len(noms)} fichiers, {sum((app / n).stat().st_size for n in noms) / 1e6:.0f} Mo dans pkprobe/")
PY

(cd "$ROOT/build/release" && python3 -I -m zipfile -c "$NOM.zip" "$NOM")
( cd "$ROOT/build/release" && if command -v sha256sum > /dev/null; then sha256sum "$NOM.zip"; else shasum -a 256 "$NOM.zip"; fi ) > "$OUT.zip.sha256"
log "$(ls -l "$OUT.zip" | awk '{printf "%.0f Mo", $5 / 1e6}') : ${OUT#"$ROOT"/}.zip"
log "commit $COMMIT, rien n'est publié"
