#!/usr/bin/env bash
# G0 : builde Mono et System.Native avec la « config Vita » pour la machine
# de dev (Linux x64 ou macOS arm64). Ce n'est PAS un build Vita : il sert à
# séparer les bugs de configuration des bugs propres à la console.
#
# Config Vita reproduite ici (voir docs/DECISIONS.md, D3, D4, D10) :
#   - suspension des threads coopérative (GC_SUSPEND=coop), pas de signaux ;
#   - composants statiques, debugger / EventPipe / hot reload remplacés par
#     leurs stubs au moment du lien ;
#   - bibliothèques statiques seulement, pas d'exécutable mono ;
#   - pas d'agent de debug, pas de GC concurrent (SIMD gardé en G0, D25).
#
# On builde l'arbre patché (tools/prepare-runtime-src.sh) : les patchs de
# patches/runtime/ sont gardés par HOST_VITA ou propres à ARM, ils ne
# changent rien ici, et G0 vérifie justement qu'ils ne cassent rien.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
"$ROOT/tools/prepare-runtime-src.sh"
VMR="$ROOT/build/vita/runtime-src"
OUT="$ROOT/build/dev"
CONFIG="${CONFIG:-Debug}"

log() { printf '[build-runtime-dev] %s\n' "$*"; }


case "$(uname -s)-$(uname -m)" in
  Linux-x86_64)  ARCH=x64;   RID=linux-x64 ;;
  Darwin-arm64)  ARCH=arm64; RID=osx-arm64 ;;
  Linux-aarch64) ARCH=arm64; RID=linux-arm64 ;;
  *) echo "ERREUR : machine non prise en charge : $(uname -sm)" >&2; exit 1 ;;
esac
mkdir -p "$OUT"
log "cible de dev : $RID, configuration $CONFIG"

# Les options ENABLE_MINIMAL sont les DISABLE_* de src/mono/cmake/options.cmake.
# D25 : SIMD gardé en G0. La CoreLib android-x64 implémente Sse2.IsSupported
# (et 27 autres) par un appel à elle-même, que seul le JIT avec SIMD remplace :
# sans lui, le JIT complet boucle jusqu'au débordement de pile. La CoreLib
# android-arm de la Vita n'a pas ce cas (seul IsHardwareAccelerated, géré).
MINIMAL="ssa,debugger_agent,eventpipe,sgen_major_marksweep_conc"

log "configure Mono"
cmake -S "$VMR/src/mono" -B "$OUT/mono" -G Ninja \
  -DCMAKE_BUILD_TYPE="$CONFIG" \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DGC_SUSPEND=coop \
  -DMONO_LIB_NAME=monosgen-2.0 -DMONO_SHARED_LIB_NAME=monosgen-2.0 \
  -DSTATIC_COMPONENTS=1 -DMONO_COMPONENTS_RID="$RID" \
  -DCLR_CMAKE_HOST_ARCH="$ARCH" \
  -DENABLE_MINIMAL="$MINIMAL" \
  -DDISABLE_SHARED_LIBS=1 -DDISABLE_EXECUTABLES=1 \
  > "$OUT/mono-configure.log" 2>&1 || { tail -30 "$OUT/mono-configure.log"; exit 1; }

log "build Mono"
ninja -C "$OUT/mono" > "$OUT/mono-build.log" 2>&1 || { grep -E 'error|FAILED' "$OUT/mono-build.log" | head -30; exit 1; }

# System.Native : seule lib native de la BCL dont on a besoin (D5 : pas d'ICU,
# pas de compression, pas de crypto). Le CMake de src/native/libs configure
# aussi Globalization et la crypto, d'où les paquets ICU / OpenSSL / krb5
# requis sur Linux pour la seule étape de configuration.
log "configure System.Native"
cmake -S "$VMR/src/native/libs" -B "$OUT/native" -G Ninja \
  -DCMAKE_BUILD_TYPE="$CONFIG" \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCLR_CMAKE_TARGET_ARCH="$ARCH" -DCLR_CMAKE_HOST_ARCH="$ARCH" \
  -DSTATIC_LIBS_ONLY=1 \
  > "$OUT/native-configure.log" 2>&1 || {
    tail -15 "$OUT/native-configure.log"
    echo "Astuce Linux : sudo apt-get install libicu-dev libssl-dev libkrb5-dev" >&2
    exit 1; }

log "build System.Native"
ninja -C "$OUT/native" System.Native-Static > "$OUT/native-build.log" 2>&1 || { grep -E 'error|FAILED' "$OUT/native-build.log" | head -30; exit 1; }

log "bibliothèques produites :"
find "$OUT/mono" "$OUT/native" -name '*.a' | sed "s|$ROOT/||" | sort
log "terminé"
