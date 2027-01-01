#!/usr/bin/env bash
# Épreuve 2 de l'examen, côté Mono : la même liste d'actions, sous le Mono de la v1 (sans AOT ni écran), dans une app
# à part (PKMX00001, ux0:data/pkmonox/). L'app v1 (PKFP00001) et ses données ne sont ni lues ni touchées.
# Reprend les copies de saves et les résultats d'un paquet pkdnappN déjà passé. Une connexion FTP à la fois.
# Usage, depuis le dossier du paquet : VITA_IP=<adresse> ./console-mono.sh <dossier pkdnappN> [--sans-installer]
set -euo pipefail
cd "$(dirname "$0")"
log() { printf '[mono] %s\n' "$*"; }
R="${1:?dossier pkdnappN}"; IP="${VITA_IP:?adresse de la Vita}"; FTP="ftp://$IP:${VITA_FTP_PORT:-1337}"; D=ux0:/data/pkmonox
[ -s "$R/net/sortie/journal.txt" ] || { log "ECHEC : pas de résultats dans $R/net/sortie"; exit 2; }
(shasum -a 256 -c SHA256 2>/dev/null || sha256sum -c SHA256) > /dev/null || { log "ECHEC : paquet abîmé"; exit 1; }
commande() { printf '%s\n' "$1" | nc -w "${2:-5}" "$IP" "${VITA_CMD_PORT:-1338}"; }
# Une seule connexion pour tout un dossier : curl les enchaîne.
envoyer() { local a=(); while read -r f; do a+=(-T "$1/$f" "$FTP/$2/$f"); done < <(cd "$1" && find . -type f | sed 's#^\./##' | sort); log "envoi de $1 (${#a[@]} arguments)"; curl -sS --ftp-create-dirs "${a[@]}"; }
if [ "${2:-}" != --sans-installer ]; then
  envoyer paquet ux0:/data/pkmonox-pkg; log promote; commande "promote ux0:data/pkmonox-pkg" 90
  envoyer app "$D"
fi
vieux=(-Q "*DELE $D/log.txt" -Q "*DELE $D/examen/sortie/journal.txt")
for s in "$R"/saves/*; do vieux+=(-Q "*DELE $D/examen/sortie/$(basename "$s").out.sav"); done
curl -sS "$FTP/" "${vieux[@]}" -o /dev/null 2>/dev/null || true
envoyer "$R/saves" "$D/examen/saves"
rm -rf vita; mkdir -p vita/sortie
log "launch PKMX00001 : écran noir, l'app se ferme seule"; commande "launch PKMX00001"
for _ in $(seq 90); do
  sleep 20
  curl -sSf "$FTP/$D/log.txt" -o vita/log.txt 2>/dev/null || continue
  if grep -q 'fin : code' vita/log.txt; then break; fi
done
sleep 3
for f in $(ls "$R/net/sortie"); do curl -sSf "$FTP/$D/examen/sortie/$f" -o "vita/sortie/$f" || log "$f absent"; done
tail -8 vita/log.txt
rc=0
for ref in net/sortie vita/sortie; do
  [ -s "$R/$ref/journal.txt" ] || { log "$ref absent du paquet dn2cpp"; rc=1; continue; }
  diff "$R/$ref/journal.txt" vita/sortie/journal.txt > "ecarts-${ref%%/*}.txt" && diff -r "$R/$ref" vita/sortie > /dev/null \
    && log "Mono et $ref de $(basename "$R") : IDENTIQUES" || { log "Mono et $ref : DIFFERENTS"; rc=1; }
done
exit $rc
