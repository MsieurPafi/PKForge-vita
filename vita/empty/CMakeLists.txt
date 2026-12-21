# Phase 1 : eboot « vide » qui lie Mono pour la Vita (tools/build-runtime.sh
# d'abord). Construit par tools/build-runtime.sh --eboot.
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
set(RUNTIME_SRC "${PKPROBE_ROOT}/build/vita/runtime-src/src")

add_executable(pkprobe-empty main.c)
target_include_directories(pkprobe-empty PRIVATE "${RUNTIME_SRC}/native/public")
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
  vita-shim
  "${MONO_BUILD}/mono/minipal/minipal/libminipal.a"
  "${MONO_BUILD}/_deps/fetchzlibng-build/libz.a"
  pthread m stdc++
  SceLibKernel_stub SceKernelThreadMgr_stub SceSysmem_stub SceAppMgr_stub
  SceProcessmgr_stub SceRtc_stub)

add_subdirectory("${PKPROBE_ROOT}/vita/shim" vita-shim)

vita_create_self(eboot.bin pkprobe-empty UNSAFE)
vita_create_vpk(pkprobe-empty.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME})
