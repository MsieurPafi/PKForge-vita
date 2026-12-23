// L'accueil de PKForge : la HomePage d'origine, créée par App.CreateWindow comme sur Android.
//
// Les cartouches viennent du dossier saves/ de l'app, relié d'office au premier lancement ;
// Y et X en relient d'autres (Dossiers.cs). Le scénario passe de l'accueil aux boîtes, à
// Saves, à la Bank et au Poképark, et revient à chaque fois.
using System.Diagnostics;
using PKForge.App.Services;
using PKForge.App.ViewModels;
using PKForge.App.Views;
using PKForge.Domain;
using SkiaSharp;

namespace PKForge.App.Hote;

public static partial class Programme
{
    private const string CleRelie = "vita_saves_relie";
    private static NavigationPage s_pile = null!;

    private static Page Devant => s_pile.CurrentPage;

    private static int Accueil(App app, IServiceProvider services, IMauiContext contexte, string[] args, long debut)
    {
        // Une seule fois : si on l'oublie dans « Linked storage », il ne revient pas.
        if (!Preferences.Default.Get(CleRelie, false))
        {
            Directory.CreateDirectory(Explorateur.Saves);
            services.GetRequiredService<IWatchedRootStore>().AddRoot(new WatchedRoot(EmulatorKind.RetroArch, Explorateur.Saves, "saves"));
            Preferences.Default.Set(CleRelie, true);
        }

        long t = Stopwatch.GetTimestamp();
        var fenetre = (Window)((IApplication)app).CreateWindow(null);
        void Montrer()
        {
            s_pile = (NavigationPage)fenetre.Page!;
            Ecran.Montrer(s_pile, contexte);
            ((IPageController)s_pile).SendAppearing();
        }
        // Un nouveau thème de couleurs refait l'accueil (App.ReloadForThemeAsync).
        fenetre.PropertyChanged += (_, e) => { if (e.PropertyName == nameof(Window.Page) && fenetre.Page != s_pile) Montrer(); };
        Montrer();
        ((IWindow)fenetre).Created();
        Etape("accueil_construit", t);
        var premiere = Ecran.Image();
        Etape("premiere_image", t);
        Decrire("premiere image", premiere);
        Etape("total_depuis_main", debut);

        var modele = services.GetRequiredService<SavePickerViewModel>();
        Attendre(() => !modele.IsBusy, 120_000);
        Calmer("accueil", 30_000);
        Etape("etagere_prete", t);
        PkProbe.Out.Log($"accueil : {modele.Groups.Count} jeu(x), {modele.Saves.Count} save(s) ({modele.Status})");
        Ecran.Capturer("accueil-1.png");
        if (args.Contains("--boutons")) Rejouer(args);
        else Scenario(modele);
        if (args.Contains("--libre")) Libre();
        return 0;
    }

    private static void Scenario(SavePickerViewModel modele)
    {
        var echecs = new List<string>();
        void Verifier(bool bon, string quoi)
        {
            PkProbe.Out.Log($"{quoi} : {(bon ? "OK" : "ECHEC")} (page {Devant.GetType().Name})");
            if (!bon) echecs.Add(quoi);
        }

        // Premier lancement : le professeur parle, puis demande par où commencer.
        if (modele.ShowWizard)
        {
            // B termine la phrase en cours, passe à la suivante, puis ferme le menu : le nombre
            // d'appuis dépend de la vitesse de la machine.
            Jouer("bienvenue, phrase suivante", 1, PadButton.A);
            Calmer("bienvenue", 10_000);
            Ecran.Capturer("accueil-2-bienvenue.png");
            for (int i = 0; i < 15 && modele.ShowWizard; i++)
            {
                Jouer("bienvenue, suite", 1, PadButton.B);
                Calmer("bienvenue", 5_000);
            }
            Attendre(() => !modele.ShowWizard, 20_000);
            Calmer("bienvenue finie", 10_000);
            Verifier(!modele.ShowWizard, "bienvenue");
        }
        Verifier(modele.Groups.Count > 0, "cartouches");

        Jouer("choisir une cartouche", 1, PadButton.Right);
        Calmer("cartouche", 10_000);
        Ecran.Capturer("accueil-3-cartouche.png");
        for (int tour = 1; tour <= 2; tour++)
        {
            // Plusieurs saves du même jeu partagent une cartouche : un menu demande laquelle.
            int fenetres = Fenetres();
            // Au second tour, au doigt : les cartouches écoutent le tactile d'Android directement.
            if (tour == 2) Glisser("toucher la cartouche", new SKPoint(85, 245), new SKPoint(85, 245));
            else Jouer($"ouvrir la save, tour {tour}", 1, PadButton.A);
            Attendre(() => Devant is BoxBrowserPage || Fenetres() > fenetres, 60_000);
            if (Devant is not BoxBrowserPage)
            {
                Calmer("choix de la save", 5_000);
                Jouer($"choisir la save, tour {tour}", 1, PadButton.A);
                Attendre(() => Devant is BoxBrowserPage, 60_000);
            }
            Calmer("boites", 60_000);
            Verifier(Devant is BoxBrowserPage, "ouvrir les boites");
            Ecran.Capturer($"accueil-4-boites-{tour}.png");
            Revenir($"boites, tour {tour}");
        }
        Memoire("les deux tours");
        Ecran.Capturer("accueil-5-retour.png");

        // Les cartes du bas : Bank, Saves, Dex Autopilot, Poképark, Events, Settings.
        Aller<BankPage>("Bank", 0);
        Aller<SaveLibraryPage>("Saves", 1);
        Aller<PokeparkPage>("Pokepark", 3);
        Memoire("Bank, Saves et Pokepark");
        PkProbe.Out.Log(Ecran.EcranNoir ? "ACCUEIL: ECHEC, ecran noir" : Garde.Erreurs > 0 ? "ACCUEIL: ECHEC, erreurs d'ecran"
            : echecs.Count > 0 ? $"ACCUEIL: ECHEC, {string.Join(", ", echecs)}" : "ACCUEIL: OK");

        // PKForge pose ses menus dans la grille de la page.
        int Fenetres() => ((Devant as ContentPage)?.Content as Grid)?.Children.Count ?? 0;

        void Revenir(string nom)
        {
            Jouer($"retour ({nom})", 1, PadButton.B);
            Attendre(() => Devant is HomePage, 15_000);
            Calmer("retour", 15_000);
            Verifier(Devant is HomePage, $"retour a l'accueil ({nom})");
        }

        void Aller<T>(string nom, int carte) where T : Page
        {
            Jouer($"vers {nom}", 1, PadButton.Down);
            for (int i = 0; i < 6; i++) Jouer("carte", 1, PadButton.Left);
            for (int i = 0; i < carte; i++) Jouer("carte", 1, PadButton.Right);
            Jouer($"ouvrir {nom}", 1, PadButton.A);
            Attendre(() => Devant is T, 60_000);
            Calmer(nom, nom == "Pokepark" ? 10_000 : 15_000); // le parc bouge tout le temps, et son décor arrive après
            PkProbe.Out.Log($"{nom} : memoire {PkProbe.Out.ProcessMemory() >> 20} Mo");
            Verifier(Devant is T, $"ouvrir {nom}");
            Ecran.Capturer($"accueil-6-{nom}.png");
            Revenir(nom); // l'accueil remet le curseur sur l'étagère
        }
    }
}
