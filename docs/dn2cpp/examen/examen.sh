#!/usr/bin/env bash
# Épreuve 2 de l'examen, sur PC : Examen.cs sous .NET puis sous dn2cpp, journaux et saves comparés.
# Usage : examen.sh <dossier contenant saves/>
#   PKFORGE  checkout de PKForge avec pkforge.patch, pkhex.patch, pkforge-saves.patch, comparaison/graine.patch et examen.patch
#   DN2CPP   checkout de MsieurPafi/dn2cpp, branche vita, CLI compilé en Release ; DOTNET10, DOTNET11, LIEN, TRAVAIL : voir comparer.sh
set -euo pipefail
SAVES="$(cd "${1:?dossier}" && pwd)/saves"; ICI="$(cd "$(dirname "$0")" && pwd)"; C="$ICI/../comparaison"
: "${PKFORGE:?}" "${DN2CPP:?}" "${DOTNET10:=/usr/bin/dotnet}" "${DOTNET11:?}" "${LIEN:=}" "${TRAVAIL:=/tmp/examen}" "${CMAKE_ARGS:=}"
P=$TRAVAIL; mkdir -p "$P/projet"
cp "$ICI/Examen.cs" "$P/projet/"
cat > "$P/projet/Examen.csproj" <<X
<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup><TargetFramework>net10.0</TargetFramework><OutputType>Exe</OutputType><Nullable>enable</Nullable><ImplicitUsings>enable</ImplicitUsings><InvariantGlobalization>true</InvariantGlobalization><UseAppHost>false</UseAppHost></PropertyGroup><ItemGroup><ProjectReference Include="$PKFORGE/external/PKHeX/PKHeX.Core/PKHeX.Core.csproj" /><ProjectReference Include="$PKFORGE/src/PKForge.Engine/PKForge.Engine.csproj" /></ItemGroup></Project>
X
env -u DOTNET_ROOT "$DOTNET10" build "$P/projet/Examen.csproj" -c Release -v q -nologo -o "$P/out"
if [ -z "${SANS_CONVERSION:-}" ]; then
  echo "== conversion"
  R=(); for f in "$P"/out/*.dll; do [ "$(basename "$f")" = Examen.dll ] || R+=(-r "$f"); done
  while read -r t; do R+=(--reflection-root "$t"); done < "$C/racines.txt"
  "$DOTNET11" "$DN2CPP/src/Dn2Cpp.Cli/bin/Release/net11.0/dn2cpp.dll" "$P/out/Examen.dll" "${R[@]}" --auto-ref --link-xml "$C/link.xml" --reflection-root System.Enum -o "$P/cpp" > "$P/conversion.log" 2>&1 || { tail -5 "$P/conversion.log" >&2; exit 1; }
  # shellcheck disable=SC2086
  cmake -S "$DN2CPP/runtime" -B "$P/build" -G Ninja -DDN2CPP_APP_DIR="$P/cpp" -DDN2CPP_APP_NAME=Examen -DDN2CPP_GC_BACKEND=upstream -DCMAKE_BUILD_TYPE=Release -DDN2CPP_APP_LINK_FLAGS="$LIEN" $CMAKE_ARGS > "$P/cmake.log"
  ninja -C "$P/build" > "$P/ninja.log" || { grep -m5 'error:\|undefined' "$P/ninja.log" >&2; exit 1; }
fi
echo "== comparaison"
for m in net dn2cpp; do rm -rf "${P:?}/$m"; mkdir -p "$P/$m"; cp -r "$SAVES" "$P/$m/saves"; done
env -u DOTNET_ROOT "$DOTNET10" "$P/out/Examen.dll" "$P/net/" > "$P/net.log" 2> "$P/net.err" || true
"$P/build/Examen" "$P/dn2cpp/" > "$P/dn2cpp.log" 2> "$P/dn2cpp.err" || true
RC=0
diff "$P/net.log" "$P/dn2cpp.log" > "$P/ecarts.diff" && echo "journal : $(wc -l < "$P/net.log") lignes, IDENTIQUE" || { RC=1; echo "journal DIFFERENT, voir $P/ecarts.diff"; }
diff -r "$P/net" "$P/dn2cpp" && echo "saves : IDENTIQUES" || { RC=1; echo "saves DIFFERENTES"; }
tail -1 "$P/net.log"
exit $RC
