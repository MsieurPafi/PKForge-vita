# vita-shim : compléments POSIX absents de newlib/VitaSDK (CLAUDE.md, règle 6 :
# toute fonction non implémentée renvoie une erreur et logue une fois son nom).
add_library(vita-shim STATIC shim.c mman.c fs.c sem.c)
target_include_directories(vita-shim PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(vita-shim PRIVATE -Wall)

# Fonctions de newlib enveloppées par fs.c (chemins ux0: et inodes) et shim.c.
set(VITA_SHIM_WRAPPED open close stat lstat fstat opendir mkdir rmdir unlink
  access chdir chmod truncate utimes realpath rename getcwd fopen
  # fs.c : accès lents
  read write fsync
  # shim.c : réponses de newlib fausses sur la Vita
  sysconf getrusage
  # sem.c : signaux en trop du sem_post de VitaSDK
  sem_post)
set(flags "")
foreach(f ${VITA_SHIM_WRAPPED})
  string(APPEND flags " -Wl,--wrap=${f}")
endforeach()
set(VITA_SHIM_WRAP_FLAGS "${flags}" PARENT_SCOPE)
