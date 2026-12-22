# G0-ARM : inclus dans le CMake de src/native/libs pour ne garder que
# System.Native (le reste demande ICU, OpenSSL et krb5 en ARM).
function(add_subdirectory dir)
  if(dir MATCHES "Cryptography|Net.Security|Globalization|IO.Ports|IO.Compression")
    return()
  endif()
  _add_subdirectory(${ARGV})
endfunction()
