// Le même pont que managed/Common/Native.cs, par P/Invoke : dn2cpp n'a pas d'internal call
// pour l'application. « pkhote » est résolu dans une table de hote.cpp, rien n'est chargé.
using System.Runtime.InteropServices;

namespace PkProbe;

public static unsafe class Native
{
    private const string H = "pkhote";

    /// <summary>1 si l'hôte fournit l'écran et les entrées (la Vita), 0 sur PC.</summary>
    [DllImport(H)]
    public static extern int Hote();

    /// <summary>À appeler à chaque tour de la boucle : exécute les suites d'await et les délais de ce fil.</summary>
    [DllImport(H)]
    public static extern void Pomper();

    [DllImport(H, EntryPoint = "Log")]
    private static extern void LogUtf16(char* message, int longueur);
    public static void Log(string message) { fixed (char* p = message) LogUtf16(p, message.Length); }

    /// <summary>Mémoire utilisée par le processus en octets, ou -1 si inconnue.</summary>
    [DllImport(H)]
    public static extern long SystemMemoryUsed();

    /// <summary>
    /// Neuf mesures (épreuve 4), en Ko, -1 si inconnues : libre principale, CDRAM, PHYCONT ; tas GC, dont libre ;
    /// malloc utilisé, malloc pris au système ; puis le nombre de sémaphores et de mutex vivants.
    /// </summary>
    [DllImport(H)]
    public static extern void MesurerMemoire(long* mesures);

    /// <summary>Millisecondes depuis le démarrage de l'hôte.</summary>
    [DllImport(H)]
    public static extern double UptimeMs();

    /// <summary>
    /// Affiche une image RGBA 8888 (U1, SkiaProbe) : sur la Vita, copiée dans une texture
    /// vita2d puis présentée, sans attendre la vsync ; en G0, rien. Renvoie la durée en ms.
    /// </summary>
    [DllImport(H)]
    public static extern double Present(System.IntPtr pixels, int width, int height, int rowBytes);

    /// <summary>
    /// U2 : ouvre le contexte OpenGL ES 2 de l'hôte (PVR_PSP2 sur la Vita, Mesa en G0) et le
    /// rend courant dans ce thread. 0 si c'est fait ; -1 sans build GPU, sans PKPROBE_GPU=1, ou en échec.
    /// </summary>
    [DllImport(H)]
    public static extern int GpuInit();

    /// <summary>U2 : affiche l'image GPU (eglSwapBuffers). Renvoie la durée en ms.</summary>
    [DllImport(H)]
    public static extern double GpuSwap();

    /// <summary>U2 : logue les compteurs des appels GL de Skia (« gl [managé] par image »), pour frames images, puis les remet à zéro.</summary>
    [DllImport(H)]
    public static extern void GpuStats(int frames);

    /// <summary>
    /// Jusqu'à Record(0, 0), le canvas de surface est canvas, celui d'un SKPictureRecorder
    /// (host/enregistre.c). La fin rend le nombre de calques (SaveLayer) demandés.
    /// </summary>
    [DllImport(H)]
    public static extern int Record(System.IntPtr surface, System.IntPtr canvas);

    /// <summary>L'écran en cours de dessin, copié dans une texture GL neuve. 0 en cas d'échec.</summary>
    [DllImport(H)]
    public static extern uint GpuCopyScreen(int width, int height);

    /// <summary>
    /// Le prochain changement de la manette ou du tactile (host/entrees.c), dans quatre int :
    /// genre (1 boutons, 2 doigt posé, 3 déplacé, 4 levé), boutons ou doigt, x, y. 0 si la file est vide.
    /// </summary>
    [DllImport(H)]
    public static extern int InputNext(System.IntPtr evenement);

    /// <summary>Ouvre le clavier du système. Négatif en cas d'échec.</summary>
    public static int KeyboardOpen(string initial, int numeric, int multiline, int maxLength)
    { fixed (char* p = initial) return KeyboardOpenUtf16(p, initial.Length, numeric, multiline, maxLength); }
    [DllImport(H, EntryPoint = "KeyboardOpen")]
    private static extern int KeyboardOpenUtf16(char* initial, int longueur, int numeric, int multiline, int maxLength);

    /// <summary>À appeler à chaque image, clavier ouvert : 1 texte changé, 2 Entrée, 4 fermé, 8 taille ; bits 16 et plus, le haut du clavier.</summary>
    [DllImport(H)]
    public static extern int KeyboardPoll();

    public static string KeyboardText() => new(KeyboardTextUtf16());
    [DllImport(H, EntryPoint = "KeyboardText")]
    private static extern char* KeyboardTextUtf16();

    [DllImport(H)]
    public static extern void KeyboardClose();

    /// <summary>Méthodes compilées par le JIT depuis le démarrage : chacune coûte quelques ms sur la console.</summary>
    public static int JitCount() => 0;

    /// <summary>Morcelle le tas de la Vita en trous de <paramref name="ko"/> Ko ; 0 rend tout.</summary>
    [DllImport(H)]
    public static extern int Morceler(int ko);

    /// <summary>Rien à préparer : il n'y a pas de JIT (D47 ne concerne que Mono).</summary>
    public static void Chauffer(int quoi) { }

    /// <summary>La boucle de l'écran avance (veille.cpp).</summary>
    [DllImport(H)]
    public static extern void Pouls();

    /// <summary>Ouvre un fichier WAV, MP3, FLAC ou Ogg (host/son.c). Négatif : -1 illisible, -2 trop de sons, -3 format inconnu.</summary>
    public static int SoundOpen(string chemin) { fixed (char* p = chemin) return SoundOpenUtf16(p, chemin.Length); }
    [DllImport(H, EntryPoint = "SoundOpen")]
    private static extern int SoundOpenUtf16(char* chemin, int longueur);

    [DllImport(H)]
    public static extern int SoundPlay(int son, int marche);
    [DllImport(H)]
    public static extern void SoundVolume(int son, float volume);
    [DllImport(H)]
    public static extern int SoundState(int son);
    [DllImport(H)]
    public static extern int SoundPosition(int son);
    [DllImport(H)]
    public static extern void SoundSeek(int son, int ms);
    [DllImport(H)]
    public static extern void SoundClose(int son);
}
