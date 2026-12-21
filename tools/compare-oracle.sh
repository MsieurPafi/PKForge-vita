#!/usr/bin/env bash
# Compare deux logs de PkProbe (Mono et l'oracle CoreCLR) : mêmes Pokémon
# (emplacement, espèce, niveau, PID, OT), mêmes verdicts de légalité, mêmes
# résultats de round-trip et de PKForge. Les temps, horodatages et chemins de
# sortie (« -> saves/emerald.out.sav ») sont ignorés.
#
# Usage : tools/compare-oracle.sh <log mono> <log coreclr>
set -euo pipefail
[ $# -eq 2 ] || { echo "usage : $0 <log mono> <log coreclr>" >&2; exit 2; }

norm() {
  # Retire l'horodatage « [   123.4] », les durées et la ligne de mémoire.
  sed -E 's/^\[ *[0-9.]+\] //; s/ en [0-9.]+ ms//g; s/detectee en [0-9.]+ ms//; s/ -> [^ ]+$//' "$1" \
    | grep -E '^ *(equipe|boite 1|legalite (equipe|boite)|save :|round-trip|edition|PKForge :|G3|G5|boite G4)' \
    | grep -v '^legalite :' || true
}

a=$(mktemp); b=$(mktemp); trap 'rm -f "$a" "$b"' EXIT
norm "$1" > "$a"; norm "$2" > "$b"
printf '[compare-oracle] %s lignes (mono), %s lignes (coreclr)\n' "$(wc -l < "$a" | tr -d ' ')" "$(wc -l < "$b" | tr -d ' ')"
[ -s "$a" ] || { echo "[compare-oracle] ECHEC : rien a comparer dans $1" >&2; exit 1; }
if diff -u "$b" "$a"; then
  echo "[compare-oracle] IDENTIQUE"
else
  echo "[compare-oracle] DIFFERENT (voir ci-dessus, - = coreclr, + = mono)" >&2
  exit 1
fi
