# Sourcé par build-host.sh et run-dev.sh : copie les données d'une app managée
# listées dans managed/<App>/appdata.txt (« source destination » par ligne,
# sources relatives aux ressources de PKForge.App, ou à external/PKHeX avec
# « pkhex: »). Une destination qui finit par / est un dossier : la source est
# alors un motif. « fronts:N » : les portraits Showdown des N premières espèces.
copy_appdata() {
  local app="$1" dest="$2" list="$ROOT/managed/$1/appdata.txt"
  local pkforge="$ROOT/external/PKForge" racine src dst f n
  [ -f "$list" ] || return 0
  while read -r src dst; do
    case "$src" in ''|'#'*) continue ;; esac
    racine="$pkforge/src/PKForge.App/Resources"
    case "$src" in pkhex:*) racine="$pkforge/external/PKHeX"; src="${src#pkhex:}" ;; esac
    n=0
    if [ "${src#fronts:}" != "$src" ]; then
      mkdir -p "$dest/$dst"
      # Colonnes : espèce-forme, nom du fichier, drapeaux (1 = portrait présent).
      for f in $(awk -F '\t' -v max="${src#fronts:}" '{ split($1, e, "-") }
          e[1] >= 1 && e[1] <= max && e[2] == "0" && $3 % 2 { print $2 }' "$pkforge/src/PKForge.Domain/Resources/showdownsprites.tsv"); do
        cp "$racine/Showdown/front/$f.png" "$dest/$dst"
        n=$((n + 1))
      done
      printf '[appdata] %s : %s (%d)\n' "$app" "$dst" "$n"
      continue
    fi
    # $src sans guillemets : c'est peut-être un motif.
    for f in "$racine"/$src; do
      [ -f "$f" ] || { echo "ERREUR : $f introuvable ($list)" >&2; return 1; }
      case "$dst" in
        */) mkdir -p "$dest/$dst"; cp "$f" "$dest/$dst" ;;
        *) mkdir -p "$dest/$(dirname "$dst")"; cp "$f" "$dest/$dst" ;;
      esac
      n=$((n + 1))
    done
    printf '[appdata] %s : %s (%d)\n' "$app" "$dst" "$n"
  done < "$list"
}
