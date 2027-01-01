#!/usr/bin/env bash
# Épreuve 2 de l'examen sur la Vita : les mêmes actions sur des copies des saves, sous .NET sur cette machine et dans
# l'app dn2cpp (PKDN00002) sur la console, puis comparaison octet par octet.
# N'écrit que dans ux0:data/pkdnapp-pkg/ et ux0:data/pkdnapp/. Les originaux sont seulement lus. Une connexion FTP à la fois.
# Usage, depuis le dossier du paquet :
#   ./console.sh --preparer <save>…                 copies dans saves/ puis épreuve sous .NET, rien n'est envoyé
#   VITA_IP=<adresse> ./console.sh --console [--sans-installer]
set -euo pipefail
cd "$(dirname "$0")"
log() { printf '[examen] %s\n' "$*"; }
sha() { (shasum -a 256 "$@" 2>/dev/null || sha256sum "$@") | cut -c1-64; }
case "${1:-}" in
--preparer)
  shift; [ $# -gt 0 ] || { log "ECHEC : aucune save"; exit 2; }
  rm -rf saves net; mkdir -p saves net
  for s in "$@"; do
    n="$(basename "$(dirname "$s")")-$(basename "$s")"; n="$(printf %s "$n" | tr -c 'A-Za-z0-9._-' _)"
    [ ! -e "saves/$n" ] || { log "ECHEC : deux saves nommées $n"; exit 2; }
    cp "$s" "saves/$n"; [ "$(sha "$s")" = "$(sha "saves/$n")" ] || { log "ECHEC : copie de $s"; exit 1; }
  done
  cp -r saves net/saves
  "${DOTNET:-dotnet}" app-net/Examen.dll net/ > net/console.txt 2> net/erreurs.txt || log "des échecs sous .NET, voir net/erreurs.txt"
  grep -E ' fin : |EXAMEN|EXCEPTION' net/sortie/journal.txt
  cp -r net/sortie net/sortie1; "${DOTNET:-dotnet}" app-net/Examen.dll net/ > /dev/null 2>&1 || true
  diff -r net/sortie net/sortie1 && log ".NET donne deux fois le même résultat" || { log "ECHEC : .NET ne se répète pas"; exit 1; }
  rm -rf net/sortie1;;
--console)
  IP="${VITA_IP:?adresse de la Vita}"; FTP="ftp://$IP:${VITA_FTP_PORT:-1337}"; CMD="${VITA_CMD_PORT:-1338}"; D=ux0:/data/pkdnapp
  [ -s net/sortie/journal.txt ] || { log "ECHEC : lance d'abord --preparer"; exit 2; }
  commande() { printf '%s\n' "$1" | nc -w "${2:-5}" "$IP" "$CMD"; }
  envoyer() { log "envoi $2"; curl -sS --ftp-create-dirs -T "$1" "$FTP/$2" < /dev/null; }
  (shasum -a 256 -c SHA256 2>/dev/null || sha256sum -c SHA256) > /dev/null || { log "ECHEC : paquet abîmé"; exit 1; }
  if [ "${2:-}" != --sans-installer ]; then
    find paquet -type f | while read -r f; do envoyer "$f" "ux0:/data/pkdnapp-pkg/${f#paquet/}"; done
    log promote; commande "promote ux0:data/pkdnapp-pkg" 90
  fi
  vieux=(-Q "*DELE $D/log.txt" -Q "*DELE $D/err.txt" -Q "*DELE $D/examen/sortie/journal.txt")
  for s in saves/*; do vieux+=(-Q "*DELE $D/examen/sortie/$(basename "$s").out.sav"); done
  curl -sS "$FTP/" "${vieux[@]}" -o /dev/null 2>/dev/null || true
  # Rien d'autre que ces saves dans le dossier de l'épreuve.
  curl -sS --list-only "$FTP/$D/examen/saves/" 2>/dev/null | tr -d '\r' | while read -r n; do
    case "$n" in .|..|"") ;; *) [ -e "saves/$n" ] || curl -sS "$FTP/" -Q "*DELE $D/examen/saves/$n" -o /dev/null < /dev/null;; esac; done || true
  for s in saves/*; do envoyer "$s" "$D/examen/saves/$(basename "$s")"; done
  printf 'PKPROBE_CPU_MHZ=444 %s examen/ --examen' "${REGLAGES:-PKDN_TAS_MO=96}" > app.txt; envoyer app.txt "$D/app.txt"
  rm -rf vita; mkdir -p vita/sortie
  log "launch PKDN00002 : écran noir, l'app se ferme seule"; commande "launch PKDN00002"
  fini=0
  for _ in $(seq 180); do
    sleep 20
    curl -sSf "$FTP/$D/log.txt" -o vita/log.txt 2>/dev/null || continue
    if grep -q 'fin : code' vita/log.txt; then fini=1; break; fi
    if grep -qE 'arret force|ECHEC : ' vita/log.txt; then log "l'app a renoncé"; break; fi
  done
  sleep 3
  curl -sSf "$FTP/$D/err.txt" -o vita/err.txt || true
  for f in journal.txt $(ls net/sortie | grep -v journal.txt); do curl -sSf "$FTP/$D/examen/sortie/$f" -o "vita/sortie/$f" || log "$f absent"; done
  tail -5 vita/log.txt
  diff net/sortie/journal.txt vita/sortie/journal.txt > vita/ecarts.txt && log "journal IDENTIQUE" || { log "journal DIFFERENT, voir vita/ecarts.txt"; fini=0; }
  diff -r net/sortie vita/sortie > /dev/null && log "saves IDENTIQUES" || { log "saves DIFFERENTES"; fini=0; }
  [ "$fini" = 1 ] && log "EPREUVE 2 : OK" || { log "EPREUVE 2 : ECHEC"; exit 1; };;
*) sed -n 2,10p "$0"; exit 2;;
esac
