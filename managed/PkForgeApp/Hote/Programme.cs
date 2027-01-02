// R1 : la vraie BoxBrowserPage de PKForge (mise en page MAUI comprise), sur l'hôte Vita.
//
// Usage : PkForgeApp <save> [--pk3 box1.pk3] [--libre]
//         PkForgeApp --accueil [--libre] : l'accueil de PKForge (Accueil.cs)
//   --pk3   : remplit une copie de travail de la save (toutes les boîtes) avec ces Pokémon,
//             pour mesurer des boîtes pleines. La save donnée n'est jamais modifiée.
//   --libre : après les mesures, l'écran se pilote aux boutons (START + SELECT pour finir).
//
// Le scénario joue des boutons et mesure chaque image. Sorties : ui.json, ui-*.png.
using System.Diagnostics;
using System.Text.Json;
using PKForge.App.Services;
using PKForge.App.ViewModels;
using PKForge.App.Views;
using SkiaSharp;

namespace PKForge.App.Hote;

public static partial class Programme
{
    private static readonly Dictionary<string, object> Rapport = [];
    private static GamepadRouter s_manette = null!;

    private sealed class Plateforme(IServiceProvider services, IApplication application) : IPlatformApplication
    {
        public IServiceProvider Services => services;
        public IApplication Application => application;
    }

    private static void Etape(string nom, long depuis)
    {
        double ms = Vite.Ms(depuis);
        Rapport[nom] = Math.Round(ms, 1);
        PkProbe.Out.Log($"{nom} : {ms:F1} ms, memoire {PkProbe.Out.ProcessMemory() / 1024 / 1024} Mo");
    }

    public static int Main(string[] args)
    {
        PkProbe.Out.Log($"PkForgeApp : debut a {PkProbe.Out.UptimeMs():F0} ms ({(PkProbe.Out.OnMono ? "mono" : "coreclr")})");
        if (args.Length == 0) { PkProbe.Out.Log("usage : PkForgeApp <save> [--pk3 box1.pk3] [--libre]"); return 2; }
        try { return Lancer(args); }
        catch (Exception erreur) { PkProbe.Out.Log($"ECHEC : {erreur}"); return 1; }
        finally { File.WriteAllText("ui.json", JsonSerializer.Serialize(Rapport)); }
    }

    private static int Lancer(string[] args)
    {
        Heure.Regler();
        MainThread.Installer();
        SynchronizationContext.SetSynchronizationContext(new ContexteInterface());
        long debut = Stopwatch.GetTimestamp(), t = debut;

        Aes128.Installer();
        // Un échec que PKForge rattrape n'était écrit que dans pkforge.log (run 72).
        AppLog.Written = (niveau, ligne) => { if (niveau is "ERROR" or "WARN") PkProbe.Out.Log($"PKForge {niveau} {ligne}"); };
        var maui = MauiProgram.CreateMauiApp();
        Etape("maui_build", t);

        t = Stopwatch.GetTimestamp();
        var contexte = new MauiContext(maui.Services);
        var app = (App)maui.Services.GetRequiredService<IApplication>();
        IPlatformApplication.Current = new Plateforme(maui.Services, app);
        UiScaleSetting.ApplyToPainters(DeviceDisplay.Largeur, DeviceDisplay.Hauteur);
        s_manette = maui.Services.GetRequiredService<GamepadRouter>();
        Etape("app", t);

        t = Stopwatch.GetTimestamp();
        if (!Ecran.Ouvrir()) return 1;
        Etape("ecran", t);

        if (args.Contains("--accueil")) return Accueil(app, maui.Services, contexte, args, debut);

        t = Stopwatch.GetTimestamp();
        int pk3 = Array.IndexOf(args, "--pk3");
        Explorateur.Chemin = pk3 >= 0 ? Remplir(args[0], args[pk3 + 1]) : args[0];
        Etape("copie_de_travail", t);

        t = Stopwatch.GetTimestamp();
        var modele = maui.Services.GetRequiredService<BoxBrowserViewModel>();
        modele.OpenSaveCommand.Execute(null);
        if (!Attendre(() => !modele.IsBusy, 300_000) || modele.Save is null) { PkProbe.Out.Log($"ECHEC : save non ouverte ({modele.Status})"); return 1; }
        Etape("save_ouverte", t);

        t = Stopwatch.GetTimestamp();
        var page = maui.Services.GetRequiredService<BoxBrowserPage>();
        Etape("page_construite", t);

        t = Stopwatch.GetTimestamp();
        var pile = new NavigationPage(page);
        var fenetre = new Window(pile);
        app.AddLogicalChild(fenetre); // les styles de l'app descendent jusqu'aux contrôles
        Ecran.Montrer(pile, contexte);
        Etape("noeuds", t);
        ((IPageController)pile).SendAppearing();
        var premiere = Ecran.Image();
        Etape("premiere_image", t);
        Decrire("premiere image", premiere);
        Rapport["demarrage_total"] = Math.Round(Vite.Ms(debut), 1);
        Etape("total_depuis_main", debut);

        Calmer("chargement des sprites", 60_000);
        Ecran.Capturer("ui-1-boite.png");

        // Premier Pokémon choisi : le panneau d'édition se remplit.
        Jouer("curseur, 1re fois", 1, PadButton.Right);
        Calmer("panneau", 60_000);
        Ecran.Capturer("ui-2-editeur.png");
        // --court : l'endurance seule, sans le scénario.
        int longue = Array.IndexOf(args, "--endurance");
        if (args.Contains("--court"))
        {
            if (longue >= 0) Endurance(modele, int.Parse(args[longue + 1]));
            Rejouer(args);
            return 0;
        }
        Jouer("curseur", 24, PadButton.Right, PadButton.Right, PadButton.Down, PadButton.Left, PadButton.Left, PadButton.Up);
        Ecran.ToutRedessiner = true;
        Jouer("curseur, tout redessine", 6, PadButton.Right, PadButton.Down, PadButton.Left, PadButton.Up);
        Ecran.ToutRedessiner = false;
        Jouer("changement de boite", 8, PadButton.R, PadButton.R, PadButton.L, PadButton.L);
        Calmer("boites", 30_000);
        Ecran.Capturer("ui-3-boites.png");
        Jouer("ouvrir et fermer Tools", 4, PadButton.X, PadButton.B);
        Jouer("Tools", 1, PadButton.X);
        Calmer("Tools", 30_000);
        Ecran.Capturer("ui-4-tools.png");
        Jouer("curseur dans Tools", 8, PadButton.Right, PadButton.Down, PadButton.Left, PadButton.Up);
        Jouer("retour", 1, PadButton.B);
        Jouer("menu du Pokemon", 1, PadButton.Start);
        Calmer("menu", 30_000);
        Ecran.Capturer("ui-5-menu.png");
        Jouer("curseur dans le menu", 8, PadButton.Down, PadButton.Down, PadButton.Up);
        Jouer("fermer le menu", 1, PadButton.B);
        // Run 46 : prendre un Pokémon ralentissait, le poser écrit la save de travail (SHA-256).
        Jouer("prendre un Pokemon", 1, PadButton.A);
        Ecran.Capturer("ui-6-pris.png");
        Jouer("curseur, Pokemon pris", 6, PadButton.Right, PadButton.Down, PadButton.Left);
        Jouer("poser le Pokemon", 1, PadButton.A);
        Calmer("pose", 60_000);
        // L'écriture finit hors du thread d'interface (patches/pkforge/0007), après la dernière image (run 52).
        bool posee = Attendre(() => File.Exists(Path.Combine("data", "boites.out.sav")), 30_000);
        PkProbe.Out.Log($"apres la pose : {(posee ? "save de travail ecrite" : "ECHEC, rien d'ecrit")} ({modele.Status})");
        Ecran.Capturer("ui-7-pose.png");
        Jouer("ouvrir Save data", 1, PadButton.Y);
        Calmer("Save data", 30_000);
        Ecran.Capturer("ui-8-save-data.png");
        Jouer("fermer Save data", 1, PadButton.B);
        // Run 47 : la fiche du dresseur (Name puis Trainer) ne s'enregistrait plus, faute de mémoire.
        Jouer("ouvrir la fiche du dresseur", 1, PadButton.Y);
        Jouer("fiche du dresseur", 2, PadButton.A, PadButton.Down);
        Jouer("changer le dresseur", 1, PadButton.A);
        Calmer("dresseur", 60_000);
        bool change = modele.Status == "Trainer switched.";
        PkProbe.Out.Log($"fiche du dresseur : {(change ? "modifiee" : "ECHEC")} ({modele.Status})");
        Ecran.Capturer("ui-9-dresseur.png");
        // Run 48 : cette fenêtre plantait en se fermant. Sur la Vita le clavier s'ouvre pour de
        // vrai ; en G0, PKPROBE_CLAVIER tape un nom et le valide.
        Jouer("ouvrir la saisie du nom", 2, PadButton.Up, PadButton.A);
        Calmer("saisie", 30_000);
        PkProbe.Out.Log($"saisie du nom : {(Clavier.Champ is null ? "clavier ferme" : "clavier ouvert")}, page haute de {Ecran.HauteurUtile} ({modele.Status})");
        Ecran.Capturer("ui-11-saisie.png");
        if (Clavier.Champ is not null) Jouer("annuler la saisie", 1, PadButton.B);
        Calmer("saisie fermee", 30_000);
        bool saisie = Clavier.Champ is null && Ecran.HauteurUtile == DeviceDisplay.Hauteur;
        PkProbe.Out.Log($"saisie du nom : {(saisie ? "fermee" : "ECHEC, encore ouverte")} ({modele.Status})");
        Jouer("fermer la fiche", 2, PadButton.B);
        Calmer("fin", 30_000);

        // Le tactile : un appui sur une case, puis un glissement dans le panneau d'édition.
        Glisser("toucher une case", new SKPoint(200, 230), new SKPoint(200, 230));
        Calmer("toucher", 30_000);
        Ecran.Capturer("ui-12-toucher.png");
        Glisser("glisser dans le panneau", new SKPoint(720, 400), new SKPoint(720, 200));
        Calmer("glisser", 30_000);
        Ecran.Capturer("ui-13-glisser.png");

        // Toutes les boîtes, puis un second tour : la mémoire doit monter une fois, pas deux.
        for (int tour = 1; tour <= 2; tour++)
        {
            Jouer($"tour {tour} des boites", 28, PadButton.R, PadButton.Down);
            Calmer("sprites", 5_000);
            Memoire($"le tour {tour} des boites");
        }
        Ecran.Capturer("ui-10-tour.png");

        // Run 49 : la création, l'évolution et l'ajout d'un objet figeaient l'app.
        Jouer("case vide", 1, PadButton.A);
        Calmer("case vide", 30_000);
        Jouer("creer un Pokemon", 1, PadButton.A);
        Calmer("choix de l'espece", 30_000);
        // Run 51 : le Pokédex remplit sa liste plus tard, et l'appui tombait dans le vide.
        long liste = Stopwatch.GetTimestamp();
        int fenetres = Transition.Demandes;
        do
        {
            Jouer("espece", 1, PadButton.A);
            Calmer("reglages", 30_000);
        }
        while (Transition.Demandes == fenetres && Vite.Ms(liste) < 60_000);
        PkProbe.Out.Log($"Pokedex : espece choisie apres {Vite.Ms(liste):F0} ms");
        Ecran.Capturer("ui-14-creer.png");
        Jouer("creation", 1, PadButton.A);
        Calmer("creation", 120_000);
        bool cree = modele.Selected is { IsEmpty: false };
        PkProbe.Out.Log($"creation : {(cree ? "faite" : "ECHEC")} ({modele.Status})");
        Jouer("menu du Pokemon cree", 1, PadButton.Start);
        Calmer("menu", 30_000);
        Jouer("Evolve", 3, PadButton.Right, PadButton.Down, PadButton.A);
        Calmer("carte d'evolution", 30_000);
        Ecran.Capturer("ui-15-evolution.png");
        int avant = modele.Selected?.Species ?? 0;
        Jouer("evolution", 1, PadButton.A);
        Calmer("evolution", 120_000);
        bool evolue = modele.Selected is { } fini && fini.Species != avant;
        PkProbe.Out.Log($"evolution : {(evolue ? "faite" : "ECHEC")} ({modele.Status})");
        Ecran.Capturer("ui-16-evolue.png");
        Jouer("ouvrir le sac", 5, PadButton.Y, PadButton.Right, PadButton.Right, PadButton.Right, PadButton.A);
        Calmer("sac", 30_000);
        Jouer("ajouter un objet", 1, PadButton.Y);
        Calmer("objets", 30_000);
        Ecran.Capturer("ui-17-objets.png");
        Jouer("fermer le sac", 3, PadButton.B);
        Calmer("sac ferme", 30_000);
        Memoire("la creation, l'evolution et le sac");

        // L'écran au repos ne doit rien redessiner.
        int dessinees = 0;
        for (int i = 0; i < 60; i++) if (Tour().Dessinee) dessinees++;
        Rapport["repos_images_dessinees"] = dessinees;
        PkProbe.Out.Log($"au repos : {dessinees} image(s) dessinee(s) sur 60 tours");
        PkProbe.Out.Log($"PkForgeApp : scenario fini, memoire {PkProbe.Out.ProcessMemory() / 1024 / 1024} Mo, GC {GC.GetTotalMemory(false) / 1024 / 1024} Mo");
        PkProbe.Out.Log(Ecran.EcranNoir ? "R1: ECHEC, ecran noir" : !posee ? "R1: ECHEC, Pokemon non pose" : !saisie ? "R1: ECHEC, saisie non fermee" : Garde.Erreurs > 0 ? "R1: ECHEC, erreurs d'ecran" : !cree ? "R1: ECHEC, creation" : !evolue ? "R1: ECHEC, evolution" : change ? "R1: OK" : "R1: ECHEC, dresseur non modifie");
        PkProbe.Out.Log($"peintures au CPU (calques) : {Ecran.AuCpu}");

        Rejouer(args);
        if (longue >= 0) Endurance(modele, int.Parse(args[longue + 1]));
        if (args.Contains("--libre")) Libre();
        return 0;
    }

    /// <summary>
    /// Une longue partie en raccourci (run 50 : « tout s'accumule ») : les mêmes gestes à chaque
    /// tour. La mémoire et les durées du dernier doivent rester celles du deuxième.
    /// </summary>
    private static void Endurance(BoxBrowserViewModel modele, int tours)
    {
        for (int i = 1; i <= tours; i++)
        {
            Jouer("endurance, curseur", 4, PadButton.Right, PadButton.Down, PadButton.Left, PadButton.Up);
            Jouer("endurance, boite", 1, i % 2 == 0 ? PadButton.L : PadButton.R);
            foreach (var ouvrir in new[] { PadButton.Start, PadButton.X, PadButton.Y })
            {
                Jouer($"endurance, fenetre {ouvrir}", 1, ouvrir);
                Calmer("fenetre", 10_000);
                Jouer("endurance, fermer", 1, PadButton.B);
                Calmer("fermee", 10_000);
            }
            long t = Stopwatch.GetTimestamp();
            modele.EditShiny = !modele.EditShiny;
            modele.SaveEditCommand.Execute(null);
            bool finie = Attendre(() => !modele.IsBusy, 60_000);
            double ecriture = Vite.Ms(t);
            Calmer("chromatique", 10_000);
            PkProbe.Out.Log($"endurance {i} : chromatique {(finie ? modele.Status : "ECHEC, trop long")} en {ecriture:F0} ms, {GC.CollectionCount(1)} ramassages complets");
            // Sans ramassage forcé : ce que voit un joueur, et ce que le GC laisse s'accumuler.
            PkProbe.Out.Log($"memoire au tour {i} : {PkProbe.Out.ProcessMemory() / 1048576} Mo, dont GC {GC.GetTotalMemory(false) / 1048576} Mo, {GC.CollectionCount(0)}/{GC.CollectionCount(1)} ramassages");
        }
        Memoire("l'endurance");
    }

    /// <summary>
    /// Une copie de la save dont toutes les boîtes contiennent les Pokémon de <paramref name="pk3"/>
    /// (30 fois 80 ou 100 octets, managed/PkProbe/box1.pk3), décalés d'une boîte à l'autre.
    /// </summary>
    private static string Remplir(string save, string pk3)
    {
        var octets = File.ReadAllBytes(save);
        if (!PKHeX.Core.SaveUtil.TryGetSaveFile(octets, out var sav)) throw new InvalidDataException($"save non reconnue : {save}");
        var donnees = File.ReadAllBytes(pk3);
        int taille = donnees.Length / 30;
        var modeles = Enumerable.Range(0, 30).Select(i => new PKHeX.Core.PK3(donnees.AsSpan(i * taille, taille).ToArray())).ToArray();
        for (int boite = 0; boite < sav.BoxCount; boite++)
            for (int place = 0; place < 30; place++)
            {
                // Une place libre là où le curseur finit après les tours : on y crée un Pokémon.
                if (boite == sav.BoxCount - 1 && place == 6) { sav.SetBoxSlotAtIndex(sav.BlankPKM, boite, place, PKHeX.Core.EntityImportSettings.None); continue; }
                var pk = modeles[(place + boite * 7) % 30];
                if (boite > 1)
                {
                    // Une espèce différente par place : tous les sprites passent (mémoire, run 48).
                    pk = (PKHeX.Core.PK3)pk.Clone();
                    pk.Species = (ushort)(boite * 30 + place - 59);
                    pk.RefreshChecksum();
                }
                sav.SetBoxSlotAtIndex(pk, boite, place, PKHeX.Core.EntityImportSettings.None);
            }
        var copie = Path.Combine("data", "boites.sav");
        File.Delete(Path.Combine("data", "boites.out.sav")); // celle du lancement d'avant : le scénario vérifie la sienne
        File.WriteAllBytes(copie, sav.Write().ToArray());
        return copie;
    }

    /// <summary>
    /// Ce qui reste en mémoire une fois les déchets ramassés : un chiffre qui monte d'un bouton
    /// à l'autre est une fuite (run 47). En G0, avec PKPROBE_MALLOC_STATS=1.
    /// </summary>
    private static void Memoire(string quand)
    {
        long avant = PkProbe.Out.ProcessMemory();
        for (int i = 0; i < 2; i++) { GC.Collect(); GC.WaitForPendingFinalizers(); }
        PkProbe.Out.Log($"memoire apres {quand} : {avant / 1048576} Mo, {PkProbe.Out.ProcessMemory() / 1048576} Mo sans les dechets, dont GC {GC.GetTotalMemory(false) / 1048576} Mo");
    }

    /// <summary>Un tour de boucle : ce que ferait l'app en continu.</summary>
    private static Ecran.Bilan Tour()
    {
        MainThread.Vider();
        DispatcherVita.Instance.Echeances();
        Horloge.Instance.Image();
        VsyncLoop.Image();
        Clavier.Image();
        Tactile.Image();
        Android.Media.MediaPlayer.Image();
        var b = Ecran.Image();
        Avance.Tour(!b.Dessinee && s_pile is not null && Devant is HomePage);
        return b;
    }

    private static bool Attendre(Func<bool> fini, int max)
    {
        long t = Stopwatch.GetTimestamp();
        while (!fini())
        {
            if (Vite.Ms(t) > max) return false;
            if (PkProbe.Out.OnMono) PkProbe.Native.Pouls();
            MainThread.Vider();
            DispatcherVita.Instance.Echeances();
            Thread.Sleep(2);
        }
        return true;
    }

    /// <summary>Tourne jusqu'à ce que plus rien ne change pendant 400 ms (sprites, légalité…).</summary>
    private static void Calmer(string quoi, int max)
    {
        long t = Stopwatch.GetTimestamp(), dernier = t;
        int images = 0;
        double pire = 0;
        Ecran.Bilan pireImage = default;
        var toiles = new Dictionary<string, List<double>>();
        Ecran.SurToile = (vue, ms) => { if (!toiles.TryGetValue(vue, out var l)) toiles[vue] = l = []; l.Add(ms); };
        while (Vite.Ms(dernier) < 400 && Vite.Ms(t) < max)
        {
            long tour = Stopwatch.GetTimestamp();
            var b = Tour();
            if (Vite.Ms(tour) is var ms && ms > pire) (pire, pireImage) = (ms, b);
            if (b.Dessinee) { images++; dernier = Stopwatch.GetTimestamp(); }
            else Thread.Sleep(4);
        }
        // Un gel vu par le joueur, et où il s'est passé : le reste est du code de PKForge.
        if (pire > 300) Decrire($"  gel de {pire:F0} ms, dont l'image", pireImage);
        Ecran.SurToile = null;
        if (images > 60) PkProbe.Out.Log($"{quoi} : ne se repose pas, toiles {string.Join(", ", toiles.OrderByDescending(t => t.Value.Count).Take(4).Select(t => $"{t.Key} {t.Value.Count} fois, mediane {t.Value.Order().ElementAt(t.Value.Count / 2):F1} ms"))}");
        PkProbe.Out.Log($"{quoi} : calme apres {Vite.Ms(t) - Vite.Ms(dernier):F0} ms, {images} images");
    }

    private static void Decrire(string nom, Ecran.Bilan b) => PkProbe.Out.Log(
        $"{nom} : {b.TotalMs:F1} ms = mise en page {b.PlacementMs:F1} + positions {b.PositionsMs:F1} + toiles {b.ToilesMs:F1} + dessin {b.DessinMs:F1} + affichage {b.AffichageMs:F1}" +
        $" ; {b.Mesures} mesures, {b.Placements} placements, {b.Toiles} toiles, {b.Dessins} noeuds dessines, {b.Surface * 100:F0} % de l'ecran");

    /// <summary>
    /// Joue des boutons et mesure, pour chacun, le temps du bouton à l'écran (code de PKForge et
    /// première image), puis les images qui suivent (animations) pendant 250 ms au plus.
    /// </summary>
    private static void Jouer(string nom, int fois, params PadButton[] boutons)
    {
        var action = new List<double>();
        var reponse = new List<Ecran.Bilan>();
        var suite = new List<Ecran.Bilan>();
        var toiles = new Dictionary<string, (int N, double Ms)>();
        Ecran.SurToile = (vue, ms) => { toiles.TryGetValue(vue, out var c); toiles[vue] = (c.N + 1, c.Ms + ms); };
        for (int i = 0; i < fois; i++)
        {
            var bouton = boutons[i % boutons.Length];
            long t = Stopwatch.GetTimestamp();
            Tactile.Arreter(); // comme la vraie file (Entrees.Tenir)
            s_manette.Dispatch(bouton);
            double ms = Vite.Ms(t);
            Ecran.Bilan b = Tour();
            action.Add(ms + b.TotalMs);
            // Run 48 : un appui à 6 s dans un tour de boîtes, sans moyen de savoir où il est passé.
            if (ms + b.TotalMs > 500) Decrire($"  appui {i + 1} ({bouton}) : code de PKForge {ms:F0} ms, puis image", b);
            if (b.Dessinee) reponse.Add(b);
            s_manette.DispatchRelease(bouton);
            long apres = Stopwatch.GetTimestamp();
            int vides = 0;
            while (vides < 5 && Vite.Ms(apres) < 250)
            {
                var s = Tour();
                if (s.Dessinee) { suite.Add(s); vides = 0; }
                else { vides++; Thread.Sleep(2); }
            }
        }
        Ecran.SurToile = null;
        action.Sort();
        if (PkProbe.Out.OnMono) PkProbe.Native.GpuStats(reponse.Count + suite.Count); // appels GL et mémoire libre
        PkProbe.Out.Log($"{nom} x{fois} : bouton a l'ecran {action[action.Count / 2]:F1} ms (pire {action[^1]:F1})");
        Rapport[nom] = new Dictionary<string, object> { ["median_ms"] = action[action.Count / 2], ["pire_ms"] = action[^1], ["suite_images"] = suite.Count };
        if (reponse.Count > 0) Decrire("  1re image, moyenne", Moyenne(reponse));
        if (suite.Count > 0) Decrire($"  {suite.Count} images ensuite, moyenne", Moyenne(suite));
        foreach (var (vue, c) in toiles.OrderByDescending(x => x.Value.Ms).Take(4)) PkProbe.Out.Log($"    toile {vue} : {c.N} fois, {c.Ms / c.N:F1} ms");
    }

    private static bool s_capturerDefilement;
    private static int s_defilements;

    /// <summary>Un doigt qui fait défiler vers le bas puis vers le haut, 8 pixels par image : le prix d'une image.</summary>
    private static void Defilement(string nom, SKPoint de)
    {
        var images = new List<Ecran.Bilan>();
        Tactile.Poser(0, de.X, de.Y);
        for (int i = 1; i <= 40; i++)
        {
            Tactile.Deplacer(0, de.X, de.Y - 8 * (i <= 30 ? i : 60 - i));
            var b = Tour();
            if (b.Dessinee) images.Add(b);
            if (i == 20 && s_capturerDefilement) Ecran.Capturer($"bouton-{++s_defilements:D2}a-defile.png");
        }
        Tactile.Lever(0, de.X, de.Y - 160);
        Calmer(nom, 3_000);
        if (images.Count == 0) { PkProbe.Out.Log($"{nom} : rien n'a defile"); return; }
        Decrire($"{nom} : {images.Count} images, moyenne", Moyenne(images));
        // Les images d'après la copie du fond (Decor.cs) : la vitesse d'un défilement qui dure.
        if (images.Count > 20) Decrire($"{nom} : les 20 dernieres, {Decor.Copies} copies du fond, {Ecran.FondsVerifies} images verifiees, moyenne", Moyenne(images[^20..]));
    }

    /// <summary>La fiche lancée au doigt, puis une flèche pendant l'élan : la grille doit suivre tout de suite (D54).</summary>
    private static void Lancer()
    {
        Tactile.Poser(0, 760, 430);
        for (int i = 1; i <= 8; i++) { Tactile.Deplacer(0, 760, 430 - 12 * i); Tour(); Thread.Sleep(12); }
        Tactile.Lever(0, 760, 330);
        for (int i = 0; i < 3; i++) { Tour(); Thread.Sleep(12); }
        double grille = -1;
        long t = Stopwatch.GetTimestamp();
        Ecran.SurToile = (vue, _) => { if (grille < 0 && vue.EndsWith("/536x368")) grille = Vite.Ms(t); };
        Tactile.Arreter();
        s_manette.Dispatch(PadButton.Right);
        while (grille < 0 && Vite.Ms(t) < 5_000) { Tour(); Thread.Sleep(4); }
        s_manette.DispatchRelease(PadButton.Right);
        Ecran.SurToile = null;
        PkProbe.Out.Log($"fleche pendant l'elan : grille refaite apres {grille:F0} ms{(grille is < 0 or > 100 ? " : ERREUR" : "")}");
    }

    /// <summary>Un doigt posé, déplacé en cinq pas, puis levé : ce que ferait la file du tactile.</summary>
    private static void Glisser(string nom, SKPoint de, SKPoint vers)
    {
        long t = Stopwatch.GetTimestamp();
        Tactile.Poser(0, de.X, de.Y);
        for (int i = 1; i <= 5 && de != vers; i++)
        {
            Tour();
            Tactile.Deplacer(0, de.X + (vers.X - de.X) * i / 5, de.Y + (vers.Y - de.Y) * i / 5);
        }
        Tactile.Lever(0, vers.X, vers.Y);
        Tour();
        PkProbe.Out.Log($"{nom} : {Vite.Ms(t):F1} ms");
    }

    private static Ecran.Bilan Moyenne(List<Ecran.Bilan> l) => new(true, l.Average(b => b.PlacementMs), l.Average(b => b.PositionsMs), l.Average(b => b.ToilesMs),
        l.Average(b => b.DessinMs), l.Average(b => b.AffichageMs), (int)l.Average(b => b.Mesures), (int)l.Average(b => b.Placements), (int)l.Average(b => b.Dessins),
        (int)Math.Round(l.Average(b => b.Toiles)), l.Average(b => b.Surface));

    /// <summary>L'écran piloté à la main, jusqu'à dix minutes sans appui après un essai. START + SELECT pour finir.</summary>
    private static void Libre(double finSansAppuiMs = 600_000)
    {
        PkProbe.Out.Log("a toi : croix = A, rond = B, carre = X, triangle = Y ; START + SELECT pour finir");
        long t = Stopwatch.GetTimestamp();
        while (Vite.Ms(t) < finSansAppuiMs)
        {
            long debut = Stopwatch.GetTimestamp();
            int appuis = Entrees.Appuis, jit = Jit();
            MainThread.EnFileMs = 0;
            if (!Entrees.Traiter(s_manette)) { Bilan(); return; }
            double code = Vite.Ms(debut);
            Suivre();
            Ecran.Bilan b = default;
            Garde.Essayer("image", () => b = Tour());
            Noter(code, Vite.Ms(debut), b, Entrees.Appuis - appuis, Jit() - jit);
            if (Entrees.Appuis != appuis) t = debut;
            if (!b.Dessinee) Thread.Sleep(4);
        }
        Bilan();
        PkProbe.Out.Log("dix minutes sans appui : fin");
    }

    /// <summary>Skia lit-il une image par son chemin ? La liste des Balls est restée sans icônes sur la console (run 74).</summary>
    private static void ImageParChemin()
    {
        string chemin = System.IO.Path.Combine(FileSystem.CacheDirectory, "essai-image.png");
        using (var image = new SKBitmap(8, 8)) System.IO.File.WriteAllBytes(chemin, image.Encode(SKEncodedImageFormat.Png, 100).ToArray());
        using var parChemin = SKBitmap.Decode(chemin);
        using var parOctets = SKBitmap.Decode(System.IO.File.ReadAllBytes(chemin));
        PkProbe.Out.Log($"image par chemin : {(parChemin is null ? "ERREUR, non lue" : "lue")}, par octets : {(parOctets is null ? "non lue" : "lue")}");
        System.IO.File.Delete(chemin);
    }

    /// <summary>--boutons Y,B,Down… : rejoue une suite de boutons, pour retrouver un plantage.</summary>
    private static void Rejouer(string[] args)
    {
        int suite = Array.IndexOf(args, "--boutons"), rang = 0;
        if (suite < 0) return;
        ImageParChemin();
        foreach (var nom in args[suite + 1].Split(','))
        {
            PkProbe.Out.Log($"bouton {nom}");
            // « Bas » : fiche défilée en bas, qui y reste ; « T700x300 » : toucher ce point.
            if (nom == "Bas") { Tactile.Poser(0, 760, 430); for (int i = 1; i <= 40; i++) { Tactile.Deplacer(0, 760, 430 - 20 * i); Tour(); } Tactile.Lever(0, 760, -370); Calmer(nom, 3_000); Ecran.Capturer($"bouton-{++rang:D2}-{nom}.png"); continue; }
            if (nom[0] == 'T' && nom.Split('x') is [var tx, var ty]) { var ou = new SKPoint(int.Parse(tx[1..]), int.Parse(ty)); Glisser($"toucher {ou}", ou, ou); Calmer(nom, 3_000); Ecran.Capturer($"bouton-{++rang:D2}-{nom}.png"); continue; }
            if (nom == "Lance") { Lancer(); Calmer(nom, 3_000); Ecran.Capturer($"bouton-{++rang:D2}-{nom}.png"); continue; }
            if (nom == "Doigt") { s_capturerDefilement = true; Defilement("fiche au doigt", new(760, 430)); Ecran.Capturer($"bouton-{++rang:D2}-{nom}.png"); continue; }
            // « Theme » : les couleurs suivantes, l'accueil refait, et les accueils d'avant qui devraient être partis.
            if (nom == "Theme") { ChangerTheme(); continue; }
            if (Noeud.Verifier > 0) PkProbe.Out.Log($"{Noeud.Verifs} mises en page verifiees");
            Jouer($"bouton {nom}", 1, Enum.Parse<PadButton>(nom));
            Calmer(nom, s_profil ? 1_500 : 10_000);
            if (s_profil) continue; // profil : rien que les images
            Ecran.Capturer($"bouton-{++rang:D2}-{nom}.png");
            Memoire(nom);
        }
    }

    private static readonly List<WeakReference> s_accueils = [];

    private static void ChangerTheme()
    {
        s_accueils.Add(new WeakReference(s_pile.RootPage));
        var themes = PKForge.Chrome.ColorThemes.All;
        int rang = themes.ToList().FindIndex(t => t.Id == PKForge.Chrome.ColorTheme.Current.Id);
        ColorThemeSetting.Set(themes[(rang + 1) % themes.Count]);
        _ = ((App)Application.Current!).ReloadForThemeAsync();
        Calmer("theme", 10_000);
        Memoire($"theme {PKForge.Chrome.ColorTheme.Current.Id}");
        var vivants = s_accueils.Where(a => a.IsAlive).ToArray();
        PkProbe.Out.Log($"  accueils d'avant encore en memoire : {vivants.Length} sur {s_accueils.Count}");
        if (vivants.Length > 0 && Environment.GetEnvironmentVariable("PKPROBE_FUITES") == "1")
            PkProbe.Out.Log($"    retenu par :\n      {(vivants[0].Target is { } o ? Fuites.Chemin(o) : null) ?? "aucun champ statique (pile, code natif)"}");
    }

    private static int Jit() => PkProbe.Out.OnMono ? PkProbe.Native.JitCount() : 0;

    // Des sommes et un compte par milliseconde : trier 1 000 images d'un coup coûtait 60 ms (run 59).
    private static readonly int[] s_durees = new int[2_000];
    private static Ecran.Bilan s_somme;
    private static int s_images, s_lents, s_jit;

    /// <summary>Un tour de la boucle pendant la partie : le détail des tours lents, et de quoi faire la moyenne du reste.</summary>
    private static void Noter(double code, double total, Ecran.Bilan b, int appuis, int jit)
    {
        s_jit += jit;
        if (!b.Dessinee && total < 50) return;
        s_images++;
        s_durees[Math.Clamp((int)total, 0, s_durees.Length - 1)]++;
        s_somme = new(true, s_somme.PlacementMs + b.PlacementMs, s_somme.PositionsMs + b.PositionsMs, s_somme.ToilesMs + b.ToilesMs, s_somme.DessinMs + b.DessinMs,
            s_somme.AffichageMs + b.AffichageMs, s_somme.Mesures + b.Mesures, s_somme.Placements + b.Placements, s_somme.Dessins + b.Dessins, s_somme.Toiles + b.Toiles, s_somme.Surface + b.Surface);
        // 300 lignes au plus : le log part sur la carte mémoire, il ne doit pas ralentir la partie.
        if (total > 200 && s_lents++ < 300)
            Decrire($"  tour lent de {total:F0} ms ({appuis} appuis, {code:F0} ms de code de PKForge, {MainThread.EnFileMs:F0} ms de travail en file, {jit} methodes compilees ; {ALaManette?.GetType().Name}), dont l'image", b);
    }

    private static void ResumerTours()
    {
        if (s_images == 0) return;
        int n = s_images;
        var t = s_somme;
        Decrire($"  {n} images, mediane {Rang(n / 2)} ms, une sur dix au-dela de {Rang(n * 9 / 10)}, {s_jit} methodes compilees ; moyenne",
            new(true, t.PlacementMs / n, t.PositionsMs / n, t.ToilesMs / n, t.DessinMs / n, t.AffichageMs / n, t.Mesures / n, t.Placements / n, t.Dessins / n, t.Toiles / n, t.Surface / n));
        Array.Clear(s_durees);
        s_somme = default;
        s_images = 0;
        s_jit = 0;

        int Rang(int rang)
        {
            int ms = 0;
            for (int vues = s_durees[0]; vues <= rang && ms < s_durees.Length - 1; vues += s_durees[++ms]) { }
            return ms;
        }
    }

    private static readonly bool s_profil = Environment.GetEnvironmentVariable("PKPROBE_SAMPLE") is not null;
    private static long s_suivi = Stopwatch.GetTimestamp(), s_menage = Stopwatch.GetTimestamp();

    /// <summary>
    /// Pendant la partie : la mémoire et la durée d'une image toutes les 30 s (« tout
    /// s'accumule », run 50), et un ramassage avant que le tas soit plein. Les images de Skia
    /// ne pèsent presque rien pour le GC : il ne se presse pas de les rendre.
    /// </summary>
    private static void Suivre()
    {
        if (Vite.Ms(s_suivi) < 2_000) return;
        long memoire = PkProbe.Out.ProcessMemory() >> 20;
        // Un ramassage fige l'écran une demi-seconde. Au run 59, la mémoire utile avait dépassé 135 Mo,
        // et il revenait toutes les 20 s pour rien : il faut maintenant 12 Mo de plus qu'après le dernier.
        // Le plancher suit la mémoire quand elle descend : Skia rend ses images un peu après le ramassage.
        // Près du plein (184 Mo de tas morcelé et environ 25 de gros objets, D61), un ramassage toutes les 2 minutes au plus.
        s_plancher = Math.Min(s_plancher, memoire);
        double menage = Vite.Ms(s_menage);
        bool plein = memoire > Math.Max(167, s_plancher + 12) && menage > 20_000 || memoire > 182 && menage > 120_000;
        s_seconde += 2;
        if (s_seconde % 30 == 0 || plein)
            // Pas de GC.GetTotalMemory ici : il parcourt le tas, 150 ms d'arrêt (run 59).
            PkProbe.Out.Log($"suivi : {memoire} Mo, {GC.CollectionCount(0)}/{GC.CollectionCount(1)} ramassages, image {Ecran.DerniereMs:F0} ms, {Entrees.Appuis} appuis");
        if (s_seconde % 30 == 0) ResumerTours();
        if (s_seconde % 30 == 0 && PkProbe.Out.OnMono) PkProbe.Native.Chauffer(0);
        if (plein)
        {
            long t = Stopwatch.GetTimestamp();
            GC.Collect();
            s_plancher = PkProbe.Out.ProcessMemory() >> 20;
            PkProbe.Out.Log($"ramassage a la main : {memoire} -> {s_plancher} Mo en {Vite.Ms(t):F0} ms");
            s_menage = Stopwatch.GetTimestamp();
        }
        s_suivi = Stopwatch.GetTimestamp();
    }

    private static int s_seconde;
    private static long s_plancher;

    private static void Bilan() => PkProbe.Out.Log($"a la main : {Entrees.Appuis} appuis, {Garde.Erreurs} erreurs d'ecran");
}
