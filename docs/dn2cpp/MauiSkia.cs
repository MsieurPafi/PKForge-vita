using System.ComponentModel; using System.Diagnostics; using System.Security.Cryptography;
using Microsoft.Extensions.DependencyInjection; using Microsoft.Maui; using Microsoft.Maui.Controls; using Microsoft.Maui.Controls.Hosting;
using Microsoft.Maui.Controls.Shapes; using Microsoft.Maui.Graphics; using Microsoft.Maui.Hosting; using Microsoft.Maui.Layouts;
using PKForge.Chrome; using SkiaSharp;

static class P
{
    static int echecs;
    static void Test(string nom, Func<string> f)
    { try { Console.WriteLine($"{nom} : {f()}"); } catch (Exception e) { echecs++; Console.WriteLine($"{nom} : EXCEPTION {e.GetType().Name}: {e.Message}"); Console.Error.WriteLine(nom + "\n" + e); } }

    static int Main()
    {
        Microsoft.Maui.Dispatching.DispatcherProvider.SetCurrent(new Fil());
        Test("skia.version", () => SkiaSharpVersion.Native.ToString());
        Test("skia.vue", Vue);
        Test("skia.flux", () => { using var ms = new MemoryStream(File.ReadAllBytes("ui/icons.png")); using var s = new SKManagedStream(ms); using var c = SKCodec.Create(s); return $"{c.Info.Width}x{c.Info.Height}"; });
        Test("maui.liable", Liable);
        Test("maui.liaison.chemin", () => Liaison(false));
        Test("maui.liaison.typee", () => Liaison(true));
        MauiApp? app = null;
        Test("maui.app", () => { app = Construire(); return app.Services.GetRequiredService<PageModel>().Service.Nom; });
        Test("maui.grille", () => Grille(app));
        Test("maui.style", () => { var l = new Label(); var st = new Style(typeof(Label)); st.Setters.Add(new Setter { Property = Label.FontSizeProperty, Value = 33.0 }); l.Style = st; return l.FontSize.ToString(); });
        Test("maui.convertisseur", () => { var c = TypeDescriptor.GetConverter(typeof(GridLength)); return c.GetType().Name + " " + c.ConvertFromInvariantString("2*"); });
        Test("maui.commande", () => { int n = 0; var cmd = new Command(() => n++); var b = new Button { Command = cmd }; b.SendClicked(); cmd.ChangeCanExecute(); return $"{n} {b.IsEnabled}"; });
        Test("maui.geste", () => { int n = 0; var t = new TapGestureRecognizer(); t.Tapped += (_, _) => n++; var v = new Label(); v.GestureRecognizers.Add(t); return v.GestureRecognizers.Count.ToString(); });
        Console.WriteLine(echecs == 0 ? "MauiSkia : OK" : $"MauiSkia : {echecs} ECHEC(S)");
        return echecs;
    }

    static string Vue()
    {
        using var face = SKTypeface.FromFile("fonts/MPLUSRounded1c-Bold.ttf");
        using var sheetBitmap = SKBitmap.Decode("ui/icons.png"); using var wallBitmap = SKBitmap.Decode("ui/wallpaper.png");
        using var sheet = SKImage.FromBitmap(sheetBitmap); using var wallpaper = SKImage.FromBitmap(wallBitmap);
        int perRow = sheet.Width / 40, count = perRow * (sheet.Height / 30);
        var icons = Enumerable.Range(0, 360).Select(i => { int n = 1 + i * 7 % (count - 1); return sheet.Subset(new SKRectI(n % perRow * 40, n / perRow * 30, n % perRow * 40 + 40, n / perRow * 30 + 30)); }).ToList();
        var avg = StoragePaint.AverageColor(wallBitmap);
        var cards = Enumerable.Range(0, 12).Select(b => new BankOverviewCard(b, $"Boite {b + 1}", 30 - b, Locked: false, LivingDex: b == 0,
            Icons: icons.Skip(b * 30).Take(30).Select(x => (SKImage?)x).ToList(), Wallpaper: b % 3 == 0 ? wallpaper : null, WallpaperAverage: avg, Tone: SKColor.FromHsl(b * 30 % 360, 55, 45))).ToList();
        var runs = new List<BankOverviewRun> { new("Kanto", Enumerable.Range(0, 4).ToList()), new(null, Enumerable.Range(4, 8).ToList()) };
        var info = new SKImageInfo(960, 544, SKColorType.Rgba8888, SKAlphaType.Premul);
        using var surface = SKSurface.Create(info);
        BankOverviewScene Scene(int cur, float sc) => new(cards, runs, "All boxes", true, cur, sc, null, false, "12 boites", new List<(string, string)> { ("A", "Open"), ("Y", "Move"), ("B", "Back") }, StoragePaint.WallpaperStyle.Veiled, null);
        surface.Canvas.Clear(SKColors.Black);
        BankOverviewPaint.Paint(surface.Canvas, info, Scene(0, 0), face);
        using var pix = surface.PeekPixels();
        var h = Convert.ToHexString(SHA256.HashData(pix.GetPixelSpan()))[..16];
        using (var im = surface.Snapshot()) using (var png = im.Encode(SKEncodedImageFormat.Png, 100)) File.WriteAllBytes("frame.png", png.ToArray());
        var sw = Stopwatch.StartNew();
        for (int i = 0; i < 60; i++) { surface.Canvas.Clear(SKColors.Black); BankOverviewPaint.Paint(surface.Canvas, info, Scene(i % 12, i), face); }
        Console.Error.WriteLine($"60 images : {sw.Elapsed.TotalMilliseconds / 60:F2} ms");
        return h;
    }

    static string Liable() { var l = new Label { Text = "a", FontSize = 12 }; int n = 0; l.PropertyChanged += (_, e) => n++; l.Text = "b"; l.TextColor = Colors.Red; return $"{l.Text} {n} {l.TextColor.ToHex()}"; }

    static string Liaison(bool typee)
    {
        var m = new Modele { Titre = "un" }; var l = new Label { BindingContext = m };
        if (typee) l.SetBinding(Label.TextProperty, static (Modele x) => x.Titre); else l.SetBinding(Label.TextProperty, "Titre");
        var a = l.Text; m.Titre = "deux"; return $"{a} -> {l.Text}";
    }

    static MauiApp Construire()
    {
        var b = MauiApp.CreateBuilder(useDefaults: false);
        b.Services.AddSingleton<IServiceNom, ServiceNom>(); b.Services.AddTransient<PageModel>();
        b.ConfigureMauiHandlers(h => { h.AddHandler<Layout, H>(); h.AddHandler<BoxView, H>(); h.AddHandler<Border, H>(); h.AddHandler<Label, H>(); h.AddHandler<ScrollView, H>(); });
        return b.Build();
    }

    static string Grille(MauiApp? app)
    {
        var ctx = new MauiContext(app!.Services);
        BoxView B(double w, double h) => new() { WidthRequest = w, HeightRequest = h, HorizontalOptions = LayoutOptions.Center };
        var g = new Grid { Padding = 8, ColumnSpacing = 4, RowSpacing = 6, RowDefinitions = { new(GridLength.Auto), new(GridLength.Star), new(new GridLength(2, GridUnitType.Star)) }, ColumnDefinitions = { new(new GridLength(120)), new(GridLength.Star) } };
        var pile = new VerticalStackLayout { Spacing = 5, Children = { B(50, 20), new Label { Text = "Bonjour" }, B(70, 30) } };
        var bord = new Border { Padding = 10, StrokeShape = new RoundRectangle { CornerRadius = 6 }, Content = new Label { Text = "dans un bord" } };
        var flex = new FlexLayout { Wrap = Microsoft.Maui.Layouts.FlexWrap.Wrap }; for (int i = 0; i < 5; i++) flex.Children.Add(B(200, 25));
        g.Add(pile, 0, 0); g.Add(bord, 1, 0); g.Add(flex, 1, 1); g.Add(B(10, 10), 0, 2); g.SetColumnSpan(flex, 1);
        Attacher(g, ctx);
        IView v = g; v.Measure(960, 544); v.Arrange(new Rect(0, 0, 960, 544));
        var s = new List<string>(); void Lister(IView x) { var f = x.Frame; s.Add($"{x.GetType().Name}[{f.X:0.#},{f.Y:0.#},{f.Width:0.#},{f.Height:0.#}]"); if (x is Layout l) foreach (var c in l.Children) Lister(c); else if (x is Border o) Lister((IView)o.Content!); }
        Lister(g); return string.Join(" ", s);
    }
    static void Attacher(IView v, IMauiContext c) { var h = c.Handlers.GetHandler(v.GetType())!; h.SetMauiContext(c); h.SetVirtualView(v); if (v is Layout l) foreach (var x in l.Children) Attacher(x, c); else if (v is Border b) Attacher((IView)b.Content!, c); }
}
public interface IServiceNom { string Nom { get; } }
public sealed class ServiceNom : IServiceNom { public string Nom => "injecte"; }
public sealed class PageModel(IServiceNom s) { public IServiceNom Service => s; }
public sealed class Modele : INotifyPropertyChanged { string _t = ""; public string Titre { get => _t; set { _t = value; PropertyChanged?.Invoke(this, new(nameof(Titre))); } } public event PropertyChangedEventHandler? PropertyChanged; }
public sealed class H : IViewHandler
{
    IView? _v; public bool HasContainer { get; set; } public object? ContainerView => null; public IView? VirtualView => _v; IElement? IElementHandler.VirtualView => _v; public object? PlatformView => this; public IMauiContext? MauiContext { get; private set; }
    public void SetMauiContext(IMauiContext c) => MauiContext = c; public void SetVirtualView(IElement v) { if (_v == v) return; _v = (IView)v; if (!ReferenceEquals(v.Handler, this)) v.Handler = this; }
    public void UpdateValue(string p) { } public void Invoke(string c, object? a) { } public void DisconnectHandler() { }
    public Size GetDesiredSize(double w, double h)
    {
        var t = _v is ICrossPlatformLayout l ? l.CrossPlatformMeasure(w, h) : _v is Label b ? new Size((b.Text?.Length ?? 0) * 7, 16) : Size.Zero;
        double L(double d, double r) => double.IsNaN(d) || d < 0 ? r : d;
        return new Size(L(_v!.Width, t.Width), L(_v.Height, t.Height));
    }
    public void PlatformArrange(Rect r) { if (_v is ICrossPlatformLayout l) l.CrossPlatformArrange(new Rect(0, 0, r.Width, r.Height)); }
}

public sealed class Fil : Microsoft.Maui.Dispatching.IDispatcherProvider, Microsoft.Maui.Dispatching.IDispatcher
{
    public Microsoft.Maui.Dispatching.IDispatcher? GetForCurrentThread() => this; public bool IsDispatchRequired => false;
    public bool Dispatch(Action a) { a(); return true; } public bool DispatchDelayed(TimeSpan d, Action a) { a(); return true; }
    public Microsoft.Maui.Dispatching.IDispatcherTimer CreateTimer() => throw new NotSupportedException();
}
