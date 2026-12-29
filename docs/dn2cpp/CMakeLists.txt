# PkProbe converti par dn2cpp, avec la couche Vita de Radical. Voir docs/DN2CPP_STUDY.md.
cmake_minimum_required(VERSION 3.20)
project(pkdn C CXX ASM)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
set(GENERATED "" CACHE PATH "C++ généré par dn2cpp, main renommé en dn2cpp_app_main")
set(RADICAL "" CACHE PATH "dépôt Radical")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS ON)
include("${RADICAL}/runtime/dn2cpp/dn2cpp_vita.cmake")
radical_dn2cpp_generated(app_gen "${GENERATED}")
add_executable(pkdn lanceur.cpp)
target_include_directories(pkdn PRIVATE ${RADICAL_DN2CPP_INCLUDES})
target_compile_definitions(pkdn PRIVATE ${RADICAL_DN2CPP_DEFINES})
target_compile_options(pkdn PRIVATE ${RADICAL_DN2CPP_FLAGS} -Wall)
target_link_options(pkdn PRIVATE ${RADICAL_DN2CPP_LINK_OPTIONS} -Wl,--wrap=_exit -Wl,--wrap=_Z24dn2cpp_pal_console_writeiPKcj)
# pthread en entier : sinon thread_local retombe sur une variable partagée entre les fils.
target_link_libraries(pkdn -Wl,--start-group app_gen dn2cpp_vita_runtime dn2cpp_vita_gc -Wl,--end-group stdc++ m
  -Wl,--whole-archive pthread -Wl,--no-whole-archive ${RADICAL_DN2CPP_SYSTEM_LIBS} ScePower_stub)
vita_create_self(eboot.bin pkdn)
vita_create_vpk(pkdn.vpk PKDN00001 eboot.bin VERSION "01.01" NAME "PkProbe dn2cpp"
  FILE etude.sav etude.sav FILE box1.pk3 box1.pk3)
