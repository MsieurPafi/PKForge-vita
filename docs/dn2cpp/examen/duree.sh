#!/usr/bin/env bash
# Épreuve 4 de l'examen (la durée), sous qemu-arm, avec la mémoire de la Vita imitée (memvita.c). Prépare l'essai console, ne le remplace pas :
# ni GPU, ni CDRAM, ni objets noyau, ni vrai malloc de newlib ici.
# Usage : duree.sh <PkForgeApp ARM> <dossier de données : etude.sav, box1.pk3, assets.pak, fonts/> <minutes> <dossier de sortie>
#   VITA_USER_MO  mémoire principale laissée au GC, en plus de 20 Mo contigus (110 : ce que l’essai 14 lui laissait avec l’écran)
#   SAVE          « etude.sav --pk3 box1.pk3 » par défaut ; QEMU : options de plus, par exemple « -E GC_PRINT_STATS=1 »
#                 SAVE=--accueil : depuis l’accueil, avec la plus grosse save de <donnees>/saves/. QEMU="-E GC_FREE_SPACE_DIVISOR=6" règle le ramassage
set -euo pipefail
app="$(realpath "${1:?app}")"; donnees="$(realpath "${2:?donnees}")"; minutes="${3:?minutes}"; mkdir -p "${4:?sortie}"; cd "$4"
cp -r "$donnees"/. .
export QEMU_LD_PREFIX="${QEMU_LD_PREFIX:-/usr/arm-linux-gnueabihf}"
export LD_LIBRARY_PATH="${SKIA:-$HOME/.nuget/packages/skiasharp.nativeassets.linux.nodependencies/3.116.1/runtimes/linux-arm/native}"
# malloc comme celui de newlib (les deux viennent de dlmalloc) : un seul tas, sans mmap ni cache. « malloc X Ko sur Y » montre alors
# s'il se morcelle ; sur la Vita, Y ne peut pas dépasser _newlib_heap_size_user (hote.cpp).
export GLIBC_TUNABLES=glibc.malloc.arena_max=1:glibc.malloc.mmap_max=0:glibc.malloc.tcache_count=0:glibc.malloc.mxfast=0
# DN2CPP_GC_INCREMENTAL=1 : comme sur la console, sinon le ménage se passe autrement.
rc=0
# shellcheck disable=SC2086
timeout $((${minutes%.*} * 60 + 900)) qemu-arm -E VITA_USER_MO="${VITA_USER_MO:-110}" -E DN2CPP_GC_INCREMENTAL=1 ${QEMU:-} \
  "$app" ${SAVE:-etude.sav --pk3 box1.pk3} --epreuve "$minutes" > log.txt 2> err.txt || rc=$?
grep -E 'E4|ECHEC|ERREUR' log.txt | grep -v 'E4 minute' | cut -c1-300 || true
grep 'E4 minute' log.txt | tail -1
[ "$rc" != 124 ] || echo "ECHEC : pas de fin (gel ?)"
tail -2 err.txt
exit "$rc"
