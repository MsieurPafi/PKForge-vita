# Hôte pkprobe. Pour l'instant : build G0 (machine de dev) uniquement.
# Le build Vita (vita_create_self / vita_create_vpk) arrive en phase 3.
cmake_minimum_required(VERSION 3.20)
project(pkprobe C)

set(PKPROBE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(MONO_BUILD "${PKPROBE_ROOT}/build/dev/mono" CACHE PATH "build Mono (tools/build-runtime-dev.sh)")
set(NATIVE_BUILD "${PKPROBE_ROOT}/build/dev/native" CACHE PATH "build System.Native")
set(RUNTIME_SRC "${PKPROBE_ROOT}/external/dotnet/src/runtime/src")

set(SYSTEM_NATIVE_A "${NATIVE_BUILD}/System.Native/libSystem.Native.a")
set(PINVOKE_TABLE "${CMAKE_CURRENT_BINARY_DIR}/pinvoke_table.c")
add_custom_command(
  OUTPUT "${PINVOKE_TABLE}"
  COMMAND "${PKPROBE_ROOT}/tools/gen-pinvoke-table.sh" "${SYSTEM_NATIVE_A}" "${PINVOKE_TABLE}"
  DEPENDS "${SYSTEM_NATIVE_A}" "${PKPROBE_ROOT}/tools/gen-pinvoke-table.sh"
  COMMENT "table P/Invoke statique")

add_executable(pkprobe main.c pinvoke.c empreinte.c entrees.c dlopen_guard.c echantillons.c veille.c "${PINVOKE_TABLE}")
target_include_directories(pkprobe PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${RUNTIME_SRC}/native/public")

# AOT : objets et table d'enregistrement de tools/build-aot.sh.
include("${PKPROBE_ROOT}/host/aot.cmake")
pkprobe_link_aot(pkprobe)
include("${PKPROBE_ROOT}/host/dllpack.cmake")
pkprobe_link_dllpack(pkprobe)
include("${PKPROBE_ROOT}/host/compression.cmake")
pkprobe_link_compression(pkprobe "${NATIVE_BUILD}/Common")
include("${PKPROBE_ROOT}/host/son.cmake")
pkprobe_link_son(pkprobe)

set(MONO_MINI "${MONO_BUILD}/mono/mini")
# Les composants sont trouvés par symbole à l'init : il faut tout lier.
set(MONO_WHOLE
  "${MONO_MINI}/libmonosgen-2.0.a"
  "${MONO_MINI}/libmono-component-marshal-ilgen-static.a"
  "${MONO_MINI}/libmono-component-debugger-stub-static.a"
  "${MONO_MINI}/libmono-component-diagnostics_tracing-stub-static.a"
  "${MONO_MINI}/libmono-component-hot_reload-stub-static.a")
# G0-ARM : profileur AOT de Mono, pour tools/g0-arm.sh profile.
option(PKPROBE_AOT_PROFILER "lie le profileur AOT de Mono" OFF)
if(PKPROBE_AOT_PROFILER)
  target_compile_definitions(pkprobe PRIVATE PKPROBE_HAVE_AOT_PROFILER=1)
  list(APPEND MONO_WHOLE "${MONO_BUILD}/mono/profiler/libmono-profiler-aot.a")
endif()
set(OTHER_LIBS
  "${SYSTEM_NATIVE_A}"
  "${MONO_BUILD}/mono/minipal/minipal/libminipal.a"
  "${MONO_BUILD}/_deps/fetchzlibng-build/libz.a")

if(APPLE)
  # ld64 : pas de --whole-archive ni de --wrap. Le garde dlopen est inactif
  # sur macOS (non testé à ce jour, voir docs/PROGRESS.md).
  foreach(lib ${MONO_WHOLE})
    target_link_libraries(pkprobe PRIVATE "-Wl,-force_load,${lib}")
  endforeach()
  target_compile_definitions(pkprobe PRIVATE PKPROBE_NO_DLOPEN_GUARD=1)
  target_link_libraries(pkprobe PRIVATE ${OTHER_LIBS} m pthread
    "-framework CoreFoundation" "-framework Foundation")
else()
  # U1 : SkiaSharp (tools/build-skia.sh avec DEV=1), libs système d'Ubuntu.
  include("${PKPROBE_ROOT}/host/skia.cmake")
  # U2 : -DPKPROBE_SKIA_GPU=ON lie le build GPU (build/dev/skia-gl) et Mesa.
  option(PKPROBE_SKIA_GPU "Skia avec Ganesh GLES2 (U2)" OFF)
  if(PKPROBE_SKIA_GPU)
    pkprobe_link_skia(pkprobe "${PKPROBE_ROOT}/build/dev/skia-gl" nm freetype png expat z stdc++ EGL GLESv2)
  else()
    # G0-ARM (tools/g0-arm.sh) donne son propre build de Skia.
    set(PKPROBE_SKIA_DIR "${PKPROBE_ROOT}/build/dev/skia" CACHE PATH "build raster de Skia")
    set(PKPROBE_SKIA_LIBS freetype png expat z stdc++ CACHE STRING "libs dont Skia dépend")
    pkprobe_link_skia(pkprobe "${PKPROBE_SKIA_DIR}" "${CMAKE_NM}" ${PKPROBE_SKIA_LIBS})
  endif()
  target_link_libraries(pkprobe PRIVATE
    "-Wl,--whole-archive" ${MONO_WHOLE} "-Wl,--no-whole-archive"
    ${OTHER_LIBS} m pthread dl
    # D4 : la Vita n'a pas de dlopen, toute tentative est loguée et refusée.
    "-Wl,--wrap=dlopen")
endif()
