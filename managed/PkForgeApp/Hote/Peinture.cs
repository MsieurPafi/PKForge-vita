// Le dessin de chaque contrôle, à la place des vues natives d'Android.
using Microsoft.Maui.Controls.Shapes;
using SkiaSharp;
using SkiaSharp.Views.Maui;
using SkiaSharp.Views.Maui.Controls;

namespace PKForge.App.Hote;

public sealed partial class Noeud
{
    private enum Genre { Cadre, Texte, Bouton, Champ, Image, Boite, Toile, Forme, Progres }
    private Genre _genre;

    private void Choisir() => _genre = Vue switch
    {
        ISKCanvasView or ISKGLView => Genre.Toile,
        BoxView => Genre.Boite,
        ILabel => Genre.Texte,
        ITextButton => Genre.Bouton,
        IEntry or IEditor or IPicker => Genre.Champ,
        IImage => Genre.Image,
        IProgress => Genre.Progres,
        IShapeView => Genre.Forme,
        ICrossPlatformLayout or IStackNavigationView or ILayout => Genre.Cadre,
        _ => Inconnu(Vue),
    };

    private static Genre Inconnu(IView vue)
    {
        Absent.Dire($"dessin de {vue.GetType().Name}");
        return Genre.Cadre;
    }

    // ── Toiles : un SKCanvasView garde sa dernière peinture, refaite sur InvalidateSurface ──
    //
    // Run 45 : le pilote de la Vita refuse les textures de rendu, et Skia jette alors toute
    // l'image. La peinture est donc enregistrée (SKPicture), puis rejouée droit sur l'écran.
    // Un calque (SaveLayer) voudrait aussi une texture de rendu : la toile qui en demande un
    // est peinte au CPU, puis envoyée comme une image.

    private SKSurface? _toile;
    private SKImage? _toileImage;
    private SKPicture? _toilePeinture;
    private bool _toileAJour;

    private void EnregistrerToile(SKImageInfo info)
    {
        _toileAJour = true;
        Perimer();
        LacherToile();
        long t = System.Diagnostics.Stopwatch.GetTimestamp();
        var bords = new SKRect(0, 0, info.Width, info.Height);
        using var enregistreur = new SKPictureRecorder();
        using var surface = SKSurface.CreateNull(info.Width, info.Height);
        var canvas = enregistreur.BeginRecording(bords);
        int calques;
        PkProbe.Native.Record(surface.Handle, canvas.Handle);
        try { PeindreToile(surface, info); }
        finally { calques = PkProbe.Native.Record(0, 0); }
        _toilePeinture = enregistreur.EndRecording();
        if (calques > 0)
        {
            _toileImage = AuCpu(_toilePeinture, info.Width, info.Height, 0, 0);
            _toilePeinture.Dispose();
            _toilePeinture = null;
        }
        Ecran.ToileRefaite(Vue, Vite.Ms(t));
    }

    private void PeindreToile(SKSurface surface, SKImageInfo info)
    {
        if (Vue is ISKCanvasView toile)
        {
            toile.OnCanvasSizeChanged(info.Size);
            toile.OnPaintSurface(new SKPaintSurfaceEventArgs(surface, info));
            return;
        }
        // Le Poképark. De la cible, PKForge ne lit que la taille.
        var gl = (ISKGLView)Vue;
        gl.OnCanvasSizeChanged(info.Size);
        using var cible = new GRBackendRenderTarget(info.Width, info.Height, 0, 8, new GRGlFramebufferInfo(0, 0x8058));
        gl.OnPaintSurface(new SKPaintGLSurfaceEventArgs(surface, cible));
    }

    /// <summary>Une peinture rendue au CPU, pour ce qui demanderait un calque au GPU.</summary>
    private static SKImage AuCpu(SKPicture peinture, int largeur, int hauteur, float x, float y)
    {
        Ecran.AuCpu++;
        using var surface = SKSurface.Create(new SKImageInfo(largeur, hauteur, SKColorType.Rgba8888, SKAlphaType.Premul));
        surface.Canvas.Clear(SKColors.Transparent);
        surface.Canvas.DrawPicture(peinture, -x, -y);
        return surface.Snapshot();
    }

    internal bool TientUneToile => _toile is not null || _toileImage is not null || _toilePeinture is not null;

    private void LacherToile()
    {
        _toileImage?.Dispose();
        _toilePeinture?.Dispose();
        _toile?.Dispose();
        (_toileImage, _toilePeinture, _toile) = (null, null, null);
    }

    // Un nœud à demi transparent, avec ses enfants, aplati au CPU et gardé tant que rien n'y change.
    private SKImage? _voile;
    private SKRectI _voileBords;
    private SKMatrix _voileParents;  // celle des parents quand il a été fait : il se pose par rapport à eux
    private bool _voileEntier;       // rien n'a été coupé au bord de l'écran

    private static bool SeuleTranslation(in SKMatrix a, in SKMatrix b) =>
        a.ScaleX == b.ScaleX && a.ScaleY == b.ScaleY && a.SkewX == b.SkewX && a.SkewY == b.SkewY && a.Persp0 == b.Persp0 && a.Persp1 == b.Persp1 && a.Persp2 == b.Persp2;

    private void DessinerVoile(SKCanvas canvas, double opacite)
    {
        // Pas canvas.TotalMatrix : dans l'enregistrement d'un parent, elle ignore les siens.
        var parents = Parent?._monde ?? SKMatrix.Identity;
        if (_voile is null)
        {
            var entier = SKRectI.Ceiling(_etendue, true);
            _voileEntier = entier.Width <= DeviceDisplay.Largeur && entier.Height <= DeviceDisplay.Hauteur;
            _voileBords = _voileEntier ? entier : SKRectI.Intersect(entier, new SKRectI(0, 0, DeviceDisplay.Largeur, DeviceDisplay.Hauteur));
            _voileParents = parents;
            if (_voileBords.Width <= 0 || _voileBords.Height <= 0) return;
            using var enregistreur = new SKPictureRecorder();
            var dedans = enregistreur.BeginRecording(_voileBords);
            dedans.Concat(parents); // _etendue compte les transformations des parents
            DessinerDedans(dedans, SansBord);
            using var peinture = enregistreur.EndRecording();
            _voile = AuCpu(peinture, _voileBords.Width, _voileBords.Height, _voileBords.Left, _voileBords.Top);
        }
        using var pinceau = new SKPaint { Color = SKColors.White.WithAlpha((byte)(opacite * 255)) };
        int etat = canvas.Save();
        if (!_voileParents.IsIdentity && _voileParents.TryInvert(out var inverse)) canvas.Concat(inverse);
        canvas.DrawImage(_voile, _voileBords.Left, _voileBords.Top, pinceau);
        canvas.RestoreToCount(etat);
    }

    private void PreparerToile()
    {
        if (_genre != Genre.Toile || _toileAJour) return;
        var info = new SKImageInfo(Pixels.Width, Pixels.Height, SKColorType.Rgba8888, SKAlphaType.Premul);
        if (info.Width <= 0 || info.Height <= 0) return;
        if (!Ecran.AvecTextures) { EnregistrerToile(info); return; }
        _toileAJour = true;
        if (_toile is null || _toileInfo != info)
        {
            Relacher();
            _toile = Ecran.NouvelleToile(info);
            _toileInfo = info;
        }
        // Avant la peinture : sinon Skia recopierait l'ancienne image (copie à l'écriture).
        _toileImage?.Dispose();
        _toileImage = null;
        long t = System.Diagnostics.Stopwatch.GetTimestamp();
        int etat = _toile.Canvas.SaveCount;
        PeindreToile(_toile, info);
        _toile.Canvas.RestoreToCount(etat);
        _toileImage = _toile.Snapshot();
        Ecran.ToileRefaite(Vue, Vite.Ms(t));
    }

    private SKImageInfo _toileInfo;

    private void Relacher()
    {
        LacherToile();
        _voile?.Dispose();
        _garde?.Dispose();
        (_voile, _garde, _stable, _toileAJour) = (null, null, 0, false);
        foreach (var enfant in Enfants) enfant.Relacher();
    }

    // ── Mesure des contrôles feuilles ───────────────────────────────────────────────────────

    private Size MesurerContenu(double largeur, double hauteur)
    {
        double d = DeviceDisplay.Densite;
        switch (_genre)
        {
            case Genre.Texte or Genre.Bouton or Genre.Champ:
                var marge = Marge;
                var bloc = Texte((largeur - marge.HorizontalThickness) * d);
                double plus = _genre == Genre.Champ ? 8 : 0;
                return new Size(Math.Ceiling(bloc.Largeur) / d + marge.HorizontalThickness, Math.Ceiling(bloc.Hauteur) / d + marge.VerticalThickness + plus);
            case Genre.Image:
                if (LireImage() is not { } image) return Size.Zero;
                // Comme ImageView avec adjustViewBounds : la taille de l'image, réduite à la place.
                double k = Math.Min(1, Math.Min(largeur / image.Width, hauteur / image.Height));
                return new Size(image.Width * k, image.Height * k);
            case Genre.Boite:
                return new Size(double.IsInfinity(largeur) ? 40 : Math.Min(40, largeur), double.IsInfinity(hauteur) ? 40 : Math.Min(40, hauteur));
            case Genre.Progres:
                return new Size(double.IsInfinity(largeur) ? 40 : largeur, 4);
            default:
                return Size.Zero;
        }
    }

    private Thickness Marge => Vue is IPadding p ? p.Padding : _genre == Genre.Champ ? new Thickness(4, 0) : Thickness.Zero;

    // ── Texte ───────────────────────────────────────────────────────────────────────────────

    private BlocTexte? _texte;
    private double _texteLargeur;

    private BlocTexte Texte(double largeurMax)
    {
        if (_texte is not null && (largeurMax == _texteLargeur || largeurMax >= _texte.LargeurNaturelle && !_texte.Replie)) return _texte;
        _texteLargeur = largeurMax;
        string texte;
        Microsoft.Maui.Font police;
        var coupe = LineBreakMode.NoWrap;
        int lignes = 1;
        switch (Vue)
        {
            case Label label:
                texte = label.FormattedText is { } riche ? string.Concat(riche.Spans.Select(s => s.Text)) : label.Text ?? "";
                police = ((ITextStyle)label).Font;
                (coupe, lignes) = (label.LineBreakMode, label.MaxLines);
                break;
            case Button bouton:
                texte = bouton.Text ?? "";
                police = ((ITextStyle)bouton).Font;
                coupe = bouton.LineBreakMode;
                break;
            case Picker choix:
                texte = choix.SelectedItem?.ToString() ?? choix.Title ?? "";
                police = ((ITextStyle)choix).Font;
                break;
            default:
                var champ = (InputView)Vue;
                texte = string.IsNullOrEmpty(champ.Text) ? champ.Placeholder ?? "" : champ.Text;
                police = ((ITextStyle)champ).Font;
                if (Vue is Editor) (coupe, lignes) = (LineBreakMode.WordWrap, -1);
                break;
        }
        return _texte = BlocTexte.Creer(texte, Polices.De(police, 14), largeurMax, coupe, lignes);
    }

    private void PeindreTexte(SKCanvas canvas, Color? couleur, TextAlignment enLargeur, TextAlignment enHauteur, float bas = 0)
    {
        float d = (float)DeviceDisplay.Densite;
        var m = Marge;
        var r = new SKRect(Pixels.Left + (float)m.Left * d, Pixels.Top + (float)m.Top * d, Pixels.Right - (float)m.Right * d, Pixels.Bottom - (float)m.Bottom * d - bas);
        // Un pixel de tolérance : l'arrondi du cadre ne doit pas couper un texte mesuré juste.
        var bloc = Texte(r.Width + 1);
        float y = enHauteur switch { TextAlignment.Center => r.MidY - bloc.Hauteur / 2, TextAlignment.End => r.Bottom - bloc.Hauteur, _ => r.Top };
        if (Vue.Shadow is { } ombre && ombre.Opacity > 0)
            bloc.Dessiner(canvas, r.Left + (float)ombre.Offset.X * d, y + (float)ombre.Offset.Y * d, r.Width, enLargeur, Couleur(ombre.Paint, ombre.Opacity));
        bloc.Dessiner(canvas, r.Left, y, r.Width, enLargeur, (couleur ?? Colors.White).ToSKColor());
    }

    // ── Images ──────────────────────────────────────────────────────────────────────────────

    private SKImage? _image;
    private IImageSource? _imageSource;

    /// <summary>L'image du contrôle, ou null tant qu'elle se charge (en arrière-plan, comme Android).</summary>
    private SKImage? LireImage()
    {
        var source = ((IImage)Vue).Source;
        if (!ReferenceEquals(source, _imageSource))
        {
            (_imageSource, _image) = (source, null);
            if (source is not null) Charger(source);
        }
        return _image;
    }

    private async void Charger(IImageSource source)
    {
        SKImage? image = null;
        try
        {
            image = await Task.Run(async () =>
            {
                using Stream? flux = source switch
                {
                    IFileImageSource { File: { Length: > 0 } nom } => File.Exists(nom) ? File.OpenRead(nom) : await FileSystem.OpenAppPackageFileAsync(nom).ConfigureAwait(false),
                    IStreamImageSource s => await s.GetStreamAsync().ConfigureAwait(false),
                    _ => null,
                };
                if (flux is null) return null;
                using var bitmap = SKBitmap.Decode(flux);
                return bitmap is null ? null : SKImage.FromBitmap(bitmap);
            });
        }
        catch (Exception erreur)
        {
            PkProbe.Out.Log($"image illisible : {erreur.Message}");
        }
        if (image is null || !ReferenceEquals(source, _imageSource)) return;
        _image = image;
        // Une image de taille imposée ne change pas la mise en page.
        if (Fixe(Vue.Width) && Fixe(Vue.Height)) Salir();
        else RemesurerJusquEnHaut();
    }

    // ── Peinture ────────────────────────────────────────────────────────────────────────────

    private float Ombre(out float dx, out float dy)
    {
        float d = (float)DeviceDisplay.Densite;
        (dx, dy) = (0, 0);
        if (Vue.Shadow is not { } o || o.Opacity <= 0) return 0;
        (dx, dy) = ((float)o.Offset.X * d, (float)o.Offset.Y * d);
        return o.Radius * d;
    }

    /// <summary>La zone que la vue peut peindre : son rectangle, plus son ombre et un pixel de bord.</summary>
    private SKRect Deborder(SKRectI r)
    {
        float rayon = Ombre(out float dx, out float dy);
        return new SKRect(r.Left - 1 + Math.Min(0, dx - rayon), r.Top - 1 + Math.Min(0, dy - rayon), r.Right + 1 + Math.Max(0, dx + rayon), r.Bottom + 1 + Math.Max(0, dy + rayon));
    }

    private void Peindre(SKCanvas canvas)
    {
        SKRect r = Pixels;
        if (r.Width <= 0 || r.Height <= 0) return;
        switch (_genre)
        {
            case Genre.Toile:
                if (_toilePeinture is not null)
                {
                    int etat = canvas.Save();
                    canvas.ClipRect(r);
                    canvas.DrawPicture(_toilePeinture, r.Left, r.Top);
                    canvas.RestoreToCount(etat);
                }
                else if (_toileImage is not null) canvas.DrawImage(_toileImage, Pixels.Left, Pixels.Top);
                break;
            case Genre.Boite:
                var boite = (BoxView)Vue;
                var coin = boite.CornerRadius;
                Fond(canvas, r, new Coins(coin.TopLeft, coin.TopRight, coin.BottomRight, coin.BottomLeft), Vue.Background);
                if (boite.Color is { } plein) Fond(canvas, r, new Coins(coin.TopLeft, coin.TopRight, coin.BottomRight, coin.BottomLeft), new SolidPaint(plein));
                break;
            case Genre.Progres:
                var progres = (IProgress)Vue;
                Fond(canvas, r, default, Vue.Background ?? new SolidPaint(Colors.White.WithAlpha(0.2f)));
                float fait = r.Width * (float)Math.Clamp(progres.Progress, 0, 1);
                using (var rempli = new SKPaint { Color = (progres.ProgressColor ?? Colors.White).ToSKColor() })
                    canvas.DrawRect(r.Left, r.Top, fait, r.Height, rempli);
                break;
            case Genre.Forme:
                var forme = (IShapeView)Vue;
                Bordure(canvas, r, forme.Shape, forme.Fill, forme.Stroke, forme.StrokeThickness);
                break;
            case Genre.Bouton:
                var bouton = (ITextButton)Vue;
                double rayon = bouton.CornerRadius < 0 ? 4 : bouton.CornerRadius;
                BordureCoins(canvas, r, new Coins(rayon, rayon, rayon, rayon), Vue.Background, bouton.StrokeColor is { } trait ? new SolidPaint(trait) : null, Math.Max(0, bouton.StrokeThickness));
                PeindreTexte(canvas, bouton.TextColor, TextAlignment.Center, TextAlignment.Center);
                break;
            case Genre.Texte:
                Fond(canvas, r, default, Vue.Background);
                var label = (ILabel)Vue;
                PeindreTexte(canvas, label.TextColor, label.HorizontalTextAlignment, label.VerticalTextAlignment);
                break;
            case Genre.Champ:
                Fond(canvas, r, default, Vue.Background);
                var texte = (ITextStyle)Vue;
                var vide = Vue is InputView { Text: null or "" } saisie ? saisie.PlaceholderColor ?? texte.TextColor?.WithAlpha(0.5f) : texte.TextColor;
                var alignement = Vue is ITextAlignment a ? a.HorizontalTextAlignment : TextAlignment.Start;
                bool saisi = Vue is ITextInput ouvert && ReferenceEquals(Clavier.Champ, ouvert);
                if (saisi && Clavier.Remplace) SurlignerTexte(canvas, r);
                PeindreTexte(canvas, vide, alignement, Vue is Editor ? TextAlignment.Start : TextAlignment.Center);
                if (saisi && !Clavier.Remplace && Vue is Entry && alignement == TextAlignment.Start) PeindreCurseur(canvas, r, texte.TextColor);
                // Le trait sous le champ, comme EditText.
                using (var souligne = new SKPaint { Color = (texte.TextColor ?? Colors.White).WithAlpha(0.45f).ToSKColor() })
                    canvas.DrawRect(r.Left, r.Bottom - (float)DeviceDisplay.Densite * 3, r.Width, Math.Max(1, (float)DeviceDisplay.Densite), souligne);
                break;
            case Genre.Image:
                Fond(canvas, r, default, Vue.Background);
                if (LireImage() is { } image) canvas.DrawImage(image, Cadrer(image, r, ((IImage)Vue).Aspect), Lisse);
                break;
            default:
                if (Vue is IBorderStroke bord) Bordure(canvas, r, bord.Shape, Vue.Background, bord.Stroke, bord.StrokeThickness);
                else Fond(canvas, r, default, Vue.Background);
                break;
        }
    }

    // Le texte entier sélectionné : la prochaine touche le remplace.
    private void SurlignerTexte(SKCanvas canvas, SKRect r)
    {
        float x = r.Left + (float)(Marge.Left * DeviceDisplay.Densite);
        using var fond = new SKPaint { Color = new SKColor(0x4a, 0x90, 0xe2, 0xa0) };
        canvas.DrawRect(x, r.Top + 4, Math.Min(Texte(r.Width).Largeur, r.Right - x), r.Height - 8, fond);
    }

    private void PeindreCurseur(SKCanvas canvas, SKRect r, Color? couleur)
    {
        float largeur = Vue is InputView { Text: null or "" } ? 0 : Texte(r.Width).Largeur;
        using var trait = new SKPaint { Color = (couleur ?? Colors.White).ToSKColor() };
        canvas.DrawRect(Math.Min(r.Right - 3, r.Left + (float)(Marge.Left * DeviceDisplay.Densite) + largeur + 1), r.Top + 6, 2, r.Height - 12, trait);
    }

    private static readonly SKSamplingOptions Lisse = new(SKFilterMode.Linear, SKMipmapMode.None);

    private static SKRect Cadrer(SKImage image, SKRect r, Aspect aspect)
    {
        if (aspect == Aspect.Fill) return r;
        float kx = r.Width / image.Width, ky = r.Height / image.Height;
        float k = aspect switch { Aspect.AspectFill => Math.Max(kx, ky), Aspect.Center => 1, _ => Math.Min(kx, ky) };
        return SKRect.Create(r.MidX - image.Width * k / 2, r.MidY - image.Height * k / 2, image.Width * k, image.Height * k);
    }

    /// <summary>Les rayons des coins, en unités MAUI, dans l'ordre de Skia.</summary>
    private readonly record struct Coins(double HautGauche, double HautDroit, double BasDroit, double BasGauche)
    {
        public bool Droits => HautGauche <= 0 && HautDroit <= 0 && BasDroit <= 0 && BasGauche <= 0;
    }

    private void Bordure(SKCanvas canvas, SKRect r, IShape? forme, Paint? fond, Paint? trait, double epaisseur)
    {
        if (forme is Ellipse) { r = SKRect.Create(r.Left, r.Top, r.Width, r.Height); double e = Math.Min(r.Width, r.Height) / 2 / DeviceDisplay.Densite; BordureCoins(canvas, r, new Coins(e, e, e, e), fond, trait, epaisseur); return; }
        var coins = forme is RoundRectangle { CornerRadius: var c } ? new Coins(c.TopLeft, c.TopRight, c.BottomRight, c.BottomLeft) : default;
        if (forme is not (null or RoundRectangle or Microsoft.Maui.Controls.Shapes.Rectangle)) Absent.Dire($"forme {forme.GetType().Name}");
        BordureCoins(canvas, r, coins, fond, trait, epaisseur);
    }

    private void BordureCoins(SKCanvas canvas, SKRect r, Coins coins, Paint? fond, Paint? trait, double epaisseur)
    {
        Fond(canvas, r, coins, fond);
        if (trait is null || epaisseur <= 0) return;
        float e = (float)(epaisseur * DeviceDisplay.Densite);
        using var pinceau = Pinceau(trait, r);
        if (pinceau is null) return;
        pinceau.Style = SKPaintStyle.Stroke;
        pinceau.StrokeWidth = e;
        var dedans = SKRect.Inflate(r, -e / 2, -e / 2);
        if (coins.Droits) canvas.DrawRect(dedans, pinceau);
        else using (var arrondi = Arrondi(dedans, coins, e / 2)) canvas.DrawRoundRect(arrondi, pinceau);
    }

    private static SKRoundRect Arrondi(SKRect r, Coins c, float enMoins)
    {
        float d = (float)DeviceDisplay.Densite;
        SKPoint P(double rayon) { float v = Math.Max(0, (float)rayon * d - enMoins); return new SKPoint(v, v); }
        var rr = new SKRoundRect();
        rr.SetRectRadii(r, [P(c.HautGauche), P(c.HautDroit), P(c.BasDroit), P(c.BasGauche)]);
        return rr;
    }

    private void Fond(SKCanvas canvas, SKRect r, Coins coins, Paint? fond)
    {
        using var pinceau = Pinceau(fond, r);
        if (pinceau is null) return;
        float rayon = Ombre(out float dx, out float dy);
        if (dx != 0 || dy != 0 || rayon > 0)
        {
            var o = Vue.Shadow!;
            using var ombre = new SKPaint { IsAntialias = true, Color = Couleur(o.Paint, o.Opacity) };
            // Un flou d'un pixel ne se voit pas et coûterait un masque : seulement au-delà.
            if (rayon > 2 * DeviceDisplay.Densite) ombre.MaskFilter = SKMaskFilter.CreateBlur(SKBlurStyle.Normal, rayon / 2);
            Remplir(canvas, new SKRect(r.Left + dx, r.Top + dy, r.Right + dx, r.Bottom + dy), coins, ombre);
        }
        Remplir(canvas, r, coins, pinceau);
    }

    private static void Remplir(SKCanvas canvas, SKRect r, Coins coins, SKPaint pinceau)
    {
        if (coins.Droits) canvas.DrawRect(r, pinceau);
        else using (var arrondi = Arrondi(r, coins, 0)) canvas.DrawRoundRect(arrondi, pinceau);
    }

    private static SKColor Couleur(Paint? paint, float opacite = 1) =>
        ((paint as SolidPaint)?.Color ?? Colors.Black).MultiplyAlpha(opacite).ToSKColor();

    /// <summary>Un pinceau Skia pour une peinture MAUI, ou null quand rien ne se verrait.</summary>
    private static SKPaint? Pinceau(Paint? paint, SKRect r)
    {
        switch (paint)
        {
            case null: return null;
            case SolidPaint { Color: var c }:
                return c is null || c.Alpha <= 0 ? null : new SKPaint { IsAntialias = true, Color = c.ToSKColor() };
            case LinearGradientPaint l:
                var stops = l.GradientStops.OrderBy(s => s.Offset).ToArray();
                using (var degrade = SKShader.CreateLinearGradient(
                    new SKPoint(r.Left + (float)l.StartPoint.X * r.Width, r.Top + (float)l.StartPoint.Y * r.Height),
                    new SKPoint(r.Left + (float)l.EndPoint.X * r.Width, r.Top + (float)l.EndPoint.Y * r.Height),
                    [.. stops.Select(s => s.Color.ToSKColor())], [.. stops.Select(s => s.Offset)], SKShaderTileMode.Clamp))
                    return new SKPaint { IsAntialias = true, Shader = degrade };
            default:
                Absent.Dire($"peinture {paint.GetType().Name}");
                return null;
        }
    }
}
