// CollectionView : MAUI n'en a pas hors de ses plateformes (RecyclerView sur Android). Ces deux
// classes, dans l'espace de noms de l'app, passent avant les siennes (comme Plateforme.cs) et
// en donnent ce que PKForge utilise : une colonne, un choix, un défilement. Seules les lignes
// visibles existent : une liste d'événements en a des milliers.
using System.Collections;
using System.Collections.Specialized;
using Microsoft.Maui.Layouts;

namespace PKForge.App;

public abstract class ItemsView : ContentView
{
    public static readonly BindableProperty ItemsSourceProperty = BindableProperty.Create(nameof(ItemsSource), typeof(IEnumerable), typeof(ItemsView),
        propertyChanged: (vue, avant, apres) => ((ItemsView)vue).SourceChangee(avant as INotifyCollectionChanged, apres as INotifyCollectionChanged));

    public IEnumerable? ItemsSource { get => (IEnumerable?)GetValue(ItemsSourceProperty); set => SetValue(ItemsSourceProperty, value); }
    public DataTemplate? ItemTemplate { get; set; }

    private void SourceChangee(INotifyCollectionChanged? avant, INotifyCollectionChanged? apres)
    {
        if (avant is not null) avant.CollectionChanged -= ContenuChange;
        if (apres is not null) apres.CollectionChanged += ContenuChange;
        ElementsChanges();
    }

    private void ContenuChange(object? sender, NotifyCollectionChangedEventArgs e) => ElementsChanges();
    protected abstract void ElementsChanges();
}

public sealed class SelectionChangedEventArgs(object? avant, object? apres) : EventArgs
{
    public IReadOnlyList<object> PreviousSelection { get; } = avant is null ? [] : [avant];
    public IReadOnlyList<object> CurrentSelection { get; } = apres is null ? [] : [apres];
}

public sealed class CollectionView : ItemsView
{
    private readonly ScrollView _defile;
    private readonly AbsoluteLayout _contenu = new() { VerticalOptions = LayoutOptions.Start };
    private object[] _elements = [];
    private double[] _hauteurs = [];                  // NaN : pas encore mesurée
    private readonly Dictionary<int, View> _lignes = [];
    private readonly Stack<View> _libres = new();
    private double _estimee = 48, _largeur;
    private bool _perimee, _occupee;
    private object? _choix;

    public SelectionMode SelectionMode { get; set; }
    public event EventHandler<SelectionChangedEventArgs>? SelectionChanged;

    public CollectionView()
    {
        Content = _defile = new ScrollView { Content = _contenu };
        _defile.Scrolled += (_, _) => Remplir();
        _defile.SizeChanged += (_, _) => Remplir();
    }

    public object? SelectedItem
    {
        get => _choix;
        set
        {
            if (Equals(_choix, value)) return;
            var avant = _choix;
            _choix = value;
            foreach (var (rang, ligne) in _lignes) Marquer(rang, ligne);
            SelectionChanged?.Invoke(this, new SelectionChangedEventArgs(avant, value));
        }
    }

    public void ScrollTo(int rang, int groupe = -1, ScrollToPosition position = ScrollToPosition.MakeVisible, bool animate = true)
    {
        Remplir();
        if ((uint)rang >= (uint)_elements.Length || _defile.Height <= 0) return;
        double haut = 0, y = _defile.ScrollY, vue = _defile.Height;
        for (int i = 0; i < rang; i++) haut += Hauteur(i);
        double bas = haut + Hauteur(rang);
        double vers = position switch
        {
            ScrollToPosition.Start => haut,
            ScrollToPosition.Center => (haut + bas - vue) / 2,
            ScrollToPosition.End => bas - vue,
            _ => haut < y ? haut : bas > y + vue ? bas - vue : y,
        };
        if (vers != y) _ = _defile.ScrollToAsync(0, Math.Max(0, vers), animate);
    }

    protected override void ElementsChanges()
    {
        if (_perimee) return;
        _perimee = true;
        // Une liste se remplit ligne par ligne : une seule fois à la fin.
        Dispatcher.Dispatch(Remplir);
    }

    private double Hauteur(int rang) => double.IsNaN(_hauteurs[rang]) ? _estimee : _hauteurs[rang];

    private void Recharger()
    {
        _perimee = false;
        _elements = ItemsSource?.Cast<object>().ToArray() ?? [];
        _hauteurs = new double[_elements.Length];
        Array.Fill(_hauteurs, double.NaN);
        foreach (var rang in _lignes.Keys.ToArray()) Liberer(rang);
    }

    /// <summary>Crée, mesure et place les lignes visibles ; les autres rendent leur vue.</summary>
    private void Remplir()
    {
        if (_occupee || ItemTemplate is null || _defile.Width <= 0 || _defile.Height <= 0) return;
        _occupee = true;
        try
        {
            if (_perimee) Recharger();
            if (_largeur != _defile.Width)
            {
                _largeur = _defile.Width;
                Array.Fill(_hauteurs, double.NaN);
            }
            double haut = _defile.ScrollY, bas = haut + _defile.Height, y = 0;
            var visibles = new List<(int Rang, double Y)>();
            for (int i = 0; i < _elements.Length; i++)
            {
                double h = Hauteur(i);
                if (y + h > haut - _estimee && y < bas + _estimee)
                {
                    h = Mesurer(i);
                    visibles.Add((i, y));
                }
                y += h;
            }
            foreach (var rang in _lignes.Keys.Except(visibles.Select(v => v.Rang)).ToArray()) Liberer(rang);
            foreach (var (rang, ou) in visibles) AbsoluteLayout.SetLayoutBounds(_lignes[rang], new Rect(0, ou, _largeur, _hauteurs[rang]));
            _contenu.HeightRequest = y;
        }
        finally { _occupee = false; }
    }

    private double Mesurer(int rang)
    {
        if (!_lignes.TryGetValue(rang, out var ligne))
        {
            if (!_libres.TryPop(out ligne))
            {
                ligne = (View)ItemTemplate!.CreateContent();
                if (SelectionMode == SelectionMode.Single)
                {
                    var appui = new TapGestureRecognizer();
                    var touchee = ligne;
                    appui.Tapped += (_, _) => SelectedItem = touchee.BindingContext;
                    ligne.GestureRecognizers.Add(appui);
                }
                _contenu.Add(ligne);
            }
            _lignes[rang] = ligne;
            ligne.BindingContext = _elements[rang];
            ligne.IsVisible = true;
            Marquer(rang, ligne);
        }
        if (double.IsNaN(_hauteurs[rang]))
        {
            _hauteurs[rang] = ((IView)ligne).Measure(_largeur, double.PositiveInfinity).Height;
            _estimee = _hauteurs[rang];
        }
        return _hauteurs[rang];
    }

    private void Liberer(int rang)
    {
        if (!_lignes.Remove(rang, out var ligne)) return;
        ligne.IsVisible = false;
        _libres.Push(ligne);
    }

    private void Marquer(int rang, View ligne) =>
        VisualStateManager.GoToState(ligne, _choix is not null && Equals(_elements[rang], _choix) ? "Selected" : "Normal");
}
