# L'app PKForge complète, convertie par dn2cpp, pour la Vita. Voir docs/DN2CPP_STUDY.md et construire.sh.
cmake_minimum_required(VERSION 3.20)
project(pkdnapp C CXX ASM)
include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)
set(APP_LIB "" CACHE FILEPATH "libapp_gen.a, faite par compiler-genere.sh")
set(RADICAL "" CACHE PATH "dépôt Radical")
get_filename_component(PKPROBE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
# Les fils du pool exécutent du PKHeX : 1 Mo de pile, comme .NET, au lieu des 64 Ko de Radical.
set(RADICAL_MIN_THREAD_STACK_KB 1024 CACHE STRING "")
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS ON)
include("${RADICAL}/runtime/dn2cpp/dn2cpp_vita.cmake")
# Sans radical-arene.patch, le GC prend une vingtaine de Mo de trop au système.
file(STRINGS "${RADICAL}/runtime/dn2cpp/gc/vita_mem_arena.h" arene REGEX "spare_next")
if(NOT arene)
  message(FATAL_ERROR "Radical : appliquer docs/dn2cpp/app/radical-arene.patch (git apply) dans ${RADICAL}")
endif()

# Le PAL POSIX de dn2cpp : newlib n'a de dates de fichier qu'à la seconde.
set(CORE "${DN2CPP_ROOT}/runtime/core")
set(pal "${CMAKE_CURRENT_BINARY_DIR}/dn2cpp_system_native_vita.cpp")
add_custom_command(OUTPUT "${pal}" DEPENDS "${CORE}/platform/posix/dn2cpp_system_native.cpp" VERBATIM
  COMMAND sed -e "s/st\\.st_\\([amc]\\)tim\\.tv_sec/st.st_\\1time/" -e "s/st\\.st_[amc]tim\\.tv_nsec/0/"
    -e "s/{ st\\.st_atim, st\\.st_mtim }/{ { st.st_atime, 0 }, { st.st_mtime, 0 } }/"
    "${CORE}/platform/posix/dn2cpp_system_native.cpp" > "${pal}")
set_source_files_properties("${pal}" PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/compat/avant.h;-w")

add_executable(pkdnapp hote.cpp chemins.cpp tas.cpp gros_malloc.cpp veille.cpp systeme.cpp entrees.c son.c "${pal}"
  "${CORE}/intrinsics/dn2cpp_openssl_crypto_digest.cpp" "${RADICAL}/runtime/dn2cpp/dn2cpp_openssl_aes.cpp")
target_include_directories(pkdnapp PRIVATE compat "${PKPROBE_ROOT}/vita/native/compat" "${PKPROBE_ROOT}/host"
  "${PKPROBE_ROOT}/external/miniaudio" ${RADICAL_DN2CPP_INCLUDES})
target_compile_definitions(pkdnapp PRIVATE ${RADICAL_DN2CPP_DEFINES})
target_compile_options(pkdnapp PRIVATE -O2 -g)

# Une fonction de la libc de Sony, jamais appelée : le noyau la précharge alors pour le pilote GLES (GpuInit, hote.cpp).
# malloc_stats_fast sert au journal de host/gpu.c. Ces objets seuls : l'archive entière remplacerait des fonctions de newlib.
execute_process(COMMAND "${CMAKE_AR}" x "$ENV{VITASDK}/arm-vita-eabi/lib/libSceLibc_stub_weak.a" SceLibc_SceLibc_sceLibcGetFD.wo SceLibc_SceLibc_malloc_stats_fast.wo
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}" COMMAND_ERROR_IS_FATAL ANY)

# Écran : Skia au GPU et PVR_PSP2, comme vita/host.
set(PVR "${PKPROBE_ROOT}/external/pvr")
include("${PKPROBE_ROOT}/host/skia.cmake")
pkprobe_link_skia(pkdnapp "${PKPROBE_ROOT}/build/vita/skia-gl" "${CMAKE_NM}" freetype bz2 png expat
  "${PVR}/lib/liblibGLESv2_stub_weak.a" "${PVR}/lib/liblibIMGEGL_stub_weak.a" "${PVR}/lib/liblibgpu_es4_ext_stub_weak.a")
target_include_directories(pkdnapp PRIVATE "${PVR}/include")
set(gl_table "${CMAKE_CURRENT_BINARY_DIR}/gl_table.c")
add_custom_command(OUTPUT "${gl_table}"
  COMMAND "${PKPROBE_ROOT}/tools/gen-gl-table.sh" "${PVR}/lib/liblibGLESv2_stub_weak.a" "${gl_table}" "${CMAKE_NM}")
target_sources(pkdnapp PRIVATE "${gl_table}")

add_subdirectory("${PKPROBE_ROOT}/vita/shim" shim)
separate_arguments(shim_wrap UNIX_COMMAND "${VITA_SHIM_WRAP_FLAGS}")
foreach(f Open Rename Link Unlink MkDir FStat FTruncate Write PWrite PRead CopyFile FSync)
  list(APPEND suivi -Wl,--wrap=SystemNative_${f})
endforeach()
# Le CoreLib converti est celui de Linux : « / » partout. dn2cpp suppose celui de Windows sur Vita (vita-chemins.patch).
target_compile_definitions(dn2cpp_vita_runtime PRIVATE DN2CPP_WINDOWS_PATH_SYNTAX=0)
# Les objets de 256 Ko et plus ont leurs propres blocs, de la bonne taille (dixième essai : une save Écarlate ne tenait plus).
target_compile_definitions(dn2cpp_vita_gc PRIVATE GC_LARGE_REGIONS=262144 GC_LARGE_GET_MEM=pk_gros_bloc)
target_link_options(pkdnapp PRIVATE ${RADICAL_DN2CPP_LINK_OPTIONS} ${shim_wrap} -Wl,--wrap=abort -Wl,--wrap=_exit -Wl,--wrap=eglGetProcAddress
  ${suivi} -Wl,--wrap=sceKernelStartThread -Wl,--wrap=sceClibPrintf -Wl,--wrap=PVRSRVCreateVirtualAppHint
  -Wl,--wrap=sceKernelCreateSema -Wl,--wrap=sceKernelDeleteSema -Wl,--wrap=sceKernelCreateMutex -Wl,--wrap=sceKernelDeleteMutex
  -Wl,--wrap=sceIoOpen -Wl,--wrap=sceIoRemove -Wl,--wrap=sceIoRename -Wl,--wrap=sceIoGetstat -Wl,--wrap=sceIoChstat
  -Wl,--wrap=sceIoMkdir -Wl,--wrap=sceIoRmdir -Wl,--wrap=sceIoDopen
  -Wl,--wrap=mmap -Wl,--wrap=munmap -Wl,--wrap=_sbrk_r
  -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=realloc -Wl,--wrap=memalign -Wl,--wrap=free -Wl,--wrap=malloc_usable_size
  -Wl,--wrap=_Z24dn2cpp_pal_console_writeiPKcj -Wl,--wrap=_Z22dn2cpp_pinvoke_resolvePKcS0_S0_ii
  # lld et les options de Radical (hosts/vita/vita.clang.toolchain.cmake) : le ld de GNU ne finit pas en 7 minutes sur
  # 340 000 fonctions, lld met 20 secondes. --target2=rel : sans lui, la première exception C++ plante.
  -fuse-ld=lld -fno-use-linker-plugin "-Wl,-T,${RADICAL}/hosts/vita/vita_lld.ld" -Wl,--pic-veneer -Wl,--target2=rel
  -Wl,-z,nocopyreloc -Wl,-z,norelro -Wl,-z,nostart-stop-gc
  "-Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/pkdnapp.map")
target_link_libraries(pkdnapp PRIVATE -Wl,--start-group "${APP_LIB}" dn2cpp_vita_runtime dn2cpp_vita_gc vita-shim -Wl,--end-group stdc++ m z
  # pthread en entier : sinon thread_local retombe sur une variable partagée entre les fils.
  -Wl,--whole-archive pthread -Wl,--no-whole-archive ${RADICAL_DN2CPP_SYSTEM_LIBS}
  SceSysmodule_stub SceAppUtil_stub ScePower_stub SceCtrl_stub SceTouch_stub SceIme_stub SceDisplay_stub SceAudio_stub SceRtc_stub)
# Une option, pas une bibliothèque : CMake peut répéter une bibliothèque, et ces objets seraient alors définis deux fois.
target_link_options(pkdnapp PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/SceLibc_SceLibc_sceLibcGetFD.wo"
  "${CMAKE_CURRENT_BINARY_DIR}/SceLibc_SceLibc_malloc_stats_fast.wo")
set_target_properties(pkdnapp PROPERTIES LINK_DEPENDS "${APP_LIB}")
# 7 millions de relocations : 78 Mo dans l'eboot, 13 une fois regroupées.
include("${RADICAL}/hosts/vita/relpack.cmake")
# Jamais UNSAFE : le noyau refuse alors l'attribut VM des fils (0x8002000E), et le GC en a besoin pour les arrêter.
# C'est ce qui a fait échouer le premier essai console (« pthread_create 11 »).
radical_vita_packed_self(eboot.bin pkdnapp)
set(VITA_MKSFOEX_FLAGS "-d ATTRIBUTE2=12")  # budget mémoire étendu, comme l'app Mono (D29)
file(GLOB modules "${PVR}/module/*.suprx")
set(fichiers "")
foreach(m ${modules})
  get_filename_component(n "${m}" NAME)
  list(APPEND fichiers FILE "${m}" "module/${n}")
endforeach()
vita_create_vpk(pkdnapp.vpk PKDN00002 eboot.bin VERSION "01.00" NAME "PKForge dn2cpp" ${fichiers})
