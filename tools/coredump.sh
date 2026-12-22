#!/usr/bin/env bash
# Récupère les .psp2dmp de la console (sans rien effacer dessus) et les analyse.
#   tools/coredump.sh [dossier]        télécharge les dumps absents de [dossier]
#                                      (défaut build/vita-dumps) puis analyse le plus récent
#   tools/coredump.sh --file <dump>    analyse un dump local
# Analyse : vita-parse-core (threads, pile, désassemblage ; besoin de pyelftools
# et de l'ELF de l'eboot, PKPROBE_ELF, défaut build/vita/host/pkprobe) puis
# tools/coredump-regs.py (DFSR/DFAR/DACR et traces vita-jit « TRCE » sur la pile).
# Variables : VITA_IP (10.0.0.140), VITA_PARSE_CORE (~/Documents/Vita/vita-parse-core).
set -euo pipefail
cd "$(dirname "$0")/.."
IP=${VITA_IP:-10.0.0.140}
VPC=${VITA_PARSE_CORE:-$HOME/Documents/Vita/vita-parse-core}
ELF=${PKPROBE_ELF:-build/vita/host/pkprobe}

if [ "${1:-}" = "--file" ]; then
	DUMP=$2
else
	DIR=${1:-build/vita-dumps}
	mkdir -p "$DIR"
	echo "[coredump] dumps sur ftp://$IP:1337/ux0:/data/"
	for f in $(curl -s --max-time 10 -l "ftp://$IP:1337/ux0:/data/" | grep psp2dmp | tr -d '\r'); do
		[ -f "$DIR/$f" ] && continue
		echo "[coredump] téléchargement de $f"
		curl -s --max-time 120 -f "ftp://$IP:1337/ux0:/data/$f" -o "$DIR/$f"
	done
	DUMP=$(ls -t "$DIR"/*.psp2dmp* | head -1)
fi
echo "[coredump] analyse de $DUMP"
if [ -d "$VPC" ] && [ -f "$ELF" ] && python3 -c 'import elftools' 2>/dev/null; then
	(cd "$VPC" && PATH="${VITASDK:-$HOME/vitasdk-2026}/bin:$PATH" python3 main.py "$OLDPWD/$DUMP" "$OLDPWD/$ELF") | sed 's/\x1b\[[0-9;]*m//g'
else
	echo "[coredump] vita-parse-core sauté (dossier $VPC, ELF $ELF ou pyelftools absent)"
fi
python3 -I tools/coredump-regs.py "$DUMP" --trce
