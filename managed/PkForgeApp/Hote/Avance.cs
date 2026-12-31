// Le travail de la première ouverture d'une save, fait d'avance pendant que l'accueil attend (D47).
//
// PKForge lit des tables à la première save ouverte (la liste des jeux dérivés d'Émeraude à elle
// seule : un quart de l'attente), et Mono charge les classes du moteur. Un fil à part ouvre donc
// une fois la première save de l'étagère, puis l'oublie. OpenSession ne touche à rien d'autre que
// sa session : MakeActive, qui règle le moteur pour une save, n'est pas appelé, et rien n'est écrit.
//
// Les pages, elles, ne se construisent que sur le fil de l'interface : une par une, quand rien ne
// bouge depuis un moment sur l'accueil, puis oubliées (PKForge fait pareil avec le Poképark,
// HomePage.PrebuildParkAsync). La vraie page est construite à l'ouverture, sauf celle des boîtes :
// elle coûte 1 s, et patches/pkforge/0017 sait donner à la save ouverte une page faite d'avance.
// Une autre se prépare donc à chaque retour à l'accueil (D55).
using System.Diagnostics;
using System.Reflection;
using PKForge.App.Services;
using PKForge.App.ViewModels;
using PKForge.App.Views;
using PKForge.Chrome;
using PKForge.Domain;
using SkiaSharp;

namespace PKForge.App.Hote;

public static class Avance
{
    // PKPROBE_AVANCE=0 : pour comparer.
    private static readonly bool Refusee = Environment.GetEnvironmentVariable("PKPROBE_AVANCE") == "0";

    public static bool Finie => s_pages.Count == 0 && (s_boites is null || BoxBrowserPage.HasPageAhead);

    /// <summary>L'étagère est prête : les pages se construisent quand le joueur ne fait rien.</summary>
    public static void Pages(IServiceProvider services, IMauiContext contexte)
    {
        if (Refusee) return;
        s_boites = () => Boites(services, contexte);
        s_pages.Enqueue(Menu);
        s_pages.Enqueue(() => Boites(services, contexte));
        s_pages.Enqueue(() => Construire<BankPage>(services, contexte));
        s_pages.Enqueue(() => Construire<SaveLibraryPage>(services, contexte));
    }

    /// <summary>L'étagère est prête.</summary>
    public static void Save(IServiceProvider services)
    {
        if (Refusee) return;
        if (services.GetRequiredService<SavePickerViewModel>().Saves.FirstOrDefault() is not { } save) return;
        var moteur = services.GetRequiredService<ISaveEngine>();
        var acces = services.GetRequiredService<ISaveFileAccess>();
        new Thread(() =>
        {
            long t = Stopwatch.GetTimestamp();
            try
            {
                var octets = acces.ReadAsync(save.DocumentId, default).AsTask().GetAwaiter().GetResult();
                using var session = moteur.OpenSession(octets, save.EngineHint);
                _ = session.Snapshot;
                SaveDexDigest.Read(session);
                session.GetTrainer();
                PkProbe.Out.Log($"avance : premiere save ouverte a part en {Vite.Ms(t):F0} ms");
                Icones();
                Cri();
                Balls(services);
            }
            catch (Exception e)
            {
                // L'ouverture par le joueur dira la même chose, à l'écran.
                PkProbe.Out.Log($"avance : {e.GetType().Name} {e.Message}");
            }
        }, 1024 * 1024) { IsBackground = true, Name = "avance" }.Start();
    }

    /// <summary>
    /// Un cri téléchargé puis ouvert, sans être joué : le premier du run 59 a figé le parc 2 s
    /// (la liste de cris.pak, et 154 méthodes compilées). Par la vraie méthode de PKForge, dans un
    /// dossier à part.
    /// </summary>
    private static void Cri()
    {
        if (PokemonCries.Resolve(25, 0, 0, CryStyle.Latest) is not { } cri || !CrisLivres.Est(cri.Url) || CrisLivres.Current.NetworkAccess != NetworkAccess.Internet) return;
        long t = Stopwatch.GetTimestamp();
        string chemin = Path.Combine(FileSystem.CacheDirectory, "avance.ogg");
        var charger = typeof(CryService).GetMethod("DownloadAsync", BindingFlags.Instance | BindingFlags.NonPublic);
        if (charger?.Invoke(new CryService(), [cri, chemin, CancellationToken.None]) is not Task<bool> tache || !tache.GetAwaiter().GetResult())
        {
            PkProbe.Out.Log("ERREUR : avance, cri non charge");
            return;
        }
        var lecteur = new Android.Media.MediaPlayer();
        lecteur.SetDataSource(chemin);
        lecteur.Prepare();
        lecteur.Release();
        File.Delete(chemin);
        PkProbe.Out.Log($"avance : cri charge a part en {Vite.Ms(t):F0} ms");
    }

    /// <summary>Les icônes de la liste des Balls : 37 petits fichiers, 7 s sur le fil de l'écran la première fois (run 73).</summary>
    private static void Balls(IServiceProvider services)
    {
        long t = Stopwatch.GetTimestamp();
        var noms = services.GetRequiredService<IGameDataService>().BallNames;
        int n = 0;
        for (int i = 1; i < noms.Count; i++)
            if (noms[i].Length > 0 && BallIconCache.PathOf(i) is not null) n++;
        PkProbe.Out.Log($"avance : {n} icones de Balls en {Vite.Ms(t):F0} ms");
    }

    /// <summary>
    /// Les icônes des menus. PadMenu les teinte, les encode en PNG, les relit et en cherche le bord
    /// pixel par pixel : 0,66 s sur le fil de l'écran au premier menu d'un Pokémon (run 65). Il les
    /// garde ensuite, et sa méthode peut servir depuis un autre fil (elle prend un verrou).
    /// </summary>
    private static void Icones()
    {
        long t = Stopwatch.GetTimestamp();
        if (typeof(PadMenu).GetMethod("IconOf", BindingFlags.Static | BindingFlags.NonPublic) is not { } icone)
        {
            PkProbe.Out.Log("ERREUR : avance, PadMenu.IconOf introuvable");
            return;
        }
        SKImage? Une(string nom) => (SKImage?)icone.Invoke(null, [nom]);
        s_repetition = [.. MenuPokemon.Select(l => new PadMenuLine(l.Texte, l.Detail, Une(l.Icone)))];
        foreach (var e in PksmIconCatalog.Entries) Une(e.Name);
        PkProbe.Out.Log($"avance : {PksmIconCatalog.Entries.Count} icones de menu a part en {Vite.Ms(t):F0} ms");
    }

    // Les lignes du menu d'un Pokémon (BoxBrowserPage.ShowMonActionsAsync). Une ligne qui
    // changerait de texte coûterait seulement ses lettres à la première ouverture.
    private static readonly (string Texte, string Icone, string? Detail)[] MenuPokemon =
    [
        ("Summary", "info", null), ("Compare with…", "info", null), ("Edit", "editor", null), ("Evolve…", "evolve", null),
        ("Send to Poképark", "park", "It stays in this save too."), ("Set as widget partner", "park", "Shown by the home-screen widget."),
        ("Move", "move", null), ("Duplicate", "copy", "Into the next empty slot."), ("Send to Bank", "bank", "It leaves this save."),
        ("Copy to Bank", "copy", "The original stays here."), ("Send to another game…", "send", "It leaves this save."),
        ("Export .pk file", "export", null), ("Show as Showdown set", "script", null), ("Show as QR code", "qr", "Its Showdown set."),
        ("Show as .pk QR", "qr", "To scan with PKForge."), ("RNG / IVs", "dice", null), ("Lock / Unlock release", "padlock", null),
        ("Release", "release", null), ("Release to the Wilds", "release", "It may visit your Poképark."),
    ];
    private static volatile PadMenuLine[]? s_repetition;

    /// <summary>
    /// Ce menu dessiné une fois au GPU, sans l'afficher : ses lettres et ses icônes restent dans
    /// les caches de Skia. Son premier affichage prenait 1 s au run 66.
    /// </summary>
    private static void Repeter(PadMenuLine[] lignes)
    {
        long t = Stopwatch.GetTimestamp();
        var info = new SKImageInfo(DeviceDisplay.Largeur, DeviceDisplay.Hauteur);
        Ecran.Repeter(canvas =>
        {
            // Le haut puis le bas de la liste.
            foreach (int rangee in (int[])[0, 4])
                PadMenuPaint.Paint(canvas, info, new PadMenuScene("POKeMON", null, lignes, 2, 0, rangee, "Back"), BoxBrowserPage.PixelTypeface());
        });
        PkProbe.Out.Log($"avance : menu d'un Pokemon repete en {Vite.Ms(t):F0} ms");
    }

    private static readonly Queue<Action> s_pages = new();
    private static long s_calme;
    private static Action? s_boites;

    /// <summary>À chaque tour de boucle : construit la page suivante si l'accueil est au repos.</summary>
    public static void Tour(bool auRepos)
    {
        if (s_repetition is { } lignes) { s_repetition = null; s_pages.Enqueue(() => Repeter(lignes)); }
        bool boites = s_pages.Count == 0 && s_boites is not null && !BoxBrowserPage.HasPageAhead;
        if (s_pages.Count == 0 && !boites) return;
        if (!auRepos) { s_calme = 0; return; }
        if (s_calme == 0) s_calme = Stopwatch.GetTimestamp();
        // Au retour à l'accueil, le joueur va souvent appuyer tout de suite : attendre davantage.
        if (Vite.Ms(s_calme) < (boites ? 1_500 : 400)) return;
        if (boites) s_boites!(); else s_pages.Dequeue()();
        s_calme = 0;
    }

    /// <summary>Un menu peint à blanc : police, tailles de texte, formes.</summary>
    private static void Menu()
    {
        long t = Stopwatch.GetTimestamp();
        var info = new SKImageInfo(DeviceDisplay.Largeur, DeviceDisplay.Hauteur);
        using var surface = SKSurface.Create(info);
        PadMenuPaint.Paint(surface.Canvas, info, new PadMenuScene("Choose a save", "POKeMON", [new PadMenuLine("Open", "Play")], 1, 0, 0, "Back"), BoxBrowserPage.PixelTypeface());
        PkProbe.Out.Log($"avance : menu peint a blanc en {Vite.Ms(t):F0} ms");
    }

    private static void Construire<TPage>(IServiceProvider services, IMauiContext contexte) where TPage : Page
    {
        long t = Stopwatch.GetTimestamp();
        var page = services.GetRequiredService<TPage>();
        double construite = Vite.Ms(t);
        MettreEnPage(page, contexte);
        page.DisconnectHandlers();
        PkProbe.Out.Log($"avance : {typeof(TPage).Name} construite en {construite:F0} ms, mise en page en {Vite.Ms(t) - construite:F0} ms");
    }

    /// <summary>La page des boîtes est gardée, avec ses nœuds déjà mesurés, pour la prochaine save ouverte.</summary>
    private static void Boites(IServiceProvider services, IMauiContext contexte)
    {
        if (BoxBrowserPage.HasPageAhead) return;
        long t = Stopwatch.GetTimestamp();
        var page = BoxBrowserPage.BuildAhead(services);
        double construite = Vite.Ms(t);
        // Le panneau d'un Pokémon, caché jusqu'au premier curseur, prenait 0,2 s à ce moment-là
        // (run 67) : il est mesuré ici une fois ouvert, et retrouve ses mesures ensuite.
        if (typeof(BoxBrowserPage).GetField("_editorScroll", BindingFlags.Instance | BindingFlags.NonPublic)?.GetValue(page) is View panneau)
        {
            panneau.IsVisible = true;
            MettreEnPage(page, contexte);
            panneau.IsVisible = false;
        }
        else PkProbe.Out.Log("ERREUR : avance, panneau des boites introuvable");
        MettreEnPage(page, contexte);
        PkProbe.Out.Log($"avance : page des boites gardee, construite en {construite:F0} ms, mise en page en {Vite.Ms(t) - construite:F0} ms");
    }

    /// <summary>Mise en page sans être montrée : ses toiles ne sont pas peintes.</summary>
    internal static void MettreEnPage(Page page, IMauiContext contexte)
    {
        double d = DeviceDisplay.Densite, l = DeviceDisplay.Largeur / d, h = DeviceDisplay.Hauteur / d;
        IView vue = page;
        Noeud.De(page, contexte);
        vue.Measure(l, h);
        vue.Arrange(new Rect(0, 0, l, h));
    }
}
