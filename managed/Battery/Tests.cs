// Tests de la batterie. Chacun renvoie null s'il passe, ou un message d'erreur.
using System;
using System.Buffers.Binary;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Threading;
using System.Threading.Tasks;

namespace PkProbe;

static class Tests
{
    static string? Check(bool ok, string what) => ok ? null : what;

    // ---------------------------------------------------------------- exceptions

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void Throw3(int depth)
    {
        if (depth == 0) throw new ArgumentException("profond");
        Throw3(depth - 1);
    }

    public static string? ExceptionAcrossFrames()
    {
        try { Throw3(20); }
        catch (ArgumentException e)
        {
            if (e.Message != "profond") return "message";
            string? trace;
            try { trace = e.StackTrace; }
            catch (Exception inner) { return "StackTrace a levé : " + inner; }
            return Check(trace != null && trace.Contains("Throw3"), "pile : " + trace);
        }
        return "pas d'exception";
    }

    public static string? ExceptionFinally()
    {
        int steps = 0;
        try
        {
            try { steps++; throw new InvalidOperationException(); }
            finally { steps += 10; }
        }
        catch (InvalidOperationException) { steps += 100; }
        return Check(steps == 111, $"steps={steps}");
    }

    public static string? ExceptionFilter()
    {
        int seen = 0;
        try { throw new InvalidOperationException("b"); }
        catch (InvalidOperationException e) when (e.Message == "a") { seen = 1; }
        catch (InvalidOperationException e) when (e.Message == "b") { seen = 2; }
        return Check(seen == 2, $"seen={seen}");
    }

    static class Explodes
    {
        public static readonly int Value = Boom();
        static int Boom() => throw new InvalidOperationException("cctor");
    }

    // Même chose avec un constructeur statique explicite (pas beforefieldinit) :
    // le type ne peut être initialisé qu'au premier accès. Sert à lire l'échec
    // d'exceptions.cctor en JIT (D25).
    static class ExplodesExplicit
    {
        public static readonly int Value;
        static ExplodesExplicit() { Value = Boom(); }
        static int Boom() => throw new InvalidOperationException("cctor");
    }

    public static string? ExceptionInExplicitStaticCtor()
    {
        try { _ = ExplodesExplicit.Value; }
        catch (TypeInitializationException e) { return Check(e.InnerException is InvalidOperationException, "mauvaise exception interne"); }
        return "pas d'exception";
    }

    public static string? ExceptionInStaticCtor()
    {
        try { _ = Explodes.Value; }
        catch (TypeInitializationException e) { return Check(e.InnerException is InvalidOperationException, "mauvaise exception interne"); }
        return "pas d'exception";
    }

    // Sans signaux (Vita), les null checks et la division par zéro doivent
    // être explicites dans l'interpréteur.
    public static string? NullReference()
    {
        string? s = Environment.TickCount == int.MinValue ? "x" : null;
        try { _ = s!.Length; }
        catch (NullReferenceException) { return null; }
        return "pas d'exception";
    }

    public static string? DivideByZero()
    {
        int zero = Environment.TickCount == int.MinValue ? 1 : 0;
        try { _ = 10 / zero; }
        catch (DivideByZeroException) { return null; }
        return "pas d'exception";
    }

    public static string? CheckedOverflow()
    {
        int big = int.MaxValue - (Environment.TickCount == int.MinValue ? 1 : 0);
        try { _ = checked(big + 1); }
        catch (OverflowException) { return null; }
        return "pas d'exception";
    }

    public static string? IndexOutOfRange()
    {
        var a = new int[3];
        int i = 3 + (Environment.TickCount == int.MinValue ? 1 : 0);
        try { _ = a[i]; }
        catch (IndexOutOfRangeException) { return null; }
        return "pas d'exception";
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static int Recurse(int n) => n == 0 ? 0 : 1 + Recurse(n - 1);

    // L'interpréteur est gourmand en pile (PLAN.md §5, phase 3).
    public static string? DeepRecursion() => Check(Recurse(5000) == 5000, "profondeur");

    // ---------------------------------------------------------------- génériques

    abstract class Base { public abstract string Name<T>(T value); }
    sealed class Derived : Base { public override string Name<T>(T value) => typeof(T).Name + ":" + value; }

    public static string? GenericVirtualMethods()
    {
        Base b = new Derived();
        return Check(b.Name(5) == "Int32:5" && b.Name("x") == "String:x" && b.Name(2.5) == "Double:2.5", "dispatch générique");
    }

    struct Pair<T> where T : struct { public T A, B; public Pair(T a, T b) { A = a; B = b; } }

    static T Sum<T>(Pair<T> p) where T : struct, System.Numerics.INumber<T> => p.A + p.B;

    public static string? GenericStructs()
    {
        var l = new List<Pair<long>>();
        for (int i = 0; i < 100; i++) l.Add(new Pair<long>(i, i));
        long total = l.Sum(p => Sum(p));
        return Check(total == 9900 && Sum(new Pair<byte>(200, 50)) == 250, $"total={total}");
    }

    public static string? Covariance()
    {
        IEnumerable<object> objs = new List<string> { "a", "b" };
        Func<object> f = () => "x";
        Func<string> g = () => "y";
        f = g;
        return Check(objs.Count() == 2 && (string)f() == "y", "covariance");
    }

    interface IHasZero<TSelf> where TSelf : IHasZero<TSelf> { static abstract TSelf Zero { get; } static abstract TSelf Add(TSelf a, TSelf b); }
    readonly record struct Money(int Cents) : IHasZero<Money>
    {
        public static Money Zero => new(0);
        public static Money Add(Money a, Money b) => new(a.Cents + b.Cents);
    }

    static T SumAll<T>(IEnumerable<T> items) where T : IHasZero<T>
    {
        T acc = T.Zero;
        foreach (var i in items) acc = T.Add(acc, i);
        return acc;
    }

    public static string? StaticAbstractInterface()
    {
        var m = SumAll(new[] { new Money(5), new Money(7) });
        int n = new[] { 1, 2, 3 }.Aggregate(0, (a, b) => a + b);
        return Check(m.Cents == 12 && n == 6, $"cents={m.Cents}");
    }

    // ---------------------------------------------------------------- mémoire

    public static unsafe string? SpanAndStackalloc()
    {
        Span<int> s = stackalloc int[64];
        for (int i = 0; i < s.Length; i++) s[i] = i * i;
        int sum = 0;
        foreach (var v in s[10..20]) sum += v;
        return Check(sum == 2185, $"sum={sum}");
    }

    // PKHeX lit les saves exactement comme ça : à des offsets quelconques.
    public static string? UnalignedBinaryPrimitives()
    {
        var buf = new byte[64];
        for (int i = 0; i < buf.Length; i++) buf[i] = (byte)i;
        for (int off = 1; off < 9; off++)
        {
            ushort u16 = BinaryPrimitives.ReadUInt16LittleEndian(buf.AsSpan(off));
            uint u32 = BinaryPrimitives.ReadUInt32LittleEndian(buf.AsSpan(off));
            ulong u64 = BinaryPrimitives.ReadUInt64LittleEndian(buf.AsSpan(off));
            if (u16 != (ushort)(off | (off + 1) << 8)) return $"u16 @{off}";
            if (u32 != (uint)(off | (off + 1) << 8 | (off + 2) << 16 | (off + 3) << 24)) return $"u32 @{off}";
            if ((u64 & 0xFFFFFFFF) != u32) return $"u64 @{off}";
            BinaryPrimitives.WriteUInt32BigEndian(buf.AsSpan(off + 20), 0x11223344);
            if (buf[off + 20] != 0x11 || buf[off + 23] != 0x44) return $"write @{off}";
            double d = BitConverter.ToDouble(buf, off);
            if (double.IsNaN(d) && off < 0) return "double";
        }
        return null;
    }

    public static string? MemoryMarshalCast()
    {
        var bytes = new byte[17];
        for (int i = 0; i < bytes.Length; i++) bytes[i] = (byte)(i + 1);
        var ints = MemoryMarshal.Cast<byte, int>(bytes.AsSpan(1, 16));
        int first = ints[0];
        var read = MemoryMarshal.Read<ulong>(bytes.AsSpan(3));
        return Check(ints.Length == 4 && first == 0x05040302 && (read & 0xFF) == 4, $"first={first:X}");
    }

    // ---------------------------------------------------------------- texte

    public static string? LinqAndSort()
    {
        var rnd = new Random(1234);
        var list = Enumerable.Range(0, 2000).Select(_ => rnd.Next(100000)).ToList();
        var sorted = list.OrderBy(x => x).ToList();
        list.Sort();
        var groups = sorted.GroupBy(x => x % 7).ToDictionary(g => g.Key, g => g.Count());
        return Check(list.SequenceEqual(sorted) && groups.Values.Sum() == 2000 && groups.Count == 7, "tri ou groupage");
    }

    public static string? Formatting()
    {
        string a = string.Format("{0,5}|{1:X4}|{2:N2}|{3:P0}", 42, 255, 1234.5, 0.25);
        string b = $"{-1.5e-3:E2}|{ulong.MaxValue}|{(decimal)1.1m * 3}|{Guid.Empty}";
        string c = 123456789.ToString("D12") + (0.1 + 0.2).ToString("R");
        bool ok = a == "   42|00FF|1,234.50|25 %" && b == "-1.50E-003|18446744073709551615|3.3|00000000-0000-0000-0000-000000000000"
            && c == "0001234567890.30000000000000004";
        return Check(ok, $"a='{a}' b='{b}' c='{c}'");
    }

    [Flags] enum Ball { None = 0, Poke = 1, Great = 2, Ultra = 4, Master = 8 }

    public static string? EnumToString()
    {
        string s = (Ball.Poke | Ball.Master).ToString();
        bool parsed = Enum.TryParse<Ball>("Ultra", out var u) && u == Ball.Ultra;
        return Check(s == "Poke, Master" && parsed && Enum.GetValues<Ball>().Length == 5, $"s='{s}'");
    }

    // vita-mono-port voyait Math.Round(2.5) faux (peut-être propre à Vita3K).
    public static string? MathRound()
    {
        double half = 2.5;
        bool ok = Math.Round(2.5) == 2 && Math.Round(half) == 2 && Math.Round(-2.5) == -2 && Math.Round(3.5) == 4
            && Math.Round(2.5, MidpointRounding.AwayFromZero) == 3 && Math.Floor(-0.5) == -1
            && Math.Abs(Math.Sqrt(2) - 1.4142135623730951) < 1e-15 && Math.Abs(Math.Sin(Math.PI / 2) - 1) < 1e-15;
        return Check(ok, $"Round(2.5)={Math.Round(2.5)}");
    }

    public record Mon(int Species, string Nickname, int Level, uint PID, List<int> Moves);

    // PKForge stocke préférences et Bank en JSON. Sérialisation par réflexion
    // (pas de source generator), comme dans l'app.
    public static string? Json()
    {
        var m = new Mon(25, "Pika", 42, 0xDEADBEEF, new List<int> { 85, 98 });
        string json = JsonSerializer.Serialize(m);
        var back = JsonSerializer.Deserialize<Mon>(json)!;
        return Check(back.Species == 25 && back.PID == 0xDEADBEEF && back.Moves.SequenceEqual(m.Moves), json);
    }

    // ---------------------------------------------------------------- collections

    public static string? DictionaryAndHashCode()
    {
        var d = new Dictionary<string, int>();
        for (int i = 0; i < 5000; i++) d["k" + i] = i;
        var hs = new HashSet<(int, string)>();
        for (int i = 0; i < 1000; i++) hs.Add((i, "v" + (i % 10)));
        int h1 = HashCode.Combine(1, "a", 2.0), h2 = HashCode.Combine(1, "a", 2.0);
        bool seeded = "abc".GetHashCode() != 0; // l'aléatoire natif a servi de seed
        return Check(d["k4999"] == 4999 && d.Count == 5000 && hs.Count == 1000 && h1 == h2 && seeded, "collections");
    }

    // ---------------------------------------------------------------- temps

    public static string? Clocks()
    {
        var t0 = DateTime.UtcNow;
        var sw = Stopwatch.StartNew();
        Thread.Sleep(50);
        sw.Stop();
        var dt = DateTime.UtcNow - t0;
        bool ok = sw.ElapsedMilliseconds >= 45 && sw.ElapsedMilliseconds < 1000 && dt.TotalMilliseconds >= 40
            && t0.Year >= 2024 && Stopwatch.IsHighResolution;
        return Check(ok, $"sw={sw.ElapsedMilliseconds} ms, dt={dt.TotalMilliseconds} ms, an={t0.Year}");
    }

    // Bug n°9 de vita-mono-port : timeouts de pthread_cond mal convertis.
    public static string? MonitorWaitTimeout()
    {
        var o = new object();
        var sw = Stopwatch.StartNew();
        bool signaled;
        lock (o) signaled = Monitor.Wait(o, 100);
        long ms = sw.ElapsedMilliseconds;
        var ev = new ManualResetEventSlim(false);
        sw.Restart();
        bool set = ev.Wait(80);
        long ms2 = sw.ElapsedMilliseconds;
        return Check(!signaled && ms >= 90 && ms < 1000 && !set && ms2 >= 70 && ms2 < 1000, $"wait={ms} ms, mres={ms2} ms");
    }

    // ---------------------------------------------------------------- fichiers

    const string Dir = "battery-tmp";

    public static string? FileReadWrite()
    {
        // Temps par étape (question de Côme, run 9 : 14 s pour 128 Ko sur console).
        // Écriture et relecture sont faites deux fois : la 1re paie le code froid
        // sous l'interpréteur, la 2e mesure surtout la carte mémoire.
        var steps = new List<string>();
        var sw = Stopwatch.StartNew();
        void Step(string name) { steps.Add($"{name} {sw.Elapsed.TotalMilliseconds:F0}"); sw.Restart(); }

        Directory.CreateDirectory(Dir);
        string p = Path.Combine(Dir, "a.bin");
        Step("mkdir");
        var data = new byte[128 * 1024]; // taille d'une save Émeraude
        new Random(7).NextBytes(data);
        Step("random");
        File.WriteAllBytes(p, data);
        Step("write1");
        File.WriteAllBytes(p, data);
        Step("write2");
        var back = File.ReadAllBytes(p);
        Step("read1");
        back = File.ReadAllBytes(p);
        Step("read2");
        bool same = back.AsSpan().SequenceEqual(data);
        Step("compare");
        File.OpenHandle(p).Dispose();
        Step("open-close1");
        File.OpenHandle(p).Dispose();
        Step("open-close2");
        using (var fs = new FileStream(p, FileMode.Open, FileAccess.ReadWrite))
        {
            fs.Seek(1000, SeekOrigin.Begin);
            fs.WriteByte(0xAB);
            fs.Seek(-1, SeekOrigin.Current);
            if (fs.ReadByte() != 0xAB) return "seek/readbyte";
        }
        Step("filestream");
        File.WriteAllText(Path.Combine(Dir, "t.txt"), "Pokémon é à ü\n");
        string txt = File.ReadAllText(Path.Combine(Dir, "t.txt"));
        Step("text");
        long len = new FileInfo(p).Length;
        Step("fileinfo");
        Native.Log("  files.readwrite, ms par etape : " + string.Join(", ", steps));
        return Check(same && txt == "Pokémon é à ü\n" && len == data.Length, "contenu");
    }

    // Bug n°15 : GetFiles qui boucle si ReadDirR ne renvoie pas -1 en fin.
    public static string? FileListing()
    {
        Directory.CreateDirectory(Path.Combine(Dir, "list"));
        for (int i = 0; i < 12; i++) File.WriteAllText(Path.Combine(Dir, "list", $"f{i}.txt"), "x");
        var files = Directory.GetFiles(Path.Combine(Dir, "list"));
        var all = Directory.EnumerateFileSystemEntries(Dir, "*", SearchOption.AllDirectories).Count();
        return Check(files.Length == 12 && all >= 13 && Directory.Exists(Dir) && !File.Exists(Path.Combine(Dir, "nope")), $"files={files.Length} all={all}");
    }

    // Bugs n°12 et 14 : verrous fcntl et st_ino constant.
    public static string? TwoFilesOpen()
    {
        string a = Path.Combine(Dir, "x1.bin"), b = Path.Combine(Dir, "x2.bin");
        using var fa = new FileStream(a, FileMode.Create, FileAccess.ReadWrite, FileShare.None);
        using var fb = new FileStream(b, FileMode.Create, FileAccess.ReadWrite, FileShare.None);
        fa.Write(new byte[] { 1, 2, 3 });
        fb.Write(new byte[] { 4, 5 });
        fa.Flush(); fb.Flush();
        bool locked = false;
        try { using var again = new FileStream(a, FileMode.Open, FileAccess.Read, FileShare.Read); }
        catch (IOException) { locked = true; }
        // Sur la Vita, les verrous sont simulés (D19, bug 12) : une seule app
        // tourne, FileShare.None n'empêche donc pas la seconde ouverture.
        bool vita = AppContext.GetData("PKPROBE_PLATFORM") as string == "vita";
        bool lockOk = vita ? !locked : locked;
        string fi = $"{new FileInfo(a).Length}/{new FileInfo(b).Length}";
        return Check(fa.Length == 3 && fb.Length == 2 && lockOk, $"len={fa.Length}/{fb.Length} fileinfo={fi} verrou={locked}{(vita ? " (simulé)" : "")}");
    }

    // ---------------------------------------------------------------- ressources, réflexion

    public static string? ManifestResource()
    {
        var asm = typeof(Tests).Assembly;
        using var s = asm.GetManifestResourceStream("PkProbe.Battery.resource.bin");
        if (s == null) return "ressource introuvable : " + string.Join(",", asm.GetManifestResourceNames());
        var buf = new byte[s.Length];
        s.ReadExactly(buf);
        return Check(buf.Length == 256 && buf[255] == 255, $"len={buf.Length}");
    }

    public sealed class Bag { public int Level { get; set; } public string Name { get; set; } = ""; public int Twice(int x) => 2 * x; }

    public static string? Reflection()
    {
        var props = typeof(Bag).GetProperties().Select(p => p.Name).OrderBy(n => n).ToArray();
        var bag = (Bag)Activator.CreateInstance(typeof(Bag))!;
        typeof(Bag).GetProperty("Level")!.SetValue(bag, 7);
        var r = (int)typeof(Bag).GetMethod("Twice")!.Invoke(bag, new object[] { 21 })!;
        var t = Type.GetType("PkProbe.Tests+Bag");
        return Check(props.SequenceEqual(new[] { "Level", "Name" }) && bag.Level == 7 && r == 42 && t != null, "réflexion");
    }

    public static string? DelegatesAndClosures()
    {
        int counter = 0;
        Action inc = () => counter++;
        event_ += inc;
        event_?.Invoke(); event_?.Invoke();
        event_ -= inc;
        event_?.Invoke();
        Func<int, Func<int, int>> adder = a => b => a + b;
        return Check(counter == 2 && adder(40)(2) == 42, $"counter={counter}");
    }
    static event Action? event_;

    // ---------------------------------------------------------------- GC

    sealed class Node { public Node? Next; public byte[] Payload = new byte[32]; }

    public static string? GcAllocate()
    {
        Node? head = null;
        for (int i = 0; i < 50000; i++) head = new Node { Next = head };
        GC.Collect(0);
        GC.Collect();
        GC.WaitForPendingFinalizers();
        int n = 0;
        for (var p = head; p != null; p = p.Next) n++;
        return Check(n == 50000, $"n={n}");
    }

    static int s_finalized;
    sealed class Finalizable { ~Finalizable() { Interlocked.Increment(ref s_finalized); } }

    [MethodImpl(MethodImplOptions.NoInlining)]
    static void MakeGarbage() { for (int i = 0; i < 100; i++) _ = new Finalizable(); }

    public static string? GcFinalizer()
    {
        s_finalized = 0;
        MakeGarbage();
        for (int i = 0; i < 3 && s_finalized == 0; i++)
        {
            GC.Collect();
            GC.WaitForPendingFinalizers();
        }
        return Check(s_finalized > 0, "aucun finalizer exécuté");
    }

    public static string? GcChurn()
    {
        long before = Native.SystemMemoryUsed();
        long total = 0;
        for (int i = 0; i < 1600; i++) // 1600 × 64 Ko = 100 Mo
        {
            var b = new byte[64 * 1024];
            b[i % b.Length] = 1;
            total += b.Length;
        }
        GC.Collect();
        long after = Native.SystemMemoryUsed();
        long growMb = before < 0 ? 0 : (after - before) / 1024 / 1024;
        return Check(total == 1600L * 64 * 1024 && growMb < 64, $"croissance processus {growMb} Mo");
    }

    // ---------------------------------------------------------------- threads

    public static string? ThreadBasic()
    {
        int value = 0;
        var t = new Thread(() => { Thread.Sleep(10); value = 42; }, 1024 * 1024);
        t.Start();
        bool joined = t.Join(2000);
        return Check(joined && value == 42, $"joined={joined} value={value}");
    }

    public static string? ThreadLock()
    {
        var o = new object();
        int counter = 0;
        var threads = Enumerable.Range(0, 4).Select(_ => new Thread(() => { for (int i = 0; i < 5000; i++) lock (o) counter++; })).ToList();
        var sw = Stopwatch.StartNew();
        threads.ForEach(t => t.Start());
        // 30 s : sous l'interpréteur de la Vita, 4 threads qui se disputent un
        // verrou mettent plus de 5 s (run console 8 : 17 101 en 5 s). On
        // vérifie le résultat exact et on logue la durée.
        bool all = threads.All(t => t.Join(30000));
        return Check(all && counter == 20000, $"counter={counter} en {sw.ElapsedMilliseconds} ms");
    }

    // vita-mono-port perdait parfois quelques incréments au premier pic de contention.
    public static string? InterlockedContention()
    {
        for (int round = 0; round < 5; round++)
        {
            int counter = 0;
            using var go = new ManualResetEventSlim(false);
            var threads = Enumerable.Range(0, 4).Select(_ => new Thread(() => { go.Wait(); for (int i = 0; i < 2000; i++) Interlocked.Increment(ref counter); })).ToList();
            threads.ForEach(t => t.Start());
            go.Set();
            if (!threads.All(t => t.Join(5000))) return $"tour {round} : join";
            if (counter != 8000) return $"tour {round} : counter={counter}";
        }
        return null;
    }

    public static string? TaskRun()
    {
        var t = Task.Run(() => Enumerable.Range(1, 100).Sum());
        var t2 = Task.Run(async () => { await Task.Delay(20); return 7; });
        bool done = Task.WaitAll(new Task[] { t, t2 }, 5000);
        return Check(done && t.Result == 5050 && t2.Result == 7, $"done={done}");
    }

    public static string? ParallelFor()
    {
        var results = new int[4];
        Parallel.For(0, 4, i => results[i] = i * 10);
        return Check(results.SequenceEqual(new[] { 0, 10, 20, 30 }), string.Join(",", results));
    }

    // Problème connu chez vita-mono-port : GC.Collect bloqué par un worker vivant.
    public static string? GcWithPoolAlive()
    {
        using var stop = new ManualResetEventSlim(false);
        var worker = Task.Run(() => { while (!stop.IsSet) { _ = new byte[256]; Thread.SpinWait(100); } });
        var sw = Stopwatch.StartNew();
        for (int i = 0; i < 5; i++) GC.Collect();
        long ms = sw.ElapsedMilliseconds;
        stop.Set();
        bool done = worker.Wait(5000);
        return Check(done && ms < 5000, $"5 GC en {ms} ms, worker arrêté={done}");
    }

    // Beaucoup d'arrêts des threads, avec plusieurs workers qui allouent et se
    // disputent un verrou (runs 35a et 36 : arrêt pris pour fini trop tôt).
    public static string? GcStress()
    {
        const int Workers = 3, Collections = 100;
        using var stop = new ManualResetEventSlim(false);
        var gate = new object();
        long shared = 0, own = 0;
        var workers = Enumerable.Range(0, Workers).Select(_ => Task.Run(() =>
        {
            long n = 0;
            while (!stop.IsSet)
            {
                var data = new byte[256];
                data[n & 255] = 1;
                lock (gate) shared++;
                n++;
                if ((n & 63) == 0) Thread.Yield();
            }
            Interlocked.Add(ref own, n);
        })).ToArray();
        var sw = Stopwatch.StartNew();
        for (int i = 0; i < Collections; i++) GC.Collect(i % 10 == 0 ? 1 : 0);
        long ms = sw.ElapsedMilliseconds;
        stop.Set();
        bool done = Task.WaitAll(workers, 10000);
        return Check(done && shared == own, $"{Collections} GC en {ms} ms, arrêtés={done}, compteur {shared}/{own}");
    }
}
