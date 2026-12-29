#!/usr/bin/env bash
# Les cris de PokeAPI/cries, regroupés dans external/cris/cris.pak pour la
# Vita, qui n'a pas de réseau (D45) : « legacy » pour les saves des générations
# 1 à 5, « latest » pour les autres et le Poképark (environ 29 Mo). Ce sont les
# fichiers que PKForge télécharge lui-même, à la même adresse (PokemonCries.cs).
# Les sons sont à The Pokémon Company : ils ne vont ni dans git ni dans une release.
#
# Relancer le script ne télécharge que ce qui manque.
# CRIS_URL : une autre source, pour les essais.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="$ROOT/external/cris"
URL="${CRIS_URL:-https://raw.githubusercontent.com/PokeAPI/cries/main/cries/pokemon}"
log() { printf '[fetch-cris] %s\n' "$*"; }
# Une centaine de ces « .ogg » sont en fait des MP3 ou des WAV : host/son.c regarde
# le contenu, pas le nom. Une page d'erreur ou un fichier vide, eux, sont refusés.
est_un_son() {
  [ -f "$1" ] || return 1
  case "$(od -An -tx1 -N4 "$1" | tr -d ' \n')" in
    4f676753|52494646|494433*|ff[ef]*) return 0 ;; # OggS, RIFF, ID3, trame MPEG
    *) return 1 ;;
  esac
}

# Comme PokemonCries.All : les espèces, puis les formes.
ids="$({ seq 1 649; seq 10001 10024; } | sed 's,^,legacy/,') $({ seq 1 1025; seq 10001 10326; } | sed 's,^,latest/,')"
mkdir -p "$DEST/ogg/legacy" "$DEST/ogg/latest"
config="$DEST/telechargements.txt"
: > "$config"
n=0
for id in $ids; do
  f="$DEST/ogg/$id.ogg"
  est_un_son "$f" && continue
  rm -f "$f"
  printf 'url = "%s/%s.ogg"\noutput = "%s"\n' "$URL" "$id" "$f" >> "$config"
  n=$((n + 1))
done
if [ "$n" -gt 0 ]; then
  log "$n cris à télécharger"
  # Un échec n'arrête pas les autres : le compte est vérifié juste après.
  curl -fsSL --retry 3 --parallel --parallel-max 8 -K "$config" || log "ATTENTION : curl signale des échecs"
fi
rm -f "$config"

manquants=
for id in $ids; do est_un_son "$DEST/ogg/$id.ogg" || manquants="$manquants $id"; done
[ -z "$manquants" ] || { echo "ERREUR : cris absents ou illisibles :$manquants" >&2; exit 1; }
python3 "$ROOT/tools/pack-assets.py" "$DEST/ogg" "$DEST/cris.pak"
log "external/cris/cris.pak prêt"
