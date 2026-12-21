# Sourcé par build-host.sh et run-dev.sh : copie les données d'une app managée
# listées dans managed/<App>/appdata.txt (« source destination » par ligne,
# sources relatives aux ressources de PKForge.App).
copy_appdata() {
  local app="$1" dest="$2" list="$ROOT/managed/$1/appdata.txt"
  local res="$ROOT/external/PKForge/src/PKForge.App/Resources"
  [ -f "$list" ] || return 0
  local src dst
  while read -r src dst; do
    case "$src" in ''|'#'*) continue ;; esac
    [ -f "$res/$src" ] || { echo "ERREUR : $res/$src introuvable ($list)" >&2; return 1; }
    mkdir -p "$dest/$(dirname "$dst")"
    cp "$res/$src" "$dest/$dst"
    printf '[appdata] %s : %s\n' "$app" "$dst"
  done < "$list"
}
