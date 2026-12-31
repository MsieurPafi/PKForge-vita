# Sourcé par build-host.sh et run-dev.sh : copie les données d'une app managée
# listées dans managed/<App>/appdata.txt (« source destination » par ligne,
# sources relatives aux ressources de PKForge.App, ou à external/PKHeX avec
# « pkhex: »). Une destination qui finit par / est un dossier : la source est
# alors un motif.
# Un son AAC en WAV 16 bits (host/son.c ne décode pas l'AAC, D45). afconvert est dans macOS.
en_wav() {
  if command -v ffmpeg > /dev/null; then ffmpeg -v error -y -i "$1" -c:a pcm_s16le -f wav "$2" < /dev/null
  elif command -v afconvert > /dev/null; then afconvert -f WAVE -d LEI16 "$1" "$2"
  else echo "ERREUR : il faut ffmpeg (ou afconvert sur macOS) pour $1" >&2; return 1; fi
}

copy_appdata() {
  local app="$1" dest="$2" list="$ROOT/managed/$1/appdata.txt"
  local pkforge="$ROOT/external/PKForge" racine src dst f n
  [ -f "$list" ] || return 0
  rm -rf "$dest/assets" # reconstruit en entier, puis regroupé dans assets.pak
  while read -r src dst; do
    case "$src" in ''|'#'*) continue ;; esac
    racine="$pkforge/src/PKForge.App/Resources" wav=
    case "$src" in wav:*) wav=1; src="${src#wav:}" ;; esac
    case "$src" in pkhex:*) racine="$pkforge/external/PKHeX"; src="${src#pkhex:}" ;; esac
    # $src sans guillemets : c'est peut-être un motif.
    f=("$racine"/$src)
    [ -f "${f[0]}" ] || { echo "ERREUR : ${f[0]} introuvable ($list)" >&2; return 1; }
    n=${#f[@]}
    case "$dst" in */) mkdir -p "$dest/$dst" ;; *) mkdir -p "$dest/$(dirname "$dst")" ;; esac
    if [ -n "$wav" ]; then en_wav "${f[0]}" "$dest/$dst"; else cp "${f[@]}" "$dest/$dst"; fi
    printf '[appdata] %s : %s (%d)\n' "$app" "$dst" "$n"
  done < "$list"
  # Les icônes d'objets, que PKForge télécharge sur Android.
  [ "$app" != PkForgeApp ] || python3 "$ROOT/tools/item-icons.py" "$pkforge/external/PKHeX" "$dest/assets/items"
  # assets/ part en un seul fichier (tools/pack-assets.py) ; les autres dossiers restent tels quels.
  if [ -d "$dest/assets" ]; then
    python3 "$ROOT/tools/pack-assets.py" "$dest/assets" "$dest/assets.pak"
    rm -rf "$dest/assets"
  fi
  # Les cris, si tools/fetch-cris.sh a tourné (D45). Sans eux, les fiches sont muettes.
  if [ "$app" = PkForgeApp ]; then
    if [ -f "$ROOT/external/cris/cris.pak" ]; then cp "$ROOT/external/cris/cris.pak" "$dest/"
    else printf '[appdata] pas de cris (tools/fetch-cris.sh)\n'; fi
    # Les portraits et animations du parc (D50). Sans eux : cadre vide, sprites fixes.
    if [ -f "$ROOT/external/pmd/pmd.pak" ]; then cp "$ROOT/external/pmd/pmd.pak" "$dest/"
    else printf '[appdata] pas d’images PMDCollab (tools/fetch-pmd.sh)\n'; fi
  fi
}
