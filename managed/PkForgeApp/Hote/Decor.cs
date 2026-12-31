// L'écran autour d'une vue qui défile, gardé en texture (D54).
//
// Le tampon suivant ne garde pas l'image d'avant, donc chaque image repeint tout l'écran : la
// grille des boîtes et ses sprites, pendant que seule la fiche d'un Pokémon défile. Après
// quelques images d'un même défilement, l'écran est copié une fois, comme pour l'entrée d'une
// fenêtre (Transition.cs). Les suivantes posent cette copie et ne peignent que la vue qui défile.
// La copie ne sert que pendant le défilement : la première image d'autre chose repeint tout.
//
// Une toile qui bouge ailleurs la rendrait fausse sans arrêt (la carte de l'équipe respire toutes
// les 45 ms) : elle attend la fin du défilement, 200 ms après le dernier mouvement.
using System.Diagnostics;
using SkiaSharp;

namespace PKForge.App.Hote;

public static class Decor
{
    private const int Attente = 4; // images de suite : la copie en coûte deux (66 ms au run 64b)
    // PKPROBE_UI_FOND=0 : pour comparer.
    private static bool s_refuse = Environment.GetEnvironmentVariable("PKPROBE_UI_FOND") == "0";
    private static SKImage? s_image;
    private static SKRect s_zone;   // ce que la copie ne vaut pas
    private static int s_suite;

    private static Noeud? s_vue;   // celle qui défile
    private static long s_mouvement, s_copie, s_bouton;

    /// <summary>
    /// Un doigt, ou son élan, fait défiler cette vue. Pas un bouton : ce qu'il change ailleurs
    /// (la grille, la barre des boîtes) doit s'afficher tout de suite.
    /// </summary>
    public static void Defiler(Noeud vue)
    {
        if (s_bouton != 0 && Vite.Ms(s_bouton) < 500) return; // un doigt encore posé après un bouton
        if (!ReferenceEquals(vue, s_vue)) Lacher();
        s_vue = vue;
        s_mouvement = Stopwatch.GetTimestamp();
    }

    /// <summary>Un bouton vient d'être pressé : plus rien n'attend.</summary>
    public static void Oublier()
    {
        s_vue = null;
        s_bouton = Stopwatch.GetTimestamp();
    }

    private static bool Dure => s_vue is not null && !s_refuse && Vite.Ms(s_mouvement) < 200;

    /// <summary>Cette toile est ailleurs que la vue qui défile : son nouveau contenu peut attendre.</summary>
    public static bool Retarder(Noeud toile) => Dure && toile.EstToile && !toile.Etendue.IntersectsWith(s_vue!.Etendue);

    public static int Copies { get; private set; }

    /// <summary>Avant de peindre. Rend la zone à peindre par-dessus la copie, ou rien : tout est à peindre.</summary>
    public static SKRect? Commencer(SKCanvas canvas, SKRect[] zones, bool seul)
    {
        var zone = zones[0];
        foreach (var z in zones) zone.Union(z);
        bool defile = Dure && seul && zone.Width * zone.Height < DeviceDisplay.Largeur * DeviceDisplay.Hauteur / 2;
        if (!defile) { Lacher(); return null; }
        if (s_suite > 0 && !s_zone.Contains(zone)) Lacher();
        if (s_suite++ == 0) s_zone = zone;
        if (s_image is null) return null;
        using var pinceau = new SKPaint { BlendMode = SKBlendMode.Src };
        canvas.DrawImage(s_image, 0, 0, pinceau);
        return s_zone;
    }

    /// <summary>L'image est peinte et envoyée, pas encore affichée : la copier si le défilement dure.</summary>
    public static void Finir(GRContext gr)
    {
        if (s_image is not null || s_suite < Attente || s_copie != 0 && Vite.Ms(s_copie) < 1_000) return;
        s_copie = Stopwatch.GetTimestamp();
        s_image = Transition.Copier(gr);
        if (s_image is null) s_refuse = true;
        else Copies++;
    }

    public static void Lacher()
    {
        s_suite = 0;
        s_image?.Dispose();
        s_image = null;
    }
}
