# System.Native pour la Vita (phase 2) : sources de dotnet/runtime au commit
# épinglé (build/vita/runtime-src, patchées par patches/runtime/), pal_config.h
# écrit à la main ici. Pas de configure.cmake : ses tests de lien croient
# présentes les fonctions que newlib déclare mais n'implémente pas (ENOSYS).
cmake_minimum_required(VERSION 3.20)
project(vita-system-native C)

set(PKPROBE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(RUNTIME_SRC "${PKPROBE_ROOT}/build/vita/runtime-src/src" CACHE PATH "sources patchées")
set(LIBS "${RUNTIME_SRC}/native/libs")
set(SN "${LIBS}/System.Native")

# Variantes WASI pour ce qui n'existe pas sur la Vita (processus, signaux,
# dlopen, points de montage, uid) : elles renvoient déjà des erreurs propres.
set(SOURCES
  pal_errno.c pal_io.c pal_memory.c pal_random.c pal_runtimeinformation.c
  pal_string.c pal_time.c pal_datetime.c pal_sysctl.c
  pal_threading.c
  pal_dynamicload_wasi.c pal_mount_wasi.c pal_process_wasi.c
  pal_signal_wasi.c pal_uid_wasi.c
  pal_autoreleasepool.c pal_environment.c pal_searchpath.c pal_log.c
  pal_iossupportversion.c pal_console_wasi.c)
# Réseau hors périmètre (CLAUDE.md, règle 8) : pal_networking.c et voisins ne
# sont pas compilés. Leurs points d'entrée sont des stubs bruyants générés
# (tools/gen-native-stubs.sh).
list(TRANSFORM SOURCES PREPEND "${SN}/")

add_library(System.Native STATIC ${SOURCES})
target_include_directories(System.Native BEFORE PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"          # notre pal_config.h
  "${CMAKE_CURRENT_SOURCE_DIR}/compat"   # sys/mman.h, sys/ioctl.h
  "${LIBS}/Common" "${RUNTIME_SRC}/native" "${SN}")
target_compile_definitions(System.Native PRIVATE
  TARGET_UNIX HOST_VITA TARGET_VITA _GNU_SOURCE "PALEXPORT=EXTERN_C")
target_compile_options(System.Native PRIVATE -Wall -Wno-unused-function)

# Stubs bruyants pour les points d'entrée absents (tools/gen-native-stubs.sh).
# La table P/Invoke (tools/gen-pinvoke-table.sh) lit les deux bibliothèques.
set(STUBS_C "${CMAKE_CURRENT_BINARY_DIR}/system_native_stubs.c")
add_custom_command(
  OUTPUT "${STUBS_C}"
  COMMAND "${PKPROBE_ROOT}/tools/gen-native-stubs.sh"
          "${SN}/entrypoints.c" "$<TARGET_FILE:System.Native>" "${STUBS_C}" "${CMAKE_NM}"
  DEPENDS System.Native "${SN}/entrypoints.c" "${PKPROBE_ROOT}/tools/gen-native-stubs.sh"
  COMMENT "stubs System.Native")
add_library(System.Native-stubs STATIC "${STUBS_C}")
