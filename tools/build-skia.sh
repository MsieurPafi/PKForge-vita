#!/usr/bin/env bash
# Piste UI (phase 6.2) : builde libSkiaSharp en raster seul (pas de GPU, pas de
# PDF, pas de HarfBuzz), en bibliothèques statiques.
#
#   Vita : clang de l'hôte, cible armv7-a NEON hard-float, en-têtes et libs de
#          VitaSDK (freetype, libpng, zlib, expat) -> build/vita/skia/
#          Clang et pas GCC : avec GCC, le pipeline raster de Skia n'utilise
#          jamais NEON (UI_STUDY.md §1).
#   Dev  : DEV=1, Linux x64, clang et libs système -> build/dev/skia/ (G0)
#   ARM=1  : Linux ARM hard-float pour G0-ARM (tools/g0-arm.sh skia), raster
#          seul, clang et les .deb armhf d'Ubuntu -> build/g0arm/skia/
#   GPU=1 : U2, avec Ganesh en OpenGL ES 2 par EGL -> build/<cible>/skia-gl/.
#          Vita : en-têtes de PVR_PSP2 (tools/fetch-pvr.sh) ; G0 : Mesa (libegl-dev, libgles-dev).
#
# Sorties : libSkiaSharp.a, libskia.a, libskottie.a… et
# libSkiaSharp-stubs.a (vita/skia/stubs.cpp : GPU, JPEG, WebP).
# Prérequis : tools/fetch-skia.sh, ninja, clang, python3 (gn : voir plus bas).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SKIA="$ROOT/external/skia"
log() { printf '[build-skia] %s\n' "$*"; }
[ -f "$SKIA/BUILD.gn" ] || { echo "ERREUR : lance d'abord tools/fetch-skia.sh" >&2; exit 1; }
# gn : $GN, sinon celui du PATH, sinon le binaire que Skia télécharge lui-même
# dans external/skia/bin (bin/fetch-gn, rien d'installé sur le système).
if [ -z "${GN:-}" ]; then
  if command -v gn > /dev/null; then GN=gn
  else
    [ -x "$SKIA/bin/gn" ] || { log "gn absent : external/skia/bin/fetch-gn"; (cd "$SKIA" && python3 bin/fetch-gn); }
    GN="$SKIA/bin/gn"
  fi
fi
CLANG="${CLANG:-clang}"
command -v "$CLANG" > /dev/null || { echo "ERREUR : clang introuvable" >&2; exit 1; }

# Ce qui est commun : raster CPU seul, polices FreeType lues dans un dossier.
COMMON='is_official_build=true is_debug=false is_static_skiasharp=true
skia_enable_ganesh=false skia_enable_graphite=false skia_use_gl=false skia_use_vulkan=false
skia_enable_pdf=false skia_use_harfbuzz=false skia_use_icu=false
skia_use_libjpeg_turbo_decode=false skia_use_libjpeg_turbo_encode=false
skia_use_libwebp_decode=false skia_use_libwebp_encode=false
skia_use_fontconfig=false skia_use_freetype=true skia_enable_fontmgr_custom_directory=true
skia_enable_fontmgr_custom_empty=false skia_enable_fontmgr_custom_embedded=false
skia_use_system_freetype2=true skia_use_system_libpng=true skia_use_system_zlib=true
skia_use_expat=true skia_use_system_expat=true skia_enable_svg=true
skia_use_piex=false skia_use_dng_sdk=false skia_use_sfntly=false skia_use_wuffs=false skia_use_xps=false
skia_enable_skottie=true'

# U2 : Ganesh en GLES2 par EGL. GrGLMakeNativeInterface_egl lie les fonctions
# GL de base en statique et ne demande que les extensions à eglGetProcAddress
# (l'EGL 1.4 de PVR_PSP2 ne rend pas les fonctions communes avec ES 1.1).
GPU_INC=""
SUFFIX=""
if [ "${GPU:-0}" = 1 ]; then
  SUFFIX="-gl"
  COMMON="${COMMON/skia_enable_ganesh=false/skia_enable_ganesh=true}"
  COMMON="${COMMON/skia_use_gl=false/skia_use_gl=true}"
  COMMON="$COMMON skia_use_egl=true skia_use_x11=false skia_gl_standard=\"gles\""
  if [ "${DEV:-0}" != 1 ]; then
    [ -f "$ROOT/external/pvr/include/EGL/egl.h" ] || { echo "ERREUR : lance d'abord tools/fetch-pvr.sh" >&2; exit 1; }
    GPU_INC=", \"-I$ROOT/external/pvr/include\""
  fi
fi

if [ "${DEV:-0}" = 1 ]; then
  OUT="$ROOT/build/dev/skia$SUFFIX"
  ARGS="$COMMON target_os=\"linux\" target_cpu=\"x64\" cc=\"$CLANG\" cxx=\"${CLANG}++\"
extra_cflags=[\"-I/usr/include/freetype2\"]"
elif [ "${ARM:-0}" = 1 ]; then
  # Même génération de code que la Vita (cortex-a9, NEON, Thumb-2, enums de 4 octets).
  OUT="$ROOT/build/g0arm/skia"
  TC="$ROOT/build/g0arm/skia-tc"
  LIBS="$ROOT/build/g0arm/armhf-libs"
  mkdir -p "$TC"
  FLAGS="--target=arm-linux-gnueabihf -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb"
  printf '#!/bin/sh\nexec %s %s "$@"\n' "$CLANG" "$FLAGS" > "$TC/vclang"
  printf '#!/bin/sh\nexec %s++ %s "$@"\n' "$CLANG" "$FLAGS" > "$TC/vclang++"
  chmod +x "$TC/vclang" "$TC/vclang++"
  ARGS="$COMMON target_os=\"linux\" target_cpu=\"arm\" cc=\"$TC/vclang\" cxx=\"$TC/vclang++\" ar=\"arm-linux-gnueabihf-ar\"
extra_cflags=[\"-I$LIBS/usr/include\", \"-I$LIBS/usr/include/freetype2\", \"-I$LIBS/usr/include/arm-linux-gnueabihf\"]"
else
  [ -n "${VITASDK:-}" ] && [ -x "$VITASDK/bin/arm-vita-eabi-gcc" ] || { echo "ERREUR : VITASDK n'est pas défini" >&2; exit 1; }
  OUT="$ROOT/build/vita/skia$SUFFIX"
  TC="$ROOT/build/vita/skia-tc"
  GCCV="$("$VITASDK/bin/arm-vita-eabi-gcc" -dumpversion)"
  CXXINC="$VITASDK/arm-vita-eabi/include/c++/$GCCV"
  mkdir -p "$TC"
  # Wrappers : la cible de la Vita (comme arm-vita-eabi-gcc : cortex-a9, NEON,
  # hard-float, Thumb-2), la libstdc++ et newlib de VitaSDK, et le TLS émulé
  # (__emutls_*), que VitaSDK utilise au lieu de __aeabi_read_tp.
  # Après les arguments de gn, qui ajoute -fPIC : -fno-pic (vita-elf-create refuse
  # les relocations GOT).
  # Enums : arm-vita-eabi-gcc les fait « small » (-fshort-enums), clang en int.
  # On garde int : l'API C de SkiaSharp et sa partie managée supposent des enums
  # de 4 octets (static_assert de src/c/sk_structs.cpp). Côté FreeType, libpng et
  # expat (compilés par GCC), les enums des structures publiques sont des codes
  # sur 4 octets ou suivis d'un champ aligné sur 4 : même disposition (UI_STUDY.md).
  FLAGS="--target=armv7a-none-eabihf -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -femulated-tls -D__vita__=1 --sysroot=$VITASDK/arm-vita-eabi"
  # Polices du gestionnaire par défaut (SKTypeface.Default) : le dossier d'app.
  # FreeType minimal 2.11.1 sans le drapeau SK_FREETYPE_DLOPEN : FreeType est lié
  # statiquement, Skia n'a pas à chercher de fonctions par dlopen (absent de la Vita).
  LATE='-fno-pic -DSK_FONT_FILE_PREFIX=\"ux0:data/pkprobe/fonts/\" -DSK_FREETYPE_MINIMUM_RUNTIME_VERSION=0x020B0100'
  printf '#!/bin/sh\nexec %s %s -isystem %s "$@" %s\n' "$CLANG" "$FLAGS" "$VITASDK/arm-vita-eabi/include" "$LATE" > "$TC/vclang"
  printf '#!/bin/sh\nexec %s++ %s -nostdinc++ -isystem %s -isystem %s/arm-vita-eabi -isystem %s/backward -isystem %s "$@" %s\n' \
    "$CLANG" "$FLAGS" "$CXXINC" "$CXXINC" "$CXXINC" "$VITASDK/arm-vita-eabi/include" "$LATE" > "$TC/vclang++"
  chmod +x "$TC/vclang" "$TC/vclang++"
  # ninja ne voit pas un changement de drapeaux dans les wrappers : build complet.
  sum="$(cat "$TC/vclang" "$TC/vclang++" | cksum)"
  if [ "$(cat "$TC/sum" 2>/dev/null)" != "$sum" ]; then
    log "wrappers changés : build complet"
    rm -rf "$OUT"
    echo "$sum" > "$TC/sum"
  fi
  # SK_BUILD_FOR_UNIX : sans __linux__ ni __unix__, Skia se croirait sur Mac.
  # compat/ : le sys/mman.h de vita/native (mmap échoue en ENOSYS, Skia relit le fichier)
  # et le dlfcn.h de vita/skia (déclarations seules, pas de chargement dynamique).
  ARGS="$COMMON target_os=\"linux\" target_cpu=\"arm\" cc=\"$TC/vclang\" cxx=\"$TC/vclang++\"
ar=\"$VITASDK/bin/arm-vita-eabi-ar\"
extra_cflags=[\"-DSK_BUILD_FOR_UNIX\", \"-I$ROOT/vita/skia/compat\", \"-I$ROOT/vita/native/compat\", \"-I$VITASDK/arm-vita-eabi/include/freetype2\"$GPU_INC]"
fi

mkdir -p "$(dirname "$OUT")"
log "gn gen ${OUT#$ROOT/}"
"$GN" gen "$OUT" --root="$SKIA" --args="$(echo $ARGS)" > "$OUT.gn.log" 2>&1 || { cat "$OUT.gn.log"; exit 1; }
log "ninja SkiaSharp (log : ${OUT#$ROOT/}.log)"
ninja -C "$OUT" SkiaSharp > "$OUT.log" 2>&1 || { grep -E "error|FAILED" "$OUT.log" | head -30; exit 1; }

# Stubs bruyants (vita/skia/stubs.cpp : GPU, JPEG, WebP), pour les deux cibles.
log "stubs bruyants : vita/skia/stubs.cpp"
if [ "${DEV:-0}" = 1 ]; then CXX="${CLANG}++"; AR=ar
elif [ "${ARM:-0}" = 1 ]; then CXX="$TC/vclang++"; AR=arm-linux-gnueabihf-ar; else CXX="$TC/vclang++"; AR="$VITASDK/bin/arm-vita-eabi-ar"; fi
"$CXX" -std=c++17 -O2 -fno-exceptions -fno-rtti -DSK_RELEASE $([ "${DEV:-0}${ARM:-0}" != 00 ] || echo -DSK_BUILD_FOR_UNIX) \
  $([ "${GPU:-0}" = 1 ] && echo -DPKPROBE_SKIA_GPU=1) -I"$SKIA" \
  -c "$ROOT/vita/skia/stubs.cpp" -o "$OUT/stubs.o"
rm -f "$OUT/libSkiaSharp-stubs.a"
"$AR" rcs "$OUT/libSkiaSharp-stubs.a" "$OUT/stubs.o"
ls -l "$OUT"/*.a | awk '{printf "[build-skia]   %8d Ko  %s\n", $5/1024, $NF}' | sed "s|$ROOT/||"
log "terminé"
