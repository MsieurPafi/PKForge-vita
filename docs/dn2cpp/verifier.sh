#!/usr/bin/env bash
# Compare le log console de PkProbe dn2cpp avec l'oracle CoreCLR.
# Usage : docs/dn2cpp/verifier.sh <dossier récupéré de ux0:data/pkdn> <oracle/log.txt> [<log emerald de référence>]
set -euo pipefail
DIR="${1:?dossier}"; ORACLE="${2:?oracle}"; REF="${3:-}"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
partie() { awk -v p="=== $2" '/^=== /{ok=($0==p);next} ok&&!/^GC : /&&!/^\[hote\]/' "$1"; }
RC=0
partie "$DIR/log.txt" etude.sav > "$TMP/a"; partie "$ORACLE" etude.sav > "$TMP/b"
"$ROOT/tools/compare-oracle.sh" "$TMP/a" "$TMP/b" || RC=1
if diff <(partie "$DIR/log.txt" formats) <(partie "$ORACLE" formats); then echo "formats : IDENTIQUE"; else echo "formats : DIFFERENT"; RC=1; fi
O="$(dirname "$ORACLE")"
for f in etude.out.sav etude.edit.out.sav; do cmp "$DIR/$f" "$O/$f" && echo "$f : identique à CoreCLR" || RC=1; done
if [ -n "$REF" ]; then
  partie "$DIR/log.txt" emerald.sav > "$TMP/a"; "$ROOT/tools/compare-oracle.sh" "$TMP/a" "$REF" || RC=1
fi
grep -E '^\[hote\]|^GC : |PKDN|a froid|Open' "$DIR/log.txt" || true
exit $RC
