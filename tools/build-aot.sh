#!/usr/bin/env bash
# AOT : compile des assemblies en code ARM (objets à lier dans l'eboot) avec
# mono-aot-cross (tools/build-aot-cross.sh).
#
# Mode « normal » de Mono : ce qui est compilé d'avance vient de l'eboot, le
# reste (instances génériques absentes, méthodes refusées) passe par le JIT.
# Les .dll restent nécessaires sur la console, pour les métadonnées, et doivent
# être exactement celles compilées ici : le runtime compare leur MVID.
#
# Usage : tools/build-aot.sh <dossier d'app> <dossier de sortie>
#   <dossier d'app> contient lib/ (BCL) et les .dll des apps.
#   Sortie : <Assembly>.o, <Assembly>.log et aot_modules.c (enregistrement).
# Variables :
#   AOT_CROSS   mono-aot-cross à utiliser (build/aot/cross par défaut)
#   AOT_PREFIX  préfixe des binutils ($VITASDK/bin/arm-vita-eabi- par défaut)
#   AOT_BCL     assemblies de lib/ à compiler (défaut ci-dessous) ; toutes
#               celles des apps le sont
#   AOT_BCL_PROFIL  celles dont on ne compile que les méthodes des profils
#   JOBS        compilations en parallèle (nombre de cœurs par défaut)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
APP="$(cd "${1:?usage : tools/build-aot.sh <app> <sortie>}" && pwd)"
OUT="${2:?usage : tools/build-aot.sh <app> <sortie>}"
CROSS="${AOT_CROSS:-$ROOT/build/aot/cross/mono/mini/mono-aot-cross}"
PREFIX="${AOT_PREFIX:-${VITASDK:-}/bin/arm-vita-eabi-}"
JOBS="${JOBS:-$(getconf _NPROCESSORS_ONLN)}"
# BCL réellement chargée par Battery, PkProbe et PkForgeApp, hors façades sans code.
AOT_BCL="${AOT_BCL:-System.Private.CoreLib System.Collections System.Collections.Concurrent System.Linq System.Memory System.Text.Json System.Text.Encodings.Web System.Text.RegularExpressions System.Private.Uri System.IO.Pipelines System.ObjectModel System.ComponentModel.Primitives System.Collections.Immutable System.Runtime.Numerics System.ComponentModel System.ComponentModel.TypeConverter System.Collections.NonGeneric System.IO.Compression}"
# À peine touchées par PkForgeApp : seulement leurs méthodes vues dans les profils.
AOT_BCL_PROFIL="${AOT_BCL_PROFIL-System.Threading.Channels System.Diagnostics.DiagnosticSource System.Net.Http System.Net.Primitives System.Security.Cryptography System.Private.Xml System.Private.Xml.Linq}"
log() { printf '[build-aot] %s\n' "$*"; }

[ -x "$CROSS" ] || { echo "ERREUR : $CROSS absent, lance tools/build-aot-cross.sh" >&2; exit 1; }
[ -x "${PREFIX}as" ] || { echo "ERREUR : assembleur ${PREFIX}as introuvable" >&2; exit 1; }
sha() { if command -v sha256sum > /dev/null; then sha256sum "$@"; else shasum -a 256 "$@"; fi; }

dlls=()
for n in $AOT_BCL $AOT_BCL_PROFIL; do
  [ -f "$APP/lib/$n.dll" ] || { echo "ERREUR : $n.dll absent de lib/" >&2; exit 1; }
  dlls+=("$APP/lib/$n.dll")
done
for d in "$APP"/*.dll; do dlls+=("$d"); done

mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
# Une assembly dépend de la disposition des types des autres : tout est refait
# dès que l'une d'elles, ou le compilateur, change.
stamp="$( { sha "$CROSS" "${dlls[@]}"; echo "$PREFIX ${AOT_PROFILE_ONLY:-0} $AOT_BCL_PROFIL wrappers cle"; cat "$ROOT"/managed/*/*.aotprofile 2>/dev/null || true; } | sha | cut -c1-16)"
if [ "$(cat "$OUT/.stamp" 2>/dev/null || true)" = "$stamp" ]; then
  log "objets AOT à jour ($stamp)"
  exit 0
fi
rm -f "$OUT"/*.o "$OUT"/*.log "$OUT/.stamp"

# Profils de tools/g0-arm.sh profile : ils ajoutent les instances génériques
# vues à l'exécution. AOT_PROFILE_ONLY=1 ne garde que les méthodes du profil
# (image bien plus petite, le reste passe par le JIT).
# wrappers (patch 0028) : les passerelles vers le natif et les aides du runtime, que le
# mode normal laissait toutes au JIT (D43).
opts="static,nodebug,wrappers"
for p in "$ROOT"/managed/*/*.aotprofile; do
  if [ -f "$p" ]; then opts="$opts,profile=$p"; log "profil : ${p#$ROOT/}"; fi
done
[ "${AOT_PROFILE_ONLY:-0}" != 1 ] || opts="$opts,profile-only"

compile_one() {
  local dll="$1" name rc=0
  name="$(basename "$dll" .dll)"
  local tmp="$OUT/tmp-$name" seul=""
  case " $AOT_BCL_PROFIL " in *" $name "*) seul=",profile-only" ;; esac
  mkdir -p "$tmp"
  MONO_PATH="$APP/lib:$APP" "$CROSS" \
    "--aot=$opts$seul,tool-prefix=$PREFIX,temp-path=$tmp,outfile=$OUT/$name.o" "$dll" \
    > "$OUT/$name.log" 2>&1 || rc=$?
  rm -rf "$tmp"
  if [ $rc != 0 ] || [ ! -f "$OUT/$name.o" ]; then
    echo "ERREUR : AOT de $name (code $rc)" >&2
    tail -15 "$OUT/$name.log" >&2
    return 1
  fi
  printf '[build-aot]   %-34s %s, %s Ko de code et tables\n' "$name" \
    "$(grep -o 'Compiled: .*' "$OUT/$name.log")" "$("${PREFIX}size" "$OUT/$name.o" | awk 'NR==2 {print int($4/1024)}')"
}
export -f compile_one
export APP OUT CROSS PREFIX AOT_BCL_PROFIL opts
log "${#dlls[@]} assemblies, $JOBS en parallèle"
printf '%s\0' "${dlls[@]}" | xargs -0 -P "$JOBS" -I{} bash -c 'compile_one "$1"' _ {}

{
  echo "/* Généré par tools/build-aot.sh. */"
  echo "#include <mono/jit/jit.h>"
  symbols="$(cat "$OUT"/*.log | sed -n "s/^Linking symbol: '\(.*\)'\.$/\1/p" | sort)"
  for s in $symbols; do echo "extern void *$s;"; done
  echo "/* La liste de méthodes à préparer (host/chauffe.c) ne vaut que pour ce build. */"
  echo "extern const char probe_aot_cle[];"
  echo "const char probe_aot_cle[] = \"$stamp\";"
  echo "int probe_aot_register (void);"
  echo "int probe_aot_register (void)"
  echo "{"
  for s in $symbols; do echo "	mono_aot_register_module ((void **) $s);"; done
  echo "	return $(echo "$symbols" | wc -l | tr -d ' ');"
  echo "}"
} > "$OUT/aot_modules.c"
[ "$(grep -c '^extern void' "$OUT/aot_modules.c")" = "${#dlls[@]}" ] \
  || { echo "ERREUR : un module n'a pas de symbole d'enregistrement" >&2; exit 1; }
echo "$stamp" > "$OUT/.stamp"
log "total : $("${PREFIX}size" "$OUT"/*.o | awk 'NR>1 {t+=$1; d+=$2; b+=$3} END {printf "%.1f Mo de code, %.1f Mo de données", t/1048576, (d+b)/1048576}')"
