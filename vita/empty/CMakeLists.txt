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
include("${PKPROBE_ROOT}/vita/mono-link.cmake")

add_executable(pkprobe-empty main.c p2_native.c)
# Place pour les données SCE de vita-elf-create, comme vita/host.
target_link_options(pkprobe-empty PRIVATE "-Wl,-T,${PKPROBE_ROOT}/vita/host/sce-reserve.ld")
pkprobe_vita_link(pkprobe-empty)

vita_create_self(eboot.bin pkprobe-empty UNSAFE)
vita_create_vpk(pkprobe-empty.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME})
