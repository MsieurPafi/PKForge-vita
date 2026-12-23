#include "dllpreload.h"
#include "dllpack.h"

#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef __vita__
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#define CORE_READER SCE_KERNEL_CPU_MASK_USER_2
#define CORE_DECODER(i) ((i) == 0 ? SCE_KERNEL_CPU_MASK_USER_1 : SCE_KERNEL_CPU_MASK_USER_2)
static void
pin (int mask)
{
	sceKernelChangeThreadCpuAffinityMask (sceKernelGetThreadId (), mask);
}
#else
#define CORE_READER 0
#define CORE_DECODER(i) 0
static void pin (int mask) { (void) mask; }
#endif

#define MAX_FILES 128
#define DECODERS 2
#define READ_CHUNK (512 * 1024)

typedef enum { WAITING, LOADING, READY, FAILED, TAKEN } State;

typedef struct {
	char path[160];
	State state;
	char *mem, *in, *out;           // in : fichier entier, aligné sur 64 dans mem
	uint32_t raw, block, count;
	uint32_t *sizes;                // table des blocs, dans in
	size_t read, scan;              // octets lus ; début du premier bloc pas encore disponible
	uint32_t avail, next, done;     // blocs lus, donnés à un décodeur, décodés
	size_t next_offset;
} File;

static File files[MAX_FILES];
static int file_count, reader_done;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;

// Les .dll décompressées (48 Mo pour PKForge) restent en mémoire jusqu'à la fin.
// Sur la Vita, une partie va dans la mémoire « physiquement contiguë », que rien
// d'autre n'utilise (26 Mo libres du début à la fin au run 50) : c'est de la RAM
// ordinaire avec cache, et le tas de 168 Mo garde cette place pour l'app, qui en a
// manqué aux runs 47 et 50. 2 Mo restent libres pour le système.
#define ARENA_SIZE (24u * 1024 * 1024)
static char *arena;
static size_t arena_used;

static char *
alloc_image (size_t size)
{
	size = (size + 63) & ~(size_t) 63;
	if (arena && size <= ARENA_SIZE - arena_used) {
		char *p = arena + arena_used;
		arena_used += size;
		return p;
	}
	return malloc (size);
}

static void
arena_open (void)
{
#ifdef __vita__
	void *base = NULL;
	SceUID id = sceKernelAllocMemBlock ("pkprobe_dll", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW, ARENA_SIZE, NULL);
	if (id >= 0 && sceKernelGetMemBlockBase (id, &base) == 0)
		arena = base;
	else
		probe_log ("ERREUR : memoire contigue refusee (0x%08x), .dll dans le tas", (unsigned) id);
#else
	arena = getenv ("PKPROBE_DLL_ARENA") ? malloc (ARENA_SIZE) : NULL; // G0 : même chemin
#endif
}

size_t
dllpreload_arena_used (void)
{
	return arena_used;
}

void
dllpreload_release (void *p)
{
	// Mono ne ferme pas les assemblies de l'app ; sinon la place reste perdue.
	if (!arena || (char *) p < arena || (char *) p >= arena + ARENA_SIZE)
		free (p);
}

static uint32_t
raw_size (const File *f, uint32_t i)
{
	return i + 1 < f->count ? f->block : f->raw - i * f->block;
}

// Décode un bloc disponible de f. Appelé et rendu avec le verrou.
static void
decode_one (File *f)
{
	uint32_t i = f->next++;
	const char *src = f->in + f->next_offset;
	char *dst = f->out + (size_t) i * f->block;
	uint32_t size = f->sizes[i], want = raw_size (f, i);
	f->next_offset += size;
	pthread_mutex_unlock (&lock);
	int ok = dllpack_decode_block (src, size, dst, want);
	pthread_mutex_lock (&lock);
	f->done++;
	if (!ok)
		f->state = FAILED;
	if (f->done == f->count && f->state == LOADING)
		f->state = READY;
	if (f->state != LOADING)
		pthread_cond_broadcast (&changed);
}

static void *
decoder (void *arg)
{
	pin (CORE_DECODER ((int) (intptr_t) arg));
	pthread_mutex_lock (&lock);
	for (;;) {
		File *f = NULL;
		for (int i = 0; i < file_count && !f; i++)
			if (files[i].state == LOADING && files[i].next < files[i].avail)
				f = &files[i];
		if (f)
			decode_one (f);
		else if (reader_done)
			break;
		else
			pthread_cond_wait (&changed, &lock);
	}
	pthread_mutex_unlock (&lock);
	return NULL;
}

// Lit un fichier, en rendant ses blocs disponibles au fur et à mesure.
static int
load (File *f)
{
	int fd = open (f->path, O_RDONLY);
	if (fd < 0)
		return 0;
	size_t size = (size_t) lseek (fd, 0, SEEK_END);
	lseek (fd, 0, SEEK_SET);
	f->mem = malloc (size + 64);
	if (!f->mem) {
		close (fd);
		return 0;
	}
	f->in = (char *) (((uintptr_t) f->mem + 63) & ~(uintptr_t) 63);
	int ok = 1;
	while (ok && f->read < size) {
		size_t want = size - f->read < READ_CHUNK ? size - f->read : READ_CHUNK;
		ssize_t r = read (fd, f->in + f->read, want);
		if (r <= 0) {
			ok = 0;
			break;
		}
		size_t have = f->read + (size_t) r;
		pthread_mutex_lock (&lock);
		f->read = have;
		if (!f->out) {
			// Premier morceau : en-tête et table (au plus quelques centaines d'octets).
			ok = dllpack_header (f->in, have, size, &f->raw, &f->block, &f->count)
				&& (f->out = alloc_image (f->raw)) != NULL;
			if (ok) {
				f->sizes = (uint32_t *) (f->in + DLLPACK_HEADER);
				f->scan = f->next_offset = DLLPACK_HEADER + 4 * (size_t) f->count;
			}
		}
		while (ok && f->avail < f->count) {
			if (f->sizes[f->avail] > raw_size (f, f->avail))
				ok = 0;
			else if (f->scan + f->sizes[f->avail] > have)
				break;
			else
				f->scan += f->sizes[f->avail++];
		}
		pthread_cond_broadcast (&changed);
		pthread_mutex_unlock (&lock);
	}
	close (fd);
	return ok && f->avail == f->count;
}

static void *
reader (void *arg)
{
	(void) arg;
	pin (CORE_READER);
	for (int i = 0; i < file_count; i++) {
		File *f = &files[i];
		pthread_mutex_lock (&lock);
		int go = f->state == WAITING;
		if (go)
			f->state = LOADING;
		pthread_mutex_unlock (&lock);
		if (!go)
			continue;
		if (!load (f)) {
			pthread_mutex_lock (&lock);
			f->state = FAILED;
			pthread_cond_broadcast (&changed);
			pthread_mutex_unlock (&lock);
		}
	}
	pthread_mutex_lock (&lock);
	reader_done = 1;
	pthread_cond_broadcast (&changed);
	pthread_mutex_unlock (&lock);
	return NULL;
}

int
dllpreload_start (const char *list)
{
	FILE *f = fopen (list, "r");
	if (!f)
		return 0;
	while (file_count < MAX_FILES && fgets (files[file_count].path, sizeof (files[0].path), f)) {
		char *path = files[file_count].path;
		path[strcspn (path, "\r\n")] = 0;
		if (path[0])
			file_count++;
	}
	fclose (f);
	if (file_count)
		arena_open ();
	pthread_t t;
	pthread_attr_t attr;
	pthread_attr_init (&attr);
	pthread_attr_setstacksize (&attr, 128 * 1024);
	if (file_count == 0 || pthread_create (&t, &attr, reader, NULL) != 0) {
		file_count = 0;
		return 0;
	}
	pthread_detach (t);
	// Sans décodeur, celui qui attend fait le travail (dllpreload_take).
	for (int i = 0; i < DECODERS; i++)
		if (pthread_create (&t, &attr, decoder, (void *) (intptr_t) i) == 0)
			pthread_detach (t);
	pthread_attr_destroy (&attr);
	return file_count;
}

static const char *
base (const char *path)
{
	const char *slash = strrchr (path, '/');
	return slash ? slash + 1 : path;
}

void *
dllpreload_take (const char *path, size_t *length)
{
	void *data = NULL;
	pthread_mutex_lock (&lock);
	for (int i = 0; i < file_count; i++) {
		File *f = &files[i];
		if (f->state == TAKEN || strcmp (base (f->path), base (path)) != 0)
			continue;
		if (f->state == WAITING) {
			// Pas encore commencé : le lire tout de suite va plus vite.
			f->state = TAKEN;
			break;
		}
		while (f->state == LOADING) {
			if (f->next < f->avail)
				decode_one (f);
			else
				pthread_cond_wait (&changed, &lock);
		}
		if (f->state == READY) {
			data = f->out;
			*length = f->raw;
			free (f->mem);
			f->state = TAKEN;
		}
		// FAILED : un décodeur peut encore lire les tampons, on les garde.
		break;
	}
	pthread_mutex_unlock (&lock);
	return data;
}

int
dllpreload_unused (void)
{
	int n = 0;
	pthread_mutex_lock (&lock);
	for (int i = 0; i < file_count; i++)
		n += files[i].state != TAKEN;
	pthread_mutex_unlock (&lock);
	return n;
}
