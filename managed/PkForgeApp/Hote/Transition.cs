// L'entrée d'une fenêtre (Kit.AnimateIn : fondu et léger grossissement), sans calque (D37).
//
// Une fenêtre à demi transparente sur une page immobile, c'est un mélange de deux images :
// la page sans elle, et la page avec elle. On copie la première en texture, une seule fois,
// et chaque image dessine la page avec la fenêtre puis pose la copie dessus, de plus en plus
// transparente. La fenêtre se voit ainsi dès la première image, sans seconde copie.
using System.Diagnostics;
using SkiaSharp;

namespace PKForge.App.Hote;

public static class Transition
{
    private const double Duree = 160; // ms, comme Kit.AnimateIn
    private const float Depart = 0.92f;

    private static Noeud? s_demandee;
    // PKPROBE_UI_TRANSITION=0 : fenêtres sans animation, si la copie de l'écran gênait le pilote.
    private static bool s_refusee = Environment.GetEnvironmentVariable("PKPROBE_UI_TRANSITION") == "0";

    /// <summary>La fenêtre absente de l'image en cours de dessin.</summary>
    public static Noeud? Cachee { get; private set; }

    /// <summary>Une fenêtre vient d'apparaître en fondu. Une seule par image : la dernière, celle du dessus.</summary>
    public static void Demander(Noeud fenetre) { s_demandee = fenetre; Demandes++; }

    /// <summary>Le nombre de fenêtres ouvertes jusqu'ici.</summary>
    public static int Demandes { get; private set; }

    public static bool EnCours => Cachee is not null || Grandie is not null;

    /// <summary>La fenêtre qui entre, et sa taille du moment.</summary>
    public static (Noeud Fenetre, float Taille)? Grandie { get; private set; }

    /// <summary>Joue l'entrée demandée. L'écran d'arrivée reste à peindre.</summary>
    public static void Jouer(GRContext gr, SKCanvas canvas)
    {
        if (s_demandee is not { } fenetre) return;
        s_demandee = null;
        if (s_refusee) return;

        long t = Stopwatch.GetTimestamp();
        SKImage? sans;
        Cachee = fenetre;
        try { sans = Photo(gr, canvas); }
        finally { Cachee = null; }
        double page = Vite.Ms(t);
        if (sans is null) { s_refusee = true; return; }
        using (sans)
        using (var pinceau = new SKPaint())
        {
            double premiere = 0;
            int images = 0;
            t = Stopwatch.GetTimestamp();
            for (double fait = 0.15; fait < 1; fait = Math.Max(0.15, Vite.Ms(t) / Duree))
            {
                double reste = Math.Pow(1 - fait, 3); // Easing.CubicOut
                Grandie = (fenetre, 1 - (1 - Depart) * (float)reste);
                try { Peindre(canvas); }
                finally { Grandie = null; }
                pinceau.Color = SKColors.White.WithAlpha((byte)(255 * reste));
                canvas.DrawImage(sans, 0, 0, pinceau);
                gr.Flush();
                gr.Submit(false);
                PkProbe.Native.GpuSwap();
                // La première image prépare aussi les textures de la fenêtre : l'horloge part d'elle.
                if (images++ == 0) { premiere = Vite.Ms(t); t = Stopwatch.GetTimestamp(); }
            }
            PkProbe.Out.Log($"entree d'une fenetre : copie de la page {page:F0} ms, premiere image {premiere:F0} ms, puis {images - 1} images en {Vite.Ms(t):F0} ms");
        }
    }

    private static void Peindre(SKCanvas canvas)
    {
        canvas.Clear(SKColors.Black);
        Ecran.Racine.Dessiner(canvas, new SKRect(0, 0, DeviceDisplay.Largeur, DeviceDisplay.Hauteur));
    }

    private static SKImage? Photo(GRContext gr, SKCanvas canvas)
    {
        int l = DeviceDisplay.Largeur, h = DeviceDisplay.Hauteur;
        Peindre(canvas);
        gr.Flush();
        gr.Submit(false);
        uint texture = PkProbe.Native.GpuCopyScreen(l, h);
        gr.ResetContext();
        if (texture == 0) return null;
        using var dos = new GRBackendTexture(l, h, false, new GRGlTextureInfo(0x0DE1, texture, 0x8058));
        return SKImage.FromAdoptedTexture(gr, dos, GRSurfaceOrigin.BottomLeft, SKColorType.Rgba8888);
    }
}
