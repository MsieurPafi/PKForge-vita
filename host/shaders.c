// Cache des programmes GL compilés, d'un lancement à l'autre (D38).
//
// Skia fabrique ses shaders au premier usage, et le pilote de la Vita met 50 ms à
// 5,7 s à en compiler un (runs 48 et 49) : c'est le gros des gels à la première
// ouverture d'un écran. GL_OES_get_program_binary rend le programme compilé, qu'on
// range dans shaders.bin. Skia sait le faire, mais l'API C de SkiaSharp n'expose pas
// son cache : on se place donc entre Skia et GL (--wrap).
//
// La compilation est remise à l'édition de liens : c'est là qu'on connaît les deux
// sources, donc la clé. glBindAttribLocation aussi est retenu : glProgramBinaryOES
// libère les liaisons du programme et garde le pointeur s'il échoue (shader.c du pilote).
//
// PKPROBE_GL_NO_SHADER_CACHE=1 : sans cache.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <EGL/egl.h>
#include <GLES2/gl2.h>

#include "shaders.h"

void probe_log (const char *fmt, ...);

#define FILE_NAME "shaders.bin"
#define MAGIC 0x31534850u // PHS1
#define BINARY_LENGTH 0x8741
#define NUM_FORMATS 0x87FE

void __real_glCompileShader (GLuint);
void __real_glLinkProgram (GLuint);
void __real_glShaderSource (GLuint, GLsizei, const GLchar *const *, const GLint *);
void __real_glGetShaderiv (GLuint, GLenum, GLint *);
void __real_glAttachShader (GLuint, GLuint);
void __real_glDeleteShader (GLuint);
void __real_glBindAttribLocation (GLuint, GLuint, const GLchar *);

typedef void (*GetBinaryFn) (GLuint, GLsizei, GLsizei *, GLenum *, void *);
typedef void (*SetBinaryFn) (GLuint, GLenum, const void *, GLint);
static GetBinaryFn get_binary;
static SetBinaryFn set_binary;

// Un programme rangé : cet en-tête, puis length octets.
typedef struct { uint64_t key; uint32_t format, length, sum; uint32_t pad; } Entry;
typedef struct { Entry e; unsigned char *data; } Program;
static Program *g_programs;
static int g_count, g_room;
static int g_state; // 0 : pas ouvert, 1 : actif, -1 : sans cache

// Shaders vus et pas encore compilés, attachés, et liaisons d'attributs en attente.
// Skia construit un programme à la fois : quelques cases suffisent.
#define SLOTS 32
static struct { GLuint id, program; uint64_t hash; int pending, dead; } g_shaders [SLOTS];
static struct { GLuint program, index; char name [64]; } g_binds [SLOTS];
static int g_nbinds;

static uint64_t
hash (uint64_t h, const void *data, size_t n)
{
	const unsigned char *p = data;
	for (size_t i = 0; i < n; i++)
		h = (h ^ p [i]) * 1099511628211ull;
	return h;
}

#define HASH_START 14695981039346656037ull

static double
now (void)
{
	struct timespec ts;
	clock_gettime (CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void
keep (const Entry *e, unsigned char *data)
{
	if (g_count == g_room) {
		int room = g_room ? g_room * 2 : 64;
		Program *p = realloc (g_programs, room * sizeof (Program));
		if (!p) {
			free (data);
			return;
		}
		g_programs = p;
		g_room = room;
	}
	g_programs [g_count++] = (Program) { *e, data };
}

// Le pilote fait partie de la clé : ses binaires ne valent que pour lui.
static uint64_t
driver_key (void)
{
	uint64_t h = HASH_START;
	GLenum names [] = { GL_VENDOR, GL_RENDERER, GL_VERSION };
	for (int i = 0; i < 3; i++) {
		const char *s = (const char *) glGetString (names [i]);
		if (s)
			h = hash (h, s, strlen (s));
	}
	return h;
}

static void
open_cache (void)
{
	GLint formats = 0;
	g_state = -1;
	if (getenv ("PKPROBE_GL_NO_SHADER_CACHE")) {
		probe_log ("shaders : cache coupe (PKPROBE_GL_NO_SHADER_CACHE)");
		return;
	}
	const char *ext = (const char *) glGetString (GL_EXTENSIONS);
	if (ext && strstr (ext, "GL_OES_get_program_binary")) {
		get_binary = (GetBinaryFn) eglGetProcAddress ("glGetProgramBinaryOES");
		set_binary = (SetBinaryFn) eglGetProcAddress ("glProgramBinaryOES");
		glGetIntegerv (NUM_FORMATS, &formats);
	}
	if (!get_binary || !set_binary || formats < 1) {
		probe_log ("shaders : pas de cache, le pilote ne rend pas ses programmes (%d formats)", (int) formats);
		return;
	}
	g_state = 1;
	uint64_t driver = driver_key ();
	struct { uint32_t magic, pad; uint64_t driver; } head = { 0, 0, 0 };
	double t = now ();
	size_t good = 0;
	FILE *f = fopen (FILE_NAME, "rb");
	if (f && fread (&head, sizeof head, 1, f) == 1 && head.magic == MAGIC && head.driver == driver) {
		Entry e;
		good = sizeof head;
		while (fread (&e, sizeof e, 1, f) == 1 && e.length > 0 && e.length < 1 << 20) {
			unsigned char *data = malloc (e.length);
			if (!data)
				break;
			if (fread (data, 1, e.length, f) != e.length || (uint32_t) hash (HASH_START, data, e.length) != e.sum) {
				free (data);
				break;
			}
			keep (&e, data);
			good += sizeof e + e.length;
		}
	}
	int whole = 0;
	if (f) {
		fseek (f, 0, SEEK_END);
		whole = good && (size_t) ftell (f) == good;
		fclose (f);
	}
	probe_log ("shaders : %d programmes dans %s, %u Ko, lus en %.0f ms", g_count, FILE_NAME, (unsigned) (good / 1024), now () - t);
	if (whole)
		return;
	// Absent, d'un autre pilote ou coupé par un arrêt brutal : réécrit avec ce qui est bon.
	f = fopen (FILE_NAME, "wb");
	if (!f) {
		probe_log ("ERREUR : %s non inscriptible", FILE_NAME);
		return;
	}
	head.magic = MAGIC;
	head.driver = driver;
	fwrite (&head, sizeof head, 1, f);
	for (int i = 0; i < g_count; i++) {
		fwrite (&g_programs [i].e, sizeof (Entry), 1, f);
		fwrite (g_programs [i].data, 1, g_programs [i].e.length, f);
	}
	fclose (f);
}

static int
slot (GLuint id)
{
	for (int i = 0; i < SLOTS; i++)
		if (g_shaders [i].id == id)
			return i;
	return -1;
}

void
__wrap_glShaderSource (GLuint id, GLsizei n, const GLchar *const *text, const GLint *length)
{
	__real_glShaderSource (id, n, text, length);
	int i = slot (id);
	if (i < 0)
		i = slot (0);
	if (i < 0)
		return; // plus de place : ce programme se passera du cache
	uint64_t h = HASH_START;
	for (int k = 0; k < n; k++)
		h = hash (h, text [k], length && length [k] >= 0 ? (size_t) length [k] : strlen (text [k]));
	memset (&g_shaders [i], 0, sizeof g_shaders [i]);
	g_shaders [i].id = id;
	g_shaders [i].hash = h;
}

void
shaders_compile (GLuint id)
{
	if (!g_state)
		open_cache ();
	int i = g_state > 0 ? slot (id) : -1;
	if (i < 0)
		__real_glCompileShader (id);
	else
		g_shaders [i].pending = 1;
}

void
__wrap_glGetShaderiv (GLuint id, GLenum what, GLint *out)
{
	int i = slot (id);
	if (what == GL_COMPILE_STATUS && i >= 0 && id && g_shaders [i].pending)
		*out = GL_TRUE; // jugé à l'édition de liens
	else
		__real_glGetShaderiv (id, what, out);
}

void
__wrap_glAttachShader (GLuint program, GLuint id)
{
	int i = id ? slot (id) : -1;
	if (i >= 0)
		g_shaders [i].program = program;
	__real_glAttachShader (program, id);
}

void
__wrap_glDeleteShader (GLuint id)
{
	int i = id ? slot (id) : -1;
	if (i >= 0)
		memset (&g_shaders [i], 0, sizeof g_shaders [i]);
	__real_glDeleteShader (id);
}

void
__wrap_glBindAttribLocation (GLuint program, GLuint index, const GLchar *name)
{
	if (g_state > 0 && g_nbinds < SLOTS && strlen (name) < sizeof g_binds [0].name) {
		g_binds [g_nbinds].program = program;
		g_binds [g_nbinds].index = index;
		strcpy (g_binds [g_nbinds++].name, name);
	} else
		__real_glBindAttribLocation (program, index, name);
}

static void
store (GLuint program, uint64_t key)
{
	GLint length = 0;
	GLsizei got = 0;
	GLenum format = 0;
	glGetProgramiv (program, BINARY_LENGTH, &length);
	unsigned char *data = length > 0 ? malloc (length) : NULL;
	if (!data) {
		probe_log ("ERREUR : programme GL sans binaire (%d octets)", (int) length);
		return;
	}
	get_binary (program, length, &got, &format, data);
	GLenum error = glGetError ();
	if (error != GL_NO_ERROR || got <= 0) {
		probe_log ("ERREUR : glGetProgramBinaryOES 0x%x, %d octets", (unsigned) error, (int) got);
		free (data);
		return;
	}
	Entry e = { key, format, (uint32_t) got, (uint32_t) hash (HASH_START, data, got), 0 };
	FILE *f = fopen (FILE_NAME, "ab");
	if (f) {
		fwrite (&e, sizeof e, 1, f);
		fwrite (data, 1, got, f);
		fclose (f);
	} else
		probe_log ("ERREUR : %s non inscriptible", FILE_NAME);

	// Preuve dès le premier lancement : le pilote relit-il ce qu'il vient de rendre ?
	static int proofs;
	if (proofs < 3) {
		proofs++;
		GLuint copy = glCreateProgram ();
		GLint linked = 0;
		double t = now ();
		set_binary (copy, format, data, got);
		glGetProgramiv (copy, GL_LINK_STATUS, &linked);
		probe_log ("shaders : relecture d'un programme de %d octets : %s, %.1f ms (erreur 0x%x)", (int) got,
			linked ? "OK" : "ECHEC", now () - t, (unsigned) glGetError ());
		glDeleteProgram (copy);
	}
	keep (&e, data);
}

void
shaders_link (GLuint program)
{
	int parts [2], n = 0, whole = g_state > 0;
	for (int i = 0; i < SLOTS && whole; i++)
		if (g_shaders [i].id && g_shaders [i].program == program) {
			if (n == 2)
				whole = 0;
			else
				parts [n++] = i;
		}
	whole &= n == 2;

	uint64_t key = HASH_START;
	for (int i = 0; i < n; i++)
		key = hash (key, &g_shaders [parts [i]].hash, sizeof (uint64_t));
	for (int i = 0; i < g_nbinds; i++)
		if (g_binds [i].program == program) {
			key = hash (key, &g_binds [i].index, sizeof (GLuint));
			key = hash (key, g_binds [i].name, strlen (g_binds [i].name));
		}

	double t = now ();
	int hit = 0;
	for (int i = 0; whole && i < g_count && !hit; i++)
		if (g_programs [i].e.key == key) {
			GLint linked = 0;
			while (glGetError () != GL_NO_ERROR)
				;
			set_binary (program, g_programs [i].e.format, g_programs [i].data, g_programs [i].e.length);
			GLenum error = glGetError ();
			glGetProgramiv (program, GL_LINK_STATUS, &linked);
			hit = linked && error == GL_NO_ERROR;
			if (!hit) {
				probe_log ("ERREUR : programme du cache refuse (0x%x), recompile", (unsigned) error);
				g_programs [i].e.key = 0;
			}
		}

	// Les liaisons retenues, pour ce programme seulement.
	int left = 0;
	for (int i = 0; i < g_nbinds; i++) {
		if (g_binds [i].program != program)
			g_binds [left++] = g_binds [i];
		else if (!hit)
			__real_glBindAttribLocation (program, g_binds [i].index, g_binds [i].name);
	}
	g_nbinds = left;
	if (hit) {
		static int hits;
		if (++hits <= 3 || hits % 20 == 0)
			probe_log ("shaders : %d programmes repris du cache, le dernier en %.1f ms", hits, now () - t);
		return;
	}

	for (int i = 0; i < SLOTS; i++)
		if (g_shaders [i].id && g_shaders [i].program == program && g_shaders [i].pending) {
			GLint ok = 0;
			__real_glCompileShader (g_shaders [i].id);
			g_shaders [i].pending = 0;
			__real_glGetShaderiv (g_shaders [i].id, GL_COMPILE_STATUS, &ok);
			if (!ok)
				probe_log ("ERREUR : shader refuse par le pilote");
		}
	__real_glLinkProgram (program);
	if (!whole)
		return;
	GLint linked = 0;
	glGetProgramiv (program, GL_LINK_STATUS, &linked);
	double ms = now () - t;
	if (ms > 300)
		probe_log ("shaders : programme %d compile en %.0f ms", g_count + 1, ms);
	if (linked)
		store (program, key);
}
