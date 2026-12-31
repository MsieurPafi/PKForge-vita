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
        if (PkProbe.Out.OnMono) PkProbe.Native.Chauffer(1);

        var modele = services.GetRequiredService<SavePickerViewModel>();
        Attendre(() => !modele.IsBusy, 120_000);
        Calmer("accueil", 30_000);
        Etape("etagere_prete", t);
        Avance.Save(services);
        // Après l'étagère, et non pendant : les pages la retardaient de 1,5 s (run 59).
        Avance.Pages(services, contexte);
        PkProbe.Out.Log($"accueil : {modele.Groups.Count} jeu(x), {modele.Saves.Count} save(s) ({modele.Status})");
        // La vraie app : ni parcours de test, ni fermeture au bout de dix minutes.
        if (args.Contains("--jouer")) { Libre(double.PositiveInfinity); return 0; }
        Ecran.Capturer("accueil-1.png");
        if (args.Contains("--pages-gardees"))
        {
            bool bon = EssaiPages.Lancer(services, contexte, tache => Attendre(() => tache.IsCompleted, 60_000));
            PkProbe.Out.Log($"PAGES GARDEES: {(bon ? "OK" : "ECHEC")}");
            return bon ? 0 : 1;
        }
        if (args.Contains("--fiabilite")) PkProbe.Out.Log($"FIABILITE: {(Fiabilite(services, modele) ? "OK" : "ECHEC")}");
        else if (args.Contains("--boutons"))
        {
            Pages();
            Rejouer(args);
        }
        else Scenario(modele);
        if (args.Contains("--libre")) Libre();
        return 0;
    }

    /// <summary>Le scénario mesure ce que voit un joueur qui a regardé l'accueil quelques secondes.</summary>
    private static void Pages()
    {
        long t = Stopwatch.GetTimestamp();
        while (!Avance.Finie && Vite.Ms(t) < 30_000) if (!Tour().Dessinee) Thread.Sleep(4);
        PkProbe.Out.Log($"pages {(Avance.Finie ? "pretes" : "PAS pretes")} apres {Vite.Ms(t):F0} ms de plus");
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
        Pages();
        Verifier(modele.Groups.Count > 0, "cartouches");
        Verifier(Tenter(SavesGardees, "saves gardees"), "saves gardees");
        Verifier(Tenter(ListeAllongee, "liste allongee puis defilee"), "liste allongee puis defilee");
        Verifier(Tenter(SonEntier, "son du badge"), "son du badge");

        Jouer("choisir une cartouche", 1, PadButton.Right);
        Calmer("cartouche", 10_000);
        Ecran.Capturer("accueil-3-cartouche.png");
        for (int tour = 1; tour <= 2; tour++)
        {
            Pages(); // la page des boîtes se refait après chaque retour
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
            if (tour == 2)
            {
                // Une carte de l'équipe soulevée, 225 ms par image au run 59 ; Rond la repose sans rien écrire.
                Jouer("vers l'equipe", 1, PadButton.L);
                Calmer("equipe", 2_000);
                Jouer("soulever", 1, PadButton.A);
                Cadence("equipe, carte soulevee", 0);
                Ecran.Capturer("accueil-5-equipe.png");
                Jouer("reposer", 1, PadButton.B);
                Calmer("reposer", 2_000);
                // La fiche du Pokémon, tirée au doigt : 43 ms par image au run 64 (D53).
                Jouer("vers la fiche", 2, PadButton.Right, PadButton.Left);
                Calmer("fiche", 1_000);
                Defilement("fiche au doigt", new(760, 430));
                // Le menu d'un Pokémon : 1 s à sa première ouverture au run 66.
                for (int fois = 1; fois <= 2; fois++)
                {
                    int avant = Fenetres();
                    long appui = Stopwatch.GetTimestamp();
                    Jouer($"menu du Pokemon, fois {fois}", 1, PadButton.Start);
                    Attendre(() => Fenetres() > avant, 5_000);
                    PkProbe.Out.Log($"menu du Pokemon, fois {fois} : ouvert en {Vite.Ms(appui):F0} ms");
                    Verifier(Fenetres() > avant, "menu du Pokemon");
                    Calmer("menu", 1_000);
                    Jouer("fermer le menu", 1, PadButton.B);
                    Attendre(() => Fenetres() == avant, 5_000);
                }
            }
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
            // Le premier appui peut fermer un message : le parc raconte ce qui s'est passé en l'absence du joueur.
            // Trois appuis n'ont pas suffi au run 59 : un appui finit la phrase, le suivant la ferme, et une annonce peut suivre.
            for (int appui = 0; appui < 12 && Devant is not HomePage; appui++)
            {
                Jouer($"retour ({nom})", 1, PadButton.B);
                Attendre(() => Devant is HomePage, 2_000);
            }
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
            if (nom == "Pokepark")
            {
                // Au run 63, « While you were away » a pris le zoom pour lui : la mesure ne valait rien.
                for (int appui = 0; appui < 20 && MessageDuParc(); appui++)
                {
                    Jouer("message du parc", 1, PadButton.B);
                    Attendre(() => !MessageDuParc(), 500);
                    if (!MessageDuParc()) Attendre(MessageDuParc, 1_500); // un autre peut suivre
                }
                Cadence("parc, vue normale", 0);
                Cadence("parc, dezoome", 1); // 4 images par seconde au run 57
                Ecran.Capturer("accueil-7-parc-dezoome.png");
                Cadence("parc, rezoome", -1);
            }
            Revenir(nom); // l'accueil remet le curseur sur l'étagère
        }
    }

    /// <summary>Une fiche ou un message du parc a la manette.</summary>
    private static bool MessageDuParc() => ALaManette is PokeparkCardOverlay;

    /// <summary>La page ou la fenêtre qui reçoit les boutons.</summary>
    private static IPadHandler? ALaManette =>
        (typeof(GamepadRouter).GetField("_stack", System.Reflection.BindingFlags.NonPublic | System.Reflection.BindingFlags.Instance)?.GetValue(s_manette)
            as List<IPadHandler>)?.LastOrDefault();

    /// <summary>Le temps d'une image du parc : le stick droit tenu 2 s, puis 2 s de mesure sans y toucher.</summary>
    private static void Cadence(string nom, float zoom)
    {
        long t = Stopwatch.GetTimestamp();
        s_manette.DispatchStick(0, 0, 0, zoom);
        while (zoom != 0 && Vite.Ms(t) < 2_000) Tour();
        s_manette.DispatchStick(0, 0, 0, 0);
        for (int i = 0; i < 5; i++) Tour();
        var images = new List<Ecran.Bilan>();
        t = Stopwatch.GetTimestamp();
        while (Vite.Ms(t) < 2_000) if (Tour() is { Dessinee: true } b) images.Add(b);
        if (images.Count == 0) { PkProbe.Out.Log($"{nom} : aucune image"); return; }
        var durees = images.Select(b => b.TotalMs).Order().ToArray();
        Decrire($"{nom}{(MessageDuParc() ? " (FAUSSE, un message est ouvert)" : "")} : {images.Count / 2} images par seconde, mediane {durees[durees.Length / 2]:F1} ms", Moyenne(images));
    }

    /// <summary>Un essai qui lève une exception est un échec de plus, pas la fin du scénario.</summary>
    private static bool Tenter(Func<bool> essai, string nom)
    {
        try { return essai(); }
        catch (Exception e)
        {
            PkProbe.Out.Log($"ERREUR : {nom} : {e.GetBaseException()}");
            return false;
        }
    }

    /// <summary>La plus récente des deux versions est lue, et aucune n'est perdue (fichiers d'essai, pas de vraie save).</summary>
    private static bool SavesGardees()
    {
        var dossier = Path.GetFullPath(Path.Combine("data", "essai-saves"));
        if (Directory.Exists(dossier)) Directory.Delete(dossier, recursive: true);
        Directory.CreateDirectory(dossier);
        string save = Path.Combine(dossier, "a.srm"), sortie = Coffre.Sortie(save);
        var acces = new FichiersDeSave();
        string Lire() => System.Text.Encoding.UTF8.GetString(acces.ReadAsync(save).Result.Span);
        void Ecrire(string texte) => acces.WriteAtomicallyAsync(save, System.Text.Encoding.UTF8.GetBytes(texte)).AsTask().Wait();
        string[] Cotes() => Directory.GetFiles(dossier, ".*.old");
        var hier = DateTime.UtcNow.AddDays(-1);

        File.WriteAllText(save, "emulateur 1");
        File.SetLastWriteTimeUtc(save, hier);
        Ecrire("pkforge 1");
        bool bon = Lire() == "pkforge 1" && File.ReadAllText(save) == "emulateur 1" && Cotes().Length == 0;
        // La partie continue dans l'émulateur : l'original redevient le plus récent.
        File.SetLastWriteTimeUtc(sortie, hier);
        File.WriteAllText(save, "emulateur 2");
        bon &= Lire() == "emulateur 2";
        Ecrire("pkforge 2");
        // L'écart entre les deux écritures peut être sous la précision du système de fichiers.
        File.SetLastWriteTimeUtc(save, hier);
        bon &= Lire() == "pkforge 2" && File.ReadAllText(save) == "emulateur 2" && Cotes() is [var cote] && File.ReadAllText(cote) == "pkforge 1";
        // PKForge demande d'effacer une save : elle est mise de côté.
        Android.Provider.DocumentsContract.DeleteDocument(new Android.Content.ContentResolver(), Android.Net.Uri.Parse(save));
        bon &= !File.Exists(save) && Cotes().Length == 2;
        Directory.Delete(dossier, recursive: true);
        return bon;
    }

    /// <summary>La fanfare du badge (3,84 s) va jusqu'au bout, et sa fin est annoncée à PKForge (D45).</summary>
    private static bool SonEntier()
    {
        // La copie dans le cache et le premier usage du lecteur ne comptent pas dans la durée (1,2 s au run 57).
        long t = Stopwatch.GetTimestamp();
        var pret = PKForge.App.Services.GameSound.Achievement.StartAsync();
        while (!pret.IsCompleted && Vite.Ms(t) < 10_000) { Tour(); Thread.Sleep(4); }
        if (!pret.IsCompletedSuccessfully || pret.Result is not { } fin) return false;
        PkProbe.Out.Log($"son du badge : pret en {Vite.Ms(t):F0} ms");
        t = Stopwatch.GetTimestamp();
        int images = 0;
        while (!fin.IsCompleted && Vite.Ms(t) < 10_000) { Tour(); images++; Thread.Sleep(4); }
        PkProbe.Out.Log($"son du badge : fini apres {Vite.Ms(t):F0} ms, {images} tours");
        return Vite.Ms(t) is > 3_600 and < 4_900; // 3 797 à 3 834 ms sur la console : le lecteur finit un peu avant
    }

    /// <summary>Une liste qui s'allonge et défile dans le même appui (EventFlagsEditor).</summary>
    private static bool ListeAllongee()
    {
        var liste = new CollectionView
        {
            ItemsSource = Enumerable.Range(0, 5).ToArray(),
            ItemTemplate = new DataTemplate(() => new Label { HeightRequest = 40, Text = "ligne" }),
        };
        var page = new ContentPage { Content = liste };
        _ = s_pile.PushAsync(page, false);
        Calmer("liste", 5_000);
        liste.ItemsSource = Enumerable.Range(0, 200).ToArray();
        liste.ScrollTo(150, position: ScrollToPosition.MakeVisible, animate: false);
        double y = ((ScrollView)liste.Content).ScrollY, attendu = 151 * 40 - liste.Height;
        Calmer("liste defilee", 5_000);
        _ = s_pile.PopAsync(false);
        Calmer("liste fermee", 5_000);
        PkProbe.Out.Log($"liste : defilee a {y:F0}, attendu {attendu:F0}");
        return Math.Abs(y - attendu) < 1;
    }
}
