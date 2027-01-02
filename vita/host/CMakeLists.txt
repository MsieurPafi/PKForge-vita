# Hôte pkprobe pour la Vita (phase 3) : host/main.c et host/pinvoke.c, les
# mêmes sources que G0, avec les branches __vita__. Construit par
# tools/build-host.sh, après tools/build-runtime.sh.
cmake_minimum_required(VERSION 3.20)

if(NOT DEFINED ENV{VITASDK})
  message(FATAL_ERROR "VITASDK n'est pas défini")
endif()
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

project(pkprobe-host C)

set(VITA_APP_NAME "PKForge")
# Garder l'identifiant : un autre ferait une deuxième app à côté de celle installée.
set(VITA_TITLEID  "PKFP00001")
set(VITA_VERSION  "01.00")

set(PKPROBE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
include("${PKPROBE_ROOT}/vita/mono-link.cmake")

add_executable(pkprobe "${PKPROBE_ROOT}/host/main.c" "${PKPROBE_ROOT}/host/pinvoke.c" "${PKPROBE_ROOT}/host/empreinte.c" "${PKPROBE_ROOT}/host/entrees.c" "${PKPROBE_ROOT}/host/echantillons.c" "${PKPROBE_ROOT}/host/veille.c" "${PKPROBE_ROOT}/host/complet.c")
# host/veille.c note les fils démarrés, pour décrire un blocage.
target_link_options(pkprobe PRIVATE -Wl,--wrap=sceKernelStartThread)
# U1 : SkiaSharp (tools/build-skia.sh) et l'affichage par vita2d. Les libs de
# VitaSDK passent avant celles de pkprobe_vita_link (stdc++, pthread, zlib de Mono).
include("${PKPROBE_ROOT}/host/skia.cmake")
# U2 : -DPKPROBE_SKIA_GPU=ON lie le build GPU (build/vita/skia-gl) et les stubs
# de PVR_PSP2 (tools/fetch-pvr.sh). Les stubs « weak » se résolvent quand
# host/gpu.c charge les modules.
option(PKPROBE_SKIA_GPU "Skia avec Ganesh GLES2 (U2)" OFF)
if(PKPROBE_SKIA_GPU)
  set(PVR "${PKPROBE_ROOT}/external/pvr")
  if(NOT EXISTS "${PVR}/include/EGL/egl.h")
    message(FATAL_ERROR "PVR_PSP2 absent : lance tools/fetch-pvr.sh")
  endif()
  pkprobe_link_skia(pkprobe "${PKPROBE_ROOT}/build/vita/skia-gl" "${CMAKE_NM}" freetype bz2 png expat
    "${PVR}/lib/liblibGLESv2_stub_weak.a" "${PVR}/lib/liblibIMGEGL_stub_weak.a" "${PVR}/lib/liblibgpu_es4_ext_stub_weak.a")
  target_include_directories(pkprobe PRIVATE "${PVR}/include")
  # Table statique des fonctions GL du stub, pour le wrapper d'eglGetProcAddress.
  set(gl_table "${CMAKE_CURRENT_BINARY_DIR}/gl_table.c")
  add_custom_command(OUTPUT "${gl_table}"
    COMMAND "${PKPROBE_ROOT}/tools/gen-gl-table.sh" "${PVR}/lib/liblibGLESv2_stub_weak.a" "${gl_table}" "${CMAKE_NM}"
    DEPENDS "${PVR}/lib/liblibGLESv2_stub_weak.a" "${PKPROBE_ROOT}/tools/gen-gl-table.sh"
    COMMENT "table GL statique (PVR_PSP2)")
  target_sources(pkprobe PRIVATE "${gl_table}")
  target_include_directories(pkprobe PRIVATE "${PKPROBE_ROOT}/host")
  target_link_options(pkprobe PRIVATE -Wl,--wrap=eglGetProcAddress)
  # malloc_stats_fast de la libc de Sony (host/gpu.c, D49). Le stub entier
  # définit aussi malloc, fopen… et entrerait en conflit avec newlib : on n'en
  # prend que l'objet de cette fonction.
  set(sony_libc "$ENV{VITASDK}/arm-vita-eabi/lib/libSceLibc_stub_weak.a")
  set(sony_stats "${CMAKE_CURRENT_BINARY_DIR}/sony_malloc_stats.o")
  add_custom_command(OUTPUT "${sony_stats}"
    COMMAND "${CMAKE_AR}" p "${sony_libc}" SceLibc_SceLibc_malloc_stats_fast.wo > "${sony_stats}"
    DEPENDS "${sony_libc}"
    COMMENT "malloc_stats_fast de la libc de Sony")
  set_source_files_properties("${sony_stats}" PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
  target_sources(pkprobe PRIVATE "${sony_stats}")
else()
  pkprobe_link_skia(pkprobe "${PKPROBE_ROOT}/build/vita/skia" "${CMAKE_NM}" freetype bz2 png expat)
endif()
# Skia (clang) a des enums de 4 octets, VitaSDK (GCC) des enums « small » :
# voulu, voir tools/build-skia.sh. On coupe l'avertissement, répété par objet.
target_link_options(pkprobe PRIVATE -Wl,--no-enum-size-warning)
# Toujours au moins 16 Ko entre le code et les données, pour les données SCE
# de vita-elf-create (voir sce-reserve.ld).
target_link_options(pkprobe PRIVATE "-Wl,-T,${CMAKE_CURRENT_SOURCE_DIR}/sce-reserve.ld")
target_link_libraries(pkprobe PRIVATE vita2d SceGxm_stub SceDisplay_stub SceSysmodule_stub SceCommonDialog_stub SceAppUtil_stub ScePower_stub SceAppMgr_stub SceCtrl_stub SceTouch_stub SceIme_stub SceAudio_stub ScePgf_stub)
# AOT : AOT=1 tools/build-host.sh passe -DPKPROBE_AOT_DIR=build/vita/aot.
include("${PKPROBE_ROOT}/host/aot.cmake")
pkprobe_link_aot(pkprobe)
include("${PKPROBE_ROOT}/host/dllpack.cmake")
pkprobe_link_dllpack(pkprobe)
include("${PKPROBE_ROOT}/host/compression.cmake")
pkprobe_link_compression(pkprobe "${PKPROBE_ROOT}/vita/native")
include("${PKPROBE_ROOT}/host/son.cmake")
pkprobe_link_son(pkprobe)
pkprobe_vita_link(pkprobe)

vita_create_self(eboot.bin pkprobe UNSAFE)
# Budget mémoire étendu (D29) : 365 Mo de mémoire principale au lieu de 256.
# Lu dans le param.sfo de l'app installée, pas dans l'eboot : après ce
# changement, il faut réinstaller le VPK une fois.
set(VITA_MKSFOEX_FLAGS "-d ATTRIBUTE2=12")
vita_create_vpk(pkprobe.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
  # La bulle (tools/bulle.py). Lue à l'installation du VPK, comme param.sfo.
  FILE sce_sys/icon0.png sce_sys/icon0.png
       sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
       sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
       sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml)
