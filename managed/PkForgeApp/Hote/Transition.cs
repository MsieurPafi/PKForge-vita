// L'entrée d'une fenêtre (Kit.AnimateIn : fondu et léger grossissement), sans calque (D37).
//
// Une fenêtre à demi transparente sur une page immobile, c'est un mélange de deux images :
// la page sans elle, et la page avec elle. On copie la seconde en texture, une seule fois.
// Chaque image redessine la page, dont les peintures sont déjà gardées, et pose la copie
// dessus, de plus en plus opaque. La fenêtre elle-même n'est peinte qu'une fois : la
// redessiner à chaque taille refaisait tous ses textes (run 52, 200 ms par image).
using System.Diagnostics;
using SkiaSharp;

namespace PKForge.App.Hote;

public static class Transition
{
    private const double Duree = 160; // ms, comme Kit.AnimateIn
    private const float Depart = 0.92f;

    private static Noeud? s_demandee;
    private static string s_detail = "";
    // PKPROBE_UI_TRANSITION=0 : fenêtres sans animation, si la copie de l'écran gênait le pilote.
    private static bool s_refusee = Environment.GetEnvironmentVariable("PKPROBE_UI_TRANSITION") == "0";

    /// <summary>Une entrée attend d'être jouée.</summary>
    public static bool Attendue => s_demandee is not null;

    /// <summary>La fenêtre absente de l'image en cours de dessin.</summary>
    public static Noeud? Cachee { get; private set; }

    /// <summary>Une fenêtre vient d'apparaître en fondu. Une seule par image : la dernière, celle du dessus.</summary>
    public static void Demander(Noeud fenetre) { s_demandee = fenetre; Demandes++; }

    /// <summary>Le nombre de fenêtres ouvertes jusqu'ici.</summary>
    public static int Demandes { get; private set; }

    /// <summary>Joue l'entrée demandée. L'écran d'arrivée reste à peindre.</summary>
    public static void Jouer(GRContext gr, SKCanvas canvas)
    {
        if (s_demandee is not { } fenetre) return;
        s_demandee = null;
        if (s_refusee) return;

        long t = Stopwatch.GetTimestamp();
        using var avec = Photo(gr, canvas);
        if (avec is null) { s_refusee = true; return; }
        double preparation = Vite.Ms(t);
        var zone = fenetre.Etendue;
        using var pinceau = new SKPaint();
        int images = 0;
        t = Stopwatch.GetTimestamp();
        Cachee = fenetre;
        try
        {
            for (double fait = 0.1; fait < 1; fait = Vite.Ms(t) / Duree)
            {
                double reste = Math.Pow(1 - fait, 3); // Easing.CubicOut
                float taille = 1 - (1 - Depart) * (float)reste;
                Peindre(canvas);
                pinceau.Color = SKColors.White.WithAlpha((byte)(255 * (1 - reste)));
                canvas.DrawImage(avec, zone, SKRect.Create(zone.MidX - zone.Width * taille / 2, zone.MidY - zone.Height * taille / 2, zone.Width * taille, zone.Height * taille), Lisse, pinceau);
                gr.Flush();
                gr.Submit(false);
                PkProbe.Native.GpuSwap();
                images++;
                // Le swap n'attend pas toujours l'écran (jamais en G0).
                if (images * 16 - Vite.Ms(t) is > 1 and var avance) Thread.Sleep((int)avance);
            }
        }
        finally { Cachee = null; }
        PkProbe.Out.Log($"entree d'une fenetre : {preparation:F0} ms de preparation ({s_detail}), puis {images} images en {Vite.Ms(t):F0} ms");
    }

    private static readonly SKSamplingOptions Lisse = new(SKFilterMode.Linear, SKMipmapMode.None);

    private static void Peindre(SKCanvas canvas)
    {
        canvas.Clear(SKColors.Black);
        Ecran.Racine.Dessiner(canvas, new SKRect(0, 0, DeviceDisplay.Largeur, DeviceDisplay.Hauteur));
    }

    private static SKImage? Photo(GRContext gr, SKCanvas canvas)
    {
        int l = DeviceDisplay.Largeur, h = DeviceDisplay.Hauteur;
        long t = Stopwatch.GetTimestamp();
        int jit = PkProbe.Native.JitCount();
        Peindre(canvas);
        double peindre = Vite.Ms(t);
        gr.Flush();
        double vider = Vite.Ms(t);
        gr.Submit(false);
        var photo = Copier(gr);
        s_detail = $"peindre {peindre:F0}, flush {vider - peindre:F0}, envoi et copie {Vite.Ms(t) - vider:F0}, {PkProbe.Native.JitCount() - jit} methodes compilees";
        return photo;
    }

    /// <summary>L'écran en cours de dessin, déjà envoyé au GPU, dans une texture neuve. Rien si le pilote refuse.</summary>
    public static SKImage? Copier(GRContext gr)
    {
        int l = DeviceDisplay.Largeur, h = DeviceDisplay.Hauteur;
        uint texture = PkProbe.Native.GpuCopyScreen(l, h);
        gr.ResetContext();
        if (texture == 0) return null;
        using var dos = new GRBackendTexture(l, h, false, new GRGlTextureInfo(0x0DE1, texture, 0x8058));
        return SKImage.FromAdoptedTexture(gr, dos, GRSurfaceOrigin.BottomLeft, SKColorType.Rgba8888);
    }
}
