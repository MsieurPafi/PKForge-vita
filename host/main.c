// pkprobe : hôte d'embedding Mono pour le probe PKForge → PS Vita.
//
// Le même fichier sert à G0 (machine de dev) et, plus tard, à la Vita
// (#ifdef __vita__). Séquence d'init reprise de
// src/tasks/AndroidAppBuilder/Templates/monodroid.c au commit épinglé,
// noms d'API vérifiés dans src/native/public/mono/.
//
// Usage (dev) : pkprobe <dossier_app> <assembly.dll> [args managés...]
//   <dossier_app> contient lib/ (BCL + CoreLib) et l'assembly à lancer.
//   Le log est écrit sur stdout et dans <dossier_app>/log.txt.

#include <mono/jit/jit.h>
#include <mono/jit/mono-private-unstable.h>
#include <mono/metadata/assembly.h>
#include <mono/metadata/class.h>
#include <mono/metadata/exception.h>
#include <mono/metadata/loader.h>
#include <mono/metadata/object.h>
#include <mono/utils/mono-logger.h>

#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "pinvoke.h"

// ---------------------------------------------------------------------------
// Logs (D6). Sur Vita : sceClibPrintf + UDP + fichier. En G0 : stdout + fichier.

static FILE *g_log_file;

static double
now_ms (void)
{
	struct timespec ts;
	clock_gettime (CLOCK_MONOTONIC, &ts);
	return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static double g_t0;

void
probe_log (const char *fmt, ...)
{
	char buf[2048];
	va_list ap;
	va_start (ap, fmt);
	vsnprintf (buf, sizeof (buf), fmt, ap);
	va_end (ap);
	double t = now_ms () - g_t0;
	printf ("[%9.1f] %s\n", t, buf);
	fflush (stdout);
	if (g_log_file) {
		fprintf (g_log_file, "[%9.1f] %s\n", t, buf);
		fflush (g_log_file); // un crash ne doit pas emporter les dernières lignes
	}
}

static void
mono_log_cb (const char *domain, const char *level, const char *message, mono_bool fatal, void *user_data)
{
	probe_log ("mono[%s:%s] %s", domain ? domain : "-", level ? level : "-", message);
	if (fatal)
		abort ();
}

// ---------------------------------------------------------------------------
// Internal calls exposés au code managé (classe PkProbe.Native).

static void
icall_log (MonoString *msg)
{
	char *s = mono_string_to_utf8 (msg);
	probe_log ("%s", s);
	mono_free (s);
}

// Mémoire utilisée par le processus, en octets (RSS en G0).
static int64_t
icall_system_memory_used (void)
{
#ifdef __vita__
	return -1; // TODO phase 3 : sceKernelGetFreeMemorySize
#else
	long pages = 0, resident = 0;
	FILE *f = fopen ("/proc/self/statm", "r");
	if (!f)
		return -1; // macOS : pas de /proc, TODO task_info
	if (fscanf (f, "%ld %ld", &pages, &resident) != 2)
		resident = -1;
	fclose (f);
	return resident < 0 ? -1 : (int64_t) resident * sysconf (_SC_PAGESIZE);
#endif
}

static double
icall_uptime_ms (void)
{
	return now_ms () - g_t0;
}

// ---------------------------------------------------------------------------
// G0 : la Vita n'a pas de signaux POSIX asynchrones. Après l'init de Mono, on
// remplace ses handlers par un handler qui signale bruyamment toute
// dépendance à un signal, puis quitte. Si la batterie passe avec ce garde,
// le runtime ne compte pas sur les signaux dans cette config.

#ifndef __vita__
static void
signal_guard (int sig)
{
	char msg[96];
	int n = snprintf (msg, sizeof (msg), "FATAL signal %d recu : la Vita n'a pas de signaux\n", sig);
	write (2, msg, n);
	if (g_log_file) {
		fputs (msg, g_log_file);
		fflush (g_log_file);
	}
	_exit (128 + sig);
}

static void
install_signal_guard (void)
{
	const int sigs[] = { SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGXCPU, SIGUSR1, SIGUSR2,
#ifdef SIGPWR
		SIGPWR,
#endif
	};
	for (size_t i = 0; i < sizeof (sigs) / sizeof (sigs[0]); i++) {
		struct sigaction sa;
		memset (&sa, 0, sizeof (sa));
		sa.sa_handler = signal_guard;
		sigaction (sigs[i], &sa, NULL);
	}
}
#endif

// ---------------------------------------------------------------------------
// TRUSTED_PLATFORM_ASSEMBLIES : chemins relatifs (D8), car ':' est le
// séparateur de la liste et les chemins Vita contiennent « ux0: ».

static char *
build_tpa (const char *libdir, const char *app_dll)
{
	size_t cap = 1 << 16, len = 0;
	char *tpa = malloc (cap);
	tpa[0] = 0;
	DIR *d = opendir (libdir);
	if (!d) {
		probe_log ("ERREUR : impossible d'ouvrir %s (%s)", libdir, strerror (errno));
		exit (1);
	}
	struct dirent *e;
	int count = 0;
	while ((e = readdir (d))) {
		size_t n = strlen (e->d_name);
		if (n < 5 || strcmp (e->d_name + n - 4, ".dll"))
			continue;
		size_t need = strlen (libdir) + n + 3;
		if (len + need >= cap)
			tpa = realloc (tpa, cap *= 2);
		len += sprintf (tpa + len, "%s%s/%s", len ? ":" : "", libdir, e->d_name);
		count++;
	}
	closedir (d);
	if (len + strlen (app_dll) + 2 >= cap)
		tpa = realloc (tpa, cap + strlen (app_dll) + 2);
	sprintf (tpa + len, ":%s", app_dll);
	probe_log ("TPA : %d assemblies dans %s/ + %s", count, libdir, app_dll);
	return tpa;
}

static void
unhandled_exception (MonoObject *exc, void *user_data)
{
	MonoClass *klass = mono_object_get_class (exc);
	MonoString *str = mono_object_to_string (exc, NULL);
	char *s = str ? mono_string_to_utf8 (str) : NULL;
	probe_log ("EXCEPTION NON GEREE %s.%s : %s", mono_class_get_namespace (klass), mono_class_get_name (klass), s ? s : "?");
	exit (2);
}

int
main (int argc, char **argv)
{
	g_t0 = now_ms ();
	if (argc < 3) {
		fprintf (stderr, "usage : %s <dossier_app> <assembly.dll> [args...]\n", argv[0]);
		return 1;
	}
	if (chdir (argv[1]) != 0) {
		fprintf (stderr, "chdir %s : %s\n", argv[1], strerror (errno));
		return 1;
	}
	g_log_file = fopen ("log.txt", "w");
	const char *app_dll = argv[2];
	probe_log ("pkprobe : demarrage, app %s/%s", argv[1], app_dll);

	// D5 : pas d'ICU, heure en UTC.
	setenv ("TZ", "UTC", 1);
	// D10 : le GC concurrent est retiré au build, il faut donc choisir le
	// collecteur major non concurrent, sinon sgen s'arrête à l'init (G0).
	// Pas de sweep concurrent non plus (bug n°10 de vita-mono-port).
	setenv ("MONO_GC_PARAMS", "major=marksweep,no-concurrent-sweep", 0);
	// D9 : pas de backtrace gdb ni de rapport de crash détaillé.
	setenv ("MONO_DEBUG", "no-gdb-backtrace", 0);

	char *tpa = build_tpa ("lib", app_dll);
	char pinvoke_ptr[32];
	snprintf (pinvoke_ptr, sizeof (pinvoke_ptr), "%p", (void *) probe_pinvoke_override);

	const char *keys[] = {
		"TRUSTED_PLATFORM_ASSEMBLIES",
		"APP_PATHS",
		"APP_CONTEXT_BASE_DIRECTORY",
		"RUNTIME_IDENTIFIER",
		"System.Globalization.Invariant",
		"System.Diagnostics.Tracing.EventSource.IsSupported",
		"PINVOKE_OVERRIDE",
	};
	const char *values[] = {
		tpa,
		".",
		"./",
		"vita-arm", // purement informatif pour le code managé
		"true",
		// D11 : pas d'EventPipe dans cette config. Sans ce switch, le premier
		// ArrayPool.Rent lève une NullReferenceException (G0, voir PHASE0.md).
		"false",
		pinvoke_ptr,
	};
	int rv = monovm_initialize ((int) (sizeof (keys) / sizeof (keys[0])), keys, values);
	probe_log ("monovm_initialize -> %d", rv);
	if (rv != 0)
		return 1;

	mono_trace_set_log_handler (mono_log_cb, NULL);
	mono_install_unhandled_exception_hook (unhandled_exception, NULL);
	// D9 : pas de chaînage ni de crash reporter.
	mono_set_signal_chaining (0);
	mono_set_crash_chaining (0);

	// D3, option A : le JIT est compilé (pour les trampolines), mais tout le
	// code managé passe par l'interpréteur.
	// PKPROBE_JIT=1 : JIT complet, deuxième point de mesure de G4.
	if (getenv ("PKPROBE_JIT")) {
		probe_log ("mode d'execution : JIT");
	} else {
		probe_log ("mode d'execution : interpreteur");
		mono_jit_set_aot_mode (MONO_AOT_MODE_INTERP_ONLY);
		// PKPROBE_INTERP_OPTS : options de l'interpréteur (ex. « -all », « -inline »),
		// pour isoler un bug d'optimisation.
		const char *iopts = getenv ("PKPROBE_INTERP_OPTS");
		// mono_jit_parse_options ne connaît pas --interp= : on passe par la
		// variable interne de mini-runtime.c (diagnostic seulement).
		if (iopts) {
			extern const char *mono_interp_opts_string;
			mono_interp_opts_string = iopts;
			probe_log ("options interpreteur : %s", iopts);
		}
	}

	double t_init = now_ms ();
	MonoDomain *domain = mono_jit_init_version ("pkprobe", "v4.0.30319");
	if (!domain) {
		probe_log ("ERREUR : mono_jit_init_version a echoue");
		return 1;
	}
	probe_log ("G1a: mono_jit_init_version ok en %.1f ms", now_ms () - t_init);

#ifndef __vita__
	if (!getenv ("PKPROBE_ALLOW_SIGNALS"))
		install_signal_guard ();
#endif

	mono_add_internal_call ("PkProbe.Native::Log", (const void *) icall_log);
	mono_add_internal_call ("PkProbe.Native::SystemMemoryUsed", (const void *) icall_system_memory_used);
	mono_add_internal_call ("PkProbe.Native::UptimeMs", (const void *) icall_uptime_ms);

	MonoAssembly *assembly = mono_assembly_open (app_dll, NULL);
	if (!assembly) {
		probe_log ("ERREUR : impossible d'ouvrir %s", app_dll);
		return 1;
	}

	// argv managé : argv[0] = l'assembly, puis les arguments restants.
	int margc = argc - 2;
	char **margv = argv + 2;
	rv = mono_jit_exec (domain, assembly, margc, margv);
	probe_log ("Main a retourne %d (temps total %.1f ms)", rv, now_ms () - g_t0);
	pinvoke_report ();

	// Sur Vita, mono_jit_cleanup n'est pas fiable (vita-mono-port) : on sort
	// directement après avoir vidé les logs.
	if (g_log_file)
		fclose (g_log_file);
	fflush (stdout);
	_exit (rv);
}
