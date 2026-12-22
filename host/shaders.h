// Cache des programmes GL compilés (host/shaders.c).
#pragma once
#include <GLES2/gl2.h>

void shaders_compile (GLuint shader); // glCompileShader, remis à l'édition de liens
void shaders_link (GLuint program);   // glLinkProgram, depuis le cache si possible
