// L'entrée d'une fenêtre (Kit.AnimateIn : fondu et léger grossissement), sans calque (D37).
//
// Une fenêtre à demi transparente sur une page immobile, c'est exactement un mélange de
// deux images : la page sans elle, et la page avec elle. On dessine donc les deux, une fois
// chacune, on les copie en textures, et chaque image de l'animation n'est que deux rectangles.
using System.Diagnostics;
using SkiaSharp;

namespace PKForge.App.Hote;

public static class Transition
{
    private const double Duree = 160; // ms, comme Kit.AnimateIn
    private const float Depart = 0.92f;

    private static Noeud? s_demandee;
    private static int s_lentes;
    // PKPROBE_UI_TRANSITION=0 : fenêtres sans animation, si la copie de l'écran gênait le pilote.
    private static bool s_refusee = Environment.GetEnvironmentVariable("PKPROBE_UI_TRANSITION") == "0";

    /// <summary>La fenêtre absente de l'image en cours de dessin.</summary>
    public static Noeud? Cachee { get; private set; }

    /// <summary>Une fenêtre vient d'apparaître en fondu. Une seule par image : la dernière, celle du dessus.</summary>
    public static void Demander(Noeud fenetre) => s_demandee = fenetre;

    /// <summary>Joue l'entrée demandée. Rend l'écran d'arrivée, déjà peint, ou null s'il reste à peindre.</summary>
    public static SKImage? Jouer(GRContext gr, SKCanvas canvas)
    {
        if (s_demandee is not { } fenetre) return null;
        s_demandee = null;
        if (s_refusee) return null;

        long t = Stopwatch.GetTimestamp();
        SKImage? sans;
        Cachee = fenetre;
        try { sans = Photo(gr, canvas); }
        finally { Cachee = null; }
        double page = Vite.Ms(t);
        if (sans is null) { s_refusee = true; return null; }
        using (sans)
        {
            var avec = Photo(gr, canvas);
            if (avec is null) { s_refusee = true; return null; }
            double preparation = Vite.Ms(t);

            var zone = fenetre.Etendue;
            using var pinceau = new SKPaint();
            int images = 0;
            t = Stopwatch.GetTimestamp();
            for (double fait = 0.1; fait < 1; fait = Vite.Ms(t) / Duree)
            {
                double reste = Math.Pow(1 - fait, 3); // Easing.CubicOut
                float taille = 1 - (1 - Depart) * (float)reste;
                canvas.DrawImage(sans, 0, 0);
                pinceau.Color = SKColors.White.WithAlpha((byte)(255 * (1 - reste)));
                canvas.DrawImage(avec, zone, SKRect.Create(zone.MidX - zone.Width * taille / 2, zone.MidY - zone.Height * taille / 2, zone.Width * taille, zone.Height * taille), Lisse, pinceau);
                gr.Flush();
                gr.Submit(false);
                PkProbe.Native.GpuSwap();
                images++;
                // Le swap n'attend pas toujours l'écran (jamais en G0).
                if (images * 16 - Vite.Ms(t) is > 1 and var avance) Thread.Sleep((int)avance);
            }
            PkProbe.Out.Log($"entree d'une fenetre : {preparation:F0} ms de preparation (page seule {page:F0}), {images} images en {Vite.Ms(t):F0} ms");
            // Une première ouverture prépare aussi ses textes et son code (run 50 : 650 et 1010 ms) :
            // l'animation ne se coupe qu'après trois préparations trop longues de suite.
            s_lentes = preparation > 400 ? s_lentes + 1 : 0;
            if (s_lentes == 3) { s_refusee = true; PkProbe.Out.Log("entree d'une fenetre : trop lente, coupee"); }
            return avec;
        }
    }

    private static readonly SKSamplingOptions Lisse = new(SKFilterMode.Linear, SKMipmapMode.None);

    private static SKImage? Photo(GRContext gr, SKCanvas canvas)
    {
        int l = DeviceDisplay.Largeur, h = DeviceDisplay.Hauteur;
        canvas.Clear(SKColors.Black);
        Ecran.Racine.Dessiner(canvas, new SKRect(0, 0, l, h));
        gr.Flush();
        gr.Submit(false);
        uint texture = PkProbe.Native.GpuCopyScreen(l, h);
        gr.ResetContext();
        if (texture == 0) return null;
        using var dos = new GRBackendTexture(l, h, false, new GRGlTextureInfo(0x0DE1, texture, 0x8058));
        return SKImage.FromAdoptedTexture(gr, dos, GRSurfaceOrigin.BottomLeft, SKColorType.Rgba8888);
    }
}
