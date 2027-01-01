// managed/Common/Out.cs pour dn2cpp : « OnMono » veut dire ici « l'hôte de la Vita est là ».
using System;
using System.Diagnostics;

namespace PkProbe;

public static class Out
{
    static readonly bool s_mono = Native.Hote() != 0;
    static readonly Stopwatch s_clock = Stopwatch.StartNew();

    public static bool OnMono => s_mono;

    public static void Log(string message)
    {
        if (s_mono) Native.Log(message);
        else { Console.WriteLine($"[{s_clock.Elapsed.TotalMilliseconds,9:F1}] {message}"); Console.Out.Flush(); } // sur PC, le journal se lit pendant la partie
    }

    /// <summary>Mémoire du processus en octets, ou -1.</summary>
    public static long ProcessMemory() => s_mono ? Native.SystemMemoryUsed() : Environment.WorkingSet;

    public static double UptimeMs() => s_mono ? Native.UptimeMs() : s_clock.Elapsed.TotalMilliseconds;
}
