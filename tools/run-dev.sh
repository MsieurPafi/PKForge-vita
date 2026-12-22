#!/usr/bin/env bash
# G0 : prépare un dossier d'app (BCL du pack android de l'arch de dev + app
# managée) et lance pkprobe dessus.
#
# Usage : tools/run-dev.sh Hello|Battery [args managés...]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP="${1:?usage : tools/run-dev.sh <Hello|Battery> [args]}"; shift
case "$(uname -m)" in
  x86_64) RID=android-x64 ;;
  arm64|aarch64) RID=android-arm64 ;;
  *) echo "ERREUR : arch $(uname -m) non prise en charge" >&2; exit 1 ;;
esac
PACK="$ROOT/external/packs/$RID/runtimes/$RID"
RUN="$ROOT/build/dev/run/$APP"
log() { printf '[run-dev] %s\n' "$*"; }

log "build de managed/$APP"
dotnet build "$ROOT/managed/$APP" -c Release -nologo -v q > "$ROOT/build/dev/$APP-build.log" 2>&1 \
  || { tail -20 "$ROOT/build/dev/$APP-build.log"; exit 1; }

log "dossier d'app : ${RUN#$ROOT/} (BCL $RID)"
mkdir -p "$RUN/lib"
cp "$PACK"/lib/net10.0/*.dll "$RUN/lib/"
cp "$PACK/native/System.Private.CoreLib.dll" "$RUN/lib/"
# L'app et ses dépendances (PKHeX.Core…) vont à côté, trouvées via APP_PATHS.
cp "$ROOT/managed/$APP/bin/Release/net10.0/"*.dll "$RUN/"
# shellcheck source=tools/appdata.sh
. "$ROOT/tools/appdata.sh"
copy_appdata "$APP" "$RUN"

log "lancement"
# HOST=build/dev/host-gl : l'hôte lié au build GPU de Skia (U2).
exec "$ROOT/${HOST:-build/dev/host}/pkprobe" "$RUN" "$APP.dll" "$@"
