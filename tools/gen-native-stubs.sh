#!/usr/bin/env bash
# Stubs bruyants pour les points d'entrée de System.Native que la Vita ne
# compile pas (réseau, hors périmètre : CLAUDE.md, règle 8).
#
# Compare la liste officielle (entrypoints.c) aux symboles définis par la
# bibliothèque réelle, et écrit un stub pour chaque manquant. Un stub met
# errno à ENOSYS, renvoie -1 et logue une fois son nom (règle 6).
#
# Usage : tools/gen-native-stubs.sh <entrypoints.c> <libSystem.Native.a> <sortie.c> [nm]
set -euo pipefail
EP="$1"; LIB="$2"; OUT="$3"; NM="${4:-nm}"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
grep -o 'DllImportEntry(SystemNative_[A-Za-z0-9_]*)' "$EP" \
  | sed 's/DllImportEntry(//; s/)//' | sort -u > "$tmp/ep"
"$NM" -g --defined-only "$LIB" | awk '$2=="T"{print $3}' | sort -u > "$tmp/def"
comm -23 "$tmp/ep" "$tmp/def" > "$tmp/missing"
count="$(grep -c . "$tmp/missing" || true)"
{
  echo "// Généré par tools/gen-native-stubs.sh. Ne pas éditer."
  echo "// $count points d'entrée de System.Native sans implémentation Vita."
  echo "#include <errno.h>"
  echo "#include <stdint.h>"
  echo "extern void vita_shim_log_once(int *flag, const char *fmt, ...);"
  echo "#define VITA_NATIVE_STUB(name) \\"
  echo "  intptr_t name(void); \\"
  echo "  intptr_t name(void) { \\"
  echo "    static int logged; \\"
  echo "    vita_shim_log_once(&logged, #name \" : non implémenté sur la Vita, ENOSYS\"); \\"
  echo "    errno = ENOSYS; return -1; }"
  sed 's/.*/VITA_NATIVE_STUB(&)/' "$tmp/missing"
} > "$OUT"
echo "[gen-native-stubs] $count stubs -> $OUT"
