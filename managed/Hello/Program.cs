// G1b : un Main qui logue, interpole, lève et attrape une exception.
using System;

namespace PkProbe;

public static class Program
{
    public static int Main(string[] args)
    {
        Native.Log("Hello depuis le code manage");
        int answer = 6 * 7;
        Native.Log($"interpolation : {answer} | {3.5:F2} | {DateTime.UnixEpoch:yyyy-MM-dd}");
        try
        {
            throw new InvalidOperationException("exception de test");
        }
        catch (InvalidOperationException e)
        {
            Native.Log($"exception attrapee : {e.Message}");
        }
        Native.Log($"memoire : GC {GC.GetTotalMemory(false) / 1024} Ko, processus {Native.SystemMemoryUsed() / 1024 / 1024} Mo");
        Native.Log("G1b: OK");
        return 42;
    }
}
