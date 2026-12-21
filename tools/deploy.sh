#!/usr/bin/env bash
# Envoie l'hôte et ses assemblies sur la Vita par vitacompanion, puis lance
# l'app. L'app PKFP00001 doit déjà être installée (VPK promu une fois) :
# on remplace seulement son eboot.bin.
#
#   build/vita/host/eboot.bin -> ux0:app/PKFP00001/eboot.bin (ancien sauvegardé)
#   build/vita/app/*          -> ux0:data/pkprobe/ (lib/, apps, app.txt)
#
# Rien d'autre n'est écrit ni supprimé sur la console.
#
# Usage : tools/deploy.sh [--no-launch] [--no-lib]
#   --no-lib : n'envoie pas lib/ (172 fichiers, ~23 Mo) s'il est déjà à jour.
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
LAUNCH=1; LIB=1
for a in "$@"; do
  case "$a" in
    --no-launch) LAUNCH=0 ;;
    --no-lib) LIB=0 ;;
    *) echo "ERREUR : option inconnue $a" >&2; exit 1 ;;
  esac
done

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
