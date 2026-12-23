using System.Collections.Concurrent;
using SkiaSharp;

namespace PKForge.App.Hote;

/// <summary>Les polices déclarées par MauiProgram (ConfigureFonts), par leur alias.</summary>
public static class Polices
{
    private static readonly Dictionary<string, string> Fichiers = new(StringComparer.Ordinal)
    {
        ["Rounded"] = "MPLUSRounded1c-Regular.ttf",
        ["RoundedBold"] = "MPLUSRounded1c-Bold.ttf",
        ["RoundedBlack"] = "MPLUSRounded1c-ExtraBold.ttf",
        ["PixelUI"] = "NDS12.ttf",
    };
    private static readonly Dictionary<string, SKTypeface> Faces = new(StringComparer.Ordinal);
    private static readonly Dictionary<(SKTypeface, float), SKFont> Tailles = [];

    private static SKTypeface Face(string nom)
    {
        if (Faces.TryGetValue(nom, out var face)) return face;
        face = SKTypeface.FromFile(System.IO.Path.Combine("fonts", Fichiers[nom]));
        if (face is null) { PkProbe.Out.Log($"ERREUR : police {nom} illisible"); face = SKTypeface.Default; }
        return Faces[nom] = face;
    }

    public static SKFont De(Microsoft.Maui.Font police, double parDefaut)
    {
        var nom = police.Family is { } f && Fichiers.ContainsKey(f) ? f : police.Weight >= FontWeight.Bold ? "RoundedBold" : "Rounded";
        return Taille(Face(nom), (float)((police.Size > 0 ? police.Size : parDefaut) * DeviceDisplay.Densite));
    }

    private static SKFont Taille(SKTypeface face, float taille)
    {
        if (!Tailles.TryGetValue((face, taille), out var font))
            Tailles[(face, taille)] = font = new SKFont(face, taille) { Subpixel = true, Edging = SKFontEdging.Antialias };
        return font;
    }

    /// <summary>La police de secours d'un caractère absent de <paramref name="font"/> (Android cherche dans les siennes).</summary>
    public static SKFont Secours(SKFont font, int point)
    {
        var secours = Taille(Face("RoundedBold"), font.Size);
        if (!ReferenceEquals(secours, font) && secours.ContainsGlyph(point)) return secours;
        return font;
    }
}

/// <summary>Un texte coupé en lignes, prêt à dessiner : mesuré une fois, rejoué à chaque image.</summary>
public sealed class BlocTexte
{
    private readonly record struct Morceau(SKTextBlob Blob, float X);
    private readonly record struct Ligne(List<Morceau> Morceaux, float Largeur);

    private readonly List<Ligne> _lignes = [];
    private float _montee, _pas;

    public float Largeur { get; private set; }
    public float Hauteur { get; private set; }
    public float LargeurNaturelle { get; private set; }
    /// <summary>Coupé ou replié pour tenir : à refaire si la place change.</summary>
    public bool Replie { get; private set; }

    public static BlocTexte Creer(string texte, SKFont font, double largeurMax, LineBreakMode coupe, int lignesMax)
    {
        var bloc = new BlocTexte();
        var m = font.Metrics;
        bloc._pas = m.Descent - m.Ascent + m.Leading;
        // TextView garde la place des accents (includeFontPadding) sur la première et la dernière ligne.
        bloc._montee = -m.Top;
        float max = double.IsInfinity(largeurMax) ? float.MaxValue : (float)Math.Max(0, largeurMax);
        bool replier = coupe is LineBreakMode.WordWrap or LineBreakMode.CharacterWrap;
        // Une troncature sur plusieurs lignes (MaxLines) replie d'abord.
        bool tronquer = coupe is LineBreakMode.TailTruncation or LineBreakMode.HeadTruncation or LineBreakMode.MiddleTruncation;
        if (tronquer && lignesMax > 1) replier = true;
        if (!replier) lignesMax = 1;
        else if (lignesMax <= 0) lignesMax = int.MaxValue;

        var lignes = new List<string>();
        foreach (var paragraphe in replier ? texte.Replace("\r", "").Split('\n') : [texte.Replace('\n', ' ').Replace("\r", "")])
        {
            float naturelle = Mesurer(paragraphe, font);
            bloc.LargeurNaturelle = Math.Max(bloc.LargeurNaturelle, naturelle);
            if (!replier || naturelle <= max) { lignes.Add(paragraphe); continue; }
            bloc.Replie = true;
            Replier(paragraphe, font, max, coupe == LineBreakMode.CharacterWrap, lignes);
        }
        if (lignes.Count > lignesMax)
        {
            bloc.Replie = true;
            var reste = string.Join(' ', lignes.Skip(lignesMax - 1));
            lignes.RemoveRange(lignesMax - 1, lignes.Count - lignesMax + 1);
            lignes.Add(reste);
        }
        if (tronquer && Mesurer(lignes[^1], font) > max)
        {
            bloc.Replie = true;
            lignes[^1] = Tronquer(lignes[^1], font, max);
        }
        foreach (var ligne in lignes) bloc.Ajouter(ligne, font);
        bloc.Hauteur = m.Bottom - m.Top + (lignes.Count - 1) * bloc._pas;
        return bloc;
    }

    private static void Replier(string texte, SKFont font, float max, bool parLettre, List<string> lignes)
    {
        int debut = 0;
        while (debut < texte.Length)
        {
            int fin = debut, dernierEspace = -1;
            float l = 0;
            while (fin < texte.Length)
            {
                int n = char.IsSurrogatePair(texte, fin) ? 2 : 1;
                l += Avance(texte, fin, n, font);
                if (l > max && fin > debut) break;
                if (texte[fin] == ' ') dernierEspace = fin;
                fin += n;
            }
            if (fin >= texte.Length) { lignes.Add(texte[debut..]); return; }
            int coupe = !parLettre && texte[fin] == ' ' ? fin : !parLettre && dernierEspace > debut ? dernierEspace : fin;
            lignes.Add(texte[debut..coupe].TrimEnd());
            debut = coupe;
            while (debut < texte.Length && texte[debut] == ' ') debut++;
        }
    }

    private static string Tronquer(string texte, SKFont font, float max)
    {
        float place = max - Mesurer("…", font), l = 0;
        int fin = 0;
        while (fin < texte.Length)
        {
            int n = char.IsSurrogatePair(texte, fin) ? 2 : 1;
            l += Avance(texte, fin, n, font);
            if (l > place) break;
            fin += n;
        }
        return texte[..fin].TrimEnd() + "…";
    }

    // Les avances des caractères, gardées par police : un P/Invoke par caractère la première fois.
    private static readonly Dictionary<(SKFont, int), (float Avance, SKFont Font)> Avances = [];

    private static (float Avance, SKFont Font) Caractere(int point, SKFont font)
    {
        if (Avances.TryGetValue((font, point), out var c)) return c;
        var avec = font.ContainsGlyph(point) ? font : Polices.Secours(font, point);
        return Avances[(font, point)] = (avec.MeasureText(char.ConvertFromUtf32(point)), avec);
    }

    private static int Point(string texte, int i, int n) => n == 2 ? char.ConvertToUtf32(texte, i) : char.IsSurrogate(texte[i]) ? 0xFFFD : texte[i];
    private static float Avance(string texte, int i, int n, SKFont font) => Caractere(Point(texte, i, n), font).Avance;

    private static float Mesurer(string texte, SKFont font)
    {
        float l = 0;
        for (int i = 0; i < texte.Length;)
        {
            int n = char.IsSurrogatePair(texte, i) ? 2 : 1;
            l += Avance(texte, i, n, font);
            i += n;
        }
        return l;
    }

    private void Ajouter(string texte, SKFont font)
    {
        var morceaux = new List<Morceau>();
        float x = 0, debutX = 0;
        int debut = 0;
        SKFont? courant = null;
        void Fermer(int fin)
        {
            if (fin > debut && courant is not null && SKTextBlob.Create(texte.AsSpan(debut, fin - debut), courant) is { } blob) morceaux.Add(new(blob, debutX));
        }
        for (int i = 0; i < texte.Length;)
        {
            int n = char.IsSurrogatePair(texte, i) ? 2 : 1;
            var (avance, avec) = Caractere(Point(texte, i, n), font);
            if (!ReferenceEquals(avec, courant))
            {
                Fermer(i);
                (debut, debutX, courant) = (i, x, avec);
            }
            x += avance;
            i += n;
        }
        Fermer(texte.Length);
        _lignes.Add(new(morceaux, x));
        Largeur = Math.Max(Largeur, x);
    }

    private static readonly SKPaint Encre = new() { IsAntialias = true };

    public void Dessiner(SKCanvas canvas, float x, float y, float place, TextAlignment alignement, SKColor couleur)
    {
        Encre.Color = couleur;
        float base_ = y + _montee;
        foreach (var ligne in _lignes)
        {
            float x0 = alignement switch { TextAlignment.Center => x + (place - ligne.Largeur) / 2, TextAlignment.End => x + place - ligne.Largeur, _ => x };
            foreach (var morceau in ligne.Morceaux) canvas.DrawText(morceau.Blob, x0 + morceau.X, base_, Encre);
            base_ += _pas;
        }
    }
}
