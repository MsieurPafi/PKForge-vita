# Sons (D45) : host/son.c et miniaudio (tools/fetch-miniaudio.sh).
function(pkprobe_link_son target)
  set(ma "${PKPROBE_ROOT}/external/miniaudio")
  if(NOT EXISTS "${ma}/miniaudio.h")
    message(FATAL_ERROR "miniaudio absent : lance tools/fetch-miniaudio.sh")
  endif()
  target_sources(${target} PRIVATE "${PKPROBE_ROOT}/host/son.c")
  target_include_directories(${target} PRIVATE "${ma}")
  # Le décodage ne doit pas ralentir l'app, même dans un build de debug.
  set_source_files_properties("${PKPROBE_ROOT}/host/son.c" PROPERTIES COMPILE_OPTIONS "-O2;-w")
endfunction()
