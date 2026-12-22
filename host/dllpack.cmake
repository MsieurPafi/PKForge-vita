# .dll compressées (D28) : décodeur de l'hôte et LZ4 (tools/fetch-lz4.sh).
function(pkprobe_link_dllpack target)
  set(lz4 "${PKPROBE_ROOT}/external/lz4")
  if(NOT EXISTS "${lz4}/lz4.c")
    message(FATAL_ERROR "LZ4 absent : lance tools/fetch-lz4.sh")
  endif()
  target_sources(${target} PRIVATE 
    "${PKPROBE_ROOT}/host/dllpack.c" "${PKPROBE_ROOT}/host/dllpreload.c" "${PKPROBE_ROOT}/host/lz4_fast.c" "${lz4}/lz4.c")
  target_include_directories(${target} PRIVATE "${PKPROBE_ROOT}/host" "${lz4}")
endfunction()
