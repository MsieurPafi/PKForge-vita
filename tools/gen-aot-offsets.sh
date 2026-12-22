#!/usr/bin/env bash
# AOT : génère le fichier d'offsets du compilateur croisé (tailles, alignements
# et positions des champs du runtime sur la Vita).
#
# offsets-tool.py de Mono les calcule avec libclang et des en-têtes Android ou
# Apple. Ici, c'est le GCC de VitaSDK qui les donne, avec la ligne de commande
# exacte de chaque fichier du build Vita : mêmes macros, mêmes en-têtes newlib
# et mêmes enums courts que le runtime de la console. La liste des champs est
# celle de metadata/object-offsets.h.
#
# Usage : tools/gen-aot-offsets.sh <build Mono Vita> <fichier .h de sortie>
set -euo pipefail

BUILD="$1"
OUT="$2"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

cat > "$work/emit.h" <<'C'
#define EMIT(fmt, ...) __asm__ volatile ("\n->" fmt : : __VA_ARGS__)
#define DECL_OFFSET(s, f) EMIT ("DECL_OFFSET2(" #s "," #f ",%c0)", "i" (offsetof (s, f)));
#define DECL_OFFSET2(s, f, o)
#define DECL_SIZE(t) EMIT ("DECL_SIZE2(" #t ",%c0)", "i" (sizeof (t)));
#define DECL_SIZE2(t, s)
#define DECL_ALIGN2(n, a)
#define ALIGN(t) EMIT ("DECL_ALIGN2(" #t ",%c0)", "i" (offsetof (struct { char c; t v; }, v)));
C

# extrait <source du runtime> <corps de la fonction>
extract() {
  local src="$1" body="$2" name cmd
  name="$(basename "$src" .c)"
  cmd="$(ninja -C "$BUILD" -t commands mono/mini/libmonosgen-2.0.a | grep -E " -c [^ ]*/$src\$")"
  [ "$(printf '%s\n' "$cmd" | wc -l)" = 1 ] || { echo "ERREUR : commande de compilation de $src introuvable" >&2; return 1; }
  local path="${cmd##* -c }"
  {
    printf '#include <stddef.h>\n#include "%s"\n' "$path"
    printf '#undef DECL_OFFSET\n#undef DECL_OFFSET2\n#undef DECL_SIZE\n#undef DECL_SIZE2\n#undef DECL_ALIGN2\n'
    printf '#include "%s/emit.h"\n%s\n' "$work" "$body"
  } > "$work/$name-offsets.c"
  # Même commande, sans les dépendances ni la sortie d'origine.
  cmd="$(printf '%s\n' "$cmd" | sed -E 's/ -MD.*$//; s/ -Wl,-q//')"
  (cd "$BUILD" && $cmd -w -S -o "$work/$name.s" "$work/$name-offsets.c")
  sed -n 's/^->//p' "$work/$name.s" > "$work/$name.txt"
  [ -s "$work/$name.txt" ] || { echo "ERREUR : aucun offset pour $src" >&2; return 1; }
}

extract mono/metadata/metadata-cross-helpers.c '
void pkforge_offsets (void);
void pkforge_offsets (void)
{
	ALIGN (gint8) ALIGN (gint16) ALIGN (gint32) ALIGN (gint64)
	ALIGN (float) ALIGN (double) ALIGN (gpointer)
#define DISABLE_JIT_OFFSETS
#include <mono/metadata/object-offsets.h>
}'
extract mono/mini/mini-cross-helpers.c '
void pkforge_offsets (void);
void pkforge_offsets (void)
{
#define DISABLE_METADATA_OFFSETS
#include <mono/metadata/object-offsets.h>
}'
# Les types de base sont hors des gardes d'object-offsets.h, et MonoTypedRef
# est déclaré des deux côtés : une seule déclaration de chaque. abi-details.h
# en fait des constantes d'enum, un doublon ne compilerait pas.
metadata="$(LC_ALL=C sort -u "$work/metadata-cross-helpers.txt")"
jit="$(LC_ALL=C sort -u "$work/mini-cross-helpers.txt" | grep -vE '^DECL_SIZE2\((gint(8|16|32|64)|float|double|gpointer),')"

mkdir -p "$(dirname "$OUT")"
cat > "$work/out.h" <<H
/* Généré par tools/gen-aot-offsets.sh depuis $BUILD. */
#ifndef USED_CROSS_COMPILER_OFFSETS
#ifdef TARGET_ARM
#ifdef TARGET_VITA
#ifndef HAVE_BOEHM_GC
#define HAS_CROSS_COMPILER_OFFSETS
#if defined (USE_CROSS_COMPILE_OFFSETS) || defined (MONO_CROSS_COMPILE)
#if !defined (DISABLE_METADATA_OFFSETS)
#define USED_CROSS_COMPILER_OFFSETS
$metadata
#endif //disable metadata check
#ifndef DISABLE_JIT_OFFSETS
#define USED_CROSS_COMPILER_OFFSETS
$jit
#endif //disable jit check
#endif //cross compiler checks
#endif //gc check
#endif //TARGET_VITA
#endif //TARGET_ARM
#endif //USED_CROSS_COMPILER_OFFSETS check
H
cmp -s "$work/out.h" "$OUT" || cp "$work/out.h" "$OUT"
echo "[gen-aot-offsets] $(grep -c '^DECL_' "$OUT") déclarations -> $OUT"
