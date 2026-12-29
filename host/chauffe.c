// Les premières ouvertures d'écran passent la moitié de leur temps dans Mono, à charger des
// classes et à instancier des génériques (D47). La liste des méthodes utilisées est gardée
// dans chauffe.txt ; au lancement suivant, un fil à part résout leurs références pendant que
// l'accueil s'affiche (mono_aot_vita_prepare_method, patches/runtime/0030).
//
// chauffe.txt : la clé du build AOT, puis « =module » et ses numéros de méthode, un par ligne.
// Une méthode n'y est qu'une fois ; l'ordre n'a pas d'importance.
#include "chauffe.h"
#include "jitnote.h"

#include <mono/jit/jit.h>
#include <mono/metadata/appdomain.h>
#include <mono/metadata/assembly.h>
#include <mono/metadata/image.h>
#include <mono/metadata/threads.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pinvoke.h"

#ifdef __vita__
#include <psp2/kernel/threadmgr.h>
#endif

double now_ms (void);
void mono_aot_vita_set_note (void (*note) (const char *aot_name, uint32_t method_index));
int32_t mono_aot_vita_prepare_method (MonoImage *image, uint32_t method_index);
// mono-threads-api.h, absent des en-têtes publics de l'embedding.
void *mono_threads_enter_gc_safe_region (void **stackdata);
void mono_threads_exit_gc_safe_region (void *cookie, void **stackdata);

#define MODULES 128
#define METHODES (1u << 20)      // par module ; PKHeX.Core en a 47 000
#define FICHIER "chauffe.txt"

typedef struct {
	char nom[96];
	const char *adresse;     // aot_name de Mono : le même pointeur à chaque appel
	uint32_t *bits;          // une méthode par bit : vue dans le fichier ou pendant ce lancement
	uint32_t mots;
} Module;

static Module modules[MODULES];
static int module_count, nouvelles, connues, lancee, ecriture;
static char cle_build[96];
static pthread_mutex_t verrou = PTHREAD_MUTEX_INITIALIZER;

static Module *
module_get (const char *nom)
{
	for (int i = 0; i < module_count; i++)
		if (!strcmp (modules[i].nom, nom))
			return &modules[i];
	if (module_count == MODULES || strlen (nom) >= sizeof (modules[0].nom))
		return NULL;
	strcpy (modules[module_count].nom, nom);
	return &modules[module_count++];
}

// 1 si la méthode n'était pas encore dans la liste.
static int
marquer (Module *m, uint32_t index)
{
	uint32_t mot = index / 32;
	if (index >= METHODES)
		return 0;
	if (mot >= m->mots) {
		// L'ancienne table n'est pas rendue : chauffe_save peut être en train de la lire.
		uint32_t mots = mot * 2 + 256;
		uint32_t *bits = calloc (mots, sizeof (uint32_t));
		if (!bits)
			return 0;
		if (m->bits)
			memcpy (bits, m->bits, m->mots * sizeof (uint32_t));
		m->bits = bits;
		__sync_synchronize ();
		m->mots = mots;
	}
	if (m->bits[mot] >> (index % 32) & 1)
		return 0;
	m->bits[mot] |= 1u << (index % 32);
	return 1;
}

static void
note (const char *aot_name, uint32_t index)
{
	pthread_mutex_lock (&verrou);
	Module *m = NULL;
	for (int i = 0; i < module_count && !m; i++)
		if (modules[i].adresse == aot_name)
			m = &modules[i];
	if (!m && (m = module_get (aot_name)))
		m->adresse = aot_name;
	if (m)
		nouvelles += marquer (m, index);
	pthread_mutex_unlock (&verrou);
}

void
chauffe_open (const char *cle)
{
	char ligne[128];
	Module *m = NULL;
	snprintf (cle_build, sizeof (cle_build), "%s", cle);
	FILE *f = fopen (FICHIER, "r");
	if (f) {
		// Le fichier peut être abîmé (coupure pendant l'écriture) : strcspn, et des bornes.
		int bonne = fgets (ligne, sizeof (ligne), f) != NULL;
		if (bonne) {
			ligne[strcspn (ligne, "\n")] = 0;
			bonne = !strcmp (ligne, cle);
		}
		while (bonne && fgets (ligne, sizeof (ligne), f)) {
			ligne[strcspn (ligne, "\n")] = 0;
			if (ligne[0] == '=')
				m = module_get (ligne + 1);
			else if (m && ligne[0] >= '0' && ligne[0] <= '9')
				connues += marquer (m, (uint32_t) strtoul (ligne, NULL, 10));
		}
		fclose (f);
		probe_log (bonne ? "chauffe : %d methodes a preparer" : "chauffe : liste d'un autre build, ignoree", connues);
	}
	mono_aot_vita_set_note (note);
}

static void *
preparer (void *arg)
{
	(void) arg;
	double t = now_ms ();
	int faites = 0, absentes = 0;
#ifdef __vita__
	// Le fil de l'app garde son coeur.
	sceKernelChangeThreadCpuAffinityMask (sceKernelGetThreadId (), SCE_KERNEL_CPU_MASK_USER_2);
#endif
	MonoThread *fil = mono_thread_attach (mono_get_root_domain ());
	for (int i = 0; i < module_count; i++) {
		// Une .dll que rien n'a encore ouverte le restera : l'ouvrir coûte sa lecture.
		MonoImage *image = mono_image_loaded (modules[i].nom);
		for (uint32_t mot = 0; mot < modules[i].mots; mot++) {
			pthread_mutex_lock (&verrou);
			uint32_t bits = modules[i].bits[mot];
			pthread_mutex_unlock (&verrou);
			for (uint32_t b = 0; bits; b++, bits >>= 1) {
				if (!(bits & 1))
					continue;
				if (image && mono_aot_vita_prepare_method (image, mot * 32 + b))
					faites++;
				else
					absentes++;
			}
			// Laisse passer le ramasse-miettes, qui attend tous les fils attachés.
			void *pile;
			void *region = mono_threads_enter_gc_safe_region (&pile);
			mono_threads_exit_gc_safe_region (region, &pile);
		}
	}
	mono_thread_detach (fil);
	probe_log ("chauffe : %d methodes preparees en %.0f ms, %d laissees", faites, now_ms () - t, absentes);
	return NULL;
}

void
chauffe_start (void)
{
	pthread_t fil;
	pthread_attr_t attr;
	if (lancee++ || !connues)
		return;
	pthread_attr_init (&attr);
	pthread_attr_setstacksize (&attr, 1024 * 1024);
	if (pthread_create (&fil, &attr, preparer, NULL) != 0) {
		probe_log ("ERREUR : chauffe, fil non cree");
		return;
	}
	if (getenv ("PKPROBE_CHAUFFE_ATTENDRE"))
		pthread_join (fil, NULL);
	else
		pthread_detach (fil);
}

// Le fichier s'écrit sans le verrou : les autres fils chargent des méthodes pendant ce temps.
// Ce qui arrive en cours d'écriture ira au prochain tour.
static void *
ecrire (void *arg)
{
	(void) arg;
	jitnote_save ();
	pthread_mutex_lock (&verrou);
	int de_plus = nouvelles, n = module_count;
	nouvelles = 0;
	pthread_mutex_unlock (&verrou);
	FILE *f = fopen (FICHIER ".tmp", "w");
	int bon = 0;
	if (f) {
		fprintf (f, "%s\n", cle_build);
		for (int i = 0; i < n; i++) {
			pthread_mutex_lock (&verrou);
			uint32_t *bits = modules[i].bits, mots = modules[i].mots;
			pthread_mutex_unlock (&verrou);
			fprintf (f, "=%s\n", modules[i].nom);
			for (uint32_t k = 0; k < mots * 32; k++)
				if (bits[k / 32] >> (k % 32) & 1)
					fprintf (f, "%u\n", (unsigned) k);
		}
		bon = !ferror (f);
		bon = fclose (f) == 0 && bon;
		if (bon) {
			remove (FICHIER);
			bon = rename (FICHIER ".tmp", FICHIER) == 0;
		}
	}
	if (!bon) {
		// Le prochain appel réessaiera.
		pthread_mutex_lock (&verrou);
		nouvelles += de_plus;
		pthread_mutex_unlock (&verrou);
	}
	probe_log (bon ? "chauffe : %d methodes de plus dans la liste" : "ERREUR : chauffe, liste non ecrite (%d de plus)", de_plus);
	__sync_lock_release (&ecriture);
	return NULL;
}

void
chauffe_save (int attendre)
{
	pthread_t fil;
	if (!nouvelles || __sync_lock_test_and_set (&ecriture, 1))
		return;
	if (pthread_create (&fil, NULL, ecrire, NULL) != 0) {
		__sync_lock_release (&ecriture);
		return;
	}
	if (attendre)
		pthread_join (fil, NULL);
	else
		pthread_detach (fil);
}
