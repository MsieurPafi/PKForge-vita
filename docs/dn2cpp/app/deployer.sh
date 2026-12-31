#!/usr/bin/env bash
# Installe l'app PKForge en dn2cpp (PKDN00002) sur une Vita, la lance et récupère ses résultats.
# N'écrit que dans ux0:data/pkdnapp-pkg/ et ux0:data/pkdnapp/ : ni l'app Mono (PKFP00001), ni ux0:data/pkprobe/,
# ni aucune save de Côme (le scénario travaille sur etude.sav, une save fabriquée).
# Une seule connexion FTP à la fois : deux figent la Vita.
# Épreuve 4 : mettre « --epreuve 60 » à la fin de donnees/app.txt et ATTENTE=80 (minutes) devant la commande.
# Usage, depuis le dossier du paquet : VITA_IP=<adresse> ./deployer.sh [--sans-installer | --sans-donnees]
#   --sans-donnees : l'app seulement, quand polices et images sont déjà sur la console.
set -euo pipefail
cd "$(dirname "$0")"
IP="${VITA_IP:?adresse de la Vita}"; FTP="ftp://$IP:${VITA_FTP_PORT:-1337}"; CMD="${VITA_CMD_PORT:-1338}"
log() { printf '[pkdnapp] %s\n' "$*"; }
commande() { printf '%s\n' "$1" | nc -w "${2:-5}" "$IP" "$CMD"; }
envoyer() { # <dossier local> <dossier de la Vita>
  find "$1" -type f | while read -r f; do
    log "envoi ${f#"$1"/}"
    curl -sS --ftp-create-dirs -T "$f" "$FTP/ux0:/data/$2/${f#"$1"/}" < /dev/null
  done
}
shasum -a 256 -c SHA256 > /dev/null 2>&1 || sha256sum -c SHA256 > /dev/null || { log "ECHEC : paquet abîmé"; exit 1; }
if [ "${1:-}" != --sans-installer ]; then
  envoyer paquet pkdnapp-pkg
  [ "${1:-}" = --sans-donnees ] || envoyer donnees pkdnapp
  log "promote"; commande "promote ux0:data/pkdnapp-pkg" 90
fi
# Les résultats d'un essai d'avant passeraient pour ceux de celui-ci (quatrième essai). « * » : absent, on continue.
vieux=(); for f in log.txt err.txt ui.json data/boites.out.sav ui-{1-boite,2-editeur,3-boites,4-tools,5-menu,6-pris,7-pose,8-save-data,9-dresseur}.png \
  e4-echec-{1,2,3,4,5}.png ui-{10-tour,11-saisie,12-toucher,13-glisser,14-creer,15-evolution,16-evolue,17-objets}.png; do vieux+=(-Q "*DELE ux0:/data/pkdnapp/$f"); done
curl -sS "$FTP/" "${vieux[@]}" -o /dev/null 2>/dev/null || true
dumps() { curl -sS --list-only "$FTP/ux0:/data/" 2>/dev/null | tr -d "\r" | grep psp2dmp | sort || true; }
mkdir -p resultats
dumps > resultats/dumps-avant.txt
log "launch PKDN00002 : l'écran de PKForge joue seul un scénario, puis l'app se ferme"
commande "launch PKDN00002"
fini=0
for _ in $(seq $((${ATTENTE:-15} * 6))); do
  sleep 10
  curl -sSf "$FTP/ux0:/data/pkdnapp/log.txt" -o resultats/log.txt 2>/dev/null || continue
  if grep -q 'fin : code' resultats/log.txt; then fini=1; break; fi
  if grep -q 'arret force' resultats/log.txt; then log "l'app s'est figée, la veille l'a arrêtée"; sleep 30; break; fi
  if grep -q 'ECHEC : ' resultats/log.txt; then log "l'app a renoncé"; break; fi
done
sleep 3
for f in log.txt err.txt ui.json ui-1-boite.png ui-2-editeur.png ui-3-boites.png ui-4-tools.png ui-5-menu.png ui-6-pris.png ui-7-pose.png \
  ui-8-save-data.png ui-9-dresseur.png ui-10-tour.png ui-11-saisie.png ui-12-toucher.png ui-13-glisser.png ui-14-creer.png \
  ui-15-evolution.png ui-16-evolue.png ui-17-objets.png; do
  curl -sSf "$FTP/ux0:/data/pkdnapp/$f" -o "resultats/$f" 2>/dev/null || log "$f absent"
done
for n in 1 2 3 4 5; do # l'écran des premières actions ratées de l'épreuve 4
  curl -sSf "$FTP/ux0:/data/pkdnapp/e4-echec-$n.png" -o "resultats/e4-echec-$n.png" 2>/dev/null || break
done
if [ "$fini" = 0 ]; then # seulement les dumps de ce lancement
  dumps | comm -13 resultats/dumps-avant.txt - | while read -r d; do
    log "dump $d"; curl -sS "$FTP/ux0:/data/$d" -o "resultats/$d" < /dev/null
  done
fi
[ "$fini" = 1 ] || { log "ECHEC : pas de fin normale (plantage ? voir ux0:data/*.psp2dmp)"; tail -20 resultats/log.txt 2>/dev/null || true; exit 1; }
grep -E 'fin : code|R1|E4|ECHEC|ERREUR|REFUSE|premiere_image|total_depuis|memoire :' resultats/log.txt
