// Ce qui évite de repeindre ce qui n'a pas changé (D36).
//
// Sans texture de rendu, chaque image repeint tout l'écran. Deux économies :
// - un nœud dont rien ne change depuis deux images garde sa peinture (SKPicture), avec
//   ses enfants, et la rejoue : le code managé ne redescend plus dans l'arbre ;
// - un fondu demanderait un calque, donc un aplat au CPU à chaque image (200 à 450 ms au
//   run 48). Une petite vue garde son aplat. Une fenêtre est dessinée opaque et à sa
//   taille, et son entrée est jouée par Transition.cs, entre deux copies de l'écran.
using Microsoft.Maui.Controls;
using SkiaSharp;

namespace PKForge.App.Hote;

public sealed partial class Noeud
{
    private SKPicture? _garde;
    private int _stable;           // images de suite sans changement ici ou dessous
    private static bool s_enregistre;

    /// <summary>Quelque chose a changé ici : les peintures gardées jusqu'à la racine ne valent plus.</summary>
    private void Perimer()
    {
        for (var n = this; n is not null; n = n.Parent)
        {
            n._stable = 0;
            n._garde?.Dispose();
            n._garde = null;
            n._voile?.Dispose();
            n._voile = null;
        }
    }

    private static readonly SKRect SansBord = SKRect.Create(-32768, -32768, 65536, 65536);

    /// <summary>Peint le nœud et ses enfants, sans sa transformation : la garde y survit.</summary>
    private void Rejouer(SKCanvas canvas, SKRect zone)
    {
        // Un seul enregistrement à la fois : la garde d'un parent contient déjà ses enfants.
        // Et jamais un parent de la fenêtre qui entre : il la garderait absente.
        bool sans = Transition.Cachee is { } fenetre && Contient(fenetre);
        if (_garde is null && !sans && !Ecran.AvecTextures && !Ecran.ToutRedessiner && !s_enregistre && Enfants.Count > 0 && ++_stable > 2)
        {
            s_enregistre = true;
            try
            {
                using var enregistreur = new SKPictureRecorder();
                // Tout, même hors de l'écran : un défilement l'amènera peut-être sans refaire la garde.
                // Avec un index des zones : ce qui reste hors de l'écran n'est pas rejoué.
                PeindreTout(enregistreur.BeginRecording(SansBord, true), SansBord);
                _garde = enregistreur.EndRecording();
            }
            finally { s_enregistre = false; }
        }
        if (_garde is null) PeindreTout(canvas, zone);
        else { Ecran.Rejoues++; canvas.DrawPicture(_garde); }
    }

    private bool Contient(Noeud noeud)
    {
        for (var n = noeud; n is not null; n = n.Parent) if (ReferenceEquals(n, this)) return true;
        return false;
    }

    private void PeindreTout(SKCanvas canvas, SKRect zone)
    {
        Ecran.Dessins++;
        int etat = canvas.Save();
        Peindre(canvas);
        if (Rogne) canvas.ClipRect(Pixels);
        if (_glissement != default) canvas.Translate(-_glissement.X, -_glissement.Y);
        foreach (var enfant in Enfants) enfant.Dessiner(canvas, zone);
        canvas.RestoreToCount(etat);
    }

    // ── Animations simplifiées ──────────────────────────────────────────────────────────────

    private bool Grande => _etendue.Width * _etendue.Height > DeviceDisplay.Largeur * DeviceDisplay.Hauteur / 10;
    public SKRect Etendue => _etendue;

    // Les noms que donnent FadeToAsync et ScaleToAsync à leur animation (ViewExtensions).
    private bool Fondu => !Ecran.AvecTextures && Grande && Vue is VisualElement v && v.AnimationIsRunning("FadeToAsync");

    /// <summary>Une fenêtre entière qui grandit : chaque taille redessinerait toutes ses lettres dans l'atlas.</summary>
    private bool Grandit => !Ecran.AvecTextures && Pixels.Width * Pixels.Height > DeviceDisplay.Largeur * DeviceDisplay.Hauteur / 6
        && Vue is VisualElement v && v.AnimationIsRunning("ScaleToAsync");

    /// <summary>Un pas d'animation qui ne changera rien à l'écran : on note seulement d'en vérifier la fin.</summary>
    private bool PasInvisible(string propriete)
    {
        if (!_montree) return false;
        bool invisible = propriete == "Opacity" ? Vue.Opacity > 0 && Fondu : Grandit;
        if (invisible) Ecran.Animes.Add(this);
        return invisible;
    }

    /// <summary>L'animation est finie : la vue prend son opacité et sa taille d'arrivée. Faux tant qu'elle dure.</summary>
    public bool FinirAnimation()
    {
        if (Fondu || Grandit) return false;
        if (_montree && (Vue.Opacity < 1 || Vue.Scale != 1)) TransformationChangee();
        return true;
    }
}
