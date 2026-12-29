#!/usr/bin/env bash
# Compile le C++ produit par dn2cpp pour la Vita avec clang, en une bibliothèque statique.
# clang relit l'en-tête précompilé (230 Mo) sept fois plus vite que GCC : 15 minutes au lieu de 2 heures.
# -fshort-enums -fsigned-char : comme GCC de VitaSDK, qui compile le reste. Les types entiers concordent.
# Usage : compiler-genere.sh <dossier généré> <dossier de sortie> [-O2|-Os]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
gen="$(cd "$1" && pwd)"; mkdir -p "$2"; out="$(cd "$2" && pwd)"; opt="${3:--O2}"
RADICAL="${RADICAL:?dépôt Radical}"; DN2CPP="${DN2CPP:?dépôt dn2cpp}"
cxx="$ROOT/build/vita/skia-tc/vclang++"
[ -x "$cxx" ] || { echo "ERREUR : lance d'abord tools/build-skia.sh (il crée $cxx)" >&2; exit 1; }
defs="DN2CPP_USE_BOEHM_GC=1 DN2CPP_NULL_CHECKS=1 DN2CPP_ARITH_CHECKS=1 GC_NOT_DLL=1 GC_THREADS=1 ALL_INTERIOR_POINTERS=1 NO_EXECUTE_PERMISSION=1
GC_NO_THREADS_DISCOVERY=1 IGNORE_DYNAMIC_LOADING=1 GC_DONT_REGISTER_MAIN_STATIC_DATA=1 GC_BUILTIN_ATOMIC=1 NDEBUG"
{
  echo "cxx = $cxx"
  echo "flags = $opt -std=gnu++17 -fshort-enums -fsigned-char -fexceptions -ffunction-sections -fdata-sections -fno-strict-aliasing -fwrapv -ffp-contract=off -fno-math-errno -fno-trapping-math -g0 -w $(printf -- '-D%s ' $defs) -I$RADICAL/runtime -I$RADICAL/runtime/dn2cpp -I$DN2CPP/runtime/core -I$DN2CPP/third_party/bdwgc-upstream/include -I$gen"
  echo 'rule pch'; echo '  command = $cxx $flags -x c++-header $in -o $out'
  echo 'rule cc'; echo '  command = $cxx $flags -include-pch generated.pch -c $in -o $out'
  echo 'rule entree'; echo '  command = $cxx $flags -include-pch generated.pch -c $in -o $out && $$VITASDK/bin/arm-vita-eabi-objcopy --redefine-sym main=_Z15dn2cpp_app_mainiPPc $out'
  echo 'rule ar'; echo '  command = rm -f $out && $$VITASDK/bin/arm-vita-eabi-ar rcs $out @$out.rsp'; echo '  rspfile = $out.rsp'; echo '  rspfile_content = $in'
  echo "build generated.pch: pch $gen/generated.h"
  objs=""
  for f in "$gen"/generated*.cpp; do
    b="$(basename "$f" .cpp)"; r=cc; [ "$b" = generated ] && r=entree
    echo "build $b.o: $r $f | generated.pch"; objs="$objs $b.o"
  done
  echo "build libapp_gen.a: ar$objs"
} > "$out/build.ninja"
ninja -C "$out" -k 0
