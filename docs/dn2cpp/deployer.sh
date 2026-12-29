#!/usr/bin/env bash
# Installe PkProbe dn2cpp (PKDN00001) sur la Vita, le lance, récupère le log et le vérifie.
# N'écrit que dans ux0:data/pkdn-pkg/ et ux0:data/pkdn/. La save de Côme est seulement lue.
# Usage, depuis le dossier du paquet : ./deployer.sh [--sans-installer] [<log emerald de référence>]
set -euo pipefail
cd "$(dirname "$0")"
IP="${VITA_IP:-10.0.0.140}"; FTP="ftp://$IP:${VITA_FTP_PORT:-1337}"; CMD="${VITA_CMD_PORT:-1338}"
INSTALLER=1; [ "${1:-}" = --sans-installer ] && { INSTALLER=0; shift; }
REF="${1:-}"
log() { printf '[pkdn] %s\n' "$*"; }
commande() { printf '%s\n' "$1" | nc -w "${2:-5}" "$IP" "$CMD"; }
sha() { (shasum -a 256 2>/dev/null || sha256sum) | cut -c1-64; }
save() { curl -sSf "$FTP/ux0:/data/pkprobe/saves/emerald.sav" | sha; }

avant="$(save)"; log "save d'origine : $avant"
if [ "$INSTALLER" = 1 ]; then
  find paquet -type f | while read -r f; do
    log "envoi ${f#paquet/}"
    curl -sS --ftp-create-dirs -T "$f" "$FTP/ux0:/data/pkdn-pkg/${f#paquet/}"
  done
  log "promote"; commande "promote ux0:data/pkdn-pkg" 60
fi
# Un vieux log ne doit pas passer pour celui de ce run.
curl -sS "$FTP/" -Q "DELE ux0:/data/pkdn/log.txt" -o /dev/null 2>/dev/null || true
log "launch PKDN00001 (écran noir, l'app se ferme seule)"
commande "launch PKDN00001"
mkdir -p resultats
fini=0
for _ in $(seq 40); do
  sleep 5
  curl -sSf "$FTP/ux0:/data/pkdn/log.txt" -o resultats/log.txt 2>/dev/null || continue
  if grep -q '^\[hote\] memoire a la fin' resultats/log.txt; then fini=1; break; fi
done
for f in log.txt err.txt report.json etude.out.sav etude.edit.out.sav; do
  curl -sSf "$FTP/ux0:/data/pkdn/$f" -o "resultats/$f" || log "$f absent"
done
apres="$(save)"
[ "$avant" = "$apres" ] && log "save d'origine inchangée" || log "ALERTE : la save d'origine a changé ($apres)"
[ "$fini" = 1 ] || { log "ECHEC : pas de fin de log en 200 s (plantage ? voir ux0:data/*.psp2dmp)"; tail -20 resultats/log.txt 2>/dev/null || true; exit 1; }
docs/dn2cpp/verifier.sh resultats oracle/log.txt $REF
