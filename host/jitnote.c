// Les méthodes que l'AOT n'a pas couvertes, avec leur durée de compilation, dans jit.txt :
// « <dixièmes de ms> <nom> » par ligne. Elles disent quelles séquences capturer en plus
// (D52) : qemu ne passe pas par le GPU, la console en compile environ 1 000.
#include "jitnote.h"

#include <mono/metadata/debug-helpers.h>
#include <mono/utils/mono-publib.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pinvoke.h"

void mono_jit_vita_set_note (void (*note) (MonoMethod *method, int64_t time)); // patches/runtime/0032

#define FICHIER "jit.txt"
#define TEXTE (256 * 1024)

static char *texte;
static size_t taille, ecrite;
static int notees, perdues;
static double total_ms;
static pthread_mutex_t verrou = PTHREAD_MUTEX_INITIALIZER;

static void
note (MonoMethod *method, int64_t time)
{
	char *nom = mono_method_full_name (method, 1); // hors du verrou : Mono prend les siens
	pthread_mutex_lock (&verrou);
	notees++;
	total_ms += time / 1e4; // unités de 100 ns
	int n = snprintf (texte + taille, TEXTE - taille, "%d %s\n", (int) (time / 1000), nom);
	if (n > 0 && (size_t) n < TEXTE - taille)
		taille += (size_t) n;
	else
		perdues++;
	pthread_mutex_unlock (&verrou);
	mono_free (nom);
}

void
jitnote_start (void)
{
	texte = malloc (TEXTE);
	if (!texte)
		return;
	remove (FICHIER);
	mono_jit_vita_set_note (note);
}

void
jitnote_save (void)
{
	if (!texte)
		return;
	pthread_mutex_lock (&verrou);
	size_t debut = ecrite, fin = taille;
	ecrite = taille;
	int n = notees, p = perdues;
	double ms = total_ms;
	pthread_mutex_unlock (&verrou);
	if (fin == debut)
		return;
	FILE *f = fopen (FICHIER, "a");
	// Le texte déjà écrit ne bouge plus : pas besoin du verrou pendant l'écriture.
	if (!f || fwrite (texte + debut, 1, fin - debut, f) != fin - debut)
		probe_log ("ERREUR : %s non ecrit", FICHIER);
	if (f)
		fclose (f);
	probe_log ("jit : %d methodes hors AOT, %.0f ms de compilation%s", n, ms, p ? ", liste incomplete" : "");
}
