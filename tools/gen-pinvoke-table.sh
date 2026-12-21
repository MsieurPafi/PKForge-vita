#!/usr/bin/env bash
# Génère la table de résolution P/Invoke statique (D4 : pas de dlopen).
# Lit les symboles SystemNative_* exportés par libSystem.Native.a et écrit
# un fichier C qui associe chaque nom à son adresse.
#
# Usage : tools/gen-pinvoke-table.sh <libSystem.Native.a> <sortie.c> [nm] [autres .a...]
# Les .a supplémentaires (ex. libSystem.Native-stubs.a sur la Vita) sont lus aussi.
set -euo pipefail
LIB="$1"; OUT="$2"; NM="${3:-nm}"
shift $(( $# < 3 ? $# : 3 ))
syms="$(for l in "$LIB" "$@"; do "$NM" -g --defined-only "$l"; done | awk '$2=="T"{print $3}' | sed 's/^_//' | grep '^SystemNative_' | sort -u)"
count="$(printf '%s\n' "$syms" | grep -c .)"
{
  echo "// Généré par tools/gen-pinvoke-table.sh depuis $(basename "$LIB"). Ne pas éditer."
  echo "#include \"pinvoke.h\""
  printf '%s\n' "$syms" | sed 's/.*/extern void &(void);/'
  echo "const PinvokeEntry probe_system_native_table[] = {"
  printf '%s\n' "$syms" | sed 's/.*/\t{ "&", (void *) \&& },/'
  printf "\t{ 0, 0 }\n"
  echo "};"
} > "$OUT"
echo "[gen-pinvoke-table] $count entrées SystemNative_* -> $OUT"
