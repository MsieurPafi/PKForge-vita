#!/usr/bin/env bash
# miniaudio et stb_vorbis dans external/miniaudio, pour décoder les sons de
# PKForge (host/son.c, D45). Pris dans l'archive figée de pyminiaudio 1.73 sur
# PyPI, vérifiée par empreinte. miniaudio : domaine public ou MIT-0, comme
# stb_vorbis (voir la fin de chaque fichier).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="$ROOT/external/miniaudio"
NOM=miniaudio-1.73
URL=https://files.pythonhosted.org/packages/1b/8b/2da6a5df7be82ff56810bd90fb79ef3574b2ffd121caa168d3cba4498f9d/$NOM.tar.gz
SHA=6652da7e60fabde24d4f3b56c062d4be5f3bfb626818c5a2877f2c782d6e2c4f
log() { printf '[fetch-miniaudio] %s\n' "$*"; }
sha256() { if command -v sha256sum > /dev/null; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }

if [ -f "$DEST/.source" ] && [ "$(cat "$DEST/.source")" = "$SHA" ]; then log "external/miniaudio prêt"; exit 0; fi
rm -rf "$DEST"
mkdir -p "$DEST"
log "téléchargement de $NOM"
curl -fsSL -o "$DEST/src.tar.gz" "$URL"
got=$(sha256 "$DEST/src.tar.gz")
[ "$got" = "$SHA" ] || { echo "ERREUR : empreinte de $NOM = $got, attendu $SHA" >&2; exit 1; }
tar xzf "$DEST/src.tar.gz" -C "$DEST" --strip-components=2 "$NOM/miniaudio/miniaudio.h" "$NOM/miniaudio/stb_vorbis.c"
rm "$DEST/src.tar.gz"
echo "$SHA" > "$DEST/.source"
log "external/miniaudio prêt ($NOM)"
