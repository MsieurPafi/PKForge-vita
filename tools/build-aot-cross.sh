#!/usr/bin/env bash
# AOT : builde mono-aot-cross pour la Vita, c'est-à-dire le compilateur AOT de
# Mono, qui tourne sur la machine de dev et génère du code ARM pour la console.
#
#   1. tools/gen-aot-offsets.sh : offsets des structures du runtime Vita ;
#   2. CMake de Mono, cible armv7-vita-eabi (patch 0022), options reprises de
#      BuildMonoAOTCrossCompiler dans mono.proj ;
#   3. mono-aot-cross dans build/aot/cross/mono/mini/.
#
# Le backend est celui du JIT (pas de LLVM). tools/build-runtime.sh doit avoir
# tourné avant : les offsets viennent de ce build.
#
# Variables (G0-ARM, tools/g0-arm.sh) : MONO_BUILD, build de Mono dont on prend
# les offsets, et AOT_OUT, dossier de sortie.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT/build/vita/runtime-src"
OUT="${AOT_OUT:-$ROOT/build/aot}"
MONO_BUILD="${MONO_BUILD:-$ROOT/build/vita/mono}"
log() { printf '[build-aot-cross] %s\n' "$*"; }

[ -f "$MONO_BUILD/mono/mini/libmonosgen-2.0.a" ] \
  || { echo "ERREUR : lance d'abord tools/build-runtime.sh" >&2; exit 1; }
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
OFFSETS="$OUT/offsets.h"

"$ROOT/tools/gen-aot-offsets.sh" "$MONO_BUILD" "$OFFSETS"

log "configure mono-aot-cross (armv7-vita-eabi)"
# GC_SUSPEND=coop : le code AOT doit contenir les safepoints, sinon le runtime
# de la Vita le refuse. Hard-float et ARMv7 viennent de TARGET_VITA.
cmake -S "$SRC/src/mono" -B "$OUT/cross" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DAOT_TARGET_TRIPLE=armv7-vita-eabi \
  -DAOT_OFFSETS_FILE="$OFFSETS" \
  -DGC_SUSPEND=coop \
  -DENABLE_MINIMAL=simd,eventpipe \
  -DENABLE_ICALL_SYMBOL_MAP=1 \
  -DDISABLE_SHARED_LIBS=1 -DDISABLE_LIBS=1 \
  -DAOT_COMPONENTS=1 -DSTATIC_COMPONENTS=1 \
  -DMONO_CROSS_COMPILE_EXECUTABLE_NAME=1 \
  > "$OUT/cross-configure.log" 2>&1 || { tail -30 "$OUT/cross-configure.log"; exit 1; }

log "build mono-aot-cross"
ninja -C "$OUT/cross" mono-aot-cross > "$OUT/cross-build.log" 2>&1 \
  || { grep -E 'error|FAILED|undefined' "$OUT/cross-build.log" | head -30; exit 1; }
# --version rend 1 mais imprime : c'est l'architecture qu'on vérifie.
{ "$OUT/cross/mono/mini/mono-aot-cross" --version || true; } | sed 's/^/  /'
log "terminé"
