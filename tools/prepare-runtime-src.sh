#!/usr/bin/env bash
# Prépare un arbre propre des sources du runtime, patché pour la Vita.
#
# external/ n'est jamais modifié (CLAUDE.md, règle 4). On copie la partie
# utile de dotnet/runtime (eng/native, src/mono, src/native) dans
# build/vita/runtime-src, on en fait un dépôt git dont le premier commit est
# l'état épinglé, puis on applique patches/runtime/*.patch avec `git am`.
#
# Pour écrire un nouveau patch : modifier build/vita/runtime-src, commiter
# là-bas, puis `git -C build/vita/runtime-src format-patch -o patches/runtime base`
# (en renumérotant au besoin).
#
# Option --force : refait l'arbre même s'il est déjà à jour.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
VMR="$ROOT/external/dotnet/src/runtime"
SRC="$ROOT/build/vita/runtime-src"
PATCHES="$ROOT/patches/runtime"
log() { printf '[prepare-runtime-src] %s\n' "$*"; }

[ -d "$VMR/src/mono" ] || { echo "ERREUR : lancer tools/fetch.sh d'abord" >&2; exit 1; }
VMR_COMMIT=$(git -C "$ROOT/external/dotnet" rev-parse HEAD)

# Empreinte = commit VMR + contenu des patchs : l'arbre n'est refait que si
# l'un des deux change (idempotence).
STAMP=$( { echo "$VMR_COMMIT"; cat "$PATCHES"/*.patch 2>/dev/null || true; } | sha256sum | cut -c1-16)
if [ "${1:-}" != "--force" ] && [ -f "$SRC/.pkforge-stamp" ] && [ "$(cat "$SRC/.pkforge-stamp")" = "$STAMP" ]; then
  log "arbre à jour ($STAMP), rien à faire"; exit 0
fi
if [ -d "$SRC/.git" ] && [ -n "$(git -C "$SRC" status --porcelain)" ]; then
  echo "ERREUR : $SRC contient des modifications non commitées ; les transformer en patch ou les jeter d'abord" >&2
  exit 1
fi

log "copie de dotnet/runtime@$VMR_COMMIT (eng/native, src/mono, src/native)"
rm -rf "$SRC"
mkdir -p "$SRC/eng" "$SRC/src"
cp -a "$VMR/eng/native" "$SRC/eng/"
cp -a "$VMR/src/mono" "$VMR/src/native" "$SRC/src/"
cp -a "$VMR/global.json" "$VMR/LICENSE.TXT" "$SRC/"

git -C "$SRC" init -q -b vita
# Le CMake de Mono écrit des fichiers générés dans artifacts/ : hors dépôt.
printf '%s\n' .pkforge-stamp artifacts/ >> "$SRC/.git/info/exclude"
git -C "$SRC" -c user.name=pkforge-vita -c user.email=pkforge-vita@invalid add -A
git -C "$SRC" -c user.name=pkforge-vita -c user.email=pkforge-vita@invalid \
  commit -q -m "base : dotnet/dotnet@$VMR_COMMIT"
git -C "$SRC" tag base

shopt -s nullglob
patches=("$PATCHES"/*.patch)
log "${#patches[@]} patch(s) à appliquer"
for p in "${patches[@]}"; do
  log "  $(basename "$p")"
  git -C "$SRC" -c user.name=pkforge-vita -c user.email=pkforge-vita@invalid am -q --keep-cr "$p" \
    || { git -C "$SRC" am --abort || true; echo "ERREUR : le patch $(basename "$p") ne s'applique pas" >&2; exit 1; }
done
echo "$STAMP" > "$SRC/.pkforge-stamp"
log "arbre prêt : $SRC"
