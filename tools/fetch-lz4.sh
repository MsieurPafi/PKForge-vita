#!/usr/bin/env bash
# LZ4 v1.10.0 (licence BSD) dans external/lz4, chaque fichier vérifié par
# empreinte. Sert à compresser les .dll envoyées à la console
# (tools/pack-dll.sh) et à les décompresser dans l'hôte (host/dllpack.c). D28.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="$ROOT/external/lz4"
URL=https://raw.githubusercontent.com/lz4/lz4/v1.10.0/lib
FILES="lz4.c:9396f7de527bc8435de9c7569fb7998e56545a84b4f3c2d808c0235c01774539
lz4.h:26b82efc53d1570f3b54eef02e9c4764c1ad374ff03cac04e2ced5ea4d4c552f
lz4hc.c:126cafafdb91767e6e55238298a910903851b35b2cee27ce80ae2280469ee232
lz4hc.h:e43824e8a9ba16f54100c4ccbccfa5782a858ca9ab83c48aac303fea3e76e21e
LICENSE:8b58c446121a109ccf32edc094bba3010a3d85e4ee3702950db55e4d3e87736c"
log() { printf '[fetch-lz4] %s\n' "$*"; }
sha256() { if command -v sha256sum > /dev/null; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }

mkdir -p "$DEST"
for pair in $FILES; do
  f=${pair%%:*}; want=${pair#*:}
  if [ -f "$DEST/$f" ] && [ "$(sha256 "$DEST/$f")" = "$want" ]; then continue; fi
  log "téléchargement de $f"
  curl -fsSL -o "$DEST/$f.tmp" "$URL/$f"
  got=$(sha256 "$DEST/$f.tmp")
  [ "$got" = "$want" ] || { echo "ERREUR : empreinte de $f = $got, attendu $want (fichier laissé dans external/lz4/$f.tmp)" >&2; exit 1; }
  mv "$DEST/$f.tmp" "$DEST/$f"
done
log "external/lz4 prêt (v1.10.0)"
