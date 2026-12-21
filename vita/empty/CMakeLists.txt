# Eboot « vide » : phase 1 (Mono lié, arène de code VM) et phase 2 (System.Native
# lié avec la table P/Invoke complète, tests p2_native.c). Construit par
# tools/build-runtime.sh.
cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED ENV{VITASDK})
  message(FATAL_ERROR "VITASDK n'est pas défini")
endif()
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

project(pkprobe-empty C)

set(VITA_APP_NAME "PKProbe")
set(VITA_TITLEID  "PKFP00001")
set(VITA_VERSION  "00.01")

set(PKPROBE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(MONO_BUILD "${PKPROBE_ROOT}/build/vita/mono" CACHE PATH "build Mono Vita")
set(NATIVE_BUILD "${PKPROBE_ROOT}/build/vita/native" CACHE PATH "build System.Native Vita")
set(RUNTIME_SRC "${PKPROBE_ROOT}/build/vita/runtime-src/src")
set(LIBS_SRC "${RUNTIME_SRC}/native/libs")

# Table P/Invoke statique (D4) : tous les SystemNative_* réels et stubs.
set(SN_A "${NATIVE_BUILD}/libSystem.Native.a")
set(SN_STUBS_A "${NATIVE_BUILD}/libSystem.Native-stubs.a")
set(PINVOKE_TABLE "${CMAKE_CURRENT_BINARY_DIR}/pinvoke_table.c")
add_custom_command(
  OUTPUT "${PINVOKE_TABLE}"
  COMMAND "${PKPROBE_ROOT}/tools/gen-pinvoke-table.sh" "${SN_A}" "${PINVOKE_TABLE}" "${CMAKE_NM}" "${SN_STUBS_A}"
  DEPENDS "${SN_A}" "${SN_STUBS_A}" "${PKPROBE_ROOT}/tools/gen-pinvoke-table.sh"
  COMMENT "table P/Invoke statique")

add_executable(pkprobe-empty main.c p2_native.c "${PINVOKE_TABLE}")
target_include_directories(pkprobe-empty PRIVATE
  "${RUNTIME_SRC}/native/public"
  "${PKPROBE_ROOT}/host"                       # pinvoke.h
  "${PKPROBE_ROOT}/vita/native"                # pal_config.h de la Vita
  "${LIBS_SRC}/System.Native" "${LIBS_SRC}/Common" "${RUNTIME_SRC}/native")
target_compile_definitions(pkprobe-empty PRIVATE "PALEXPORT=EXTERN_C" TARGET_UNIX TARGET_VITA _GNU_SOURCE)
target_compile_options(pkprobe-empty PRIVATE -Wall)

set(MONO_MINI "${MONO_BUILD}/mono/mini")
set(MONO_WHOLE
  "${MONO_MINI}/libmonosgen-2.0.a"
  "${MONO_MINI}/libmono-component-marshal-ilgen-static.a"
  "${MONO_MINI}/libmono-component-debugger-stub-static.a"
  "${MONO_MINI}/libmono-component-diagnostics_tracing-stub-static.a"
  "${MONO_MINI}/libmono-component-hot_reload-stub-static.a")

target_link_libraries(pkprobe-empty PRIVATE
  "-Wl,--whole-archive" ${MONO_WHOLE} "-Wl,--no-whole-archive"
  "${SN_A}" "${SN_STUBS_A}"
  vita-shim
  "${MONO_BUILD}/mono/minipal/minipal/libminipal.a"
  "${MONO_BUILD}/_deps/fetchzlibng-build/libz.a"
  pthread m stdc++
  SceLibKernel_stub SceKernelThreadMgr_stub SceSysmem_stub SceAppMgr_stub
  SceProcessmgr_stub SceRtc_stub)

add_subdirectory("${PKPROBE_ROOT}/vita/shim" vita-shim)
# Chemins ux0: et inodes (vita/shim/fs.c) : enveloppe open, stat, etc. de newlib.
separate_arguments(wrap_flags UNIX_COMMAND "${VITA_SHIM_WRAP_FLAGS}")
target_link_options(pkprobe-empty PRIVATE ${wrap_flags})

vita_create_self(eboot.bin pkprobe-empty UNSAFE)
vita_create_vpk(pkprobe-empty.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME})
