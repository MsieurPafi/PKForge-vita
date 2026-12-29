# AOT : lie dans l'hôte les assemblies compilées d'avance par
# tools/build-aot.sh. Facultatif : sans -DPKPROBE_AOT_DIR=<sortie du script>,
# l'hôte se construit comme avant, sans AOT.
set(PKPROBE_AOT_DIR "" CACHE PATH "sortie de tools/build-aot.sh (vide : pas d'AOT)")

function(pkprobe_link_aot target)
  if(NOT PKPROBE_AOT_DIR)
    return()
  endif()
  file(GLOB objs CONFIGURE_DEPENDS "${PKPROBE_AOT_DIR}/*.o")
  if(NOT objs OR NOT EXISTS "${PKPROBE_AOT_DIR}/aot_modules.c")
    message(FATAL_ERROR "pas d'objets AOT dans ${PKPROBE_AOT_DIR} : lance tools/build-aot.sh")
  endif()
  list(LENGTH objs n)
  message(STATUS "AOT : ${n} modules de ${PKPROBE_AOT_DIR}")
  set_source_files_properties(${objs} PROPERTIES EXTERNAL_OBJECT TRUE GENERATED TRUE)
  target_sources(${target} PRIVATE ${objs} "${PKPROBE_AOT_DIR}/aot_modules.c"
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/chauffe.c" # D47
    "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/jitnote.c")
  target_compile_definitions(${target} PRIVATE PKPROBE_HAVE_AOT=1)
endfunction()
