// Faux en-têtes de Mono : host/entrees.c se compile tel quel, sans Mono (voir entrees.c, à côté).
#pragma once
#include <stdint.h>
typedef struct { const uint16_t *chars; int32_t length; } MonoString;
typedef uint16_t mono_unichar2;
static inline int mono_string_length (MonoString *s) { return s->length; }
static inline const uint16_t *mono_string_chars (MonoString *s) { return s->chars; }
static inline MonoString *mono_string_from_utf16 (const uint16_t *s) { static MonoString r; r.chars = s; return &r; }
static inline void mono_add_internal_call (const char *n, const void *f) { (void) n; (void) f; }
