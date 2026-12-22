#!/usr/bin/env bash
# Compresse sur place les .dll d'un dossier (format de host/dllpack.h), pour
# que la console lise moins d'octets au démarrage (D28). Un fichier déjà
# compressé est laissé tel quel. Le nom ne change pas : seul l'hôte lit ces
# fichiers, et il reconnaît le format à son en-tête.
#
# Usage : tools/pack-dll.sh <dossier...>   (.dll du dossier, sans récursion)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
[ $# -gt 0 ] || { echo "usage : tools/pack-dll.sh <dossier...>" >&2; exit 1; }
"$ROOT/tools/fetch-lz4.sh"
BIN="$ROOT/build/tools/dllpack"
mkdir -p "$ROOT/build/tools"
cc -O2 -Wall -I"$ROOT/external/lz4" -I"$ROOT/host" -o "$BIN" \
  "$ROOT/tools/dllpack.c" "$ROOT/host/dllpack.c" "$ROOT/host/lz4_fast.c" "$ROOT/external/lz4/lz4.c" "$ROOT/external/lz4/lz4hc.c"
for d in "$@"; do
  find "$d" -maxdepth 1 -name '*.dll' -print0 | xargs -0 -n 8 -P "$(getconf _NPROCESSORS_ONLN)" "$BIN"
  printf '[pack-dll] %s : %s de .dll\n' "${d#$ROOT/}" "$(du -ch "$d"/*.dll | tail -1 | cut -f1)"
done
