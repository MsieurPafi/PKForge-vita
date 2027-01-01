// Faux en-têtes de Mono : host/entrees.c et host/son.c se compilent tels quels, sans Mono (voir entrees.c et son.c, à côté).
#pragma once
#include <stdint.h>
#include <stdlib.h>
typedef struct { const uint16_t *chars; int32_t length; } MonoString;
typedef uint16_t mono_unichar2;
static inline int mono_string_length (MonoString *s) { return s->length; }
static inline const uint16_t *mono_string_chars (MonoString *s) { return s->chars; }
static inline MonoString *mono_string_from_utf16 (const uint16_t *s) { static MonoString r; r.chars = s; return &r; }
static inline void mono_add_internal_call (const char *n, const void *f) { (void) n; (void) f; }
static inline void mono_free (void *p) { free (p); }
static inline char *
mono_string_to_utf8 (MonoString *s)
{
	char *b = malloc ((size_t) s->length * 3 + 1);
	size_t o = 0;
	for (int32_t i = 0; b && i < s->length; i++) {
		uint32_t c = s->chars [i];
		if (c >= 0xD800 && c < 0xDC00 && i + 1 < s->length && (s->chars [i + 1] & 0xFC00) == 0xDC00)
			c = 0x10000 + ((c - 0xD800) << 10) + (s->chars [++i] - 0xDC00);
		if (c < 0x80) b [o++] = c;
		else if (c < 0x800) { b [o++] = 0xC0 | c >> 6; b [o++] = 0x80 | (c & 63); }
		else if (c < 0x10000) { b [o++] = 0xE0 | c >> 12; b [o++] = 0x80 | (c >> 6 & 63); b [o++] = 0x80 | (c & 63); }
		else { b [o++] = 0xF0 | c >> 18; b [o++] = 0x80 | (c >> 12 & 63); b [o++] = 0x80 | (c >> 6 & 63); b [o++] = 0x80 | (c & 63); }
	}
	if (b) b [o] = 0;
	return b;
}
