#!/usr/bin/env bash
# Télécharge les runtime packs Mono, lit le commit source dans le .nuspec,
# et prépare un checkout sparse de dotnet/dotnet (VMR) à ce commit.
#
# Idempotent : relancer ne retélécharge que ce qui manque.
#
# Usage : tools/fetch.sh            (version par défaut ci-dessous)
#         RUNTIME_VERSION=10.0.17 tools/fetch.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# Version figée : ne la changer qu'avec une entrée dans docs/DECISIONS.md (D1).
RUNTIME_VERSION="${RUNTIME_VERSION:-10.0.16}"
# Commit attendu pour cette version, vérifié contre le .nuspec.
EXPECTED_COMMIT="${EXPECTED_COMMIT:-70751fcf866e05a69b085a8d9e233b5da81aef80}"

# android-arm : la cible Vita. android-x64 : G0 sur une machine de dev x64.
# android-arm64 : G0 sur un Mac Apple Silicon.
RIDS="${RIDS:-android-arm android-x64 android-arm64}"

# PKForge au commit de la v3.2.4 (D7, D12). PKHeX et ALM viennent de ses
# sous-modules, aux commits qu'il épingle.
PKFORGE_COMMIT="${PKFORGE_COMMIT:-8014a2533e6563fa9c659397c0c7e4ecf5b3960f}"

PACKS="$ROOT/external/packs"
VMR="$ROOT/external/dotnet"
mkdir -p "$PACKS"

log() { printf '[fetch] %s\n' "$*"; }

commit=""
for rid in $RIDS; do
  id="microsoft.netcore.app.runtime.mono.$rid"
  dir="$PACKS/$rid"
  if [ ! -f "$dir/.done" ]; then
    log "téléchargement de $id $RUNTIME_VERSION"
    mkdir -p "$dir"
    curl -fsSL -o "$dir.nupkg" \
      "https://api.nuget.org/v3-flatcontainer/$id/$RUNTIME_VERSION/$id.$RUNTIME_VERSION.nupkg"
    (cd "$dir" && unzip -q -o "$dir.nupkg")
    rm -f "$dir.nupkg"
    touch "$dir/.done"
  else
    log "$rid déjà extrait"
  fi
  c="$(grep -o 'commit="[0-9a-f]*"' "$dir"/*.nuspec | head -1 | cut -d'"' -f2)"
  log "$rid : commit $c"
  if [ -n "$commit" ] && [ "$c" != "$commit" ]; then
    echo "ERREUR : les packs ne viennent pas du même commit ($commit / $c)" >&2
    exit 1
  fi
  commit="$c"
done

if [ "$commit" != "$EXPECTED_COMMIT" ]; then
  echo "ERREUR : commit $commit, attendu $EXPECTED_COMMIT. Mettre à jour DECISIONS.md (D1) avant de changer." >&2
  exit 1
fi
echo "$commit" > "$PACKS/COMMIT"

# Checkout sparse du VMR : seulement ce dont on a besoin pour builder Mono,
# System.Native et lire les hôtes de référence.
if [ ! -d "$VMR/.git" ]; then
  log "init du checkout sparse de dotnet/dotnet"
  git init -q "$VMR"
  git -C "$VMR" remote add origin https://github.com/dotnet/dotnet
  git -C "$VMR" sparse-checkout init --cone
fi
git -C "$VMR" sparse-checkout set \
  src/runtime/src/mono \
  src/runtime/src/native \
  src/runtime/eng/native \
  src/runtime/src/tasks/AppleAppBuilder \
  src/runtime/src/tasks/AndroidAppBuilder \
  src/runtime/src/tasks/WasmAppBuilder
if [ "$(git -C "$VMR" rev-parse -q --verify HEAD || true)" != "$commit" ]; then
  log "fetch de dotnet/dotnet @ $commit (blobless, profondeur 1)"
  git -C "$VMR" fetch -q --depth 1 --filter=blob:none origin "$commit"
  git -C "$VMR" checkout -q FETCH_HEAD
fi
log "VMR prêt : $(git -C "$VMR" rev-parse HEAD)"

PKF="$ROOT/external/PKForge"
if [ ! -d "$PKF/.git" ]; then
  log "init de PKForge"
  git init -q "$PKF"
  git -C "$PKF" remote add origin https://github.com/sofianeelhor/PKForge
fi
if [ "$(git -C "$PKF" rev-parse -q --verify refs/tags/base || true)" != "$PKFORGE_COMMIT" ]; then
  log "fetch de PKForge @ $PKFORGE_COMMIT"
  git -C "$PKF" fetch -q --depth 1 origin "$PKFORGE_COMMIT"
  git -C "$PKF" checkout -q FETCH_HEAD
  git -C "$PKF" tag -f base FETCH_HEAD > /dev/null
fi
# Nos correctifs de PKForge (règle 4, D29), réappliqués seulement s'ils ont
# changé, pour ne pas recompiler les apps à chaque appel.
pkf_stamp="$( { echo "$PKFORGE_COMMIT"; cat "$ROOT"/patches/pkforge/*.patch 2>/dev/null || true; } | cksum)"
if [ "$(cat "$PKF/.git/pkforge-vita-stamp" 2>/dev/null || true)" != "$pkf_stamp" ]; then
  if [ -n "$(git -C "$PKF" status --porcelain --untracked-files=no --ignore-submodules=all)" ]; then
    echo "ERREUR : $PKF contient des modifications non commitées ; en faire un patch (patches/pkforge) ou les jeter" >&2
    exit 1
  fi
  git -C "$PKF" checkout -q -f --detach base
  for p in "$ROOT"/patches/pkforge/*.patch; do
    [ -f "$p" ] || continue
    log "PKForge : $(basename "$p")"
    git -C "$PKF" -c user.name=pkforge-vita -c user.email=pkforge-vita@invalid am -q --keep-cr "$p" \
      || { git -C "$PKF" am --abort || true; echo "ERREUR : $(basename "$p") ne s'applique pas" >&2; exit 1; }
  done
  echo "$pkf_stamp" > "$PKF/.git/pkforge-vita-stamp"
fi
log "sous-modules de PKForge (PKHeX, PKHeX-Plugins)"
# PKHeX a ses propres correctifs (D60), réappliqués eux aussi seulement s'ils ont changé.
PKH="$PKF/external/PKHeX"
pkh_stamp="$( { git -C "$PKF" ls-tree base external/PKHeX external/PKHeX-Plugins; cat "$ROOT"/patches/pkhex/*.patch 2>/dev/null || true; } | cksum)"
if [ "$(cat "$PKF/.git/pkhex-vita-stamp" 2>/dev/null || true)" != "$pkh_stamp" ]; then
  if [ -e "$PKH/.git" ] && [ -n "$(git -C "$PKH" status --porcelain --untracked-files=no)" ]; then
    echo "ERREUR : $PKH contient des modifications non commitées ; en faire un patch (patches/pkhex) ou les jeter" >&2
    exit 1
  fi
  git -C "$PKF" submodule update -q --init --depth 1 external/PKHeX external/PKHeX-Plugins
  for p in "$ROOT"/patches/pkhex/*.patch; do
    [ -f "$p" ] || continue
    log "PKHeX : $(basename "$p")"
    git -C "$PKH" -c user.name=pkforge-vita -c user.email=pkforge-vita@invalid am -q --keep-cr "$p" \
      || { git -C "$PKH" am --abort || true; echo "ERREUR : $(basename "$p") ne s'applique pas" >&2; exit 1; }
  done
  echo "$pkh_stamp" > "$PKF/.git/pkhex-vita-stamp"
fi
git -C "$PKF" submodule status | sed 's/^/[fetch]   /'
log "terminé"
