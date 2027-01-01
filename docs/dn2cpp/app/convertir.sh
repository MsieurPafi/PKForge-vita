#!/usr/bin/env bash
# Convertit PkForgeApp.dll en C++ avec dn2cpp (CoreLib linux-arm : la même conversion sert à la Vita
# et à qemu-arm). Environ 5 minutes. Usage : convertir.sh <dossier des .dll> <dossier de sortie>
# DN2CPP : MsieurPafi/dn2cpp, branche vita. CORELIB : System.Private.CoreLib.dll linux-arm de .NET 11, à côté des autres .dll du
# paquet microsoft.netcore.app.runtime.linux-arm : --auto-ref ne cherche que là (sinon « external generic types »).
set -euo pipefail
ici="$(cd "$(dirname "$0")" && pwd)"
refs=(-r "${CORELIB:?}"); for f in "$1"/*.dll; do [ "$(basename "$f")" = PkForgeApp.dll ] || refs+=(-r "$f"); done
opts=(); while read -r m; do opts+=(--cut "$m"); done < "$ici/coupures.txt"
while read -r t; do opts+=(--reflection-root "$t"); done < <(cat "$ici/../comparaison/racines.txt" "$ici/racines.txt")
dotnet "${DN2CPP:?}/src/Dn2Cpp.Cli/bin/Release/net11.0/dn2cpp.dll" "$1/PkForgeApp.dll" "${refs[@]}" --auto-ref --no-shared-generics \
  "${opts[@]}" --link-xml "$ici/../comparaison/link.xml" --link-xml "$ici/link.xml" --reflection-root System.Enum -o "$2"
