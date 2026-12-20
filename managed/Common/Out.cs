// Sortie de log commune : l'internal call de l'hôte sous Mono (pkprobe),
// la console sous CoreCLR (oracle sur la machine de dev, PLAN.md §5, phase 5).
using System;
using System.Diagnostics;

namespace PkProbe;

public static class Out
{
    static readonly bool s_mono = Type.GetType("Mono.RuntimeStructs") != null;
    static readonly Stopwatch s_clock = Stopwatch.StartNew();

    public static bool OnMono => s_mono;

    public static void Log(string message)
    {
        if (s_mono) Native.Log(message);
        else Console.WriteLine($"[{s_clock.Elapsed.TotalMilliseconds,9:F1}] {message}");
    }

    /// <summary>Mémoire du processus en octets, ou -1.</summary>
    public static long ProcessMemory() => s_mono ? Native.SystemMemoryUsed() : Environment.WorkingSet;

    public static double UptimeMs() => s_mono ? Native.UptimeMs() : s_clock.Elapsed.TotalMilliseconds;
}
