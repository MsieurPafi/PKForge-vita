#!/usr/bin/env bash
# G0-ARM : la config Vita sur Linux ARM hard-float, exécutée par qemu-arm.
#
# G0 (x64) ne dit rien du backend ARM de Mono. Ici, le même mono-aot-cross
# (cible armv7-vita-eabi, mêmes choix de génération de code) compile les mêmes
# .dll android-arm que sur la console. Seuls trois offsets de threads
# diffèrent, d'où un deuxième build du compilateur. Comme G0, ça sert à itérer
# sans la console et ne valide rien (CLAUDE.md, règle 1) : ni les relocations de
# vita-elf-create, ni l'arène VM, ni la mémoire, ni les temps.
#
# Usage : tools/g0-arm.sh skia     (facultatif, avant build : ajoute SkiaProbe, en raster)
#         tools/g0-arm.sh build
#         tools/g0-arm.sh run interp|jit|aot <App> [args managés...]
#         tools/g0-arm.sh profile <App> [args managés...]
#            -> managed/<App>/<App>.aotprofile, repris par tools/build-aot.sh,
#               et <App>.preload, repris par tools/build-host.sh
# Paquets Ubuntu : qemu-user g++-arm-linux-gnueabihf ninja-build clang
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/g0arm"
SRC="$ROOT/build/vita/runtime-src"
PACK="$ROOT/external/packs/android-arm/runtimes/android-arm"
SYSROOT=/usr/arm-linux-gnueabihf
# APPS="PkForgeApp" pour ne builder qu'une app.
APPS="${APPS:-Hello Battery PkProbe}"
SKIA="$OUT/skia"
LIBS="$OUT/armhf-libs"
if [ -f "$SKIA/libSkiaSharp-stubs.a" ] && [ "$APPS" = "Hello Battery PkProbe" ]; then APPS="$APPS SkiaProbe"; fi
# shellcheck source=tools/appdata.sh
. "$ROOT/tools/appdata.sh"
log() { printf '[g0-arm] %s\n' "$*"; }
# step <journal> <commande...> : sortie dans un journal, montrée en cas d'échec
step() {
  local l="$OUT/$1.log"; shift
  "$@" > "$l" 2>&1 || { grep -E 'error|FAILED|undefined' "$l" | cut -c1-300 | head -20; tail -5 "$l" | cut -c1-300; exit 1; }
}

# Skia raster pour ARM, avec les bibliothèques armhf d'Ubuntu (rien n'est
# installé sur le système : les .deb sont extraits dans build/).
skia() {
  local mirror=http://ports.ubuntu.com/ubuntu-ports suite idx pkg path sum
  # shellcheck disable=SC1091
  suite="$(. /etc/os-release && echo "$VERSION_CODENAME")"
  if [ ! -f "$LIBS/.done" ]; then
    log "bibliothèques armhf ($suite)"
    rm -rf "$LIBS"; mkdir -p "$LIBS/deb"
    idx="$LIBS/deb/Packages"
    curl -fsSL "$mirror/dists/$suite/main/binary-armhf/Packages.gz" | gunzip > "$idx"
    for pkg in libfreetype-dev libpng-dev libexpat1-dev zlib1g-dev libbz2-dev libbrotli-dev; do
      read -r path sum < <(awk -v p="$pkg" '$1=="Package:"{ok=($2==p)} ok&&$1=="Filename:"{f=$2} ok&&$1=="SHA256:"{print f, $2; exit}' "$idx")
      curl -fsSL -o "$LIBS/deb/$pkg.deb" "$mirror/$path"
      echo "$sum  $LIBS/deb/$pkg.deb" | sha256sum -c --quiet
      dpkg-deb -x "$LIBS/deb/$pkg.deb" "$LIBS"
    done
    touch "$LIBS/.done"
  fi
  ARM=1 "$ROOT/tools/build-skia.sh"
}

build() {
  "$ROOT/tools/prepare-runtime-src.sh"
  "$ROOT/tools/fetch-lz4.sh"
  "$ROOT/tools/fetch-miniaudio.sh"
  mkdir -p "$OUT/app/lib"
  # -O2 et pas -O3 : avec le GCC 13 ARM d'Ubuntu, -O3 casse read_enum_value
  # (icall.c), voir D26. Mêmes options que CONFIG=Release sur la Vita. SGEN_SANS_SECTIONS :
  # les grands objets du GC comme sur la Vita (patches/runtime/0034).
  local tc=(-G Ninja "-DCMAKE_TOOLCHAIN_FILE=$ROOT/cmake/arm-linux.toolchain.cmake" -DCMAKE_BUILD_TYPE=Release
    "-DCMAKE_C_FLAGS_RELEASE=-O2 -g -DNDEBUG -DSGEN_SANS_SECTIONS" "-DCMAKE_CXX_FLAGS_RELEASE=-O2 -g -DNDEBUG")

  log "Mono (arm-linux-gnueabihf, config Vita)"
  step mono-configure cmake -S "$SRC/src/mono" -B "$OUT/mono" "${tc[@]}" \
    -DGC_SUSPEND=coop -DMONO_LIB_NAME=monosgen-2.0 -DMONO_SHARED_LIB_NAME=monosgen-2.0 \
    -DSTATIC_COMPONENTS=1 -DMONO_COMPONENTS_RID=linux-arm -DCLR_CMAKE_HOST_ARCH=arm \
    -DMONO_ARM_FPU=vfp-hard -DENABLE_MINIMAL=ssa,simd,debugger_agent,eventpipe,sgen_major_marksweep_conc \
    -DDISABLE_SHARED_LIBS=1 -DDISABLE_EXECUTABLES=1
  step mono-build ninja -C "$OUT/mono"

  log "System.Native"
  step native-configure cmake -S "$SRC/src/native/libs" -B "$OUT/native" "${tc[@]}" \
    "-DCMAKE_PROJECT_LibsNative_INCLUDE=$ROOT/cmake/system-native-only.cmake" \
    -DCLR_CMAKE_TARGET_ARCH=arm -DCLR_CMAKE_HOST_ARCH=arm -DSTATIC_LIBS_ONLY=1
  step native-build ninja -C "$OUT/native" System.Native-Static

  log "mono-aot-cross (offsets de ce build)"
  AOT_OUT="$OUT/aot" MONO_BUILD="$OUT/mono" "$ROOT/tools/build-aot-cross.sh"

  log "apps managées et BCL android-arm"
  rm -f "$OUT"/app/*.dll
  cp "$PACK"/lib/net10.0/*.dll "$PACK/native/System.Private.CoreLib.dll" "$OUT/app/lib/"
  local a
  for a in $APPS; do
    step "$a" dotnet build "$ROOT/managed/$a" -c Release -nologo -v q
    cp "$ROOT/managed/$a/bin/Release/net10.0/"*.dll "$OUT/app/"
  done
  cp "$ROOT"/managed/PkProbe/*.pk3 "$OUT/app/"
  for a in $APPS; do copy_appdata "$a" "$OUT/app"; done

  AOT_CROSS="$OUT/aot/cross/mono/mini/mono-aot-cross" AOT_PREFIX=/usr/bin/arm-linux-gnueabihf- \
    "$ROOT/tools/build-aot.sh" "$OUT/app" "$OUT/aotobj"

  log "hôte"
  step host-configure cmake -S "$ROOT/host" -B "$OUT/host" "${tc[@]}" \
    -DMONO_BUILD="$OUT/mono" -DNATIVE_BUILD="$OUT/native" -DPKPROBE_AOT_DIR="$OUT/aotobj" -DPKPROBE_AOT_PROFILER=ON \
    -DPKPROBE_SKIA_DIR="$SKIA" "-DPKPROBE_SKIA_LIBS=$(printf '%s;' "$LIBS"/usr/lib/arm-linux-gnueabihf/lib{freetype,png,expat,z,bz2,brotlidec,brotlicommon}.a)stdc++"
  step host-build ninja -C "$OUT/host"
  log "terminé"
}

run() {
  local mode="${1:?mode : interp, jit ou aot}" app="${2:?app}"; shift 2
  case "$mode" in
    interp) ;;
    jit) export PKPROBE_JIT=1 ;;
    aot) export PKPROBE_AOT=1 ;;
    *) echo "ERREUR : mode $mode inconnu" >&2; exit 1 ;;
  esac
  # Un dossier par app et par mode : les runs peuvent aller en parallèle.
  local dir="$OUT/run/$app-$mode"
  mkdir -p "$dir"
  cp -r "$OUT/app/." "$dir/"
  exec qemu-arm -L "$SYSROOT" "$OUT/host/pkprobe" "$dir" "$app.dll" "$@"
}

# Un profil par app : les méthodes que le JIT a compilées, dont les instances
# génériques que mono-aot-cross ne devine pas seul (tools/build-aot.sh).
profile() {
  local app="${1:?app}" out="$ROOT/managed/$1/$1.aotprofile"; shift
  local tmp; tmp="$(mktemp)"
  (PKPROBE_AOT_PROFILE="$tmp" run jit "$app" "$@") > "$OUT/profile-$app.log" 2>&1 \
    || log "$app a rendu une erreur (Battery : normal en JIT, D25), voir profile-$app.log"
  [ -s "$tmp" ] || { echo "ERREUR : profil vide" >&2; tail -5 "$OUT/profile-$app.log" >&2; exit 1; }
  mv "$tmp" "$out"; chmod 644 "$out"
  log "${out#$ROOT/} : $(wc -c < "$out" | tr -d ' ') octets"
  # <App>.preload : .dll ouvertes, dans l'ordre (host/dllpreload.h).
  local list="$ROOT/managed/$app/$app.preload" seen; seen="$(mktemp)"
  (PKPROBE_PRELOAD_OUT="$seen" run aot "$app" "$@") > "$OUT/preload-$app.log" 2>&1 || true
  awk '!vu[$0]++' "$seen" > "$list"
  log "${list#$ROOT/} : $(wc -l < "$list" | tr -d ' ') .dll"
}

case "${1:-}" in
  profile) shift; profile "$@" ;;
  skia) skia ;;
  build) build ;;
  run) shift; run "$@" ;;
  *) echo "usage : tools/g0-arm.sh skia | build | run interp|jit|aot <App> [args] | profile <App> [args]" >&2; exit 1 ;;
esac
