#!/usr/bin/env bash
# U2 : table statique des fonctions GLES2 exportées par le stub de PVR_PSP2
# (base et extensions OES/EXT/IMG), pour host/gpu.c. L'eglGetProcAddress
# d'IMGEGL (EGL 1.4) ne rend pas toutes ces fonctions (love-vita, patch 03),
# et Ganesh refuse le contexte s'il manque une fonction d'une extension
# annoncée (run 14). Usage : gen-gl-table.sh <stub.a> <sortie.c> <nm>
set -euo pipefail
STUB="$1"; OUT="$2"; NM="${3:-nm}"
names=$("$NM" "$STUB" | awk '$2 ~ /^[TW]$/ && $3 ~ /^gl[A-Z]/ {print $3}' | sort -u)
[ -n "$names" ] || { echo "ERREUR : aucune fonction gl* dans $STUB" >&2; exit 1; }
{
  echo "// Généré par tools/gen-gl-table.sh depuis $(basename "$STUB"). Ne pas éditer."
  echo "// Les prototypes réels importent peu : on ne prend que les adresses."
  echo "#include <stddef.h>"
  echo "#include \"gpu.h\""
  for n in $names; do echo "extern void $n (void);"; done
  echo "const GpuGlEntry probe_gl_table[] = {"
  for n in $names; do echo "	{ \"$n\", (void *) $n },"; done
  echo "	{ NULL, NULL }"
  echo "};"
} > "$OUT"
echo "[gen-gl-table] $(echo "$names" | wc -l | tr -d ' ') fonctions -> $(basename "$OUT")"
