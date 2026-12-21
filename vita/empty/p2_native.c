/*
 * Tests P2 : System.Native appelé directement depuis le C, sans Mono.
 *
 * Ils couvrent ce que la BCL demandera en premier (PHASE0.md, étape 2 : les
 * 37 P/Invoke appelés par la batterie en G0) et les bugs 6, 9 et 12 à 16 de
 * PLAN.md §3.1. Chaque test logue « OK » ou « ECHEC » avec les valeurs lues,
 * pour qu'un seul run console suffise à tout trier.
 *
 * Tout se passe dans ux0:data/pkprobe/p2/, recréé à chaque run. Rien d'autre
 * n'est écrit ni supprimé.
 */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/resource.h>

#include <psp2/kernel/threadmgr.h>

#include "pal_errno.h"
#include "pal_io.h"
#include "pal_random.h"
#include "pal_threading.h"
#include "pal_time.h"
#include "pal_datetime.h"
#include "pal_environment.h"
#include "pal_process.h"

#include "vita_shim.h"
#include "pinvoke.h"

void plog (const char *fmt, ...);
int64_t minipal_hires_tick_frequency (void);

/* Un point d'entrée réseau, donc un stub généré (tools/gen-native-stubs.sh). */
intptr_t SystemNative_Socket (void);

#define DIR_P2 "ux0:data/pkprobe/p2"

static int failures;

static void
check (int ok, const char *what, const char *detail)
{
	plog ("P2: %s %s%s%s", what, ok ? "OK" : "ECHEC", detail && *detail ? " : " : "", detail ? detail : "");
	if (!ok)
		failures++;
}

static void
test_paths (void)
{
	static const char *cases [][2] = {
		{ "ux0:data/pkprobe/ux0:data/x.sav", "ux0:data/x.sav" },
		{ "app0:/ux0:data/x", "ux0:data/x" },
		{ "/ux0:data//a///b", "ux0:data/a/b" },
		{ "ux0:data/pkprobe", "ux0:data/pkprobe" },
		{ "lib/a.dll", "lib/a.dll" },
		{ "/ux0:/data/pkprobe/lib/a.dll", "ux0:/data/pkprobe/lib/a.dll" },
	};
	char buf [256], detail [256];
	int ok = 1;
	for (size_t i = 0; i < sizeof (cases) / sizeof (cases [0]); i++) {
		const char *r = vita_path_normalize (cases [i][0], buf, sizeof (buf));
		if (strcmp (r, cases [i][1])) {
			snprintf (detail, sizeof (detail), "%s -> %s (attendu %s)", cases [i][0], r, cases [i][1]);
			ok = 0;
			break;
		}
	}
	check (ok, "chemins normalisés", ok ? "6 cas" : detail);
}

static void
test_files (void)
{
	char detail [256];
	char cwd [256];
	FileStatus st1, st2, st3;
	const char msg [] = "PKForge sur Vita";
	char rd [32];
	intptr_t fd;

	memset (cwd, 0, sizeof (cwd));
	SystemNative_GetCwd (cwd, sizeof (cwd));
	plog ("P2: getcwd = [%s]", cwd);

	SystemNative_MkDir (DIR_P2, 0777);
	/* Chemin doublé exprès : bug 13, le shim doit le ramener à DIR_P2/a.bin. */
	fd = SystemNative_Open ("ux0:data/pkprobe/" DIR_P2 "/a.bin", PAL_O_RDWR | PAL_O_CREAT | PAL_O_TRUNC | PAL_O_CLOEXEC, 0666);
	snprintf (detail, sizeof (detail), "fd %d, errno %d", (int)fd, errno);
	check (fd >= 0, "Open (chemin doublé)", detail);
	if (fd < 0)
		return;

	int32_t w = SystemNative_Write (fd, msg, (int32_t)sizeof (msg));
	int64_t pos = SystemNative_LSeek (fd, 0, PAL_SEEK_SET);
	memset (rd, 0, sizeof (rd));
	int32_t r = SystemNative_PRead (fd, rd, (int32_t)sizeof (msg), 0);
	snprintf (detail, sizeof (detail), "write %d, lseek %d, pread %d [%s]", (int)w, (int)pos, (int)r, rd);
	check (w == (int32_t)sizeof (msg) && pos == 0 && r == w && !strcmp (rd, msg), "Write/LSeek/PRead", detail);

	int32_t lk = SystemNative_FLock (fd, PAL_LOCK_EX);
	snprintf (detail, sizeof (detail), "%d (bug 12, verrou simulé)", (int)lk);
	check (lk == 0, "FLock", detail);

	int32_t tr = SystemNative_FTruncate (fd, 4);
	int32_t fs = SystemNative_FStat (fd, &st1);
	snprintf (detail, sizeof (detail), "ftruncate %d, fstat %d, taille %d", (int)tr, (int)fs, (int)st1.Size);
	check (tr == 0 && fs == 0 && st1.Size == 4, "FTruncate/FStat", detail);
	SystemNative_Close (fd);

	/* Bug 14 : deux fichiers différents ont deux inodes, le même fichier
	 * garde le sien entre Stat et FStat. */
	fd = SystemNative_Open (DIR_P2 "/b.bin", PAL_O_RDWR | PAL_O_CREAT | PAL_O_TRUNC, 0666);
	if (fd >= 0)
		SystemNative_Close (fd);
	int s2 = SystemNative_Stat (DIR_P2 "/a.bin", &st2);
	int s3 = SystemNative_Stat (DIR_P2 "/b.bin", &st3);
	snprintf (detail, sizeof (detail), "a %u (fstat %u), b %u, stat %d/%d",
		(unsigned)st2.Ino, (unsigned)st1.Ino, (unsigned)st3.Ino, s2, s3);
	check (s2 == 0 && s3 == 0 && st2.Ino != st3.Ino && st2.Ino == st1.Ino, "inodes distincts", detail);

	/* Bugs 15 et 16 : ReadDir doit finir par -1. Borné à 50 tours. */
	DIR *dir = SystemNative_OpenDir (DIR_P2);
	int entries = 0, last = 0, seen_a = 0, seen_b = 0, i;
	if (dir) {
		DirectoryEntry e;
		for (i = 0; i < 50; i++) {
			last = SystemNative_ReadDir (dir, &e);
			if (last != 0)
				break;
			entries++;
			if (e.Name && !strcmp (e.Name, "a.bin")) seen_a = 1;
			if (e.Name && !strcmp (e.Name, "b.bin")) seen_b = 1;
		}
		SystemNative_CloseDir (dir);
	}
	snprintf (detail, sizeof (detail), "%d entrées, fin %d, a %d, b %d", entries, last, seen_a, seen_b);
	check (dir && last == -1 && entries < 50 && seen_a && seen_b, "OpenDir/ReadDir finit", detail);

	int rn = SystemNative_Rename (DIR_P2 "/b.bin", DIR_P2 "/c.bin");
	int ul1 = SystemNative_Unlink (DIR_P2 "/a.bin");
	int ul2 = SystemNative_Unlink (DIR_P2 "/c.bin");
	int rm = SystemNative_RmDir (DIR_P2);
	snprintf (detail, sizeof (detail), "rename %d, unlink %d/%d, rmdir %d", rn, ul1, ul2, rm);
	check (rn == 0 && ul1 == 0 && ul2 == 0 && rm == 0, "Rename/Unlink/RmDir", detail);

	FileStatus gone;
	int sg = SystemNative_Stat (DIR_P2, &gone);
	int pal = SystemNative_ConvertErrorPlatformToPal (SystemNative_GetErrNo ());
	snprintf (detail, sizeof (detail), "stat %d, erreur PAL 0x%x (ENOENT = 0x%x)", sg, pal, Error_ENOENT);
	check (sg == -1 && pal == Error_ENOENT, "Stat d'un absent -> ENOENT", detail);
}

static void
test_time (void)
{
	char detail [256];
	int64_t freq = minipal_hires_tick_frequency ();
	int64_t t0 = SystemNative_GetTimestamp ();
	int64_t l0 = SystemNative_GetLowResolutionTimestamp ();
	sceKernelDelayThread (100 * 1000);
	int64_t t1 = SystemNative_GetTimestamp ();
	int64_t l1 = SystemNative_GetLowResolutionTimestamp ();
	int hires_ms = freq > 0 ? (int)((t1 - t0) * 1000 / freq) : -1;
	int lowres_ms = (int)(l1 - l0);
	snprintf (detail, sizeof (detail), "100 ms attendus : hires %d ms (fréq %lld), lowres %d ms",
		hires_ms, (long long)freq, lowres_ms);
	check (hires_ms >= 90 && hires_ms < 200 && lowres_ms >= 80 && lowres_ms < 220, "horloges monotones", detail);

	/* Ticks de 100 ns depuis l'epoch Unix (pal_datetime.c). */
	int64_t ticks = SystemNative_GetSystemTimeAsTicks ();
	int year = 1970 + (int)(ticks / 10000000LL / 31556952LL);
	snprintf (detail, sizeof (detail), "année ~%d", year);
	check (year >= 2024 && year < 2100, "GetSystemTimeAsTicks", detail);
}

static void
test_misc (void)
{
	char detail [256];
	uint8_t buf [100];
	int nonzero = 0;

	memset (buf, 0, sizeof (buf));
	int r = SystemNative_GetCryptographicallySecureRandomBytes (buf, sizeof (buf));
	for (size_t i = 0; i < sizeof (buf); i++)
		nonzero += buf [i] != 0;
	snprintf (detail, sizeof (detail), "retour %d, %d octets non nuls sur 100", r, nonzero);
	check (r == 0 && nonzero > 50, "aléa cryptographique (sceKernelGetRandomNumber)", detail);

	memset (buf, 0, sizeof (buf));
	SystemNative_GetNonCryptographicallySecureRandomBytes (buf, sizeof (buf));
	nonzero = 0;
	for (size_t i = 0; i < sizeof (buf); i++)
		nonzero += buf [i] != 0;
	snprintf (detail, sizeof (detail), "%d octets non nuls sur 100", nonzero);
	check (nonzero > 50, "aléa non cryptographique", detail);

	int64_t page = SystemNative_SysConf (PAL_SC_PAGESIZE);
	int64_t tck = SystemNative_SysConf (PAL_SC_CLK_TCK);
	snprintf (detail, sizeof (detail), "page %lld, clk_tck %lld", (long long)page, (long long)tck);
	check (page == 4096 && tck > 0, "SysConf", detail);

	char *home = SystemNative_GetEnv ("HOME");
	plog ("P2: GetEnv(HOME) = %s", home ? home : "(null)");

	/* Bug 6 : getrusage. On logue la réponse brute, puis l'appel managé. */
	struct rusage ru;
	memset (&ru, 0, sizeof (ru));
	errno = 0;
	int gr = getrusage (RUSAGE_SELF, &ru);
	snprintf (detail, sizeof (detail), "getrusage %d errno %d, user %ld.%06ld s", gr, errno,
		(long)ru.ru_utime.tv_sec, (long)ru.ru_utime.tv_usec);
	check (gr == 0, "getrusage (bug 6, shim : zéros)", detail);
	ProcessCpuInformation cpu;
	memset (&cpu, 0, sizeof (cpu));
	double u = SystemNative_GetCpuUtilization (&cpu);
	snprintf (detail, sizeof (detail), "%d %%", (int)u);
	check (u >= 0, "GetCpuUtilization", detail);

	snprintf (detail, sizeof (detail), "cpu %d, tid %u (noyau 0x%x)", (int)SystemNative_SchedGetCpu (),
		(unsigned)SystemNative_TryGetUInt32OSThreadId (), (unsigned)sceKernelGetThreadId ());
	check (SystemNative_TryGetUInt32OSThreadId () == (uint32_t)sceKernelGetThreadId (), "identifiant de thread", detail);

	/* Stub généré : -1, ENOSYS, et une ligne [vita-shim] dans la sortie de debug. */
	errno = 0;
	intptr_t s = SystemNative_Socket ();
	snprintf (detail, sizeof (detail), "retour %d, errno %d (ENOSYS = %d)", (int)s, errno, ENOSYS);
	check (s == -1 && errno == ENOSYS, "stub réseau bruyant", detail);
}

static void
test_monitor (void)
{
	char detail [256];
	/* Bug 9 : une attente de 100 ms doit durer 100 ms, pas 0 ni l'infini. */
	LowLevelMonitor *m = SystemNative_LowLevelMonitor_Create ();
	if (!m) {
		check (0, "LowLevelMonitor_Create", "NULL");
		return;
	}
	SystemNative_LowLevelMonitor_Acquire (m);
	int64_t freq = minipal_hires_tick_frequency ();
	int64_t t0 = SystemNative_GetTimestamp ();
	int32_t signaled = SystemNative_LowLevelMonitor_TimedWait (m, 100);
	int64_t t1 = SystemNative_GetTimestamp ();
	SystemNative_LowLevelMonitor_Release (m);
	SystemNative_LowLevelMonitor_Destroy (m);
	int ms = (int)((t1 - t0) * 1000 / freq);
	snprintf (detail, sizeof (detail), "signalé %d, %d ms (attendu 0 et ~100 ms)", (int)signaled, ms);
	check (!signaled && ms >= 90 && ms < 300, "LowLevelMonitor_TimedWait (bug 9)", detail);
}

static void
test_pinvoke_table (void)
{
	char detail [128];
	int n = 0, found = 0;
	for (const PinvokeEntry *e = probe_system_native_table; e->name; e++) {
		n++;
		if (!strcmp (e->name, "SystemNative_Open") && e->fn == (void *)SystemNative_Open)
			found = 1;
	}
	snprintf (detail, sizeof (detail), "%d entrées (attendu 253), Open %s", n, found ? "trouvé" : "absent");
	check (n == 253 && found, "table P/Invoke", detail);
}

int
p2_run (void)
{
	plog ("P2: tests System.Native");
	test_pinvoke_table ();
	test_paths ();
	test_files ();
	test_time ();
	test_misc ();
	test_monitor ();
	plog ("P2: %s (%d échec%s)", failures ? "ECHEC" : "OK", failures, failures > 1 ? "s" : "");
	return failures;
}
