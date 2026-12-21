# vita-shim : compléments POSIX absents de newlib/VitaSDK (CLAUDE.md, règle 6 :
# toute fonction non implémentée renvoie une erreur et logue une fois son nom).
add_library(vita-shim STATIC shim.c)
target_compile_options(vita-shim PRIVATE -Wall)
