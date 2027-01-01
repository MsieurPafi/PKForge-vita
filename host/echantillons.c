#define _GNU_SOURCE
#include "echantillons.h"

#ifdef __linux__
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <ucontext.h>
#include <unistd.h>
#include "pinvoke.h"

double now_ms (void);

// PKPROBE_SAMPLE_PILES=1 : en plus, qui appelle qui, dans <fichier>.piles (tools/piles.py).
// Pas de vrai déroulé de pile (celui de Mono n'est pas sûr dans un signal) : on garde les
// mots de la pile qui sont des adresses de code de l'hôte, donc quelques appels déjà finis.
#define ADRESSES 254
#define PILE_LUE (24 * 1024)
static int piles = -1;
static uintptr_t code_debut, code_fin, pile_haut;
typedef struct { uint32_t ms, n; uint32_t pc[ADRESSES]; } Pile;

typedef struct { uint32_t ms; uint32_t rien; uint64_t pc, lr; } Echantillon;
static Echantillon tampon[16];
static int n, fd = -1;
static pid_t principal;
static double zero;

static void
vider (void)
{
	signal (SIGPROF, SIG_IGN);
	if (fd >= 0 && write (fd, tampon, sizeof (tampon[0]) * (size_t) n) < 0)
		probe_log ("ERREUR : echantillons non ecrits");
	n = 0;
}

static void
note (int sig, siginfo_t *info, void *context)
{
	(void) sig; (void) info;
	if ((pid_t) syscall (SYS_gettid) != principal)
		return;
	mcontext_t *m = &((ucontext_t *) context)->uc_mcontext;
	Echantillon *e = &tampon[n++];
	e->ms = (uint32_t) (now_ms () - zero);
#if defined(__arm__)
	e->pc = m->arm_pc;
	e->lr = m->arm_lr;
#elif defined(__x86_64__)
	e->pc = (uint64_t) m->gregs[REG_RIP];
	e->lr = 0;
#endif
	if (piles >= 0) {
		static Pile p;
#if defined(__arm__)
		uintptr_t *mot = (uintptr_t *) (uintptr_t) m->arm_sp, *haut = mot + PILE_LUE / sizeof (*mot);
#else
		uintptr_t *mot = (uintptr_t *) (uintptr_t) m->gregs[REG_RSP], *haut = mot + PILE_LUE / sizeof (*mot);
#endif
		if (haut > (uintptr_t *) pile_haut)
			haut = (uintptr_t *) pile_haut;
		p.ms = e->ms;
		p.n = 0;
		for (; mot < haut && p.n < ADRESSES; mot++)
			if (*mot >= code_debut && *mot < code_fin)
				p.pc[p.n++] = (uint32_t) (*mot - code_debut);
		if (write (piles, &p, sizeof (p)) < 0)
			piles = -1;
	}
	if (n == 16) {
		if (write (fd, tampon, sizeof (tampon)) < 0)
			fd = -1;
		n = 0;
	}
}

void
echantillons_start (const char *path, double origine)
{
	fd = open (path, O_CREAT | O_TRUNC | O_WRONLY, 0644);
	zero = origine;
	atexit (vider);
	principal = (pid_t) syscall (SYS_gettid);
	// L'adresse de chargement : les symboles de l'exécutable sont relatifs (PIE).
	char carte[600];
	snprintf (carte, sizeof (carte), "%s.maps", path);
	FILE *in = fopen ("/proc/self/maps", "r"), *out = fopen (carte, "w");
	size_t lu;
	while (in && out && (lu = fread (carte, 1, sizeof (carte), in)) > 0)
		fwrite (carte, 1, lu, out);
	if (in)
		fclose (in);
	if (out)
		fclose (out);
	struct sigaction a;
	if (getenv ("PKPROBE_SAMPLE_PILES")) {
		char ligne[600];
		FILE *f = fopen ("/proc/self/maps", "r");
		unsigned long de, vers;
		while (f && fgets (ligne, sizeof (ligne), f)) {
			if (sscanf (ligne, "%lx-%lx", &de, &vers) != 2)
				continue;
			if (strstr (ligne, "/pkprobe\n")) {
				if (!code_debut)
					code_debut = de;
				code_fin = vers;
			}
			if ((uintptr_t) &a >= de && (uintptr_t) &a < vers)
				pile_haut = vers;
		}
		if (f)
			fclose (f);
		snprintf (ligne, sizeof (ligne), "%s.piles", path);
		piles = open (ligne, O_CREAT | O_TRUNC | O_WRONLY, 0644);
	}
	memset (&a, 0, sizeof (a));
	a.sa_sigaction = note;
	a.sa_flags = SA_SIGINFO | SA_RESTART | SA_ONSTACK;
	sigaction (SIGPROF, &a, NULL);
	struct itimerval t = { { 0, 2000 }, { 0, 2000 } };
	setitimer (ITIMER_PROF, &t, NULL);
	probe_log ("echantillons : toutes les 2 ms de CPU, dans %s", path);
}
#else
#include "pinvoke.h"

void
echantillons_start (const char *path, double origine)
{
	(void) path; (void) origine;
	probe_log ("ERREUR : PKPROBE_SAMPLE ne marche que sur la machine de dev et qemu");
}
#endif
