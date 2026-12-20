// G2 : batterie de conformité (PLAN.md §6), en un seul lancement.
//
// Chaque test logue PASS ou FAIL avec sa durée, dès qu'il est fini, pour
// qu'un crash ne masque pas les résultats précédents. Les arguments filtrent
// les tests par préfixe de nom (ex. « gc thread ») ; sans argument, tout passe.
// Les tests de thread pool sont en dernier (problème connu de GC.Collect avec
// un worker vivant, PLAN.md §3.1).
using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace PkProbe;

public static partial class Program
{
    static int s_pass, s_fail;
    static readonly List<string> s_failed = new();

    public static int Main(string[] args)
    {
        string[] filters = args;
        Native.Log($"Battery : debut, filtres [{string.Join(' ', filters)}]");

        var tests = new (string Name, Func<string?> Body)[]
        {
            ("exceptions.frames", Tests.ExceptionAcrossFrames),
            ("exceptions.finally", Tests.ExceptionFinally),
            ("exceptions.filter", Tests.ExceptionFilter),
            ("exceptions.cctor", Tests.ExceptionInStaticCtor),
            ("exceptions.nullref", Tests.NullReference),
            ("exceptions.divzero", Tests.DivideByZero),
            ("exceptions.overflow", Tests.CheckedOverflow),
            ("exceptions.bounds", Tests.IndexOutOfRange),
            ("exceptions.stackdepth", Tests.DeepRecursion),
            ("generics.virtual", Tests.GenericVirtualMethods),
            ("generics.struct", Tests.GenericStructs),
            ("generics.covariance", Tests.Covariance),
            ("generics.static-abstract", Tests.StaticAbstractInterface),
            ("memory.span", Tests.SpanAndStackalloc),
            ("memory.unaligned", Tests.UnalignedBinaryPrimitives),
            ("memory.cast", Tests.MemoryMarshalCast),
            ("text.linq-sort", Tests.LinqAndSort),
            ("text.format", Tests.Formatting),
            ("text.enum", Tests.EnumToString),
            ("text.round", Tests.MathRound),
            ("text.json", Tests.Json),
            ("collections.dictionary", Tests.DictionaryAndHashCode),
            ("time.clocks", Tests.Clocks),
            ("time.monitor-wait", Tests.MonitorWaitTimeout),
            ("files.readwrite", Tests.FileReadWrite),
            ("files.list", Tests.FileListing),
            ("files.two-open", Tests.TwoFilesOpen),
            ("resources.manifest", Tests.ManifestResource),
            ("reflection.basic", Tests.Reflection),
            ("delegates.closures", Tests.DelegatesAndClosures),
            ("gc.alloc", Tests.GcAllocate),
            ("gc.finalizer", Tests.GcFinalizer),
            ("gc.churn", Tests.GcChurn),
            ("thread.basic", Tests.ThreadBasic),
            ("thread.lock", Tests.ThreadLock),
            ("thread.interlocked", Tests.InterlockedContention),
            ("threadpool.task", Tests.TaskRun),
            ("threadpool.parallel", Tests.ParallelFor),
            ("threadpool.gc", Tests.GcWithPoolAlive),
        };

        // Auto-test du garde de signaux de l'hôte (G0) : un accès mémoire
        // invalide doit faire quitter l'hôte avec « FATAL signal 11 ».
        // Jamais lancé par défaut.
        if (filters.Length == 1 && filters[0] == "selftest.signal-guard")
        {
            Native.Log("selftest : ecriture a l'adresse 0x10, l'hote doit quitter");
            unsafe { *(int*)0x10 = 1; } // pas 0 : l'interpréteur teste déjà null
            Native.Log("selftest : ECHEC, le garde n'a rien fait");
            return 3;
        }

        foreach (var (name, body) in tests)
        {
            if (filters.Length > 0 && !filters.Any(f => name.StartsWith(f, StringComparison.Ordinal)))
                continue;
            Run(name, body);
        }

        Native.Log($"Battery : {s_pass} PASS, {s_fail} FAIL");
        if (s_fail > 0)
            Native.Log("echecs : " + string.Join(", ", s_failed));
        Native.Log($"memoire en fin : GC {GC.GetTotalMemory(false) / 1024 / 1024} Mo, processus {Native.SystemMemoryUsed() / 1024 / 1024} Mo");
        Native.Log(s_fail == 0 ? "G2: OK" : "G2: ECHEC");
        return s_fail == 0 ? 0 : 1;
    }

    static void Run(string name, Func<string?> body)
    {
        var sw = Stopwatch.StartNew();
        string? error;
        try
        {
            error = body();
        }
        catch (Exception e)
        {
            error = $"exception {e.GetType().Name} : {e.Message}";
        }
        sw.Stop();
        if (error == null)
        {
            s_pass++;
            Native.Log($"PASS {name} ({sw.Elapsed.TotalMilliseconds:F1} ms)");
        }
        else
        {
            s_fail++;
            s_failed.Add(name);
            Native.Log($"FAIL {name} ({sw.Elapsed.TotalMilliseconds:F1} ms) : {error}");
        }
    }
}
