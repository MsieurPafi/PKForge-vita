#!/usr/bin/env bash
# Un essai console complet de l'app dn2cpp (PKDN00002), en quatre lancements, sans personne devant la Vita :
#   boites    scénario des boîtes sur etude.sav          R1: OK
#   examen    épreuve 2, mêmes saves que .NET            console.sh
#   duree     épreuve 4, une heure de gestes             E4: OK
#   accueil   accueil, Banque, Saves, Poképark           ACCUEIL: OK (en dernier : le plus gourmand en mémoire)
# N'écrit que dans ux0:data/pkdnapp-pkg/ et ux0:data/pkdnapp/. Les saves données sont seulement lues, l'app travaille sur
# des copies. Une connexion FTP à la fois. Un échec n'arrête pas la suite, sauf si la Vita ne répond plus.
# Usage, depuis le dossier du paquet, après « console.sh --preparer <save>… » :
#   VITA_IP=<adresse> [SAVE_DUREE=<save>] [MINUTES=60] ./sequence.sh [--sans-installer] [étape…]
set -euo pipefail
cd "$(dirname "$0")"
IP="${VITA_IP:?adresse de la Vita}"; export VITA_IP
FTP="ftp://$IP:${VITA_FTP_PORT:-1337}"; CMD="${VITA_CMD_PORT:-1338}"; D=ux0:/data/pkdnapp
MINUTES="${MINUTES:-60}"; SAVE_DUREE="${SAVE_DUREE:-donnees/etude.sav}"; PAUSE="${PAUSE:-10}"
# Variables en tête de app.txt. Sans plafond du tas du GC : c'est ce qui laisse le plus de mémoire après une heure.
export REGLAGES="${REGLAGES:-PKDN_TAS_MO=0}"
R="$PWD/resultats"; mkdir -p "$R"
log() { printf '[sequence %s] %s\n' "$(date +%H:%M:%S)" "$*" | tee -a "$R/sequence.txt"; }
commande() { printf '%s\n' "$1" | nc -w "${2:-5}" "$IP" "$CMD"; }
envoyer() { curl -sS --ftp-create-dirs -T "$1" "$FTP/$2" < /dev/null; }
repond() {
  for _ in 1 2 3 4 5 6; do
    if curl -sS -m 10 --list-only "$FTP/$D/" > /dev/null 2>&1 && nc -z -w 5 "$IP" "$CMD" 2>/dev/null; then return 0; fi
    sleep "$PAUSE"
  done
  return 1
}
installer=1; if [ "${1:-}" = --sans-installer ]; then installer=0; shift; fi
etapes=("$@"); [ $# -gt 0 ] || etapes=(boites examen duree accueil)
for e in "${etapes[@]}"; do case "$e" in boites|examen|duree|accueil) ;; *) log "étape inconnue : $e"; exit 2;; esac; done
[ -s "$SAVE_DUREE" ] || { log "ECHEC : $SAVE_DUREE absente"; exit 2; }
(shasum -a 256 -c SHA256 2>/dev/null || sha256sum -c SHA256) > /dev/null || { log "ECHEC : paquet abîmé"; exit 1; }
repond || { log "ECHEC : la Vita ne répond pas"; exit 1; }

if [ "$installer" = 1 ]; then
  log "envoi du paquet et des données"
  find paquet -type f | while read -r f; do envoyer "$f" "ux0:/data/pkdnapp-pkg/${f#paquet/}"; done
  find donnees -type f | while read -r f; do envoyer "$f" "$D/${f#donnees/}"; done
  log promote; commande "promote ux0:data/pkdnapp-pkg" 90
fi

# lancer <étape> <arguments de app.txt> <minutes au plus> <ligne de succès>
lancer() {
  local nom="$1" r="$R/$1" fini=0; rm -rf "$r"; mkdir -p "$r"
  # Les journaux et captures d'avant passeraient pour ceux de ce lancement.
  local vieux=(-Q "*DELE $D/log.txt" -Q "*DELE $D/err.txt") f
  captures > "$r/avant.txt"
  while read -r f; do vieux+=(-Q "*DELE $D/$f"); done < "$r/avant.txt"
  curl -sS "$FTP/" "${vieux[@]}" -o /dev/null 2>/dev/null || true
  if curl -sSf "$FTP/$D/log.txt" -o /dev/null 2>/dev/null; then log "$nom : ECHEC, l'ancien journal ne s'efface pas"; return 1; fi
  printf 'PKPROBE_CPU_MHZ=444 %s %s' "$REGLAGES" "$2" > "$r/app.txt"; envoyer "$r/app.txt" "$D/app.txt"
  log "$nom : lancement ($2)"; commande "launch PKDN00002"
  local limite=$((SECONDS + $3 * 60))
  while [ $SECONDS -lt $limite ]; do
    sleep "$PAUSE"
    curl -sSf "$FTP/$D/log.txt" -o "$r/log.txt" 2>/dev/null || continue
    if grep -q 'fin : code' "$r/log.txt"; then fini=1; break; fi
    if grep -qE 'arret force|ECHEC : ' "$r/log.txt"; then sleep 30; break; fi
  done
  sleep 3
  curl -sSf "$FTP/$D/log.txt" -o "$r/log.txt" 2>/dev/null || true
  curl -sSf "$FTP/$D/err.txt" -o "$r/err.txt" 2>/dev/null || true
  captures | while read -r f; do curl -sSf "$FTP/$D/$f" -o "$r/$f" < /dev/null || true; done
  if [ "$fini" = 1 ] && grep -q "$4" "$r/log.txt"; then log "$nom : OK"; return 0; fi
  log "$nom : ECHEC"; { grep -E 'ECHEC|ERREUR|REFUSE|arret force' "$r/log.txt" || true; } | tail -8 | tee -a "$R/sequence.txt"
  return 1
}
captures() { curl -sS --list-only "$FTP/$D/" 2>/dev/null | tr -d '\r' | grep -E '^(ui|accueil|e4)-.*\.png$' || true; }

rates=0
for e in "${etapes[@]}"; do
  ok=0
  case "$e" in
  boites) lancer boites "etude.sav --pk3 box1.pk3" 15 'R1: OK' && ok=1 || true;;
  examen)
    log "examen : lancement"
    if ./console.sh --console --sans-installer > "$R/examen.txt" 2>&1; then ok=1; log "examen : OK"; else log "examen : ECHEC"; tail -5 "$R/examen.txt"; fi
    ;;
  duree)
    # Partie de l'accueil, comme un joueur : l'app ouvre la plus grosse save de saves/.
    envoyer "$SAVE_DUREE" "$D/saves/epreuve.sav"
    lancer duree "--accueil --epreuve $MINUTES" $((MINUTES + 20)) 'E4: OK' && ok=1 || true;;
  accueil)
    # Sur la petite save : les copies de l'heure de gestes ne doivent pas s'ouvrir à sa place.
    curl -sS "$FTP/" -Q "*DELE $D/saves/epreuve.sav" -Q "*DELE $D/saves/epreuve.out.sav" -o /dev/null 2>/dev/null || true
    envoyer donnees/etude.sav "$D/saves/etude.sav"
    lancer accueil "--accueil --banque" 15 'ACCUEIL: OK' && ok=1 || true;;
  esac
  [ "$ok" = 1 ] || rates=$((rates + 1))
  repond || { log "ECHEC : la Vita ne répond plus après $e, on s'arrête là"; exit 1; }
done
log "fin : ${#etapes[@]} étapes, $rates ratées"
[ "$rates" = 0 ]
