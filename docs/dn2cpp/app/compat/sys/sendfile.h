#pragma once
#include <sys/types.h>
extern "C" ssize_t sendfile(int out, int in, off_t* pos, size_t n);  // systeme.cpp : lecture puis écriture
