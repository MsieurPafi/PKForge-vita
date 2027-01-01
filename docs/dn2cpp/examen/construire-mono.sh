#!/usr/bin/env bash
# Prépare une copie de la v1 (branche main) pour jouer l'épreuve 2 sous Mono, dans une app à part : titre PKMX00001,
# données dans ux0:data/pkmonox/. À lancer sur un worktree jetable : ses sources sont modifiées, rien n'est à committer.
# Usage : construire-mono.sh <worktree de main>, après tools/fetch.sh et CONFIG=Release tools/build-runtime.sh, puis :
#   APP_ENV="PKPROBE_JIT=1 PKPROBE_CPU_MHZ=444" APP_ARGS="examen/" CONFIG=Release tools/build-host.sh Examen
# Le paquet : build/vita/app -> app/, le VPK extrait -> paquet/, console-mono.sh, puis un fichier SHA256 du tout.
set -euo pipefail
V="$(cd "${1:?worktree de main}" && pwd)"; ICI="$(cd "$(dirname "$0")" && pwd)"
[ ! -e "$V/managed/Examen" ] || { echo "ERREUR : $V est déjà préparé" >&2; exit 1; }
sed -i 's#data/pkprobe#data/pkmonox#g' "$V/host/main.c" "$V/host/gpu.c"
sed -i 's/PKFP00001/PKMX00001/' "$V/vita/host/CMakeLists.txt"
# PKForge de la v1, avec le hasard et l'heure fixés, hors de external/.
P="$V/build/pkforge-examen"; mkdir -p "$P"
tar cf - --exclude=.git --exclude=bin --exclude=obj -C "$V/external/PKForge" . | tar xf - -C "$P"
(cd "$P/external/PKHeX" && patch -p1 < "$ICI/../comparaison/graine.patch")
(cd "$P" && patch -p1 < "$ICI/examen.patch")
E="$V/managed/Examen"; mkdir -p "$E"; cp "$ICI/Examen.cs" "$V/managed/PkForgeApp/Hote/Aes128.cs" "$E/"
# Comme dans la v1 : l'AES vient de PKForge.App, la bibliothèque crypto d'Android n'existe pas sur la Vita.
echo 'static class DebutMono { [System.Runtime.CompilerServices.ModuleInitializer] internal static void Init() => PKForge.App.Hote.Aes128.Installer(); }' > "$E/DebutMono.cs"
cat > "$E/Examen.csproj" <<'C'
<Project Sdk="Microsoft.NET.Sdk"><PropertyGroup><TargetFramework>net10.0</TargetFramework><OutputType>Exe</OutputType><Nullable>enable</Nullable><ImplicitUsings>enable</ImplicitUsings><InvariantGlobalization>true</InvariantGlobalization><TreatWarningsAsErrors>false</TreatWarningsAsErrors><NoWarn>$(NoWarn);CS0649</NoWarn><UseAppHost>false</UseAppHost></PropertyGroup><ItemGroup><ProjectReference Include="../../build/pkforge-examen/external/PKHeX/PKHeX.Core/PKHeX.Core.csproj" /><ProjectReference Include="../../build/pkforge-examen/src/PKForge.Engine/PKForge.Engine.csproj" /></ItemGroup></Project>
C
echo "prêt : $V"
