#!/usr/bin/env bash
# Remplace std::mutex par un verrou sans objet noyau (radical::platform::Mutex) dans le runtime de dn2cpp, sur la Vita.
# Le std::mutex de VitaSDK crée un sémaphore noyau à son premier verrouillage et ne le rend jamais. dn2cpp garde un
# moniteur par objet verrouillé et un mutex par Task : au bout de 18 s, le noyau refusait tout nouvel objet (0x8002450d,
# septième essai console). Les autres std::mutex du runtime sont statiques, donc en nombre fixe. Ailleurs que sur la
# Vita, Dn2CppMutex reste std::mutex. Un script plutôt qu'un patch : le changement est le même sur 250 lignes.
# Usage : vita-verrous.sh <dépôt dn2cpp de l'étude>, une seule fois, après dn2cpp.patch.
set -euo pipefail
cd "$1/runtime/core"
if grep -q Dn2CppMutex dn2cpp_wait_condition.h; then echo "déjà fait"; exit 0; fi
sed -i -E '/^\s*\/\//!s/std::mutex\b/Dn2CppMutex/g' dn2cpp_wait_condition.h dn2cpp_tasks.cpp dn2cpp_threading.cpp dn2cpp_gc.cpp \
  intrinsics/dn2cpp_system_threading.cpp intrinsics/dn2cpp_system_collections_concurrent.cpp
sed -i -e 's|^#include "core/cond_var.h"|&\n#include "core/mutex.h"|' \
  -e 's|^using Dn2CppBaseCondVar = radical::platform::CondVar;|&\nusing Dn2CppMutex = radical::platform::Mutex;|' \
  -e 's|^using Dn2CppBaseCondVar = std::condition_variable;|&\nusing Dn2CppMutex = std::mutex;|' \
  -e 's|^#include <condition_variable>|&\n#include <mutex>|' dn2cpp_wait_condition.h
[ "$(grep -c '^using Dn2CppMutex' dn2cpp_wait_condition.h)" = 2 ] || { echo "ERREUR : dn2cpp_wait_condition.h a changé" >&2; exit 1; }
echo "verrous remplacés"
