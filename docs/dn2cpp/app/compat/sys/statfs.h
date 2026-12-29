#pragma once
#include <sys/types.h>
// Le type de système de fichiers n'existe pas sur la Vita : statfs échoue (systeme.cpp).
struct statfs { unsigned long f_type; };
extern "C" int fstatfs(int fd, struct statfs* s);
