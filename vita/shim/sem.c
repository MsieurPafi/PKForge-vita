/*
 * sem_post : la version de VitaSDK 2026.08 signale le sémaphore du noyau à
 * chaque appel, même si personne n'attend. sem_wait, lui, ne le consomme que
 * s'il doit bloquer. Un signal reste donc en trop, et une attente suivante
 * revient aussitôt, sans sem_post correspondant. Conséquences vues :
 *   - Mono croit un thread arrêté alors qu'il tourne (runs 35a et 36,
 *     « Cannot read suspend state … ASYNC_SUSPEND_REQUESTED ») ;
 *   - pthread_cond_wait se sert d'un sémaphore comme verrou interne, qui peut
 *     alors laisser passer deux threads.
 * Ici, la correction de pthread-embedded en amont (postérieure à notre image) :
 * signaler le noyau seulement si un thread attend. --wrap la donne aussi aux
 * appels internes de libpthread. Voir D27.
 */
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <time.h>

#include <psp2/kernel/threadmgr.h>

#include "vita_shim.h"

/* implement.h de pthread-embedded, vérifié sur le binaire de VitaSDK : valeur
 * négative = nombre de threads en attente. */
struct sem_t_ {
	int value;
	pthread_mutex_t lock;
	SceUID sem;
};
#define PTE_SEM_VALUE_MAX 0x7fff

int __real_sem_post (sem_t *sem);

int
__wrap_sem_post (sem_t *sem)
{
	struct sem_t_ *s = *sem;
	int err = 0;

	if (!s) {
		errno = EINVAL;
		return -1;
	}
	err = pthread_mutex_lock (&s->lock);
	if (err) {
		errno = err;
		return -1;
	}
	if (s->value >= PTE_SEM_VALUE_MAX) {
		err = ERANGE;
	} else if (++s->value <= 0 && sceKernelSignalSema (s->sem, 1) < 0) {
		s->value--;
		err = EINVAL;
	}
	pthread_mutex_unlock (&s->lock);
	if (err) {
		errno = err;
		return -1;
	}
	return 0;
}

/* Un post consommé sans attendre, puis une attente de 20 ms qui doit expirer. */
int
vita_sem_check (int original)
{
	sem_t sem;
	struct timespec ts;
	int rv = -1;

	if (sem_init (&sem, 0, 0) != 0)
		return -1;
	if ((original ? __real_sem_post (&sem) : sem_post (&sem)) == 0 && sem_wait (&sem) == 0) {
		clock_gettime (CLOCK_REALTIME, &ts);
		ts.tv_nsec += 20 * 1000 * 1000;
		if (ts.tv_nsec >= 1000000000) {
			ts.tv_nsec -= 1000000000;
			ts.tv_sec++;
		}
		if (sem_timedwait (&sem, &ts) == 0)
			rv = 0;
		else if (errno == ETIMEDOUT)
			rv = 1;
	}
	sem_destroy (&sem);
	return rv;
}
