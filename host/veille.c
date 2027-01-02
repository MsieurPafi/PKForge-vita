// Veille du fil de l'écran.
//
// Run 60 : l'app s'est figée avant la première image. Rien dans le log, et pas
// de dump puisque rien n'avait planté. Ce fil regarde une fois par seconde si
// la boucle de l'écran avance (veille_pouls) et si son fil consomme du CPU :
//   - sans avancer ni calculer pendant 20 s (PKPROBE_VEILLE_S) : l'état de tous
//     les fils connus va dans le log ;
//   - sans avancer pendant 60 s, mais en calculant : pareil, le fil tourne en rond ;
//   - toujours rien à 90 s : l'app est perdue. Sur la Vita, une faute voulue
//     donne un .psp2dmp avec les piles de tous les fils (tools/coredump.sh).
// Le temps est compté en tours de ce fil : une mise en veille de la console ne
// compte pas.

#include "veille.h"

#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifdef __vita__
#include <psp2/kernel/threadmgr.h>
#endif

void probe_log (const char *fmt, ...);

static volatile uint32_t g_pouls;
static volatile int g_arret;
static int g_seuil = 20;

#ifdef __vita__
static SceUID g_ecran;

// Le noyau ne donne pas la liste des fils à une app : on note ceux que notre
// code démarre (--wrap=sceKernelStartThread). Ceux du pilote PVR n'y sont pas.
// Les 48 premiers (écran, GC, son…) gardent leur place, les suivants tournent :
// les fils de travail sont recréés souvent (D63).
static SceUID g_fils [96];
static uint32_t g_nfils;

int __real_sceKernelStartThread (SceUID, SceSize, void *);

int
__wrap_sceKernelStartThread (SceUID id, SceSize n, void *arg)
{
	uint32_t rang = __atomic_fetch_add (&g_nfils, 1, __ATOMIC_RELAXED);
	g_fils [rang < 48 ? rang : 48 + rang % 48] = id;
	return __real_sceKernelStartThread (id, n, arg);
}

static int
info (SceUID id, SceKernelThreadInfo *i)
{
	memset (i, 0, sizeof (*i));
	i->size = sizeof (*i);
	return sceKernelGetThreadInfo (id, i);
}

static uint64_t
cpu_us (void)
{
	SceKernelThreadInfo i;
	uint64_t us = 0;
	if (info (g_ecran, &i) >= 0)
		memcpy (&us, &i.runClocks, sizeof (us));
	return us;
}

static void *
decrire (void *arg)
{
	(void) arg;
	for (int n = 0; n < 96; n++) {
		SceKernelThreadInfo i;
		if (!g_fils [n] || info (g_fils [n], &i) < 0)
			continue; // place libre, ou fil terminé
		uint64_t us = 0;
		memcpy (&us, &i.runClocks, sizeof (us));
		SceKernelSemaInfo s;
		memset (&s, 0, sizeof (s));
		s.size = sizeof (s);
		int sema = i.waitId ? sceKernelGetSemaInfo (i.waitId, &s) : -1;
		probe_log ("veille : fil 0x%08x %s%s, etat %u, attente %u sur 0x%08x%s%s (valeur %d), priorite %d, cpu %d, %u ms de calcul",
			(unsigned) g_fils [n], i.name, g_fils [n] == g_ecran ? " (ECRAN)" : "", (unsigned) i.status, (unsigned) i.waitType,
			(unsigned) i.waitId, sema >= 0 ? " semaphore " : "", sema >= 0 ? s.name : "", sema >= 0 ? s.currentCount : 0,
			(int) i.currentPriority, (int) i.lastExecutedCpuId, (unsigned) (us / 1000));
	}
	return NULL;
}
#else
static pthread_t g_ecran;

static uint64_t
cpu_us (void)
{
#ifdef __linux__
	clockid_t c;
	struct timespec ts;
	if (pthread_getcpuclockid (g_ecran, &c) == 0 && clock_gettime (c, &ts) == 0)
		return (uint64_t) ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
#endif
	return 0;
}

static void *
decrire (void *arg)
{
	return arg; // G0 : gdb fait mieux
}
#endif

// Dans un fil à part : si le blocage est dans le log, la veille continue.
static void
signaler (const char *quoi, int s)
{
	static struct { const char *quoi; int s; } g;
	extern void *veille_signaler (void *);
	pthread_t t;
	g.quoi = quoi;
	g.s = s;
	if (pthread_create (&t, NULL, veille_signaler, &g) == 0)
		pthread_detach (t);
}

void *
veille_signaler (void *arg)
{
	struct { const char *quoi; int s; } *g = arg;
	probe_log ("ERREUR : veille, l'ecran n'avance plus depuis %d s, %s (%u tours faits)", g->s, g->quoi, (unsigned) g_pouls);
	return decrire (NULL);
}

static void *
veiller (void *arg)
{
	(void) arg;
	uint32_t pouls = g_pouls;
	uint64_t cpu = cpu_us ();
	int immobile = 0, sans = 0;
	while (!g_arret) {
		sleep (1);
		uint64_t c = cpu_us ();
		if (g_pouls != pouls) {
			pouls = g_pouls;
			cpu = c;
			immobile = sans = 0;
			continue;
		}
		// 20 ms de calcul : le fil vit encore (même une boucle qui dort).
		if (c - cpu > 20 * 1000) {
			cpu = c;
			immobile = 0;
		} else {
			immobile++;
		}
		sans++;
		if (immobile == g_seuil || immobile == 3 * g_seuil)
			signaler ("fil arrete", sans);
		else if (sans == 3 * g_seuil)
			signaler ("fil au travail", sans);
		if (immobile >= 4 * g_seuil + g_seuil / 2) {
			signaler ("app perdue, arret force", sans);
			sleep (5); // le temps d'écrire le log
			if (g_arret || g_pouls != pouls)
				continue;
#ifdef __vita__
			*(volatile int *) 0 = 60;
#else
			abort ();
#endif
		}
	}
	return NULL;
}

void
veille_demarrer (void)
{
	const char *s = getenv ("PKPROBE_VEILLE_S");
	if (s)
		g_seuil = atoi (s);
	if (g_seuil <= 0)
		return;
#ifdef __vita__
	g_ecran = sceKernelGetThreadId ();
#else
	g_ecran = pthread_self ();
#endif
	pthread_t t;
	if (pthread_create (&t, NULL, veiller, NULL) == 0)
		pthread_detach (t);
	else
		probe_log ("ERREUR : fil de veille refuse");
}

void
veille_pouls (void)
{
	g_pouls++;
#ifndef __vita__
	// Essai de la veille : le fil de l'écran s'arrête pour de bon au tour N.
	static int essai = -1;
	if (essai < 0)
		essai = getenv ("PKPROBE_VEILLE_ESSAI") ? atoi (getenv ("PKPROBE_VEILLE_ESSAI")) : 0;
	if (essai && g_pouls == (uint32_t) essai)
		for (;;)
			pause ();
#endif
}

int
veille_est_ecran (void)
{
#ifdef __vita__
	return sceKernelGetThreadId () == g_ecran;
#else
	return pthread_equal (pthread_self (), g_ecran);
#endif
}

void
veille_arreter (void)
{
	g_arret = 1;
}
