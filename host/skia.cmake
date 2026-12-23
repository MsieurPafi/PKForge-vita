# Piste UI (U1) : libSkiaSharp lié statiquement dans l'hôte, avec sa table
# P/Invoke (bibliothèque « libSkiaSharp »). Facultatif : sans build de Skia
# (tools/build-skia.sh), l'hôte se construit comme avant.
#
# pkprobe_link_skia(<cible> <dossier du build Skia> <nm> [libs système…])
function(pkprobe_link_skia target skia_build nm)
  set(skia_libs
    "${skia_build}/libSkiaSharp.a" "${skia_build}/libskottie.a" "${skia_build}/libsksg.a"
    "${skia_build}/libskshaper.a" "${skia_build}/libskresources.a" "${skia_build}/libskia.a"
    "${skia_build}/libskcms.a")
  if(NOT EXISTS "${skia_build}/libskia.a")
    message(STATUS "Skia absent (${skia_build}) : hôte sans SkiaSharp")
    return()
  endif()
  message(STATUS "Skia : ${skia_build}")
  list(APPEND skia_libs "${skia_build}/libSkiaSharp-stubs.a")
  set(table "${CMAKE_CURRENT_BINARY_DIR}/pinvoke_skiasharp.c")
  set(others ${skia_libs})
  list(REMOVE_AT others 0)
  add_custom_command(
    OUTPUT "${table}"
    COMMAND ${CMAKE_COMMAND} -E env "PINVOKE_PREFIX=^(sk|gr|skottie|sksg|skresources)_" "PINVOKE_TABLE=probe_skiasharp_table"
      "${PKPROBE_ROOT}/tools/gen-pinvoke-table.sh" "${skia_build}/libSkiaSharp.a" "${table}" "${nm}" ${others}
    DEPENDS ${skia_libs} "${PKPROBE_ROOT}/tools/gen-pinvoke-table.sh"
    COMMENT "table P/Invoke de SkiaSharp"
    VERBATIM)
  # Banc d'essai C (U1). GCC de VitaSDK fait des enums « small » : ce fichier
  # partage les structs de l'API C avec Skia (clang, enums int), donc int ici aussi.
  set(bench "${PKPROBE_ROOT}/host/skia_bench.c")
  set_source_files_properties("${bench}" PROPERTIES
    COMPILE_OPTIONS "-fno-short-enums"
    INCLUDE_DIRECTORIES "${PKPROBE_ROOT}/external/skia;${PKPROBE_ROOT}/host")
  target_sources(${target} PRIVATE "${table}" "${bench}" "${PKPROBE_ROOT}/host/enregistre.c")
  # U2 : build GPU de Skia (GPU=1 tools/build-skia.sh, dossier skia-gl) : Ganesh
  # en GLES2, contexte EGL de host/gpu.c. Les libs GL sont données par l'appelant.
  if(skia_build MATCHES "-gl$")
    message(STATUS "Skia : build GPU (Ganesh GLES2)")
    set(gpu "${PKPROBE_ROOT}/host/gpu.c")
    target_sources(${target} PRIVATE "${gpu}" "${PKPROBE_ROOT}/host/shaders.c")
    target_compile_definitions(${target} PRIVATE PKPROBE_HAVE_SKIA_GPU=1)
    set_property(SOURCE "${bench}" APPEND PROPERTY COMPILE_DEFINITIONS PKPROBE_HAVE_SKIA_GPU=1)
    # Compteurs GL (host/gpu.c, run 18) : appels de Skia enveloppés.
    foreach(fn glTexImage2D glTexSubImage2D glCompileShader glLinkProgram
               glShaderSource glGetShaderiv glAttachShader glDeleteShader glBindAttribLocation glBufferData glBufferSubData
               glDrawArrays glDrawElements glReadPixels glUseProgram glBindTexture glFlush glFinish
               glActiveTexture glPixelStorei glDeleteTextures glGetString glBindFramebuffer
               glGenTextures glTexParameteri glTexParameteriv glTexParameterf glGenerateMipmap
               glCopyTexSubImage2D glFramebufferTexture2D glCheckFramebufferStatus)
      target_link_options(${target} PRIVATE "-Wl,--wrap=${fn}")
    endforeach()
  endif()
  target_compile_definitions(${target} PRIVATE PKPROBE_HAVE_SKIA=1)
  # L'API C (dans libskia) appelle skottie, sksg… qui rappellent libskia : un groupe.
  target_link_libraries(${target} PRIVATE "-Wl,--start-group" ${skia_libs} "-Wl,--end-group" ${ARGN})
endfunction()
