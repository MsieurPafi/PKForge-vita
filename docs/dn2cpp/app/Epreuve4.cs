// Épreuve 4 de l'examen de dn2cpp : la durée. PkForgeApp <save> [--pk3 box1.pk3] --epreuve <minutes>
//   ou PkForgeApp --accueil --epreuve <minutes> : la plus grosse save de saves/, ouverte depuis l’accueil.
//
// Des gestes tirés au sort (graine fixe) pendant toute la durée, comme une longue partie : boîtes, fenêtres, sac,
// déplacements, éditions, créations, évolutions, tactile, pauses, save rouverte. Après chaque action, le résultat est
// vérifié ; à chaque tour, la save écrite est relue par PKHeX et comparée à l'écran, case par case.
// Une ligne « E4 minute » par minute (mémoire, verrous, pire geste). Tout s'arrête seul, sur « E4: OK » ou « E4: ECHEC ».
using System.Diagnostics;
using System.Security.Cryptography;
using PKForge.App.Services;
using PKForge.App.ViewModels;
using PKForge.App.Views;
using PKForge.Domain;
using SkiaSharp;

namespace PKForge.App.Hote;

public static partial class Programme
{
    private static class Epreuve4
    {
        private const double Gel = 10_000;      // ms : un geste plus long compte comme un gel
        private const long LibreVoulu = 20 * 1024; // Ko libres à la fin (examen)
        private const long Derive = 2 * 1024;   // Ko perdus au plus entre la dixième minute et la fin
        private const long DeriveMalloc = 4 * 1024; // le plus haut de malloc après la dixième minute, comparé à celui d'avant : les caches d'images montent et descendent de quelques Mo

        private static readonly Random Hasard = new(4);
        private static readonly PadButton[] Croix = [PadButton.Up, PadButton.Down, PadButton.Left, PadButton.Right];
        private static readonly Dictionary<string, (int Fois, int Echecs, double Pire)> Actions = [];
        private static BoxBrowserViewModel s_modele = null!;
        public static Func<bool>? Rouverture; // EpreuveAccueil
        private static int s_retours, s_gestes, s_gels, s_echecs, s_captures, s_lents;
        private static double s_pire;
        private static string s_ou = "", s_pireOu = "";
        private static bool s_dessine;
        private static long s_libreMin = long.MaxValue, s_mallocMax;

        private struct Memo
        {
            public long Libre, Cdram, Phycont, Tas, TasLibre, Malloc, MallocPris, Semaphores, Mutex;
            public override readonly string ToString() =>
                $"libre {Libre} Ko, CDRAM {Cdram}, PHYCONT {Phycont} ; tas GC {Tas} Ko dont {TasLibre} libres ; malloc {Malloc} Ko sur {MallocPris} ; {Semaphores} semaphores, {Mutex} mutex";
        }

        private static unsafe Memo Mesurer()
        {
            long* v = stackalloc long[9];
            for (int i = 0; i < 9; i++) v[i] = -1;
            PkProbe.Native.MesurerMemoire(v);
            var m = new Memo { Libre = v[0], Cdram = v[1], Phycont = v[2], Tas = v[3], TasLibre = v[4], Malloc = v[5], MallocPris = v[6], Semaphores = v[7], Mutex = v[8] };
            s_mallocMax = Math.Max(s_mallocMax, m.Malloc);
            if (m.Libre >= 0) s_libreMin = Math.Min(s_libreMin, m.Libre);
            return m;
        }

        /// <summary>Ce qui sert vraiment, déchets ramassés : ce chiffre qui monte est une fuite.</summary>
        private static Memo Vivant(string quand)
        {
            for (int i = 0; i < 2; i++) { GC.Collect(); GC.WaitForPendingFinalizers(); Tour(); }
            var m = Mesurer();
            PkProbe.Out.Log($"E4 vivant ({quand}) : GC {GC.GetTotalMemory(false) / 1024} Ko ; {m}");
            if (s_ouvertes.Count > 0) PkProbe.Out.Log($"E4 saves encore en memoire ({quand}) : {s_ouvertes.Count(o => o.Session.IsAlive)}, celle ouverte comprise");
            return m;
        }

        public static bool Jouer(BoxBrowserViewModel modele, double minutes)
        {
            s_modele = modele;
            string original = Explorateur.Chemin!, empreinte = Empreinte(original);
            long debut = Stopwatch.GetTimestamp();
            double duree = minutes * 60_000, prochaine = 60_000, repere = Math.Min(600_000, duree / 3);
            Memo reference = default, fin;
            long vivantAvant = 0, mallocAvant = 0;
            int tours = 0;
            PkProbe.Out.Log($"E4 debut : {minutes} minutes, {modele.BoxCount} boites, {Occupees()} Pokemon, save {empreinte} ; {Mesurer()}");

            (string Nom, Func<bool> Faire)[] actions =
            [
                ("parcourir", Parcourir), ("menu", () => Fenetre(PadButton.Start)), ("outils", () => Fenetre(PadButton.X)),
                ("donnees", () => Fenetre(PadButton.Y)), ("deplacer", Deplacer), ("chromatique", Chromatique), ("dresseur", Dresseur),
                ("creer", Creer), ("sac", Sac), ("toucher", Toucher), ("pause", Pause),
            ];
            while (Vite.Ms(debut) < duree)
            {
                tours++;
                Hasard.Shuffle(actions);
                foreach (var (nom, faire) in actions)
                {
                    Action(nom, faire);
                    Mesurer();
                    double ms = Vite.Ms(debut);
                    if (ms >= prochaine)
                    {
                        Minute((int)(ms / 60_000), tours);
                        prochaine = (Math.Floor(ms / 60_000) + 1) * 60_000;
                    }
                    if (reference.Tas == 0 && ms >= repere) { reference = Vivant("repere"); vivantAvant = GC.GetTotalMemory(false); mallocAvant = s_mallocMax; s_mallocMax = 0; }
                    if (ms >= duree) break;
                }
                Action("verifier", Verifier);
                if (tours % 3 == 0) Action("rouvrir", Rouvrir);
            }

            fin = Vivant("fin");
            long vivantFin = GC.GetTotalMemory(false);
            foreach (var (nom, a) in Actions.OrderBy(a => a.Key)) PkProbe.Out.Log($"E4 action {nom} : {a.Fois} fois, {a.Echecs} echecs, pire geste {a.Pire:F0} ms");
            Minute((int)(Vite.Ms(debut) / 60_000), tours);
            PkProbe.Out.Log($"E4 derive depuis le repere : libre {fin.Libre - reference.Libre} Ko, tas GC {fin.Tas - reference.Tas} Ko, CDRAM {fin.Cdram - reference.Cdram} Ko, vivant {(vivantFin - vivantAvant) / 1024} Ko, plus haut de malloc {s_mallocMax - mallocAvant} Ko (pris au systeme {fin.MallocPris - reference.MallocPris} Ko), semaphores {fin.Semaphores - reference.Semaphores}");

            var raisons = new List<string>();
            if (s_echecs > 0) raisons.Add($"{s_echecs} actions ratees");
            if (s_gels > 0) raisons.Add($"{s_gels} gels");
            if (Garde.Erreurs > 0) raisons.Add($"{Garde.Erreurs} erreurs d'ecran");
            if (Ecran.EcranNoir) raisons.Add("ecran noir");
            if (Empreinte(original) != empreinte) raisons.Add("save d'origine modifiee");
            if (fin.Libre >= 0 && fin.Libre < LibreVoulu) raisons.Add($"{fin.Libre / 1024} Mo libres a la fin");
            if (fin.Libre >= 0 && reference.Libre - fin.Libre > Derive) raisons.Add($"memoire instable ({(reference.Libre - fin.Libre) / 1024} Mo perdus)");
            if (s_mallocMax - mallocAvant > DeriveMalloc) raisons.Add($"malloc instable (+{(s_mallocMax - mallocAvant) / 1024} Mo)");
            if (fin.Cdram >= 0 && reference.Cdram - fin.Cdram > Derive) raisons.Add($"CDRAM instable ({(reference.Cdram - fin.Cdram) / 1024} Mo perdus)");
            if (fin.Semaphores - reference.Semaphores > 4) raisons.Add("semaphores qui s'accumulent");
            PkProbe.Out.Log(raisons.Count == 0 ? "E4: OK" : $"E4: ECHEC, {string.Join(" ; ", raisons)}");
            return raisons.Count == 0;
        }

        private static void Minute(int minute, int tours)
        {
            PkProbe.Out.Log($"E4 minute {minute} : {tours} tours, {s_gestes} gestes ; {Mesurer()} ; minimum libre {(s_libreMin == long.MaxValue ? -1 : s_libreMin)} Ko ; " +
                $"GC {GC.CollectionCount(0)} ramassages ; pire geste {s_pire:F0} ms ({s_pireOu}) ; {s_echecs} echecs, {s_gels} gels, {Garde.Erreurs} erreurs, {s_retours} retours par l'accueil");
            s_pire = 0;
            if (PkProbe.Out.OnMono && minute % 5 == 0) PkProbe.Native.GpuStats(1); // l'essai des objets noyau de hote.cpp
        }

        private static void Action(string nom, Func<bool> faire)
        {
            s_ou = nom;
            double pireAvant = s_pire;
            s_pire = 0;
            bool bon = false;
            string pourquoi = "";
            try { bon = faire(); pourquoi = s_modele.Status; }
            catch (Exception e) when (e is not OutOfMemoryException) { pourquoi = e.ToString(); }
            if (!AuxBoites()) { bon = false; pourquoi += " ; fenetre restee ouverte"; }
            Actions.TryGetValue(nom, out var a);
            Actions[nom] = (a.Fois + 1, a.Echecs + (bon ? 0 : 1), Math.Max(a.Pire, s_pire));
            if (s_pire < pireAvant) s_pire = pireAvant; else s_pireOu = nom;
            if (bon) return;
            s_echecs++;
            if (s_echecs <= 50) PkProbe.Out.Log($"E4 ECHEC d'action, {nom} : {pourquoi}");
            if (s_captures < 5) Ecran.Capturer($"e4-echec-{++s_captures}.png");
        }

        /// <summary>Un bouton, son image, puis les images qui suivent pendant <paramref name="pause"/> ms, comme un joueur.</summary>
        private static void Geste(PadButton bouton, int pause = 150)
        {
            s_gestes++;
            long t = Stopwatch.GetTimestamp();
            s_manette.Dispatch(bouton);
            s_dessine = Tour().Dessinee;
            double ms = Vite.Ms(t);
            s_manette.DispatchRelease(bouton);
            if (ms > s_pire) s_pire = ms;
            if (ms > Gel) s_gels++;
            if (ms > 2_000 && s_lents++ < 100) PkProbe.Out.Log($"E4 geste lent : {bouton} dans {s_ou}, {ms:F0} ms");
            Tourner(() => false, pause);
        }

        private static bool Tourner(Func<bool> fini, double max)
        {
            long t = Stopwatch.GetTimestamp();
            while (!fini())
            {
                if (Vite.Ms(t) > max) return false;
                long image = Stopwatch.GetTimestamp();
                bool dessinee = Tour().Dessinee;
                double ms = Vite.Ms(image);
                if (ms > s_pire) s_pire = ms;
                if (ms > Gel) s_gels++;
                if (dessinee) s_dessine = true; else Thread.Sleep(4);
            }
            return true;
        }

        /// <summary>Jusqu'à 300 ms sans rien de neuf à l'écran.</summary>
        private static void Calme(double max = 5_000)
        {
            long dernier = Stopwatch.GetTimestamp();
            Tourner(() =>
            {
                if (s_dessine) { s_dessine = false; dernier = Stopwatch.GetTimestamp(); }
                return Vite.Ms(dernier) > 300;
            }, max);
        }

        private static bool Fini(double max = 60_000) => Tourner(() => !s_modele.IsBusy, max);

        private static bool Pret(string statut, double max = 60_000) => Tourner(() => s_modele.Status == statut && !s_modele.IsBusy, max);

        /// <summary>Vrai si les boutons arrivent à la vue des boîtes ; sinon une fenêtre est restée ouverte, et on la ferme.</summary>
        private static bool AuxBoites()
        {
            for (int essai = 0; essai < 8; essai++)
            {
                // Un B de trop aux boîtes ramène à l'accueil : le joueur rouvre la save. Ce n'est pas une fenêtre oubliée.
                if (Rouverture is not null && Devant is HomePage)
                {
                    s_retours++;
                    if (!Rouverture()) return false;
                    essai = 0;
                    Calme();
                }
                if (s_modele.CarrySource is not null) s_modele.CancelCarry();
                s_modele.JumpTo(Math.Max(0, s_modele.BoxIndex), 0);
                Geste(PadButton.Right, 40);
                if (s_modele.SelectedSlot == 1) return essai == 0;
                Geste(PadButton.B);
                Calme();
            }
            return false;
        }

        private static int Occupees() => s_modele.LiveSlots.Count(c => c.Box >= 0 && c.Species is not null);

        private static (int Box, int Slot)? Case(bool occupee)
        {
            var cases = s_modele.LiveSlots.Where(c => c.Box >= 0 && c.Species is not null == occupee).ToArray();
            return cases.Length == 0 ? null : (cases[Hasard.Next(cases.Length)] is var c ? (c.Box, c.Slot) : null);
        }

        // ---- Les actions ----------------------------------------------------------------------

        private static bool Parcourir()
        {
            for (int i = 0; i < 4; i++)
            {
                Geste(Hasard.Next(2) == 0 ? PadButton.R : PadButton.L);
                for (int j = 0; j < 5; j++) Geste(Croix[Hasard.Next(4)]);
            }
            Calme();
            return true;
        }

        private static bool Fenetre(PadButton ouvrir)
        {
            if (Case(true) is not { } c) return true;
            s_modele.JumpTo(c.Box, c.Slot);
            Geste(ouvrir);
            Calme();
            for (int i = 0; i < 6; i++) Geste(Croix[Hasard.Next(4)]);
            Geste(PadButton.B);
            Calme();
            return true;
        }

        private static bool Deplacer()
        {
            if (Case(true) is not { } de) return true;
            s_modele.JumpTo(de.Box, de.Slot);
            var espece = s_modele.Selected?.Species;
            Geste(PadButton.A);
            if (s_modele.CarrySource is null) return false;
            for (int i = Hasard.Next(1, 4); i > 0; i--) Geste(PadButton.R);
            if (s_modele.BoxIndex < 0) Geste(PadButton.R); // pas dans l'équipe : elle a ses propres règles
            for (int i = 0; i < 5; i++) Geste(Croix[Hasard.Next(4)]);
            if (s_modele.SelectedSlot < 0) Geste(PadButton.Down);
            s_modele.Status = "";
            var vers = (s_modele.BoxIndex, s_modele.SelectedSlot);
            Geste(PadButton.A);
            bool fait = Tourner(() => !s_modele.IsBusy && s_modele.Status.Length > 0, 60_000);
            Calme();
            return fait && (vers == de || s_modele.LiveSlots.First(c => (c.Box, c.Slot) == vers).Species == espece);
        }

        private static bool Chromatique()
        {
            if (Case(true) is not { } c) return true;
            s_modele.JumpTo(c.Box, c.Slot);
            Calme();
            bool voulu = !s_modele.EditShiny;
            s_modele.Status = "";
            s_modele.EditShiny = voulu;
            s_modele.SaveEditCommand.Execute(null);
            bool fait = Pret("Saved.");
            Calme();
            return fait && s_modele.Selected?.IsShiny == voulu;
        }

        /// <summary>La fenêtre Save data, curseur sur la première case : elle retient la dernière utilisée.</summary>
        private static void Donnees()
        {
            Geste(PadButton.Y);
            Calme();
            for (int i = 0; i < 4; i++) Geste(PadButton.L, 40);
        }

        private static bool Dresseur()
        {
            Donnees();
            Geste(PadButton.A);
            Calme();
            Geste(PadButton.Down);
            s_modele.Status = "";
            Geste(PadButton.A);
            bool fait = Pret("Trainer switched.", 20_000);
            Calme();
            Geste(PadButton.B);
            Geste(PadButton.B);
            Calme();
            return fait;
        }

        private static bool Creer()
        {
            if (Case(false) is not { } vide) return true;
            int avant = Occupees();
            s_modele.JumpTo(vide.Box, vide.Slot);
            s_modele.Status = "";
            Geste(PadButton.A);
            Calme();
            Geste(PadButton.A);
            Calme();
            // Le Pokédex remplit sa liste plus tard, et l'appui tombe dans le vide jusque-là : A, à nouveau, tant que rien n'est créé.
            long t = Stopwatch.GetTimestamp();
            bool cree = false;
            while (!cree && Vite.Ms(t) < 120_000)
            {
                if (!s_modele.IsBusy) Geste(PadButton.A);
                cree = Tourner(() => !s_modele.IsBusy && s_modele.Selected is { IsEmpty: false }, 1_500);
            }
            if (!cree) return false;
            Calme();
            int espece = s_modele.Selected!.Species;
            Geste(PadButton.Start);
            Calme();
            Geste(PadButton.Right);
            Geste(PadButton.Down);
            Geste(PadButton.A);
            Calme();
            Geste(PadButton.A);
            bool evolue = Tourner(() => !s_modele.IsBusy && s_modele.Selected is { IsEmpty: false } p && p.Species != espece, 60_000);
            Calme();
            if (!evolue || Occupees() != avant + 1) { PkProbe.Out.Log($"E4 creer : evolue {evolue}, {Occupees()} Pokemon au lieu de {avant + 1}"); return false; }
            // Marqué et déplacé en groupe, quand il reste une autre case libre.
            var ou = vide;
            if (Case(false) is { } libre)
            {
                if (!s_modele.ToggleMark(vide.Slot)) { PkProbe.Out.Log("E4 creer : case pas marquee"); return false; }
                var deplace = s_modele.BulkMoveAsync(new SlotRef(libre.Box, libre.Slot));
                if (!Tourner(() => deplace.IsCompleted, 60_000)) return false;
                Calme();
                if (!deplace.GetAwaiter().GetResult() || Occupees() != avant + 1) return false;
                ou = libre;
            }
            // Relâché aussitôt : il reste une case libre pour le tour d'après.
            var relache = s_modele.BulkReleaseAsync([(ou.Box, ou.Slot)]);
            if (!Tourner(() => relache.IsCompleted, 60_000)) return false;
            Calme();
            return relache.GetAwaiter().GetResult() && Occupees() == avant;
        }

        private static bool Sac()
        {
            Donnees();
            for (int i = 0; i < 3; i++) Geste(PadButton.Right);
            Geste(PadButton.A);
            Calme();
            for (int i = Hasard.Next(4); i > 0; i--) Geste(PadButton.R);
            Geste(PadButton.Y);
            Calme();
            for (int i = 0; i < 8; i++) Geste(PadButton.Down);
            for (int i = 0; i < 3; i++) Geste(PadButton.B);
            Calme();
            return true;
        }

        private static bool Toucher()
        {
            Doigt(new(200, 230), new(200, 230));
            Calme();
            for (int i = 0; i < 3; i++) Doigt(new(720, 400), new(720, 200));
            Doigt(new(720, 200), new(720, 400));
            Calme();
            // Toucher une case vide ouvre « Add a Pokémon » : on referme. Le contrôle d'après revérifie que la page a bien repris la main.
            AuxBoites();
            return true;
        }

        private static void Doigt(SKPoint de, SKPoint vers)
        {
            s_gestes++;
            Tactile.Poser(0, de.X, de.Y);
            for (int i = 1; i <= 5 && de != vers; i++)
            {
                Tour();
                Tactile.Deplacer(0, de.X + (vers.X - de.X) * i / 5, de.Y + (vers.Y - de.Y) * i / 5);
            }
            Tactile.Lever(0, vers.X, vers.Y);
            Tourner(() => false, 150);
        }

        /// <summary>Le joueur pose la console : rien ne bouge.</summary>
        private static bool Pause() { Tourner(() => false, 3_000); return true; }

        /// <summary>La save écrite, relue par PKHeX : sommes de contrôle justes, mêmes espèces que l'app dans chaque case.</summary>
        private static bool Verifier()
        {
            Fini();
            var chemin = Path.ChangeExtension(Explorateur.Chemin!, ".out.sav");
            if (!File.Exists(chemin)) return false;
            if (!PKHeX.Core.SaveUtil.TryGetSaveFile(File.ReadAllBytes(chemin), out var sav) || !sav.ChecksumsValid)
            {
                PkProbe.Out.Log("E4 save ecrite illisible ou sommes fausses");
                return false;
            }
            int faux = 0;
            foreach (var c in s_modele.LiveSlots)
                if (c.Box >= 0 && sav.GetBoxSlotAtIndex(c.Box, c.Slot).Species != (c.Species is { } e ? Convert.ToInt32(e) : 0)) faux++;
            if (faux > 0) PkProbe.Out.Log($"E4 {faux} cases differentes entre l'app et la save ecrite");
            return faux == 0;
        }

        private static bool Rouvrir()
        {
            int avant = Occupees();
            bool fait = true;
            if (Rouverture is { } parAccueil) fait = parAccueil(); else s_modele.OpenSaveCommand.Execute(null);
            fait = Fini() && fait && s_modele.Save is not null;
            Calme();
            return fait && Occupees() == avant;
        }

        private static string Empreinte(string chemin) => Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(chemin)))[..16];
    }
    /// <summary>« --accueil --epreuve 60 » : la même heure en passant par l'accueil, dont les pages restent en mémoire. Joue la
    /// plus grosse save de l'étagère ; « rouvrir » revient à l'accueil et la rouvre.</summary>
    private static int EpreuveAccueil(IServiceProvider services, SavePickerViewModel etagere, double minutes)
    {
        for (int i = 0; i < 20 && etagere.ShowWizard; i++) { Jouer("bienvenue", 1, i == 0 ? PadButton.A : PadButton.B); Calmer("bienvenue", 5_000); }
        Pages();
        var save = etagere.Saves.Where(s => !Coffre.EstSortie(s.DocumentId)).MaxBy(s => new FileInfo(s.DocumentId).Length);
        if (save is null) { PkProbe.Out.Log("E4: ECHEC, aucune save sur l'etagere"); return 1; }
        PkProbe.Out.Log($"E4 save {save.FileName}, ouverte depuis l'accueil");
        File.Delete(Coffre.Sortie(save.DocumentId)); // une copie de travail d'un essai d'avant
        bool Ouvrir()
        {
            var ouvrir = (Task)typeof(HomePage).GetMethod("OpenSaveAsync", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic, [typeof(DetectedSave)])!.Invoke(Devant, [save])!;
            for (int i = 0; i < 12 && !Attendre(() => Devant is BoxBrowserPage || ouvrir.IsCompleted, 5_000); i++) { if (ALaManette is not HomePage) Jouer("repondre A", 1, PadButton.A); }
            Calmer("boites", 30_000);
            if (Devant is not BoxBrowserPage) return false;
            s_ouvertes.Add((save.FileName, new WeakReference(services.GetRequiredService<ISaveSessionService>().CurrentSession)));
            s_ouvertes.RemoveAll(o => !o.Session.IsAlive);
            return true;
        }
        if (!Ouvrir()) { PkProbe.Out.Log($"E4: ECHEC, save pas ouverte ({etagere.Status})"); return 1; }
        Explorateur.Chemin = save.DocumentId;
        Epreuve4.Rouverture = () =>
        {
            for (int i = 0; i < 12 && Devant is not HomePage; i++) { Jouer("retour", 1, PadButton.B); Calmer("retour", 3_000); }
            return Devant is HomePage && Ouvrir();
        };
        return Epreuve4.Jouer(services.GetRequiredService<BoxBrowserViewModel>(), minutes) ? 0 : 1;
    }
}
