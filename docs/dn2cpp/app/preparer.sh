#!/usr/bin/env bash
# Prépare l'app dn2cpp à partir de la v1 (managed/PkForgeApp) : PKForge corrigé, projet, .dll et données.
# À relancer tel quel quand la v1 change : tout est repris de ce dépôt, rien n'est copié à la main.
# Un patch qui ne s'applique plus arrête le script ; c'est le seul travail à refaire.
# Usage : preparer.sh <dossier de travail>   ->  <dossier>/out (les .dll, pour convertir.sh) et <dossier>/run (données)
# DOTNET10 : dotnet du SDK 10. PKFORGE_SRC : dépôt PKForge déjà cloné (facultatif, évite un téléchargement).
set -euo pipefail
R="$(cd "$(dirname "$0")/../../.." && pwd)"; D="$R/docs/dn2cpp"
mkdir -p "${1:?dossier de travail}"; W="$(cd "$1" && pwd)"; : "${DOTNET10:=/usr/bin/dotnet}"
log() { printf '[preparer] %s\n' "$*"; }
G=(git -c user.name=pkforge-vita -c user.email=pkforge-vita@invalid -c advice.detachedHead=false)
COMMIT="$(sed -n 's/^PKFORGE_COMMIT="${PKFORGE_COMMIT:-\([0-9a-f]*\)}"$/\1/p' "$R/tools/fetch.sh")"
P="$W/external/PKForge"; X="$P/external/PKHeX"

# Refaits seulement si un patch a changé : la compilation de PKForge reste en cache.
sceau="$( { echo "$COMMIT"; cat "$R"/patches/pkforge/*.patch "$R"/patches/pkhex/*.patch "$D"/*.patch "$D"/comparaison/graine.patch "$D"/examen/examen.patch; } | cksum)"
if [ "$(cat "$W/sceau" 2>/dev/null || true)" != "$sceau" ]; then
  if [ ! -d "$P/.git" ]; then
    log "PKForge @ $COMMIT"
    "${G[@]}" clone -q --no-checkout "${PKFORGE_SRC:-https://github.com/sofianeelhor/PKForge}" "$P"
  fi
  "${G[@]}" -C "$P" checkout -q -f "$COMMIT"; "${G[@]}" -C "$P" clean -q -fd
  "${G[@]}" -C "$P" submodule update -q --init --force --depth 1 external/PKHeX external/PKHeX-Plugins
  "${G[@]}" -C "$X" clean -q -fd
  log "patchs de la v1"
  "${G[@]}" -C "$P" am -q --keep-cr "$R"/patches/pkforge/*.patch
  "${G[@]}" -C "$X" am -q --keep-cr "$R"/patches/pkhex/*.patch
  log "patchs de dn2cpp"
  for p in pkforge pkforge-saves pkforge-accueil pkforge-parc examen/examen; do "${G[@]}" -C "$P" apply "$D/$p.patch"; done
  for p in pkhex comparaison/graine; do "${G[@]}" -C "$X" apply "$D/$p.patch"; done
  echo "$sceau" > "$W/sceau"
fi

log "projet : managed/PkForgeApp, avec Natif.cs et Out.cs à la place du pont de Mono"
rm -rf "$W/projet.neuf"; mkdir -p "$W/projet.neuf/managed/Common"
cp -r "$R/managed/PkForgeApp" "$W/projet.neuf/managed/"
patch -s -p1 -d "$W/projet.neuf" < "$D/app/app.patch"
cp "$D/app/Natif.cs" "$D/app/Out.cs" "$W/projet.neuf/managed/Common/"
cp "$D/app/AppJson.cs" "$D/app/EssaiBanque.cs" "$D/app/Epreuve4.cs" "$D/examen/Examen.cs" "$W/projet.neuf/managed/PkForgeApp/"
# Deux Main (l'app et l'examen), et la SkiaSharp de Linux pour l'app sous .NET, qui sert de référence.
sed 's#</Project>##' "$R/managed/Directory.Build.props" > "$W/projet.neuf/managed/Directory.Build.props"
cat >> "$W/projet.neuf/managed/Directory.Build.props" <<'X'
  <PropertyGroup>
    <StartupObject>PKForge.App.Hote.Programme</StartupObject>
    <RuntimeIdentifier>linux-x64</RuntimeIdentifier><SelfContained>false</SelfContained>
  </PropertyGroup>
  <ItemGroup><PackageReference Include="SkiaSharp.NativeAssets.Linux.NoDependencies" Version="3.116.1" /></ItemGroup>
</Project>
X
rsync -a --checksum --delete --exclude obj --exclude bin "$W/projet.neuf/managed/" "$W/managed/"; rm -rf "$W/projet.neuf"
env -u DOTNET_ROOT "$DOTNET10" build "$W/managed/PkForgeApp/PkForgeApp.csproj" -c Release -v q -nologo -o "$W/out"

log "données de l'app"
ln -sfn "$R/tools" "$W/tools"
for f in cris pmd; do [ ! -d "$R/external/$f" ] || ln -sfn "$R/external/$f" "$W/external/$f"; done
donnees="$( { echo "$sceau"; cat "$R/tools/appdata.sh" "$R/managed/PkForgeApp/appdata.txt"; ls "$W"/external/cris/ "$W"/external/pmd/ 2>/dev/null || true; } | cksum)"
if [ "$(cat "$W/run/.donnees" 2>/dev/null || true)" != "$donnees" ]; then
  mkdir -p "$W/run"
  # shellcheck source=/dev/null
  (ROOT="$W"; . "$W/tools/appdata.sh"; copy_appdata PkForgeApp "$W/run") > "$W/appdata.log"
  echo "$donnees" > "$W/run/.donnees"
fi
log "prêt : $W/out et $W/run"
