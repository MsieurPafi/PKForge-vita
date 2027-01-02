// --fiabilite : les saves d'essai de l'étagère, l'une après l'autre (mémoire et équipe).
//
// Seules les saves nommées « essai-… » sont touchées : ce sont des copies faites pour ce run.
// Pour chacune : ouverture par l'accueil, neuf changements de boîte, un Pokémon porté d'une boîte
// vers l'équipe aux boutons, puis le fichier écrit est relu par une session neuve. L'original ne
// doit pas avoir bougé d'un octet.
using System.Diagnostics;
using System.Reflection;
using System.Security.Cryptography;
using PKForge.App.Services;
using PKForge.App.ViewModels;
using PKForge.App.Views;
using PKForge.Domain;

namespace PKForge.App.Hote;

public static partial class Programme
{
    private static bool Fiabilite(IServiceProvider services, SavePickerViewModel etagere)
    {
        var essais = etagere.Saves.Where(s => s.FileName.StartsWith("essai-", StringComparison.Ordinal)).ToArray();
        bool bon = essais.Length > 0;
        PkProbe.Out.Log($"fiabilite : {essais.Length} save(s) d'essai");
        // Trois tours : le premier normal, puis avec un tas morcelé en trous de 3 Mo, moins qu'une save
        // Écarlate (run 72 : 47 Mo libres et plus moyen de l'ouvrir), puis encore un tour normal.
        var tours = new[] { ("tour 1", 0), ("tas morcele", 3072), ("tour 3", 0) };
        foreach (var (quoi, trous) in tours)
        foreach (var save in essais)
        {
            // Comme un joueur qui passe par le Poképark avant d'ouvrir sa save : le décor du parc
            // (plus de 20 Mo) doit être rendu à l'ouverture (D64).
            // Tour 3 : seulement avant la 9e génération, pour que le décor soit encore à charger.
        bool dernier = quoi == "tour 3";
        if (!(dernier && save.Generation < 9) && !VisiterLeParc(!dernier)) return false;
            if (PkProbe.Out.OnMono && save == essais[0])
            {
                PkProbe.Native.Morceler(0);
                if (trous > 0) PkProbe.Out.Log($"fiabilite : {PkProbe.Native.Morceler(trous)} blocs de {trous} Ko gardes");
            }
            // Le tour d'avant a laissé son fichier écrit : chaque tour repart de la même save.
            File.Delete(Coffre.Sortie(save.DocumentId));
            Pages();
            bool ok = Tenter(() => EssaiSave(services, save), save.FileName);
            PkProbe.Out.Log($"fiabilite, {quoi} {save.FileName} : {(ok ? "OK" : "ECHEC")} (page {Devant.GetType().Name})");
            bon &= ok;
            for (int i = 0; i < 12 && Devant is not HomePage; i++) { Jouer("retour", 1, PadButton.B); Calmer("retour", 3_000); }
            Memoire($"{save.FileName}, revenu a l'accueil");
            Retenues();
            if (Devant is not HomePage) return false;
        }
        // En dernier, pour ne rien changer à la mémoire des essais : où passe le temps d'une grosse save.
        if (essais.FirstOrDefault(s => new FileInfo(s.DocumentId).Length > 2_000_000) is { } grosse) MesureSv(grosse.DocumentId);
        return bon;
    }

    private static PokeparkPage? s_parc;
    private static object? Champ(object o, string nom) => o.GetType().GetField(nom, BindingFlags.Instance | BindingFlags.NonPublic)!.GetValue(o);
    private static object? DecorDuParc() => Champ(Champ(s_parc!, "_scene")!, "_art");

    private static int ToilesDuParc() => s_parc!.GetVisualTreeDescendants().OfType<IView>().Count(v => v.Handler is Noeud { TientUneToile: true });

    /// <summary>Le parc, quitté dézoomé une fois prêt ; ou quitté pendant qu'il charge encore.</summary>
    private static bool VisiterLeParc(bool attendre)
    {
        _ = (Task)typeof(HomePage).GetMethod("PushParkAsync", BindingFlags.Instance | BindingFlags.NonPublic)!.Invoke(Devant, null)!;
        Attendre(() => Devant is PokeparkPage, 30_000);
        if (Devant is not PokeparkPage parc) { PkProbe.Out.Log("  ERREUR : le parc ne s'ouvre pas"); return false; }
        s_parc = parc;
        bool bon = true;
        if (attendre)
        {
            long t = Stopwatch.GetTimestamp();
            Attendre(() => DecorDuParc() is not null, 30_000);
            bon = DecorDuParc() is not null;
            PkProbe.Out.Log($"parc : decor {(bon ? "pret" : "ABSENT")} en {Vite.Ms(t):F0} ms");
            // La vue large dessine droit dans la carte, sans la petite image intermédiaire.
            Cadence("parc, dezoome", 1);
            int toiles = ToilesDuParc();
            PkProbe.Out.Log($"parc : {toiles} dessin(s) a l'ecran");
            bon &= toiles > 0;
            Memoire("le parc");
        }
        else PkProbe.Out.Log($"parc : quitte sans attendre, decor {(DecorDuParc() is null ? "pas encore la" : "deja la")}");
        for (int i = 0; i < 12 && Devant is not HomePage; i++) { Jouer("quitter le parc", 1, PadButton.B); Attendre(() => Devant is HomePage, 2_000); }
        if (attendre) Calmer("retour du parc", 3_000);
        return bon && Devant is HomePage;
    }

    /// <summary>Après l'ouverture d'une save de 9e génération : ni décor, ni dessin du parc qui le retiendrait (D64).</summary>
    private static bool ParcRendu()
    {
        Attendre(() => Champ(s_parc!, "_loading") is false, 30_000);
        bool decor = DecorDuParc() is not null;
        int toiles = ToilesDuParc();
        PkProbe.Out.Log($"parc : decor {(decor ? "ENCORE LA" : "rendu")}, {toiles} dessin(s) garde(s)");
        return !decor && toiles == 0;
    }

    private static readonly List<(string Nom, WeakReference Session)> s_ouvertes = [];

    /// <summary>Les sessions des saves d'avant doivent être parties : seule la dernière peut rester ouverte.</summary>
    private static void Retenues()
    {
        var vivantes = s_ouvertes.SkipLast(1).Where(s => s.Session.IsAlive).ToArray();
        PkProbe.Out.Log($"  saves fermees encore en memoire : {vivantes.Length} sur {Math.Max(0, s_ouvertes.Count - 1)} {string.Join(", ", vivantes.Select(v => v.Nom))}");
        if (vivantes.Length > 0 && Environment.GetEnvironmentVariable("PKPROBE_FUITES") == "1")
            PkProbe.Out.Log($"    retenue par :\n      {(vivantes[0].Session.Target is { } o ? Fuites.Chemin(o) : null) ?? "aucun champ statique (pile, code natif)"}");
    }

    /// <summary>Les étapes d'une ouverture et d'une écriture Écarlate/Violet, une par une (13 s au run 69).</summary>
    private static void MesureSv(string chemin)
    {
        var d = File.ReadAllBytes(chemin);
        void M(string nom, Action a) { long t = Stopwatch.GetTimestamp(); int gc = GC.CollectionCount(1); a(); PkProbe.Out.Log($"  mesure {nom} : {Vite.Ms(t):F0} ms, {GC.CollectionCount(1) - gc} grands ramassages"); }
        var c = d.ToArray();
        IReadOnlyList<PKHeX.Core.SCBlock>? b = null;
        PKHeX.Core.SaveFile? s = null;
        M("hash", () => PKHeX.Core.SwishCrypto.GetIsHashValid(d));
        M("xorpad", () => PKHeX.Core.SwishCrypto.CryptStaticXorpadBytes(c));
        M("dechiffrer (xorpad + blocs)", () => b = PKHeX.Core.SwishCrypto.Decrypt(d.ToArray()));
        M("ecrire les blocs", () => PKHeX.Core.SwishCrypto.GetDecryptedRawData(b!));
        M("chiffrer", () => PKHeX.Core.SwishCrypto.Encrypt(b!));
        M("TryGetSaveFile", () => PKHeX.Core.SaveUtil.TryGetSaveFile(d.ToArray(), out s));
        M("Write", () => s!.Write());
        var m = new PKForge.Engine.SaveEngine();
        M("OpenSession", () => m.OpenSession(d).Dispose());
        M("Validate", () => m.Validate(d));
        M("AssessLayoutRisk", () => m.AssessLayoutRisk(d));
        M("CheckWriteSafety", () => m.CheckWriteSafety(d, d, null));
    }

    private static bool EssaiSave(IServiceProvider services, DetectedSave save)
    {
        string chemin = save.DocumentId, avant = Empreinte(chemin);
        PkProbe.Out.Log($"fiabilite, {save.FileName} : {new FileInfo(chemin).Length / 1024} Ko, {save.GameLabel}, generation {save.Generation}");
        var boites = services.GetRequiredService<BoxBrowserViewModel>();
        var sessions = services.GetRequiredService<ISaveSessionService>();

        // Par le chemin de l'étagère. Une question éventuelle (édition du jeu) reçoit A.
        long t = Stopwatch.GetTimestamp();
        var ouvrir = (Task)typeof(HomePage).GetMethod("OpenSaveAsync", BindingFlags.Instance | BindingFlags.NonPublic, [typeof(DetectedSave)])!.Invoke(Devant, [save])!;
        for (int i = 0; i < 12 && !Attendre(() => Devant is BoxBrowserPage || ouvrir.IsCompleted, 5_000); i++) { if (ALaManette is not HomePage) Jouer("repondre A", 1, PadButton.A); }
        if (Devant is not BoxBrowserPage) { PkProbe.Out.Log($"  pas ouverte : {services.GetRequiredService<SavePickerViewModel>().Status}"); return false; }
        PkProbe.Out.Log($"  ouverte en {Vite.Ms(t):F0} ms, {boites.BoxCount} boites");
        Calmer("boites", 15_000);
        if (save.Generation >= 9 && !ParcRendu()) return false;
        Memoire($"{save.FileName}, ouverte");
        Ecran.Capturer($"fiabilite-{save.FileName}-1.png");

        Jouer("changer de boite", Math.Min(9, boites.BoxCount - 1), PadButton.R);
        Calmer("neuf boites", 15_000);
        Memoire($"{save.FileName}, boites parcourues");

        // Le premier Pokémon rangé, et une place de l'équipe : libre, ou la dernière (échange).
        if (sessions.CurrentSession is not { } session) return false;
        s_ouvertes.Add((save.FileName, new WeakReference(session)));
        int cases = session.Snapshot.Slots.Max(x => x.Slot) + 1; // 20 sur Game Boy, 25 dans Let's Go
        var pris = Enumerable.Range(0, boites.BoxCount).SelectMany(b => Enumerable.Range(0, cases).Select(s => (Box: b, Slot: s)))
            .FirstOrDefault(p => !session.ReadEntity(p.Box, p.Slot).IsEmpty, (Box: -1, Slot: -1));
        if (pris.Box < 0) { PkProbe.Out.Log("  aucun Pokemon dans les boites"); return false; }
        // PKForge n'échange pas avec une équipe pleine, comme les jeux : le dernier est rangé d'abord.
        int place = Enumerable.Range(0, 6).FirstOrDefault(i => session.ReadEntity(-1, i).IsEmpty, 6);
        if (place == 6)
        {
            var vide = Enumerable.Range(0, boites.BoxCount).SelectMany(b => Enumerable.Range(0, cases).Select(s => (Box: b, Slot: s)))
                .FirstOrDefault(p => session.ReadEntity(p.Box, p.Slot).IsEmpty, (Box: -1, Slot: -1));
            if (vide.Box < 0 || !Porter("equipe vers boite", (-1, 5), vide)) return false;
            place = 5;
        }
        var porte = session.ReadEntity(pris.Box, pris.Slot);
        if (!Porter("boite vers equipe", pris, (-1, place))) return false;
        Ecran.Capturer($"fiabilite-{save.FileName}-3.png");
        Memoire($"{save.FileName}, Pokemon pose");

        // Relu depuis le fichier écrit, sans rien reprendre de la session ouverte.
        using var relue = services.GetRequiredService<ISaveEngine>().OpenSession(File.ReadAllBytes(Coffre.Sortie(chemin)), save.EngineHint);
        var arrive = relue.ReadEntity(-1, place);
        var laisse = relue.ReadEntity(pris.Box, pris.Slot);
        bool deplace = Meme(arrive, porte), rendu = !Meme(laisse, porte);
        bool intact = Empreinte(chemin) == avant;
        PkProbe.Out.Log($"  boite {pris.Box + 1}, case {pris.Slot + 1} (espece {porte.Species}) vers l'equipe, place {place + 1} : {(deplace ? "arrive" : "PAS ARRIVE")}, case d'origine {(rendu ? "juste" : "FAUSSE")}, original {(intact ? "intact" : "MODIFIE")}");
        return deplace && rendu && intact;

        // Prendre, changer de boîte, poser : aux boutons, comme un joueur.
        bool Porter(string quoi, (int Box, int Slot) de, (int Box, int Slot) vers)
        {
            boites.BoxIndex = de.Box;
            boites.SelectSlot(de.Slot);
            Calmer("Pokemon choisi", 3_000);
            Jouer("prendre", 1, PadButton.A);
            Attendre(() => boites.CarrySource is not null, 10_000);
            Jouer("changer de boite en le tenant", Math.Abs(vers.Box - de.Box), vers.Box < de.Box ? PadButton.L : PadButton.R);
            Calmer("arrivee", 3_000);
            if (boites.BoxIndex != vers.Box || boites.CarrySource is null) { PkProbe.Out.Log($"  {quoi} : boite {boites.BoxIndex}, en main : {boites.CarrySource} ({boites.Status})"); return false; }
            boites.SelectSlot(vers.Slot);
            Ecran.Capturer($"fiabilite-{save.FileName}-2.png");
            long depuis = Stopwatch.GetTimestamp();
            Jouer("poser", 1, PadButton.A);
            Attendre(() => boites.CarrySource is null && !boites.IsBusy, 120_000);
            PkProbe.Out.Log($"  {quoi}, pose et ecriture en {Vite.Ms(depuis):F0} ms : {boites.Status}");
            Calmer("pose", 3_000);
            return boites.Status == "Moved.";
        }

        static bool Meme(EntityDetail a, EntityDetail b) =>
            (a.IsEmpty, a.Species, a.Form, a.Nickname, a.Level, a.Move1, a.Move2, a.Move3, a.Move4) == (b.IsEmpty, b.Species, b.Form, b.Nickname, b.Level, b.Move1, b.Move2, b.Move3, b.Move4);
        static string Empreinte(string f) => Convert.ToHexString(SHA256.HashData(File.ReadAllBytes(f)));
    }
}
