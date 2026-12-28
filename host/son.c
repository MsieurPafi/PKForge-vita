// Sons de l'app managée (managed/PkForgeApp/Sons.cs, D45).
//
// miniaudio décode (WAV, MP3, FLAC, Ogg Vorbis) et convertit en 48 kHz stéréo ;
// un seul fil mélange les lecteurs en marche et donne le résultat à la console.
// Il dort quand rien ne joue. Il ne passe pas par Mono : un ramassage mémoire
// ne coupe pas la musique.
//
// Hors de la Vita, il n'y a pas de carte son : le fil avance au même rythme.
// PKPROBE_SON=<fichier.wav> garde ce qu'on aurait entendu.
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"
#define MA_NO_RUNTIME_LINKING // pas de dlopen sur la Vita
#define MA_NO_DEVICE_IO
#define MA_NO_THREADING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#undef STB_VORBIS_HEADER_ONLY
#include "stb_vorbis.c"

#include <mono/metadata/loader.h>
#include <mono/utils/mono-publib.h>
#include <mono/metadata/object.h>

#include "son.h"
#ifdef __vita__
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>
#include "vita_shim.h"
#endif

void probe_log (const char *fmt, ...);

#define RATE 48000
#define GRAIN 1024 // 21 ms
#define VOICES 6

enum { PRET = 0, JOUE = 1, FINI = 2 };

typedef struct {
	int used, state;
	int seeking;	// un fil déplace le lecteur : personne d'autre n'y touche
	int closing;	// fermé pendant ce temps : c'est ce fil qui libère
	int target_ms;
	uint32_t generation;
	float gain;
	FILE *file;
	ma_decoder decoder;
} Voice;

static Voice g_voices [VOICES];
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_wake = PTHREAD_COND_INITIALIZER;
static int g_thread; // 0 pas lancé, 1 en marche, -1 refusé

static ma_result
on_read (ma_decoder *d, void *out, size_t want, size_t *got)
{
	Voice *v = d->pUserData;
	// Un son fermé pendant un déplacement : faire croire à la fin du fichier l'interrompt.
	*got = __atomic_load_n (&v->closing, __ATOMIC_RELAXED) ? 0 : fread (out, 1, want, v->file);
	return *got ? MA_SUCCESS : MA_AT_END;
}

static ma_result
on_seek (ma_decoder *d, ma_int64 offset, ma_seek_origin origin)
{
	int from = origin == ma_seek_origin_start ? SEEK_SET : origin == ma_seek_origin_current ? SEEK_CUR : SEEK_END;
	return fseek (((Voice *) d->pUserData)->file, (long) offset, from) == 0 ? MA_SUCCESS : MA_ERROR;
}

// Ajoute au mélange ce que chaque lecteur en marche a à dire. 0 : silence partout.
static int
mix (int32_t *sum)
{
	int16_t part [GRAIN * 2];
	int playing = 0;
	memset (sum, 0, GRAIN * 2 * sizeof (*sum));
	for (int i = 0; i < VOICES; i++) {
		Voice *v = &g_voices [i];
		if (!v->used || v->state != JOUE)
			continue;
		playing = 1;
		if (v->seeking)
			continue; // muet en attendant, sans couper les autres
		ma_uint64 frames = 0;
		ma_result r = ma_decoder_read_pcm_frames (&v->decoder, part, GRAIN, &frames);
		int gain = (int) (v->gain * 4096 + 0.5f);
		for (ma_uint64 s = 0; s < frames * 2; s++)
			sum [s] += part [s] * gain >> 12;
		if (frames < GRAIN || r != MA_SUCCESS)
			v->state = FINI;
	}
	return playing;
}

#ifdef __vita__
static int g_port = -1;

static int
output_open (void)
{
	sceKernelChangeThreadPriority (0, 0x10000100 - 32); // avant l'app : un trou s'entend
	g_port = sceAudioOutOpenPort (SCE_AUDIO_OUT_PORT_TYPE_MAIN, GRAIN, RATE, SCE_AUDIO_OUT_MODE_STEREO);
	if (g_port < 0)
		probe_log ("ERREUR : sceAudioOutOpenPort 0x%x, app sans son", (unsigned) g_port);
	return g_port >= 0;
}

// Attend que le bloc d'avant soit joué ; le tampon doit rester intact d'ici là.
static void
output (const int16_t *pcm)
{
	int rv = sceAudioOutOutput (g_port, pcm);
	static int logged;
	if (rv < 0 && !logged) {
		logged = 1;
		probe_log ("ERREUR : sceAudioOutOutput 0x%x", (unsigned) rv);
	}
	if (rv < 0)
		sceKernelDelayThread (GRAIN * 1000000ll / RATE);
}
#else
static FILE *g_wav;
static uint32_t g_wav_bytes;

static void
wav_header (void)
{
	uint32_t head [11] = { 0x46464952, 36 + g_wav_bytes, 0x45564157, 0x20746d66, 16, 2 << 16 | 1, RATE, RATE * 4, 16 << 16 | 4, 0x61746164, g_wav_bytes };
	fseek (g_wav, 0, SEEK_SET);
	fwrite (head, 1, sizeof (head), g_wav);
	fseek (g_wav, 0, SEEK_END);
	fflush (g_wav);
}

static int
output_open (void)
{
	const char *path = getenv ("PKPROBE_SON");
	if (path && (g_wav = fopen (path, "wb")))
		wav_header ();
	return 1;
}

static void
output (const int16_t *pcm)
{
	if (g_wav) {
		fwrite (pcm, 4, GRAIN, g_wav);
		g_wav_bytes += GRAIN * 4;
		wav_header ();
	}
	struct timespec ts = { 0, GRAIN * 1000000000ll / RATE };
	nanosleep (&ts, NULL);
}
#endif

static void *
sound_thread (void *arg)
{
	(void) arg;
	static int32_t sum [GRAIN * 2];
	static int16_t pcm [2][GRAIN * 2];
	int side = 0;
	if (!output_open ()) {
		pthread_mutex_lock (&g_lock);
		g_thread = -1;
		pthread_mutex_unlock (&g_lock);
		return NULL;
	}
	int idle = 1;
	for (;;) {
		pthread_mutex_lock (&g_lock);
		int playing = mix (sum);
		// Un bloc de silence après le dernier son, puis on dort.
		while (!playing && idle) {
			pthread_cond_wait (&g_wake, &g_lock);
			playing = mix (sum);
		}
		pthread_mutex_unlock (&g_lock);
		idle = !playing;
		side ^= 1;
		for (int i = 0; i < GRAIN * 2; i++)
			pcm [side][i] = sum [i] > 32767 ? 32767 : sum [i] < -32768 ? -32768 : (int16_t) sum [i];
		output (pcm [side]);
	}
	return NULL;
}

// À appeler avec le verrou.
static Voice *
voice_of (int32_t id)
{
	int i = id & 0xff;
	if (id < 0 || i >= VOICES || !g_voices [i].used || g_voices [i].closing || g_voices [i].generation != (uint32_t) id >> 8)
		return NULL;
	return &g_voices [i];
}

static int32_t
icall_sound_open (MonoString *path)
{
	char *s = mono_string_to_utf8 (path);
	const char *p = s;
#ifdef __vita__
	char path_buf [1024];
	p = vita_path_normalize (s, path_buf, sizeof (path_buf)); // fopen ne passe pas par le shim
#endif
	FILE *f = fopen (p, "rb");
	mono_free (s);
	if (!f)
		return -1;
	setvbuf (f, NULL, _IOFBF, 32 * 1024);

	int slot = -1;
	pthread_mutex_lock (&g_lock);
	for (int i = 0; i < VOICES && slot < 0; i++)
		if (!g_voices [i].used)
			slot = i;
	if (slot >= 0) {
		static uint32_t generation;
		generation = (generation + 1) & 0x7fffff;
		g_voices [slot].used = 1;
		g_voices [slot].state = PRET;
		g_voices [slot].seeking = g_voices [slot].closing = 0;
		g_voices [slot].generation = generation;
		g_voices [slot].gain = 1;
		g_voices [slot].file = f;
	}
	pthread_mutex_unlock (&g_lock);
	if (slot < 0) {
		fclose (f);
		probe_log ("ERREUR : plus de %d sons ouverts", VOICES);
		return -2;
	}
	// Hors du verrou : lire l'en-tête peut prendre du temps, et personne d'autre n'a ce lecteur.
	Voice *v = &g_voices [slot];
	ma_decoder_config config = ma_decoder_config_init (ma_format_s16, 2, RATE);
	ma_result r = ma_decoder_init (on_read, on_seek, v, &config, &v->decoder);
	if (r != MA_SUCCESS) {
		fclose (f);
		pthread_mutex_lock (&g_lock);
		v->used = 0;
		pthread_mutex_unlock (&g_lock);
		return -3;
	}
	return (int32_t) (v->generation << 8 | (uint32_t) slot);
}

// Met en marche (1) ou en pause (0). 0 si le son n'existe plus ou si la console le refuse.
static int32_t
icall_sound_play (int32_t id, int32_t on)
{
	pthread_mutex_lock (&g_lock);
	Voice *v = voice_of (id);
	if (v && on && !g_thread) {
		pthread_attr_t attr;
		pthread_t t;
		pthread_attr_init (&attr);
		pthread_attr_setstacksize (&attr, 256 * 1024); // dr_mp3 et stb_vorbis travaillent sur la pile
		g_thread = pthread_create (&t, &attr, sound_thread, NULL) == 0 ? 1 : -1;
		if (g_thread == 1)
			pthread_detach (t);
		else
			probe_log ("ERREUR : fil du son refuse");
	}
	int ok = v && g_thread != -1;
	if (ok && v->state != FINI)
		v->state = on ? JOUE : PRET;
	if (ok && on)
		pthread_cond_signal (&g_wake);
	pthread_mutex_unlock (&g_lock);
	return ok;
}

static void
icall_sound_volume (int32_t id, float gain)
{
	pthread_mutex_lock (&g_lock);
	Voice *v = voice_of (id);
	if (v)
		v->gain = gain < 0 ? 0 : gain > 1 ? 1 : gain;
	pthread_mutex_unlock (&g_lock);
}

// 0 prêt ou en pause, 1 en marche, 2 fini. Sans fil du son, tout est fini.
static int32_t
icall_sound_state (int32_t id)
{
	pthread_mutex_lock (&g_lock);
	Voice *v = voice_of (id);
	int state = !v || g_thread == -1 ? FINI : v->state;
	pthread_mutex_unlock (&g_lock);
	return state;
}

static int32_t
icall_sound_position (int32_t id)
{
	ma_uint64 frames = 0;
	pthread_mutex_lock (&g_lock);
	Voice *v = voice_of (id);
	if (v && v->seeking)
		frames = (ma_uint64) v->target_ms * RATE / 1000;
	else if (v)
		ma_decoder_get_cursor_in_pcm_frames (&v->decoder, &frames);
	pthread_mutex_unlock (&g_lock);
	return (int32_t) (frames * 1000 / RATE);
}

// À appeler avec le verrou.
static void
release (Voice *v)
{
	ma_decoder_uninit (&v->decoder);
	fclose (v->file);
	v->used = 0;
}

// Un MP3 n'a pas de table de positions : miniaudio le décode depuis le début, ce qui
// peut prendre des secondes. Ni l'app ni les autres sons ne doivent l'attendre.
static void *
seek_thread (void *arg)
{
	Voice *v = arg;
#ifdef __vita__
	sceKernelChangeThreadPriority (0, 0x10000100 + 16); // après l'app
#endif
	pthread_mutex_lock (&g_lock);
	int done = -1;
	while (!v->closing && done != v->target_ms) {
		done = v->target_ms;
		pthread_mutex_unlock (&g_lock);
		ma_result r = ma_decoder_seek_to_pcm_frame (&v->decoder, (ma_uint64) done * RATE / 1000);
		pthread_mutex_lock (&g_lock);
		if (r != MA_SUCCESS && !v->closing)
			probe_log ("son : deplacement a %d ms refuse", done);
	}
	v->seeking = 0;
	if (v->closing)
		release (v);
	pthread_mutex_unlock (&g_lock);
	return NULL;
}

static void
icall_sound_seek (int32_t id, int32_t ms)
{
	pthread_mutex_lock (&g_lock);
	Voice *v = voice_of (id);
	if (v) {
		v->target_ms = ms < 0 ? 0 : ms;
		if (!v->seeking) {
			pthread_attr_t attr;
			pthread_t t;
			pthread_attr_init (&attr);
			pthread_attr_setstacksize (&attr, 256 * 1024);
			v->seeking = pthread_create (&t, &attr, seek_thread, v) == 0;
			if (v->seeking)
				pthread_detach (t);
			else
				probe_log ("ERREUR : fil de deplacement du son refuse");
		}
	}
	pthread_mutex_unlock (&g_lock);
}

static void
icall_sound_close (int32_t id)
{
	pthread_mutex_lock (&g_lock);
	Voice *v = voice_of (id);
	if (v && v->seeking)
		__atomic_store_n (&v->closing, 1, __ATOMIC_RELAXED);
	else if (v)
		release (v);
	pthread_mutex_unlock (&g_lock);
}

void
probe_son_register (void)
{
	mono_add_internal_call ("PkProbe.Native::SoundOpen", (const void *) icall_sound_open);
	mono_add_internal_call ("PkProbe.Native::SoundPlay", (const void *) icall_sound_play);
	mono_add_internal_call ("PkProbe.Native::SoundVolume", (const void *) icall_sound_volume);
	mono_add_internal_call ("PkProbe.Native::SoundState", (const void *) icall_sound_state);
	mono_add_internal_call ("PkProbe.Native::SoundPosition", (const void *) icall_sound_position);
	mono_add_internal_call ("PkProbe.Native::SoundSeek", (const void *) icall_sound_seek);
	mono_add_internal_call ("PkProbe.Native::SoundClose", (const void *) icall_sound_close);
}
