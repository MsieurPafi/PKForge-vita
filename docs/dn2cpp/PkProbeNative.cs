namespace PkProbe;
// Remplace managed/Common/Native.cs : ces chemins ne servent que sous Mono (Out.OnMono).
public static class Native
{
    public static void Log(string m) => throw new System.PlatformNotSupportedException("Native.Log");
    public static long SystemMemoryUsed() => throw new System.PlatformNotSupportedException("Native.SystemMemoryUsed");
    public static double UptimeMs() => throw new System.PlatformNotSupportedException("Native.UptimeMs");
}
