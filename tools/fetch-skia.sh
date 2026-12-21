#!/usr/bin/env bash
# Piste UI (phase 6.2) : sources de mono/skia au commit du sous-module
# externals/skia de SkiaSharp 3.116.1, la version que PKForge référence (D23).
# Checkout superficiel dans external/skia, puis patches/skia/ appliqués avec
# git am (aucun pour l'instant).
#
# Idempotent. Usage : tools/fetch-skia.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# Version figée : ne la changer qu'avec une entrée dans docs/DECISIONS.md (D23).
SKIASHARP_VERSION="3.116.1"
SKIA_COMMIT="${SKIA_COMMIT:-c16e913577083761d847146db7a04b8d3b3bf755}"
SKIA="$ROOT/external/skia"
log() { printf '[fetch-skia] %s\n' "$*"; }

# Vérifie que le commit est bien celui de SkiaSharp $SKIASHARP_VERSION (tag v$SKIASHARP_VERSION).
log "SkiaSharp v$SKIASHARP_VERSION : sous-module externals/skia"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
git -C "$tmp" init -q
git -C "$tmp" fetch -q --depth 1 --filter=tree:0 https://github.com/mono/SkiaSharp "refs/tags/v$SKIASHARP_VERSION"
pinned="$(git -C "$tmp" ls-tree FETCH_HEAD externals/skia | awk '{print $3}')"
[ "$pinned" = "$SKIA_COMMIT" ] || { echo "ERREUR : SkiaSharp v$SKIASHARP_VERSION épingle $pinned, attendu $SKIA_COMMIT" >&2; exit 1; }

if [ ! -d "$SKIA/.git" ]; then
  git init -q "$SKIA"
  git -C "$SKIA" remote add origin https://github.com/mono/skia
fi
base="$(git -C "$SKIA" rev-parse -q --verify refs/tags/base || true)"
if [ "$base" != "$SKIA_COMMIT" ]; then
  log "fetch de mono/skia @ $SKIA_COMMIT"
  git -C "$SKIA" fetch -q --depth 1 origin "$SKIA_COMMIT"
  git -C "$SKIA" checkout -q -f FETCH_HEAD
  git -C "$SKIA" tag -f base FETCH_HEAD > /dev/null
fi

# Arbre propre au commit de base, puis les patchs (règle 4).
git -C "$SKIA" checkout -q -f base
git -C "$SKIA" clean -qfd
shopt -s nullglob
patches=("$ROOT"/patches/skia/*.patch)
if [ ${#patches[@]} -gt 0 ]; then
  log "${#patches[@]} patch(s) de patches/skia"
  git -C "$SKIA" -c user.name=pkforge-vita -c user.email=pkforge-vita@invalid am -q "${patches[@]}"
fi
log "mono/skia prêt : $(git -C "$SKIA" rev-parse --short HEAD) (m$(grep -o 'SK_MILESTONE [0-9]*' "$SKIA/include/core/SkMilestone.h" | cut -d' ' -f2))"
