#!/usr/bin/env bash
# U2 : PVR_PSP2 (GrapheneCt), le pilote OpenGL ES 2 de la puce SGX de la Vita,
# dans external/pvr. Même source que love-vita : release v3.9 vérifiée par
# empreinte (modules .suprx et stubs vitasdk), en-têtes pris dans le dépôt au
# tag v3.9. Rien n'est installé dans $VITASDK (D24).
#
#   external/pvr/module/   les 5 modules chargés par l'hôte (app0:module/)
#   external/pvr/lib/      liblib*_stub_weak.a (convention vitasdk)
#   external/pvr/include/  EGL, GLES2, KHR, gpu_es4
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="$ROOT/external/pvr"
TAG=v3.9
TAG_COMMIT=bb441056082bc7d51085c98b8c99e74d9c94de4f
REL=https://github.com/GrapheneCt/PVR_PSP2/releases/download/$TAG
REL_SHA=ed69be89f21c4894e8009a8c3567c89b1778c8db0beb3c2f4ea134adab4c494f
STUBS_SHA=7ee2498b58cb97871fcb0e3e134ce1045acf2c22ce4873b1844a391b5da4fe47
MODULES="libgpu_es4_ext.suprx libIMGEGL.suprx libGLESv1_CM.suprx libGLESv2.suprx libpvrPSP2_WSEGL.suprx"
log() { printf '[fetch-pvr] %s\n' "$*"; }

if [ -f "$DEST/.done-$TAG" ]; then
  log "déjà là : ${DEST#$ROOT/} ($TAG)"
  exit 0
fi

sha256() { if command -v sha256sum >/dev/null; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
for pair in "PSVita_Release.zip:$REL_SHA" "vitasdk_stubs.zip:$STUBS_SHA"; do
  f=${pair%%:*}; want=${pair#*:}
  log "téléchargement de $f ($TAG)"
  curl -fsSL -o "$TMP/$f" "$REL/$f"
  got=$(sha256 "$TMP/$f")
  [ "$got" = "$want" ] || { echo "ERREUR : empreinte de $f = $got, attendu $want" >&2; exit 1; }
done

rm -rf "$DEST"
mkdir -p "$DEST/module" "$DEST/lib"
(cd "$TMP" && unzip -q PSVita_Release.zip -d rel && unzip -q vitasdk_stubs.zip -d stubs)
for m in $MODULES; do cp "$TMP/rel/$m" "$DEST/module/"; done
find "$TMP/stubs" -name 'liblib*_stub_weak.a' -exec cp {} "$DEST/lib/" \;

log "en-têtes : dépôt au tag $TAG"
git -c advice.detachedHead=false clone -q --depth 1 --branch "$TAG" https://github.com/GrapheneCt/PVR_PSP2.git "$TMP/src"
got=$(git -C "$TMP/src" rev-parse HEAD)
[ "$got" = "$TAG_COMMIT" ] || { echo "ERREUR : $TAG = $got, attendu $TAG_COMMIT" >&2; exit 1; }
mkdir -p "$DEST/include"
cp -R "$TMP/src/include/EGL" "$TMP/src/include/GLES2" "$TMP/src/include/KHR" "$TMP/src/include/gpu_es4" "$DEST/include/"

touch "$DEST/.done-$TAG"
log "prêt : $(ls "$DEST/module" | wc -l | tr -d ' ') modules, $(ls "$DEST/lib" | wc -l | tr -d ' ') stubs, en-têtes dans ${DEST#$ROOT/}/include"
