# Toolchain CMake du projet pour la Vita : celle de VitaSDK, plus nos réglages.
#
# VitaSDK règle déjà le compilateur par défaut sur la cible de la console
# (armv7-a + NEON, Cortex-A9, Thumb-2, ABI hard-float, newlib) : on ne répète
# pas ces drapeaux. CMAKE_SYSTEM_NAME reste "Generic" ; c'est la variable VITA
# (posée par VitaSDK) que le patch runtime 0001 reconnaît pour choisir l'hôte
# "vita" dans le CMake de Mono.
if(NOT DEFINED ENV{VITASDK})
  message(FATAL_ERROR "VITASDK n'est pas défini (voir tools/fetch-vitasdk.sh)")
endif()
include("$ENV{VITASDK}/share/vita.toolchain.cmake")

# Les tests de configuration (check_function_exists, try_compile…) lient de
# vrais exécutables : il leur faut pthread, comme à l'eboot final.
set(CMAKE_C_STANDARD_LIBRARIES "-lpthread" CACHE STRING "" FORCE)
set(CMAKE_CXX_STANDARD_LIBRARIES "-lpthread" CACHE STRING "" FORCE)

# eng/native/configuretools.cmake cherche ar, nm, objdump… sous la forme
# "<CMAKE_C_COMPILER_TARGET>-ar" quand le compilateur est GCC et qu'on
# compile en croisé. (GCC ignore cette variable pour la compilation elle-même.)
set(CMAKE_C_COMPILER_TARGET arm-vita-eabi)
set(CMAKE_CXX_COMPILER_TARGET arm-vita-eabi)
set(CMAKE_ASM_COMPILER_TARGET arm-vita-eabi)

# VitaSDK met -DDEBUG dans CMAKE_C_FLAGS_DEBUG, ce qui active dans Mono du
# code de debug interne qui ne compile plus (w32handle.c, metadata.c…).
# On garde les niveaux d'optimisation, sans ces macros.
set(CMAKE_C_FLAGS_DEBUG   "-O0 -g" CACHE STRING "" FORCE)
set(CMAKE_CXX_FLAGS_DEBUG "-O0 -g" CACHE STRING "" FORCE)
# -O2 et pas le -O3 de CMake : sur ARM, un Mono en -O3 rate read_enum_value
# (icall.c, vu avec GCC 13 en G0-ARM, voir D26). -g garde les symboles pour les dumps.
set(CMAKE_C_FLAGS_RELEASE   "-O2 -g -DNDEBUG" CACHE STRING "" FORCE)
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -g -DNDEBUG" CACHE STRING "" FORCE)
