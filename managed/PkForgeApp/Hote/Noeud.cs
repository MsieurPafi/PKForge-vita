// Le handler unique : la « vue native » de chaque contrôle MAUI est un nœud d'arbre dessiné
// avec Skia. MAUI garde sa mise en page (Grid, stacks, Border…) ; le nœud tient lieu du
// système de vues d'Android : cache des mesures, propagation de « à refaire », dessin.
using SkiaSharp;
using SkiaSharp.Views.Maui;

namespace PKForge.App.Hote;

public sealed partial class Noeud : IViewHandler
{
    public IView Vue { get; private set; } = null!;
    public Noeud? Parent { get; private set; }
    public List<Noeud> Enfants { get; private set; } = [];
    public IMauiContext? MauiContext { get; private set; }

    bool IViewHandler.HasContainer { get; set; }
    object? IViewHandler.ContainerView => null;
    object? IElementHandler.PlatformView => _native ??= new();
    IView? IViewHandler.VirtualView => Vue;
    IElement? IElementHandler.VirtualView => Vue;

    /// <summary>La vue d'Android que PKForge écoute directement, si c'est le cas (les cartouches de l'accueil).</summary>
    public Android.Views.View? Ecoutee => _native is { EcouteLeToucher: true } ? _native : null;
    private Android.Views.View? _native;

    private bool _enfantsAJour, _placementAJour;
    // Les mesures encore bonnes, une par contrainte (View.mMeasureCache d'Android) : un Grid
    // mesure ses enfants avec plusieurs contraintes, et sans ce cache le coût double à chaque niveau.
    private readonly List<(double L, double H, Size Taille)> _mesures = [];
    private Rect _cadre;
    private double _defilX, _defilY;
    private IView? _pageCourante;

    public void SetMauiContext(IMauiContext mauiContext) => MauiContext = mauiContext;

    public void SetVirtualView(IElement view)
    {
        if (ReferenceEquals(Vue, view)) return;
        Vue = (IView)view;
        Choisir();
        if (!ReferenceEquals(view.Handler, this)) view.Handler = this;
    }

    void IElementHandler.DisconnectHandler() { Relacher(); }

    /// <summary>Le nœud d'une vue, créé avec son handler au premier besoin.</summary>
    public static Noeud De(IView vue, IMauiContext contexte)
    {
        if (vue.Handler is Noeud deja) return deja;
        var handler = contexte.Handlers.GetHandler(vue.GetType()) as Noeud
            ?? throw new NotSupportedException($"pas de dessin pour {vue.GetType()}");
        handler.SetMauiContext(contexte);
        handler.SetVirtualView(vue);
        return handler;
    }

    // ── Changements annoncés par MAUI ───────────────────────────────────────────────────────

    public void UpdateValue(string property)
    {
        switch (property)
        {
            // La taille ou la position : InvalidateMeasure arrive à part.
            case "Width" or "Height" or "MinimumWidth" or "MinimumHeight" or "MaximumWidth" or "MaximumHeight":
            case "AutomationId" or "Semantics" or "ToolTip" or "InputTransparent" or "FlowDirection" or "IsFocused" or "ContainerView":
                return;
            case "Content" or "PresentedContent":
                Creer((Vue as IContentView)?.PresentedContent);
                EnfantsChanges();
                return;
            case "Visibility" or "Opacity" or "TranslationX" or "TranslationY" or "Scale" or "ScaleX" or "ScaleY"
                or "Rotation" or "AnchorX" or "AnchorY" or "Clip" or "Shadow":
                if (property is "Opacity" or "Scale" && PasInvisible(property)) return;
                if (property is "Clip" or "Shadow") Perimer();
                TransformationChangee();
                return;
            default:
                _texte = null;
                Salir();
                return;
        }
    }

    public void Invoke(string command, object? args)
    {
        switch (command)
        {
            case "InvalidateMeasure":
                _texte = null;
                Remesurer();
                break;
            case "InvalidateSurface":
                _toileAJour = false;
                Salir();
                break;
            case "Add" or "Remove" or "Clear" or "Insert" or "Update" or "UpdateZIndex" or "ZIndex":
                Creer((args as Microsoft.Maui.Handlers.LayoutHandlerUpdate)?.View);
                (command == "ZIndex" ? Parent : this)?.EnfantsChanges();
                break;
            case "RequestScrollTo" when args is ScrollToRequest vers:
                Defiler(vers.HorizontalOffset, vers.VerticalOffset);
                ((IScrollView)Vue).ScrollFinished();
                break;
            case "RequestNavigation" when args is NavigationRequest demande:
                _pageCourante = demande.NavigationStack[^1];
                EnfantsChanges();
                ((IStackNavigation)Vue).NavigationFinished(demande.NavigationStack);
                break;
            case "Focus" when args is FocusRequest focus:
                focus.TrySetResult(Vue is ITextInput champ && Clavier.Ouvrir(champ));
                break;
            case "Unfocus":
                if (Vue is ITextInput quitte) Clavier.Fermer(quitte);
                break;
            case "Frame":
                break;
            default:
                Absent.Dire($"commande MAUI {command}");
                break;
        }
    }

    private void EnfantsChanges()
    {
        _enfantsAJour = false;
        Remesurer();
    }

    private void RemesurerJusquEnHaut()
    {
        // Jusqu'à la racine : un enfant jamais mesuré peut être « à refaire » sous un parent à jour.
        for (var n = this; n is not null; n = n.Parent) { n._mesures.Clear(); n._placementAJour = false; }
        Ecran.PlacementAFaire = true;
        Salir();
    }

    /// <summary>
    /// Sa taille a pu changer. On ne remonte qu'aux parents dont la taille change vraiment
    /// (RemesurerSales) : un texte qui change dans un panneau de taille fixe ne refait plus
    /// la mise en page de tout l'écran.
    /// </summary>
    private void Remesurer()
    {
        // Pas encore placé, ou un parent déjà à refaire de fond en comble : le chemin complet.
        if (Parent is null || !_montree || _mesures.Count == 0 && !_aRemesurer) { RemesurerJusquEnHaut(); return; }
        if (!_aRemesurer) { _aRemesurer = true; Ecran.ARemesurer.Add(this); }
        Salir();
    }

    private bool _aRemesurer;
    // Ce dont le parent se sert en plus de la taille.
    private (Thickness, Microsoft.Maui.Primitives.LayoutAlignment, Microsoft.Maui.Primitives.LayoutAlignment) _place;
    private (Thickness, Microsoft.Maui.Primitives.LayoutAlignment, Microsoft.Maui.Primitives.LayoutAlignment) Place => (Vue.Margin, Vue.HorizontalLayoutAlignment, Vue.VerticalLayoutAlignment);

    private int Profondeur()
    {
        int n = 0;
        for (var p = Parent; p is not null; p = p.Parent) n++;
        return n;
    }

    /// <summary>
    /// Refait les mesures des nœuds annoncés, du plus profond au moins profond, et s'arrête à
    /// chaque nœud dont la taille ne bouge pas : lui et son contenu sont replacés sur place.
    /// </summary>
    public static void RemesurerSales()
    {
        if (Ecran.PlacementAFaire)
        {
            // Tout l'écran est à refaire de toute façon.
            var tous = Ecran.ARemesurer.ToArray();
            Ecran.ARemesurer.Clear();
            foreach (var n in tous) { n._aRemesurer = false; n.RemesurerJusquEnHaut(); }
            return;
        }
        var file = new PriorityQueue<Noeud, int>();
        foreach (var n in Ecran.ARemesurer) file.Enqueue(n, -n.Profondeur());
        Ecran.ARemesurer.Clear();
        var stables = new List<Noeud>();
        while (file.TryDequeue(out var n, out _))
        {
            n._aRemesurer = false;
            n._placementAJour = false;
            if (n.Parent is not { } parent || !n._montree) { n.RemesurerJusquEnHaut(); continue; }
            var avant = n._mesures.ToArray();
            n._mesures.Clear();
            bool pareil = avant.Length > 0 && n._place == n.Place;
            foreach (var m in avant) pareil &= n.GetDesiredSize(m.L, m.H) == m.Taille;
            if (pareil) stables.Add(n);
            else if (!parent._aRemesurer)
            {
                parent._aRemesurer = true;
                file.Enqueue(parent, -parent.Profondeur());
            }
        }
        // Les parents d'abord : ils replacent parfois un nœud plus bas de la liste.
        stables.Reverse();
        foreach (var n in stables)
            if (!n._placementAJour && n._montree) n.PlatformArrange(n._cadre);
    }

    /// <summary>Positionner devra repasser par ce nœud : le chemin est noté jusqu'à la racine.</summary>
    private void Repositionner()
    {
        for (var n = this; n is not null; n = n.Parent) n._aPositionner = true;
        Ecran.PositionsAFaire = true;
    }

    private bool _aPositionner = true;

    /// <summary>PKPROBE_UI_VERIFIER=n : une image sur n, refait la mise en page en entier et compare.</summary>
    public static readonly int Verifier = int.TryParse(Environment.GetEnvironmentVariable("PKPROBE_UI_VERIFIER"), out int n) ? n : 0;
    public static int Verifs;

    public void Comparer(double largeur, double hauteur)
    {
        var avant = new List<(Noeud N, SKRectI R, bool M, SKRect E)>();
        void Noter(Noeud n) { avant.Add((n, n.Pixels, n._montree, n._etendue)); foreach (var e in n.Enfants) Noter(e); }
        void Oublier(Noeud n) { n._mesures.Clear(); n._placementAJour = false; n._aPositionner = true; foreach (var e in n.Enfants) Oublier(e); }
        Verifs++;
        Noter(this);
        Oublier(this);
        Vue.Measure(largeur, hauteur);
        Vue.Arrange(new Rect(0, 0, largeur, hauteur));
        Positionner(0, 0, SKMatrix.Identity, false);
        foreach (var (n, r, m, e) in avant)
            if (m != n._montree || m && (r != n.Pixels || e != n._etendue))
                PkProbe.Out.Log($"ERREUR : mise en page partielle, {n.Vue.GetType().Name} dans {n.Parent?.Vue.GetType().Name} : {r} au lieu de {n.Pixels}, {(m ? "montre" : "cache")}, etendue {e} / {n._etendue}");
    }

    private void Defiler(double x, double y)
    {
        var contenu = ((IScrollView)Vue).ContentSize;
        // Une hauteur fixée depuis la dernière mise en page (Liste.cs) compte déjà.
        if (Vue is ScrollView { Content.HeightRequest: >= 0 and var h } v) contenu.Height = h + v.Padding.VerticalThickness + v.Content.Margin.VerticalThickness;
        var (nx, ny) = (Math.Clamp(x, 0, Math.Max(0, contenu.Width - _cadre.Width)), Math.Clamp(y, 0, Math.Max(0, contenu.Height - _cadre.Height)));
        if (nx == _defilX && ny == _defilY) return;
        (_defilX, _defilY) = (nx, ny);
        ((ScrollView)Vue).SetScrolledPosition(nx, ny);
        Decor.Defiler(this);
        Repositionner();
        Salir();
    }

    // ── Enfants ─────────────────────────────────────────────────────────────────────────────

    private void MajEnfants()
    {
        if (_enfantsAJour) return;
        _enfantsAJour = true;
        var avant = Enfants;
        var apres = new List<Noeud>();
        void Prendre(IView? vue)
        {
            if (vue is null) return;
            var noeud = De(vue, MauiContext!);
            noeud.Parent = this;
            apres.Add(noeud);
        }
        switch (Vue)
        {
            case IStackNavigationView: Prendre(_pageCourante ?? (Vue as NavigationPage)?.CurrentPage); break;
            case IContentView contenu: Prendre(contenu.PresentedContent); break;
            case ILayout layout:
                bool ordonner = false;
                foreach (var enfant in layout) { ordonner |= enfant.ZIndex != 0; Prendre(enfant); }
                if (ordonner) apres = [.. apres.OrderBy(n => n.Vue.ZIndex)];
                break;
        }
        Enfants = apres;
        Repositionner();
        foreach (var ancien in avant)
            if (!apres.Contains(ancien)) ancien.Retirer();
    }

    /// <summary>
    /// Les handlers d'une vue ajoutée, tout de suite comme sur Android : PKForge demande le
    /// clavier (Focus) avant la mise en page, et sans handler la demande se perdrait.
    /// </summary>
    private void Creer(IView? vue)
    {
        if (vue is null || MauiContext is null) return;
        var noeud = De(vue, MauiContext);
        noeud.Parent ??= this;
        noeud.Creer();
    }

    private void Creer()
    {
        MajEnfants();
        foreach (var enfant in Enfants) enfant.Creer();
    }

    private void Retirer()
    {
        Parent = null;
        LacherClavier();
        EffacerSousArbre();
        Relacher();
    }

    private void LacherClavier()
    {
        if (Clavier.Champ is null) return;
        if (Vue is ITextInput champ) Clavier.Fermer(champ);
        foreach (var enfant in Enfants) enfant.LacherClavier();
    }

    // ── Toucher ─────────────────────────────────────────────────────────────────────────────

    public bool EstToile => _genre == Genre.Toile;

    /// <summary>La vue la plus haute sous le doigt qui accepte l'appui, comme dispatchTouchEvent d'Android.</summary>
    public Noeud? Toucher(SKPoint p, Func<Noeud, bool> prendre)
    {
        if (!_montree || !Contient(p)) return null;
        bool transparent = Vue.InputTransparent;
        if (transparent && Vue is not Layout { CascadeInputTransparent: false }) return null;
        for (int i = Enfants.Count - 1; i >= 0; i--)
            if (Enfants[i].Toucher(p, prendre) is { } pris) return pris;
        return !transparent && prendre(this) ? this : null;
    }

    /// <summary>Un point de l'écran, avant les transformations de la vue et de ses parents.</summary>
    public SKPoint? Dans(SKPoint p) => _monde.IsIdentity ? p : _monde.TryInvert(out var inverse) ? inverse.MapPoint(p) : null;

    public bool Contient(SKPoint p) => Dans(p) is { } q && ((SKRect)Pixels).Contains(q);

    public bool EnvoyerToucher(int doigt, SKTouchAction action, SKPoint p)
    {
        if (!(Vue is ISKCanvasView { EnableTouchEvents: true } or ISKGLView { EnableTouchEvents: true }) || Dans(p) is not { } q) return false;
        var e = new SKTouchEventArgs(doigt, action, new SKPoint(q.X - Pixels.Left, q.Y - Pixels.Top), action is SKTouchAction.Pressed or SKTouchAction.Moved);
        if (Vue is ISKCanvasView toile) toile.OnTouch(e);
        else ((ISKGLView)Vue).OnTouch(e);
        return e.Handled;
    }

    /// <summary>Le contenu dépasse-t-il dans le sens du geste ?</summary>
    public bool PeutDefiler(float dx, float dy)
    {
        var vue = (IScrollView)Vue;
        bool vertical = Math.Abs(dy) >= Math.Abs(dx);
        return vertical
            ? vue.Orientation is not ScrollOrientation.Horizontal && vue.ContentSize.Height > _cadre.Height + 0.5
            : vue.Orientation is ScrollOrientation.Horizontal or ScrollOrientation.Both && vue.ContentSize.Width > _cadre.Width + 0.5;
    }

    public bool DefilerDe(float dx, float dy)
    {
        var (x, y) = (_defilX, _defilY);
        double d = DeviceDisplay.Densite;
        bool horizontal = ((IScrollView)Vue).Orientation is ScrollOrientation.Horizontal or ScrollOrientation.Both;
        Defiler(_defilX + (horizontal ? dx / d : 0), _defilY + dy / d);
        return x != _defilX || y != _defilY;
    }

    public void Rafraichir() => Salir();

    // ── Mesure et placement : la partie que fait le système de vues d'Android ───────────────

    public Size GetDesiredSize(double largeur, double hauteur)
    {
        foreach (var m in _mesures)
            if (m.L == largeur && m.H == hauteur) return m.Taille;
        Ecran.Mesures++;
        MajEnfants();
        var v = Vue;
        double l = Contrainte(largeur, v.Width, v.MaximumWidth), h = Contrainte(hauteur, v.Height, v.MaximumHeight);
        var t = v is ICrossPlatformLayout mise ? mise.CrossPlatformMeasure(l, h) : MesurerContenu(l, h);
        if (v is IScrollView) t = new Size(Math.Min(t.Width, l), Math.Min(t.Height, h));
        t = new Size(Borner(t.Width, v.Width, v.MinimumWidth, v.MaximumWidth, largeur), Borner(t.Height, v.Height, v.MinimumHeight, v.MaximumHeight, hauteur));
        if (_mesures.Count == 16) _mesures.RemoveAt(0);
        _mesures.Add((largeur, hauteur, t));
        // La mise en page garde des calculs de sa dernière mesure : PlatformArrange la refait.
        _placementAJour = false;
        return t;
    }

    private static bool Fixe(double d) => !double.IsNaN(d) && d >= 0;

    private static double Contrainte(double donnee, double voulue, double max)
    {
        double c = Fixe(voulue) ? voulue : donnee;
        if (!double.IsNaN(max)) c = Math.Min(c, max);
        return Math.Max(0, c);
    }

    private static double Borner(double mesuree, double voulue, double min, double max, double donnee)
    {
        double d = Fixe(voulue) ? voulue : Math.Min(mesuree, donnee);
        if (!double.IsNaN(max)) d = Math.Min(d, max);
        if (Fixe(min)) d = Math.Max(d, min);
        return Math.Max(0, d);
    }

    public void PlatformArrange(Rect cadre)
    {
        if (cadre != _cadre) Repositionner();
        bool taille = cadre.Width != _cadre.Width || cadre.Height != _cadre.Height;
        _cadre = cadre;
        if (!taille && _placementAJour) return;
        Ecran.Placements++;
        _place = Place;
        MajEnfants();
        var dedans = new Rect(0, 0, cadre.Width, cadre.Height);
        if (Vue is IStackNavigationView)
        {
            foreach (var page in Enfants) { page.Vue.Measure(cadre.Width, cadre.Height); page.Vue.Arrange(dedans); }
        }
        else if (Vue is ICrossPlatformLayout mise)
        {
            // Android remesure à la taille reçue avant de placer (MeasureSpec exact).
            mise.CrossPlatformMeasure(cadre.Width, cadre.Height);
            mise.CrossPlatformArrange(dedans);
            if (Vue is IScrollView) Defiler(_defilX, _defilY);
        }
        _placementAJour = true;
        if (taille) { _toileAJour = false; _texte = null; Salir(); }
    }

    // ── Positions absolues, en pixels, et zones à redessiner ────────────────────────────────

    /// <summary>Le rectangle de la vue sur l'écran, en pixels, avant ses transformations.</summary>
    public SKRectI Pixels { get; private set; }
    /// <summary>Tout ce que la vue et ses enfants peignent, transformations comprises.</summary>
    private SKRect _etendue;
    private SKRect _propre;
    private SKMatrix? _transformation;
    private SKMatrix _monde = SKMatrix.Identity;
    /// <summary>Le défilement d'une vue défilante, en pixels entiers : il décale ce que ses enfants peignent.</summary>
    private SKPointI _glissement;
    private double _opacite = 1;
    private bool _montree, _sale;

    private void Salir()
    {
        if (_sale) return;
        _sale = true;
        Ecran.ASalir.Add(this);
    }

    private void TransformationChangee()
    {
        // MAUI ne redemande pas de mesure pour une translation ou une opacité.
        _sousArbreSale = true;
        Repositionner();
        if (Vue.Visibility == Visibility.Collapsed == _montree) (Parent ?? this).Remesurer();
        else Ecran.Reveiller();
    }

    private bool _sousArbreSale;
    private double _x, _y;
    private SKMatrix _mondeRecu;

    /// <summary>Descend l'arbre, calcule les pixels et note les zones qui ont changé.</summary>
    public SKRect Positionner(double x, double y, SKMatrix monde, bool sale)
    {
        // Rien n'a bougé ni ici ni dessous : l'étendue d'avant est encore bonne.
        if (!sale && !_aPositionner && x == _x && y == _y && monde == _mondeRecu) return _montree ? _etendue : SKRect.Empty;
        if (!sale && !_aPositionner && _montree && x == _x && y == _y && SeuleTranslation(monde, _mondeRecu))
        {
            float dx = monde.TransX - _mondeRecu.TransX, dy = monde.TransY - _mondeRecu.TransY;
            if (dx == MathF.Round(dx) && dy == MathF.Round(dy))
            {
                Ecran.Abimer(_etendue);
                Decaler(dx, dy);
                Ecran.Abimer(_etendue);
                return _etendue;
            }
        }
        (_x, _y, _mondeRecu) = (x, y, monde);
        _aPositionner = false;
        sale |= _sousArbreSale;
        _sousArbreSale = false;
        if (Vue.Visibility != Visibility.Visible || Vue.Opacity <= 0)
        {
            if (_montree) EffacerSousArbre();
            return SKRect.Empty;
        }
        double d = DeviceDisplay.Densite;
        double x0 = x + _cadre.X, y0 = y + _cadre.Y;
        var avant = Pixels;
        Pixels = new SKRectI((int)Math.Round(x0 * d), (int)Math.Round(y0 * d), (int)Math.Round((x0 + _cadre.Width) * d), (int)Math.Round((y0 + _cadre.Height) * d));
        var transforme = _transformation;
        _transformation = Transformation(Pixels, d);
        if (_transformation is { } m) monde = SKMatrix.Concat(monde, m);
        if (avant != Pixels || !_montree) Perimer();
        // La garde est sans la transformation du nœud : seuls ses parents la contiennent.
        else if (transforme != _transformation || Vue.Opacity != _opacite) Parent?.Perimer();
        // Un aplat est en pixels de l'écran, mais il suit un défilement s'il est entier.
        if (Vue.Opacity < 1 && monde != _monde && !(_voileEntier && SeuleTranslation(monde, _monde))) Perimer();
        (_monde, _opacite) = (monde, Vue.Opacity);

        bool nouvelle = !_montree;
        var propre = monde.MapRect(Deborder(Pixels));
        if (sale || !_montree || propre != _propre)
        {
            if (_montree) Ecran.Abimer(_propre);
            Ecran.Abimer(propre);
        }
        _montree = true;
        _propre = propre;
        _etendue = propre;
        // Un défilement est une translation : les enfants gardent leurs pixels, donc leurs peintures.
        _glissement = Vue is IScrollView ? new SKPointI((int)Math.Round(_defilX * d), (int)Math.Round(_defilY * d)) : default;
        var dedans = _glissement == default ? monde : SKMatrix.Concat(monde, SKMatrix.CreateTranslation(-_glissement.X, -_glissement.Y));
        // Hors d'une vue défilante, ses enfants n'abîment rien : elle les rogne.
        var limite = Ecran.Limite;
        if (Vue is IScrollView) Ecran.Limite = SKRect.Intersect(limite, propre);
        foreach (var enfant in Enfants)
        {
            var e = enfant.Positionner(x0, y0, dedans, sale);
            if (!e.IsEmpty) _etendue.Union(e);
        }
        Ecran.Limite = limite;
        if (Rogne) _etendue = SKRect.Intersect(_etendue, propre);
        if (nouvelle && Vue.Opacity < 1 && Fondu) Transition.Demander(this);
        return _etendue;
    }

    /// <summary>
    /// Un parent a défilé et rien d'autre n'a changé ici ni dessous : mêmes pixels, autre place.
    /// Aucune propriété de MAUI n'est relue (14 ms par image sur la fiche au run 65).
    /// </summary>
    private void Decaler(float dx, float dy)
    {
        _mondeRecu.TransX += dx; _mondeRecu.TransY += dy;
        // Caché : ses enfants attendent un Positionner complet (EffacerSousArbre).
        if (!_montree) return;
        _monde.TransX += dx; _monde.TransY += dy;
        if (_opacite < 1 && !_voileEntier) Perimer(); // un aplat coupé au bord de l'écran
        _propre.Offset(dx, dy);
        _etendue.Offset(dx, dy);
        foreach (var enfant in Enfants) enfant.Decaler(dx, dy);
    }

    private bool Rogne => Vue is IScrollView || Vue is Layout { IsClippedToBounds: true };

    private SKMatrix? Transformation(SKRectI r, double d)
    {
        var v = Vue;
        double taille = v.Scale;
        if (taille != 1 && Grandit) { taille = 1; Ecran.Animes.Add(this); }
        if (v.TranslationX == 0 && v.TranslationY == 0 && taille == 1 && v.ScaleX == 1 && v.ScaleY == 1 && v.Rotation == 0) return null;
        float cx = r.Left + (float)(r.Width * v.AnchorX), cy = r.Top + (float)(r.Height * v.AnchorY);
        var m = SKMatrix.CreateScale((float)(taille * v.ScaleX), (float)(taille * v.ScaleY), cx, cy);
        if (v.Rotation != 0) m = SKMatrix.Concat(SKMatrix.CreateRotationDegrees((float)v.Rotation, cx, cy), m);
        return SKMatrix.Concat(SKMatrix.CreateTranslation((float)(v.TranslationX * d), (float)(v.TranslationY * d)), m);
    }

    private void EffacerSousArbre()
    {
        if (_montree) { Ecran.Abimer(_propre); Perimer(); }
        _montree = false;
        _aPositionner = true;
        foreach (var enfant in Enfants) enfant.EffacerSousArbre();
    }

    /// <summary>Après Positionner : la zone d'un nœud dont seul le contenu a changé.</summary>
    public void NoterContenu()
    {
        _sale = false;
        Perimer();
        if (_montree) Ecran.Abimer(_propre);
    }

    // ── Dessin ──────────────────────────────────────────────────────────────────────────────

    /// <summary>Peint ce qui touche la zone ; les toiles (SKCanvasView) ont été refaites avant.</summary>
    public void Dessiner(SKCanvas canvas, SKRect zone)
    {
        if (!_montree || !_etendue.IntersectsWith(zone) || ReferenceEquals(this, Transition.Cachee)) return;
        double opacite = Vue.Opacity; // pas _opacite : un fondu ne repasse pas par Positionner
        if (opacite < 1 && Fondu) { opacite = 1; Ecran.Animes.Add(this); }
        if (opacite < 1 && !Ecran.AvecTextures)
        {
            DessinerVoile(canvas, opacite);
            return;
        }
        DessinerDedans(canvas, zone, opacite);
    }

    private void DessinerDedans(SKCanvas canvas, SKRect zone, double opacite = 1)
    {
        int etat = canvas.SaveCount;
        if (opacite < 1)
        {
            using var voile = new SKPaint { Color = SKColors.White.WithAlpha((byte)(opacite * 255)) };
            canvas.SaveLayer(voile);
        }
        else if (_transformation is not null) canvas.Save();
        if (_transformation is { } m) canvas.Concat(m);
        Rejouer(canvas, zone);
        canvas.RestoreToCount(etat);
    }

    /// <summary>Les toiles à repeindre, avant d'ouvrir le dessin de l'écran (un seul rendu à la fois au GPU).</summary>
    public void RefaireToiles(SKRect zone)
    {
        if (!_montree || !_etendue.IntersectsWith(zone)) return;
        if (Ecran.ToutRedessiner) _toileAJour = false;
        PreparerToile();
        foreach (var enfant in Enfants) enfant.RefaireToiles(zone);
    }
}
