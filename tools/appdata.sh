# Sourcé par build-host.sh et run-dev.sh : copie les données d'une app managée
# listées dans managed/<App>/appdata.txt (« source destination » par ligne,
# sources relatives aux ressources de PKForge.App, ou à external/PKHeX avec
# « pkhex: »). Une destination qui finit par / est un dossier : la source est
# alors un motif.
copy_appdata() {
  local app="$1" dest="$2" list="$ROOT/managed/$1/appdata.txt"
  local pkforge="$ROOT/external/PKForge" racine src dst f n
  [ -f "$list" ] || return 0
  rm -rf "$dest/assets" # reconstruit en entier, puis regroupé dans assets.pak
  while read -r src dst; do
    case "$src" in ''|'#'*) continue ;; esac
    racine="$pkforge/src/PKForge.App/Resources"
    case "$src" in pkhex:*) racine="$pkforge/external/PKHeX"; src="${src#pkhex:}" ;; esac
    # $src sans guillemets : c'est peut-être un motif.
    f=("$racine"/$src)
    [ -f "${f[0]}" ] || { echo "ERREUR : ${f[0]} introuvable ($list)" >&2; return 1; }
    n=${#f[@]}
    case "$dst" in */) mkdir -p "$dest/$dst" ;; *) mkdir -p "$dest/$(dirname "$dst")" ;; esac
    cp "${f[@]}" "$dest/$dst"
    printf '[appdata] %s : %s (%d)\n' "$app" "$dst" "$n"
  done < "$list"
  # assets/ part en un seul fichier (tools/pack-assets.py) ; les autres dossiers restent tels quels.
  if [ -d "$dest/assets" ]; then
    python3 "$ROOT/tools/pack-assets.py" "$dest/assets" "$dest/assets.pak"
    rm -rf "$dest/assets"
  fi
}
