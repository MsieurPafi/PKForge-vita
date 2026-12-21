# Lien commun des eboots Vita (vita/empty, vita/host) : Mono en entier,
# System.Native et ses stubs, table P/Invoke statique (D4), vita-shim et ses
# --wrap (chemins ux0:, inodes, sysconf, getrusage).
#
# Avant include() : PKPROBE_ROOT défini, projet déjà déclaré.
set(MONO_BUILD "${PKPROBE_ROOT}/build/vita/mono" CACHE PATH "build Mono Vita")
set(NATIVE_BUILD "${PKPROBE_ROOT}/build/vita/native" CACHE PATH "build System.Native Vita")
set(RUNTIME_SRC "${PKPROBE_ROOT}/build/vita/runtime-src/src")
set(LIBS_SRC "${RUNTIME_SRC}/native/libs")

set(SN_A "${NATIVE_BUILD}/libSystem.Native.a")
set(SN_STUBS_A "${NATIVE_BUILD}/libSystem.Native-stubs.a")
set(PINVOKE_TABLE "${CMAKE_CURRENT_BINARY_DIR}/pinvoke_table.c")
add_custom_command(
  OUTPUT "${PINVOKE_TABLE}"
  COMMAND "${PKPROBE_ROOT}/tools/gen-pinvoke-table.sh" "${SN_A}" "${PINVOKE_TABLE}" "${CMAKE_NM}" "${SN_STUBS_A}"
  DEPENDS "${SN_A}" "${SN_STUBS_A}" "${PKPROBE_ROOT}/tools/gen-pinvoke-table.sh"
  COMMENT "table P/Invoke statique")

add_subdirectory("${PKPROBE_ROOT}/vita/shim" vita-shim)

function(pkprobe_vita_link target)
  target_sources(${target} PRIVATE "${PINVOKE_TABLE}")
  target_include_directories(${target} PRIVATE
    "${RUNTIME_SRC}/native/public"
    "${PKPROBE_ROOT}/host"                       # pinvoke.h
    "${PKPROBE_ROOT}/vita/native"                # pal_config.h de la Vita
    "${LIBS_SRC}/System.Native" "${LIBS_SRC}/Common" "${RUNTIME_SRC}/native")
  target_compile_definitions(${target} PRIVATE "PALEXPORT=EXTERN_C" TARGET_UNIX TARGET_VITA _GNU_SOURCE)
  target_compile_options(${target} PRIVATE -Wall)

  set(mini "${MONO_BUILD}/mono/mini")
  target_link_libraries(${target} PRIVATE
    # Les composants sont trouvés par symbole à l'init : il faut tout lier.
    "-Wl,--whole-archive"
    "${mini}/libmonosgen-2.0.a"
    "${mini}/libmono-component-marshal-ilgen-static.a"
    "${mini}/libmono-component-debugger-stub-static.a"
    "${mini}/libmono-component-diagnostics_tracing-stub-static.a"
    "${mini}/libmono-component-hot_reload-stub-static.a"
    "-Wl,--no-whole-archive"
    "${SN_A}" "${SN_STUBS_A}"
    vita-shim
    "${MONO_BUILD}/mono/minipal/minipal/libminipal.a"
    "${MONO_BUILD}/_deps/fetchzlibng-build/libz.a"
    pthread m stdc++
    SceLibKernel_stub SceKernelThreadMgr_stub SceSysmem_stub SceAppMgr_stub
    SceProcessmgr_stub SceRtc_stub SceCtrl_stub)
  separate_arguments(wrap_flags UNIX_COMMAND "${VITA_SHIM_WRAP_FLAGS}")
  target_link_options(${target} PRIVATE ${wrap_flags})
endfunction()
