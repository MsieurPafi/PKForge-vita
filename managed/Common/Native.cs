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

    /// <summary>Morcelle le tas de la Vita en trous de <paramref name="ko"/> Ko ; 0 rend tout.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern int Morceler(int ko);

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

    /// <summary>L'écran en cours de dessin, copié dans une texture GL neuve. 0 en cas d'échec.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern uint GpuCopyScreen(int width, int height);

    /// <summary>
    /// Le prochain changement de la manette ou du tactile (host/entrees.c), dans quatre int :
    /// genre (1 boutons, 2 doigt posé, 3 déplacé, 4 levé), boutons ou doigt, x, y. 0 si la file est vide.
    /// </summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern int InputNext(System.IntPtr evenement);

    /// <summary>Ouvre le clavier du système. Négatif en cas d'échec.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern int KeyboardOpen(string initial, int numeric, int multiline, int maxLength);

    /// <summary>À appeler à chaque image, clavier ouvert : 1 texte changé, 2 Entrée, 4 fermé, 8 taille ; bits 16 et plus, le haut du clavier.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern int KeyboardPoll();

    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern string KeyboardText();

    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern void KeyboardClose();

    /// <summary>Ouvre un fichier WAV, MP3, FLAC ou Ogg (host/son.c). Négatif : -1 illisible, -2 trop de sons, -3 format inconnu.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern int SoundOpen(string chemin);

    /// <summary>Met en marche (1) ou en pause (0). 0 si la console ne joue pas de son.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern int SoundPlay(int son, int marche);

    /// <summary>De 0 à 1.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern void SoundVolume(int son, float volume);

    /// <summary>0 prêt ou en pause, 1 en marche, 2 fini.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern int SoundState(int son);

    /// <summary>En millisecondes.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern int SoundPosition(int son);

    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern void SoundSeek(int son, int ms);

    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern void SoundClose(int son);

    /// <summary>Méthodes compilées par le JIT depuis le démarrage : chacune coûte quelques ms sur la console.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern int JitCount();

    /// <summary>1 : un fil prépare les méthodes que les lancements précédents ont utilisées (D47) ; 0 : garde la liste à jour, dans un autre fil.</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern void Chauffer(int quoi);

    /// <summary>La boucle de l'écran avance (host/veille.c).</summary>
    [MethodImpl(MethodImplOptions.InternalCall)]
    public static extern void Pouls();
}
