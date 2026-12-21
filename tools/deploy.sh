#!/usr/bin/env bash
# Envoie l'hôte et ses assemblies sur la Vita par vitacompanion, puis lance
# l'app. L'app PKFP00001 doit déjà être installée (VPK promu une fois) :
# on remplace seulement son eboot.bin.
#
#   build/vita/host/eboot.bin -> ux0:app/PKFP00001/eboot.bin (ancien sauvegardé)
#   build/vita/app/*          -> ux0:data/pkprobe/ (lib/, apps, app.txt, données des apps)
#
# Rien d'autre n'est écrit ni supprimé sur la console.
#
# Usage : tools/deploy.sh [--no-launch] [--no-lib] [--save <fichier>]
#   --no-lib : n'envoie pas lib/ (172 fichiers, ~23 Mo) s'il est déjà à jour.
#   --save   : copie une save (jamais déplacée ni modifiée) vers
#              ux0:data/pkprobe/saves/emerald.sav. Si ce fichier existe déjà sur la
#              console, il n'est jamais écrasé : identique, on passe ; différent, erreur.
# Variables : VITA_IP (10.0.0.140 par défaut), VITA_FTP_PORT (1337),
#             VITA_CMD_PORT (1338).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IP="${VITA_IP:-10.0.0.140}"
FTP="ftp://$IP:${VITA_FTP_PORT:-1337}"
CMD_PORT="${VITA_CMD_PORT:-1338}"
EBOOT="$ROOT/build/vita/host/eboot.bin"
APPDIR="$ROOT/build/vita/app"
BACKUP="$ROOT/build/vita/deploy-backup"
LAUNCH=1; LIB=1; SAVE=""
while [ $# -gt 0 ]; do
  case "$1" in
    --no-launch) LAUNCH=0 ;;
    --no-lib) LIB=0 ;;
    --save) SAVE="${2:?--save demande un fichier}"; shift ;;
    *) echo "ERREUR : option inconnue $1" >&2; exit 1 ;;
  esac
  shift
done
[ -z "$SAVE" ] || [ -f "$SAVE" ] || { echo "ERREUR : save introuvable : $SAVE" >&2; exit 1; }

log() { printf '[deploy] %s\n' "$*"; }
[ -f "$EBOOT" ] && [ -d "$APPDIR/lib" ] || { echo "ERREUR : lance d'abord tools/build-host.sh" >&2; exit 1; }

put() { curl -sS --ftp-create-dirs -T "$1" "$FTP/$2"; }

log "sauvegarde de l'eboot de la console dans ${BACKUP#$ROOT/}/"
mkdir -p "$BACKUP"
curl -sS "$FTP/ux0:/app/PKFP00001/eboot.bin" -o "$BACKUP/eboot.$(date +%Y%m%d-%H%M%S).bin"

log "eboot.bin (sha256 $( (shasum -a 256 "$EBOOT" 2>/dev/null || sha256sum "$EBOOT") | cut -c1-16)…)"
put "$EBOOT" "ux0:/app/PKFP00001/eboot.bin"

for f in "$APPDIR"/*; do
  [ -f "$f" ] || continue
  log "data/pkprobe/$(basename "$f")"
  put "$f" "ux0:/data/pkprobe/$(basename "$f")"
done
# Sous-dossiers de données des apps (fonts/, ui/… de managed/<App>/appdata.txt), lib/ à part.
for d in "$APPDIR"/*/; do
  name="$(basename "$d")"
  [ "$name" = lib ] && continue
  find "$d" -type f | while read -r f; do
    rel="${f#$APPDIR/}"
    log "data/pkprobe/$rel"
    put "$f" "ux0:/data/pkprobe/$rel"
  done
done
if [ -n "$SAVE" ]; then
  # Règle 9 : jamais par-dessus une save.
  remote="ux0:/data/pkprobe/saves/emerald.sav"
  tmp="$(mktemp)"
  if curl -sSf "$FTP/$remote" -o "$tmp" 2>/dev/null; then
    if cmp -s "$tmp" "$SAVE"; then
      log "saves/emerald.sav : déjà sur la console, identique"
    else
      rm -f "$tmp"
      echo "ERREUR : $remote existe déjà et diffère de $SAVE : rien n'est écrasé" >&2
      exit 1
    fi
  else
    log "saves/emerald.sav <- $(basename "$SAVE") ($(wc -c < "$SAVE" | tr -d ' ') octets)"
    put "$SAVE" "$remote"
  fi
  rm -f "$tmp"
fi
if [ "$LIB" = 1 ]; then
  n=0
  for f in "$APPDIR"/lib/*.dll; do
    put "$f" "ux0:/data/pkprobe/lib/$(basename "$f")"
    n=$((n + 1))
  done
  log "lib/ : $n assemblies envoyées"
fi

if [ "$LAUNCH" = 1 ]; then
  log "launch PKFP00001"
  printf 'launch PKFP00001\n' | nc -w 3 "$IP" "$CMD_PORT" || log "ATTENTION : port de commande $CMD_PORT injoignable"
fi
log "terminé"
