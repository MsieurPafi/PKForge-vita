# Hôte pkprobe pour la Vita (phase 3) : host/main.c et host/pinvoke.c, les
# mêmes sources que G0, avec les branches __vita__. Construit par
# tools/build-host.sh, après tools/build-runtime.sh.
cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED ENV{VITASDK})
  message(FATAL_ERROR "VITASDK n'est pas défini")
endif()
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

project(pkprobe-host C)

set(VITA_APP_NAME "PKProbe")
set(VITA_TITLEID  "PKFP00001")
set(VITA_VERSION  "00.02")

set(PKPROBE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
include("${PKPROBE_ROOT}/vita/mono-link.cmake")

add_executable(pkprobe "${PKPROBE_ROOT}/host/main.c" "${PKPROBE_ROOT}/host/pinvoke.c")
pkprobe_vita_link(pkprobe)

vita_create_self(eboot.bin pkprobe UNSAFE)
vita_create_vpk(pkprobe.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME})
