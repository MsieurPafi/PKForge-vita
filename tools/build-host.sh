#!/usr/bin/env bash
# Phase 3 : builde l'hôte pkprobe pour la Vita (eboot.bin et VPK, titre
# PKFP00001) et prépare le dossier à envoyer sur la console :
#   build/vita/app/            -> ux0:data/pkprobe/
#     lib/*.dll                BCL du pack android-arm + CoreLib (D8 : chemins relatifs)
#     Hello.dll…               apps managées (managed/<App>), côte à côte
#     box1.pk3…                données des apps (managed/<App>/*.pk3)
#     lib.txt                  noms des .dll de lib/, lus au démarrage
#     app.txt                  « <App>.dll [APP_ARGS] » : la première app est lancée
#
# Usage : tools/build-host.sh [App...]   (Hello par défaut)
#   ex. tools/build-host.sh Hello Battery : Hello est lancée, Battery est
#   prête (écrire « Battery.dll » dans app.txt sur la console pour la lancer).
# Variables : VITASDK (obligatoire), CONFIG=Debug|Release (Debug par défaut),
#   APP_ARGS : arguments de la première app dans app.txt,
#   ex. APP_ARGS="saves/emerald.sav --pk3 box1.pk3" tools/build-host.sh PkProbe Battery
#   APP_ENV : variables NOM=valeur mises devant, lues par l'hôte,
#   ex. APP_ENV="PKPROBE_SKIA_BENCH=1 PKPROBE_CPU_MHZ=444" tools/build-host.sh SkiaProbe
#   GPU=1 : U2, hôte lié au build GPU de Skia (build/vita/skia-gl, GPU=1
#   tools/build-skia.sh) et à PVR_PSP2 (tools/fetch-pvr.sh) ; les modules
#   du pilote vont dans app/module/ (-> ux0:data/pkprobe/module).
#   PACK_DLL=0 : envoie les .dll telles quelles, au lieu de les compresser en
#   LZ4 (D28, tools/pack-dll.sh).
#   AOT=1 : lie dans l'eboot le code ARM de la BCL et des apps (tools/build-aot.sh),
#   utilisé avec PKPROBE_AOT=1 dans app.txt. L'eboot et tout build/vita/app/
#   (lib/ comprise) viennent du même build et s'envoient ensemble.
#   AOT=1 GPU=1 demande le budget mémoire étendu, donc le VPK installé (D29).
# tools/build-runtime.sh doit avoir tourné avant (Mono et System.Native).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/vita"
APPS=("${@:-Hello}")
CONFIG="${CONFIG:-Debug}"
PACK="$ROOT/external/packs/android-arm/runtimes/android-arm"

log() { printf '[build-host] %s\n' "$*"; }
# shellcheck source=tools/appdata.sh
. "$ROOT/tools/appdata.sh"

if [ -z "${VITASDK:-}" ] || [ ! -x "$VITASDK/bin/arm-vita-eabi-gcc" ]; then
  echo "ERREUR : VITASDK n'est pas défini ou incomplet (tools/fetch-vitasdk.sh l'installe)" >&2
  exit 1
fi
[ -f "$OUT/mono/mono/mini/libmonosgen-2.0.a" ] && [ -f "$OUT/native/libSystem.Native.a" ] \
  || { echo "ERREUR : lance d'abord tools/build-runtime.sh" >&2; exit 1; }
[ -d "$PACK/lib/net10.0" ] || { echo "ERREUR : pack android-arm absent, lance tools/fetch.sh" >&2; exit 1; }
export PATH="$VITASDK/bin:$PATH"

log "dossier à envoyer : build/vita/app/ (BCL android-arm)"
rm -rf "$OUT/app"
mkdir -p "$OUT/app/lib"
cp "$PACK"/lib/net10.0/*.dll "$OUT/app/lib/"
cp "$PACK/native/System.Private.CoreLib.dll" "$OUT/app/lib/"
(cd "$OUT/app/lib" && ls -- *.dll) > "$OUT/app/lib.txt"   # évite à l'hôte de lister lib/ (D28)
for app in "${APPS[@]}"; do
  log "app managée : managed/$app"
  # Ni numéro de commit ni date dans les .dll (PKHeX met l'heure du build) : les mêmes sources
  # donnent alors les mêmes .dll, et la liste de méthodes apprise sur la console (chauffe.txt)
  # reste bonne au commit suivant.
  REPRO=(-p:EnableSourceControlManagerQueries=false -p:IncludeSourceRevisionInInformationalVersion=false -p:SourceRevisionId=)
  dotnet build "$ROOT/managed/$app" -c Release -nologo -v q "${REPRO[@]}" > "$OUT/$app-build.log" 2>&1 \
    || { tail -20 "$OUT/$app-build.log"; exit 1; }
  cp "$ROOT/managed/$app/bin/Release/net10.0/"*.dll "$OUT/app/"
  for d in "$ROOT/managed/$app/"*.pk3; do
    if [ -f "$d" ]; then log "  données : $(basename "$d")"; cp "$d" "$OUT/app/"; fi
  done
  copy_appdata "$app" "$OUT/app"
  # .dll à précharger pendant le démarrage de Mono (D28, tools/g0-arm.sh profile).
  if [ "${PACK_DLL:-1}" = 1 ] && [ -f "$ROOT/managed/$app/$app.preload" ]; then cp "$ROOT/managed/$app/$app.preload" "$OUT/app/"; fi
done
if [ "${GPU:-0}" = 1 ]; then
  log "modules PVR_PSP2 : app/module/"
  mkdir -p "$OUT/app/module"
  cp "$ROOT/external/pvr/module/"*.suprx "$OUT/app/module/"
fi
# PKForge seule : la vraie app, sans parcours de test.
[ "${APPS[0]}" != PkForgeApp ] || APP_ARGS="${APP_ARGS:---accueil --jouer}"
echo "${APP_ENV:+$APP_ENV }${APPS[0]}.dll${APP_ARGS:+ $APP_ARGS}" > "$OUT/app/app.txt"
log "app.txt : $(cat "$OUT/app/app.txt")"

# L'eboot vient après les .dll : en AOT, il contient leur code compilé.
AOT_DIR=""
if [ "${AOT:-0}" = 1 ]; then
  AOT_DIR="$OUT/aot"
  "$ROOT/tools/build-aot-cross.sh"
  "$ROOT/tools/build-aot.sh" "$OUT/app" "$AOT_DIR"
fi

"$ROOT/tools/fetch-miniaudio.sh"
if [ "${PACK_DLL:-1}" = 1 ]; then
  # Après l'AOT, qui lit les .dll d'origine.
  "$ROOT/tools/pack-dll.sh" "$OUT/app" "$OUT/app/lib"
else
  "$ROOT/tools/fetch-lz4.sh"
fi

# Le run 52 est parti avec un Mono en -O0 : tout le C# en était ralenti.
mono_config="$(sed -n 's/^CMAKE_BUILD_TYPE:[^=]*=//p' "$OUT/mono/CMakeCache.txt")"
[ "$mono_config" = "$CONFIG" ] || {
  echo "ERREUR : Mono est compilé en $mono_config, l'hôte en $CONFIG. Relance CONFIG=$CONFIG tools/build-runtime.sh" >&2; exit 1; }

log "eboot de l'hôte (vita/host), configuration $CONFIG"
cmake -S "$ROOT/vita/host" -B "$OUT/host" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE="$CONFIG" \
  -DPKPROBE_SKIA_GPU="$([ "${GPU:-0}" = 1 ] && echo ON || echo OFF)" \
  -DPKPROBE_AOT_DIR="$AOT_DIR" \
  > "$OUT/host-configure.log" 2>&1 || { tail -20 "$OUT/host-configure.log"; exit 1; }
ninja -C "$OUT/host" > "$OUT/host-build.log" 2>&1 || {
  grep -oE "undefined reference to \`[^']*'" "$OUT/host-build.log" | sort | uniq -c | sort -rn | head -40
  grep -E 'error|FAILED' "$OUT/host-build.log" | head -20
  exit 1; }

ls -l "$OUT/host/eboot.bin" "$OUT/host/pkprobe.vpk" | sed "s|$ROOT/||"
log "$(ls "$OUT/app/lib" | wc -l | tr -d ' ') assemblies dans lib/, $(du -sh "$OUT/app" | cut -f1) en tout"
log "terminé"
