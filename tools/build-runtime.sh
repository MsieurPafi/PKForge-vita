#!/usr/bin/env bash
# Builde Mono et System.Native pour la PS Vita (arm-vita-eabi), puis l'eboot
# « vide » qui lie le tout (phases 1 et 2).
#
#   1. tools/prepare-runtime-src.sh : copie propre de dotnet/runtime au commit
#      épinglé + patches/runtime/*.patch (external/ n'est jamais modifié) ;
#   2. CMake de Mono piloté directement, toolchain cmake/vita.toolchain.cmake ;
#   3. vita/native : System.Native avec le pal_config.h de la Vita, plus les
#      stubs bruyants des points d'entrée réseau (tools/gen-native-stubs.sh) ;
#   4. vita/empty : eboot.bin et VPK (PKFP00001) dans build/vita/empty/.
#
# Même config que G0 (tools/build-runtime-dev.sh) : suspension coopérative,
# composants statiques, pas de SIMD, de debugger ni d'EventPipe.
#
# Variables : VITASDK (obligatoire, voir tools/fetch-vitasdk.sh),
#             CONFIG=Debug|Release (Debug par défaut, comme G0).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/vita"
SRC="$OUT/runtime-src"
CONFIG="${CONFIG:-Debug}"

log() { printf '[build-runtime] %s\n' "$*"; }

if [ -z "${VITASDK:-}" ] || [ ! -x "$VITASDK/bin/arm-vita-eabi-gcc" ]; then
  echo "ERREUR : VITASDK n'est pas défini ou incomplet (tools/fetch-vitasdk.sh l'installe)" >&2
  exit 1
fi
export PATH="$VITASDK/bin:$PATH"
log "VitaSDK : $VITASDK ($(arm-vita-eabi-gcc -dumpversion)), configuration $CONFIG"

"$ROOT/tools/prepare-runtime-src.sh"

MINIMAL="ssa,simd,debugger_agent,eventpipe,sgen_major_marksweep_conc"

log "configure Mono pour la Vita"
cmake -S "$SRC/src/mono" -B "$OUT/mono" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/vita.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE="$CONFIG" \
  -DGC_SUSPEND=coop \
  -DMONO_LIB_NAME=monosgen-2.0 -DMONO_SHARED_LIB_NAME=monosgen-2.0 \
  -DSTATIC_COMPONENTS=1 -DMONO_COMPONENTS_RID=vita-arm \
  -DCLR_CMAKE_HOST_ARCH=arm \
  -DMONO_ARM_FPU=vfp-hard \
  -DENABLE_MINIMAL="$MINIMAL" \
  -DDISABLE_SHARED_LIBS=1 -DDISABLE_EXECUTABLES=1 \
  > "$OUT/mono-configure.log" 2>&1 || { tail -30 "$OUT/mono-configure.log"; exit 1; }

log "build Mono"
ninja -C "$OUT/mono" > "$OUT/mono-build.log" 2>&1 || { grep -E 'error|FAILED' "$OUT/mono-build.log" | head -30; exit 1; }

log "System.Native pour la Vita (vita/native)"
cmake -S "$ROOT/vita/native" -B "$OUT/native" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/vita.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE="$CONFIG" \
  > "$OUT/native-configure.log" 2>&1 || { tail -20 "$OUT/native-configure.log"; exit 1; }
ninja -C "$OUT/native" > "$OUT/native-build.log" 2>&1 || { grep -E 'error|FAILED' "$OUT/native-build.log" | head -30; exit 1; }
grep -h 'gen-native-stubs' "$OUT/native-build.log" | sed 's/^/  /' || true

log "configure et build de l'eboot vide (vita/empty)"
cmake -S "$ROOT/vita/empty" -B "$OUT/empty" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE="$CONFIG" \
  -DMONO_BUILD="$OUT/mono" \
  > "$OUT/empty-configure.log" 2>&1 || { tail -20 "$OUT/empty-configure.log"; exit 1; }
ninja -C "$OUT/empty" > "$OUT/empty-build.log" 2>&1 || {
  grep -oE "undefined reference to \`[^']*'" "$OUT/empty-build.log" | sort | uniq -c | sort -rn | head -40
  grep -E 'error|FAILED' "$OUT/empty-build.log" | head -20
  exit 1; }

log "bibliothèques et eboot produits :"
find "$OUT/mono" "$OUT/native" -name '*.a' | sed "s|$ROOT/||" | sort
ls -l "$OUT/empty/eboot.bin" "$OUT/empty/pkprobe-empty.vpk" | sed "s|$ROOT/||"
log "terminé"
