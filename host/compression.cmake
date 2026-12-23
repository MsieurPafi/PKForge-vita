# System.IO.Compression.Native réduit à zlib (GZipStream, DeflateStream) : le
# pal_zlib.c du runtime, sur le zlib-ng que Mono lie déjà. Pas de Brotli : un
# appel est refusé et logué par la table P/Invoke. PKForge en a besoin pour ses
# tables compressées (DexFacts).
#
# PAL_CONFIG_DIR : le dossier du pal_config.h de la cible.
function(pkprobe_link_compression target pal_config_dir)
  set(libs "${RUNTIME_SRC}/native/libs")
  add_library(pkprobe-zlib STATIC "${libs}/System.IO.Compression.Native/pal_zlib.c")
  target_include_directories(pkprobe-zlib PRIVATE
    "${pal_config_dir}" "${libs}/Common" "${RUNTIME_SRC}/native"
    "${MONO_BUILD}/_deps/fetchzlibng-build")
  target_compile_definitions(pkprobe-zlib PRIVATE "PALEXPORT=EXTERN_C" TARGET_UNIX _GNU_SOURCE)
  target_link_libraries(${target} PRIVATE pkprobe-zlib)
endfunction()
