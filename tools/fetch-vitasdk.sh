#!/usr/bin/env bash
# Récupère VitaSDK depuis l'image Docker officielle vitasdk/vitasdk (amd64),
# sans Docker : on tire les couches via l'API du registre et on n'extrait que
# usr/local/vitasdk. Sert aux machines sans VitaSDK installé (CI, cloud).
# Sur une machine où $VITASDK existe déjà, inutile.
#
# Image épinglée par digest (canal VitaSDK 2026.08, image du 2026-12-17).
# Changer de digest = entrée dans docs/DECISIONS.md.
set -euo pipefail

IMAGE=vitasdk/vitasdk
DIGEST=${VITASDK_IMAGE_DIGEST:-sha256:8bb36fa8f0d5a781224ec17df7cbdc29e236f1ecb9aef2d9a73f3d2073be70c3}
DEST=${1:-${VITASDK:-$HOME/vitasdk}}

if [[ -x "$DEST/bin/arm-vita-eabi-gcc" ]]; then
  echo "== VitaSDK déjà présent dans $DEST"; "$DEST/bin/arm-vita-eabi-gcc" --version | head -1; exit 0
fi

work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
token() {
  curl -fsS "https://auth.docker.io/token?service=registry.docker.io&scope=repository:$IMAGE:pull" |
    python3 -I -c 'import json,sys;print(json.load(sys.stdin)["token"])'
}
reg() { curl -fsSL -H "Authorization: Bearer $(token)" "$@"; }

echo "== manifeste $IMAGE@$DIGEST"
reg -H "Accept: application/vnd.oci.image.manifest.v1+json" \
  "https://registry-1.docker.io/v2/$IMAGE/manifests/$DIGEST" > "$work/manifest.json"
mapfile -t layers < <(python3 -I -c 'import json,sys;[print(l["digest"]) for l in json.load(open(sys.argv[1]))["layers"]]' "$work/manifest.json")

mkdir -p "$work/root"
for l in "${layers[@]}"; do
  echo "== couche $l"
  reg "https://registry-1.docker.io/v2/$IMAGE/blobs/$l" -o "$work/layer.tgz"
  echo "${l#sha256:}  $work/layer.tgz" | sha256sum -c --quiet
  # Seul usr/local/vitasdk nous intéresse ; une couche sans ce chemin est ignorée.
  tar -xzf "$work/layer.tgz" -C "$work/root" --wildcards 'usr/local/vitasdk*' 2>/dev/null || true
  rm -f "$work/layer.tgz"
done

[[ -x "$work/root/usr/local/vitasdk/bin/arm-vita-eabi-gcc" ]] || { echo "ERREUR : pas de toolchain dans l'image" >&2; exit 1; }
# Fichiers "whiteout" OCI : suppressions d'une couche à l'autre.
find "$work/root/usr/local/vitasdk" -name '.wh.*' -print0 | while IFS= read -r -d '' wh; do
  rm -rf "$(dirname "$wh")/$(basename "$wh" | sed 's/^\.wh\.//')" "$wh"
done
mkdir -p "$(dirname "$DEST")"
mv "$work/root/usr/local/vitasdk" "$DEST"
echo "== VitaSDK installé dans $DEST (export VITASDK=$DEST ; PATH=\$VITASDK/bin:\$PATH)"
"$DEST/bin/arm-vita-eabi-gcc" --version | head -1
