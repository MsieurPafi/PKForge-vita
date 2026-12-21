// Pont vers l'hôte pkprobe (host/main.c). Pas de Console : les assemblies du
// pack android l'envoient vers logcat (CLAUDE.md, règle 12).
using System.Runtime.CompilerServices;

namespace PkProbe;

public static class Native
{
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern void Log(string message);

    /// <summary>Mémoire utilisée par le processus en octets, ou -1 si inconnue.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern long SystemMemoryUsed();

    /// <summary>Millisecondes depuis le démarrage de l'hôte.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern double UptimeMs();

    /// <summary>
    /// Affiche une image RGBA 8888 (U1, SkiaProbe) : sur la Vita, copiée dans une texture
    /// vita2d puis présentée, sans attendre la vsync ; en G0, rien. Renvoie la durée en ms.
    /// </summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern double Present(System.IntPtr pixels, int width, int height, int rowBytes);
}
