// L'écran : une image par tour de boucle, et seulement ce qui a changé.
//
// À chaque image : mise en page si besoin, positions, toiles à refaire dans les zones
// abîmées, puis tout l'écran est redessiné (le tampon suivant ne garde pas l'image d'avant).
// Avec PKPROBE_UI_FBO=1, la scène est une texture qui garde son contenu et seules les zones
// abîmées sont redessinées : refusé par le pilote de la Vita au run 45.
using System.Diagnostics;
using SkiaSharp;

namespace PKForge.App.Hote;

public static class Ecran
{
    public static Noeud Racine { get; private set; } = null!;
    public static bool PlacementAFaire { get; set; } = true;
    /// <summary>Les nœuds dont la taille a pu changer (Noeud.RemesurerSales).</summary>
    public static readonly List<Noeud> ARemesurer = [];
    public static bool PositionsAFaire { get; set; } = true;
    public static readonly List<Noeud> ASalir = [];
    /// <summary>Les vues dessinées opaques ou à leur taille le temps d'une animation (Economie.cs).</summary>
    public static readonly HashSet<Noeud> Animes = [];
    /// <summary>La hauteur donnée à la page, en pixels : moins que l'écran quand le clavier est ouvert.</summary>
    public static int HauteurUtile { get; set; } = DeviceDisplay.Hauteur;

    // Compteurs d'une image, remis à zéro par Image().
    public static int Mesures, Placements, Dessins, Rejoues, Toiles, AuCpu;
    public static double ToilesMs;

    private static readonly List<SKRect> Zones = [];
    private static SKSurface _ecran = null!, _scene = null!;
    private static GRContext? _gr;
    private static bool _reveil;
    private static int s_verifs; // toutes les 5 images, les restes d'une image sur l'autre comptent aussi
    /// <summary>La durée d'une image, moyenne des dernières.</summary>
    public static double DerniereMs { get; private set; }
    /// <summary>Tout redessiner à chaque image, toiles comprises, pour comparer (PKPROBE_UI_FULL=1 : tout le temps).</summary>
    public static bool ToutRedessiner { get; set; } = Environment.GetEnvironmentVariable("PKPROBE_UI_FULL") == "1";
    /// <summary>Le détail des toiles refaites, quand le scénario le demande.</summary>
    public static Action<string, double>? SurToile { get; set; }

    public readonly record struct Bilan(bool Dessinee, double PlacementMs, double PositionsMs, double ToilesMs, double DessinMs, double AffichageMs,
        int Mesures, int Placements, int Dessins, int Toiles, float Surface)
    {
        public double TotalMs => PlacementMs + PositionsMs + ToilesMs + DessinMs + AffichageMs;
    }

    /// <summary>Toiles et scène dans des textures de rendu (PKPROBE_UI_FBO=1).</summary>
    public static readonly bool AvecTextures = !PkProbe.Out.OnMono || Environment.GetEnvironmentVariable("PKPROBE_UI_FBO") == "1";

    public static bool SurGpu => _gr is not null;

    public static bool Ouvrir()
    {
        var info = new SKImageInfo(DeviceDisplay.Largeur, DeviceDisplay.Hauteur, SKColorType.Rgba8888, SKAlphaType.Premul);
        if (PkProbe.Out.OnMono && PkProbe.Native.GpuInit() == 0)
        {
            using var gl = GRGlInterface.Create();
            // D32 : un atlas de glyphes de 512x512.
            _gr = gl is null ? null : GRContext.CreateGl(gl, new GRContextOptions { GlyphCacheTextureMaximumBytes = 256 * 1024 });
            if (_gr is null) { PkProbe.Out.Log("ERREUR : GRContext.CreateGl a echoue"); return false; }
            // Skia garde sinon 256 Mo de textures : plus que la CDRAM. Les plus anciennes partent d'abord.
            _gr.SetResourceCacheLimit(40L << 20);
            var cible = new GRBackendRenderTarget(info.Width, info.Height, 0, 8, new GRGlFramebufferInfo(0, 0x8058));
            _ecran = SKSurface.Create(_gr, cible, GRSurfaceOrigin.BottomLeft, SKColorType.Rgba8888);
        }
        else _ecran = SKSurface.Create(info);
        _scene = AvecTextures ? NouvelleToile(info) : _ecran;
        if (_ecran is null || _scene is null) { PkProbe.Out.Log("ERREUR : surfaces de l'ecran refusees"); return false; }
        PkProbe.Out.Log($"ecran : {info.Width}x{info.Height}, {(SurGpu ? "GPU" : "CPU")}, densite {DeviceDisplay.Densite:F3}, {(AvecTextures ? "avec" : "sans")} textures de rendu{(ToutRedessiner ? ", tout redessine a chaque image" : "")}");
        return true;
    }

    public static SKSurface NouvelleToile(SKImageInfo info) =>
        _gr is null ? SKSurface.Create(info) : SKSurface.Create(_gr, true, info);

    public static void Montrer(IView racine, IMauiContext contexte)
    {
        Racine = Noeud.De(racine, contexte);
        PlacementAFaire = PositionsAFaire = true;
    }

    public static void Reveiller() => _reveil = true;

    public static void ToileRefaite(IView vue, double ms)
    {
        Toiles++;
        ToilesMs += ms;
        SurToile?.Invoke($"{(vue as Element)?.Parent?.GetType().Name}/{vue.Frame.Width:F0}x{vue.Frame.Height:F0}", ms);
    }

    /// <summary>Ce qui peut être abîmé : l'écran, ou la vue défilante dont on place les enfants.</summary>
    public static SKRect Limite { get; set; } = new(0, 0, DeviceDisplay.Largeur, DeviceDisplay.Hauteur);

    /// <summary>Note une zone à redessiner. Deux zones qui se touchent n'en font qu'une.</summary>
    public static void Abimer(SKRect zone)
    {
        zone.Intersect(Limite);
        if (zone.IsEmpty || zone.Width <= 0 || zone.Height <= 0) return;
        zone = new SKRect(MathF.Floor(zone.Left), MathF.Floor(zone.Top), MathF.Ceiling(zone.Right), MathF.Ceiling(zone.Bottom));
        for (int i = Zones.Count - 1; i >= 0; i--)
        {
            if (!Zones[i].IntersectsWithInclusive(zone)) continue;
            zone.Union(Zones[i]);
            Zones.RemoveAt(i);
            i = Zones.Count; // la zone agrandie peut en toucher d'autres
        }
        Zones.Add(zone);
    }

    public static Bilan Image()
    {
        if (PkProbe.Out.OnMono) PkProbe.Native.Pouls();
        (Mesures, Placements, Dessins, Rejoues, Toiles, ToilesMs) = (0, 0, 0, 0, 0, 0);
        if (Animes.Count > 0) Animes.RemoveWhere(n => n.FinirAnimation());
        long t0 = Stopwatch.GetTimestamp();
        double d = DeviceDisplay.Densite;
        // Une mise en page peut en demander une autre (SizeChanged) : quelques tours au plus.
        for (int tour = 0; (PlacementAFaire || ARemesurer.Count > 0) && tour < 4; tour++)
        {
            if (ARemesurer.Count > 0) Noeud.RemesurerSales();
            if (!PlacementAFaire) continue; // rien n'est remonté jusqu'à la racine
            PlacementAFaire = false;
            PositionsAFaire = true;
            double l = DeviceDisplay.Largeur / d, h = HauteurUtile / d;
            Racine.Vue.Measure(l, h);
            Racine.Vue.Arrange(new Rect(0, 0, l, h));
        }
        double placement = Vite.Ms(t0);

        long t1 = Stopwatch.GetTimestamp();
        if (PositionsAFaire)
        {
            PositionsAFaire = false;
            Racine.Positionner(0, 0, SKMatrix.Identity, false);
            if (Noeud.Verifier > 0 && ++s_verifs % Noeud.Verifier == 0) Racine.Comparer(DeviceDisplay.Largeur / d, HauteurUtile / d);
        }
        ASalir.RemoveAll(noeud =>
        {
            if (Decor.Retarder(noeud)) return false;
            noeud.NoterContenu();
            return true;
        });
        // Seulement une image qui changerait : l'écran au repos reste au repos.
        if (ToutRedessiner && Zones.Count > 0) Abimer(new SKRect(0, 0, DeviceDisplay.Largeur, DeviceDisplay.Hauteur));
        double positions = Vite.Ms(t1);
        _reveil = false;
        if (Zones.Count == 0) return new Bilan(false, placement, positions, 0, 0, 0, Mesures, Placements, 0, 0, 0);

        // Une peinture peut demander un nouveau dessin (sprite pas encore là) : ce sera l'image suivante.
        var zones = Zones.ToArray();
        Zones.Clear();
        long t2 = Stopwatch.GetTimestamp();
        foreach (var zone in zones) Racine.RefaireToiles(zone);
        double toiles = Vite.Ms(t2);
        long t3 = Stopwatch.GetTimestamp();
        bool seul = _gr is not null && !AvecTextures && !ToutRedessiner && Animes.Count == 0 && !Transition.Attendue;
        if (_gr is not null) Transition.Jouer(_gr, _scene.Canvas);
        var canvas = _scene.Canvas;
        canvas.RestoreToCount(1); // une erreur a pu couper l'image d'avant
        if (!AvecTextures) zones = [Decor.Commencer(canvas, zones, seul) ?? new SKRect(0, 0, DeviceDisplay.Largeur, DeviceDisplay.Hauteur)];
        float surface = 0;
        foreach (var zone in zones)
        {
            surface += zone.Width * zone.Height;
            canvas.Save();
            canvas.ClipRect(zone);
            canvas.Clear(SKColors.Black);
            Racine.Dessiner(canvas, zone);
            canvas.Restore();
        }
        if (AvecTextures) _ecran.Canvas.DrawSurface(_scene, 0, 0);
        if (surface < DeviceDisplay.Largeur * DeviceDisplay.Hauteur && !AvecTextures && Noeud.Verifier > 0) VerifierFond();
        double dessin = Vite.Ms(t3);

        long t4 = Stopwatch.GetTimestamp();
        if (_gr is not null)
        {
            _gr.Flush();
            _gr.Submit(false);
            Decor.Finir(_gr);
            PkProbe.Native.GpuSwap();
        }
        else if (PkProbe.Out.OnMono)
        {
            using var pixels = _ecran.PeekPixels();
            PkProbe.Native.Present(pixels.GetPixels(), pixels.Width, pixels.Height, pixels.RowBytes);
        }
        var bilan = new Bilan(true, placement, positions, toiles, dessin, Vite.Ms(t4), Mesures, Placements, Dessins, Toiles, surface / (DeviceDisplay.Largeur * DeviceDisplay.Hauteur));
        // Lissé : une seule image longue (premier passage) ne ralentit pas les décorations.
        DerniereMs += (Math.Min(bilan.TotalMs, 200) - DerniereMs) / 4;
        return bilan;
    }

    /// <summary>L'image posée sur la copie du fond doit être celle qu'on aurait en repeignant tout.</summary>
    private static void VerifierFond()
    {
        var info = new SKImageInfo(DeviceDisplay.Largeur, DeviceDisplay.Hauteur, SKColorType.Rgba8888, SKAlphaType.Premul);
        using SKBitmap avec = new(info), sans = new(info);
        _gr!.Flush();
        _ecran.ReadPixels(info, avec.GetPixels(), avec.RowBytes, 0, 0);
        _ecran.Canvas.Clear(SKColors.Black);
        Racine.Dessiner(_ecran.Canvas, new SKRect(0, 0, info.Width, info.Height));
        _gr.Flush();
        _ecran.ReadPixels(info, sans.GetPixels(), sans.RowBytes, 0, 0);
        if (!avec.GetPixelSpan().SequenceEqual(sans.GetPixelSpan())) PkProbe.Out.Log("ERREUR : fond garde, image differente");
        FondsVerifies++;
    }
    public static int FondsVerifies { get; private set; }

    /// <summary>Dessine sans afficher : l'image suivante repeint tout l'écran.</summary>
    public static void Repeter(Action<SKCanvas> peindre)
    {
        if (_gr is null || AvecTextures) return;
        _ecran.Canvas.RestoreToCount(1);
        peindre(_ecran.Canvas);
        _gr.Flush();
        _gr.Submit(false);
    }

    /// <summary>Une capture était noire : le scénario a échoué, même s'il va au bout.</summary>
    public static bool EcranNoir { get; private set; }

    /// <summary>Copie l'écran dans un PNG (comparaisons et captures).</summary>
    public static void Capturer(string chemin)
    {
        var info = new SKImageInfo(DeviceDisplay.Largeur, DeviceDisplay.Hauteur, SKColorType.Rgba8888, SKAlphaType.Premul);
        using var image = new SKBitmap(info);
        // On relit le tampon de l'écran, redessiné sans l'afficher.
        if (AvecTextures) _ecran.Canvas.DrawSurface(_scene, 0, 0);
        else Racine.Dessiner(_ecran.Canvas, new SKRect(0, 0, info.Width, info.Height));
        _gr?.Flush();
        if (!_ecran.ReadPixels(info, image.GetPixels(), image.RowBytes, 0, 0)) { PkProbe.Out.Log("ERREUR : relecture de l'ecran impossible"); return; }
        // Runs 44 et 45 : tout tournait, et l'écran était noir. Une image vide est un échec.
        var pixels = image.GetPixelSpan();
        int allumes = 0;
        for (int i = 0; i < pixels.Length; i += 4) if (pixels[i] + pixels[i + 1] + pixels[i + 2] > 24) allumes++;
        double part = 400.0 * allumes / pixels.Length;
        PkProbe.Out.Log($"{chemin} : {part:F0} % de pixels allumes{(part < 20 ? " : ECHEC, ecran noir" : "")}");
        if (part < 20) EcranNoir = true;
        using var png = image.Encode(SKEncodedImageFormat.Png, 100);
        File.WriteAllBytes(chemin, png.ToArray());
    }
}
