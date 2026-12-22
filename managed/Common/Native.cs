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

    /// <summary>
    /// U2 : ouvre le contexte OpenGL ES 2 de l'hôte (PVR_PSP2 sur la Vita, Mesa en G0) et le
    /// rend courant dans ce thread. 0 si c'est fait ; -1 sans build GPU, sans PKPROBE_GPU=1, ou en échec.
    /// </summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern int GpuInit();

    /// <summary>U2 : affiche l'image GPU (eglSwapBuffers). Renvoie la durée en ms.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern double GpuSwap();

    /// <summary>U2 : logue les compteurs des appels GL de Skia (« gl [managé] par image »), pour frames images, puis les remet à zéro.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern void GpuStats(int frames);

    /// <summary>
    /// Jusqu'à Record(0, 0), le canvas de surface est canvas, celui d'un SKPictureRecorder
    /// (host/enregistre.c). La fin rend le nombre de calques (SaveLayer) demandés.
    /// </summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern int Record(System.IntPtr surface, System.IntPtr canvas);

    /// <summary>Boutons enfoncés de la Vita (SceCtrlButtons) ; 0 en G0.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern uint PadButtons();
}
