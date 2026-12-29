#!/usr/bin/env bash
# Fait tourner les tests de PKForge et de PKHeX sous .NET puis sous dn2cpp, et compare.
# Usage : comparer.sh <pkhex|engine|domain>
#   PKFORGE  checkout de PKForge avec pkforge.patch, pkhex.patch et comparaison/*.patch appliqués
#   DN2CPP   checkout de dn2cpp (Radical, format.patch, temps-reel.patch), CLI compilé en Release
#   DOTNET10 dotnet du SDK 10 ; DOTNET11 dotnet du SDK 11 (dn2cpp)
#   LIEN     objets natifs à lier (AES de PKForge, SystemNative_MkdTemp), séparés par « ; »
#   TRAVAIL  dossier de travail ; CMAKE_ARGS et LANCEUR (qemu-arm) pour l'ARM
set -euo pipefail
S="${1:?suite}"; ICI="$(cd "$(dirname "$0")" && pwd)"
: "${PKFORGE:?}" "${DN2CPP:?}" "${DOTNET10:=dotnet}" "${DOTNET11:?}" "${LIEN:=}" "${TRAVAIL:=/tmp/comparaison}" "${CMAKE_ARGS:=}" "${LANCEUR:=}"
SUP=(); RAC=(--reflection-root System.Enum)
case $S in
  engine) D=$PKFORGE/tests/PKForge.Engine.Tests; SUP=(--cut PKForge.Engine.Tests.HallOfFameServiceTests::AForeignSessionIsNotSupportedRatherThanACastThatThrows);;
  domain) D=$PKFORGE/tests/PKForge.Domain.Tests;;
  pkhex)  D=$PKFORGE/external/PKHeX/Tests/PKHeX.Core.Tests;;
  *) echo "suite inconnue : $S" >&2; exit 2;;
esac
if [ "$S" != domain ]; then
  RAC+=(--link-xml "$ICI/link.xml")
  while read -r t; do RAC+=(--reflection-root "$t"); done < "$ICI/racines.txt"
fi
N=$(basename "$D"); P=$TRAVAIL/$S; mkdir -p "$P/gen" "$P/projet"
echo "== $N : lanceur sans réflexion"
cp "$ICI/Generateur.cs" "$P/gen/"
echo '<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup><TargetFramework>net10.0</TargetFramework><OutputType>Exe</OutputType><Nullable>enable</Nullable><ImplicitUsings>enable</ImplicitUsings></PropertyGroup></Project>' > "$P/gen/Gen.csproj"
"$DOTNET10" build "$D/$N.csproj" -c Release -v q -nologo
"$DOTNET10" build "$P/gen/Gen.csproj" -c Release -v q -nologo -o "$P/gen/out"
"$DOTNET10" "$P/gen/out/Gen.dll" "$D/bin/Release/net10.0/$N.dll" "$P/projet/Cas.g.cs"
PLUS=""; [ "$S" = pkhex ] && PLUS="<Compile Include=\"$ICI/FluentAssertions.cs;$ICI/Corpus.cs\" />"
cat > "$P/projet/T.csproj" <<X
<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup><TargetFramework>net10.0</TargetFramework><OutputType>Exe</OutputType><AssemblyName>$N</AssemblyName><Nullable>disable</Nullable><ImplicitUsings>enable</ImplicitUsings><LangVersion>preview</LangVersion><NoWarn>\$(NoWarn);CS8632;CS1591;xUnit1000;xUnit1004;xUnit1013;xUnit1026;xUnit1031;xUnit1051;xUnit2013</NoWarn><UseAppHost>false</UseAppHost><StartupObject>Lanceur</StartupObject><InvariantGlobalization>true</InvariantGlobalization><GenerateAssemblyInfo>false</GenerateAssemblyInfo><AllowUnsafeBlocks>true</AllowUnsafeBlocks></PropertyGroup><ItemGroup><Compile Include="$ICI/Lanceur.cs;$ICI/Assert.cs" />$PLUS<Compile Include="$D/**/*.cs" Exclude="$D/bin/**;$D/obj/**" /><PackageReference Include="xunit.extensibility.core" Version="2.9.3" />
$(grep -o '<ProjectReference Include="[^"]*"' "$D/$N.csproj" | sed "s#Include=\"#Include=\"$D/#; s#\\\\#/#g; s#\$# />#")
</ItemGroup></Project>
X
SORTIE=$D/bin/dn-$S; "$DOTNET10" build "$P/projet/T.csproj" -c Release -v q -nologo -o "$SORTIE"
echo "== conversion"
REFS=(); for f in "$SORTIE"/*.dll; do [ "$f" = "$SORTIE/$N.dll" ] || REFS+=(-r "$f"); done
"$DOTNET11" "$DN2CPP/src/Dn2Cpp.Cli/bin/Release/net11.0/dn2cpp.dll" "$SORTIE/$N.dll" "${REFS[@]}" --auto-ref -o "$P/cpp" "${RAC[@]}" "${SUP[@]}" > "$P/conversion.log" 2>&1 || { tail -5 "$P/conversion.log" >&2; exit 1; }
# shellcheck disable=SC2086
cmake -S "$DN2CPP/runtime" -B "$P/build" -G Ninja -DDN2CPP_APP_DIR="$P/cpp" -DDN2CPP_APP_NAME=T -DDN2CPP_GC_BACKEND=upstream -DCMAKE_BUILD_TYPE=Release -DDN2CPP_APP_LINK_FLAGS="$LIEN" $CMAKE_ARGS > "$P/cmake.log"
ninja -C "$P/build" > "$P/ninja.log" || { grep -m5 'error:\|undefined' "$P/ninja.log" >&2; exit 1; }
cp "$P/build/T" "$SORTIE/T"; cd "$SORTIE"
echo "== comparaison"
RC=0
"$DOTNET10" "$N.dll" > "$P/net.log" || true; $LANCEUR ./T > "$P/dn2cpp.log" || true
diff "$P/net.log" "$P/dn2cpp.log" > "$P/ecarts.diff" && echo "$(tail -1 "$P/net.log") : IDENTIQUE" || { RC=1; echo "DIFFERENT, voir $P/ecarts.diff"; }
if [ "$S" = pkhex ]; then
  "$DOTNET10" "$N.dll" --corpus "$PKFORGE/external/PKHeX/Tests" > "$P/corpus.net"; $LANCEUR ./T --corpus "$PKFORGE/external/PKHeX/Tests" > "$P/corpus.dn2cpp"
  # GP et GE enregistrent l'heure courante : deux passages .NET diffèrent aussi.
  diff <(grep -v '^SAVE G[PE] ' "$P/corpus.net") <(grep -v '^SAVE G[PE] ' "$P/corpus.dn2cpp") > "$P/corpus.diff" && echo "corpus : $(wc -l < "$P/corpus.net") lignes, IDENTIQUE" || { RC=1; echo "corpus DIFFERENT"; }
fi
exit $RC
