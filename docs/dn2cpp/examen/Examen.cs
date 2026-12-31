// Épreuve 2 de l'examen de dn2cpp : les mêmes actions sur la même save, par le moteur de PKForge.
// Usage : Examen <dossier>/ ; lit <dossier>saves/*, écrit <dossier>sortie/<save>.out.sav et note dans
// <dossier>sortie/journal.txt l'empreinte de la save après chaque action. Mono, .NET et dn2cpp doivent donner le même journal.
// Le hasard et l'heure sont fixés (examen.patch, EncounterDate.TimeProvider). Les originaux ne sont que lus.
using System.Security.Cryptography;
using PKForge.Domain; using PKForge.Engine;
using PKHeX.Core; using PKHeX.Core.AutoMod;

sealed class HeureFixe : TimeProvider
{
    public override DateTimeOffset GetUtcNow() => new(2026, 1, 2, 12, 0, 0, TimeSpan.Zero);
    public override TimeZoneInfo LocalTimeZone => TimeZoneInfo.Utc;
}

static class Examen
{
    static readonly SaveEngine Moteur = new();
    static readonly LegalizerService Createur = new();
    static readonly EvolutionService Evolueur = new();
    static int s_exceptions;

    static string Empreinte(ReadOnlySpan<byte> b) => Convert.ToHexString(SHA256.HashData(b))[..16];
    static StreamWriter? s_journal;
    static void Note(string s)
    {
        s = s.Replace("\r", "").Replace("\n", "|");
        s_journal?.Write(s + "\n");
        Console.WriteLine(s);
        Pouls?.Invoke();
    }
    public static Action? Pouls; // pour la veille de l'hôte Vita

    // Dans l'app (essai console) : PkForgeApp examen/ --examen. Même code, même eboot que le reste.
    public static int Main(string[] args)
    {
        string dossier = args.Length > 0 ? args[0] : "";
        if (args.Contains("--vierges")) Vierges(dossier + "saves/");
        EncounterDate.TimeProvider = new HeureFixe();
        APILegality.Timeout = 3600; // une limite en secondes donnerait un autre Pokémon sur une machine lente
        Directory.CreateDirectory(dossier + "sortie");
        using var journal = s_journal = new StreamWriter(dossier + "sortie/journal.txt") { AutoFlush = true };
        int saves = 0, echecs = 0;
        foreach (var chemin in Directory.EnumerateFiles(dossier + "saves").Order(StringComparer.Ordinal))
        {
            saves++;
            try { if (!Passer(chemin, dossier + "sortie/" + Path.GetFileName(chemin) + ".out.sav")) echecs++; }
            catch (Exception e) { echecs++; Note($"{Path.GetFileName(chemin)} : EXCEPTION {e.GetType().Name} {e.Message}"); Console.Error.WriteLine(e); }
        }
        Note($"EXAMEN : {saves} saves, {echecs} echecs, {s_exceptions} actions refusees");
        return echecs;
    }

    static bool Passer(string chemin, string sortie)
    {
        string nom = Path.GetFileName(chemin);
        byte[] original = File.ReadAllBytes(chemin);
        string avant = Empreinte(original);
        Note($"=== {nom} : {original.Length} octets, {avant}");
        using var s = Moteur.OpenSession(original.ToArray(), nom);
        s.MakeActive();
        int numero = 0;

        void Action(string quoi, Func<string> faire)
        {
            numero++;
            Util.Fixe = new Random(1000 + numero);
            string r;
            try { r = faire(); }
            catch (Exception e) { s_exceptions++; r = $"REFUS {e.GetType().Name} {e.Message}"; }
            string h;
            try { h = Empreinte(s.Serialize().Span); }
            catch (Exception e) { h = "ECRITURE " + e.GetType().Name; }
            Note($"{nom} {numero:00} {quoi} : {h} {r}");
        }

        List<SlotSummary> Occupees() => s.Snapshot.Slots.Where(c => c.Box >= 0 && c.Species is > 0).ToList();
        // Les cases vides de la dernière boîte utilisable d'abord : on n'écrit pas près des Pokémon du joueur.
        List<SlotSummary> Vides() => s.Snapshot.Slots.Where(c => c.Box >= 0 && c.Species is null or 0).Where(c => c.Box >= 0).ToList();
        string Lu(int b, int c) { var x = s.ExportSlot(b, c); return $"{x.FileName} {x.Format} {Empreinte(x.Data)}"; }

        Action("reecrire", () => s.Serialize().Span.SequenceEqual(original) ? "identique a l'original" : "different de l'original");
        Action("lire tout", () =>
        {
            var tout = new System.Text.StringBuilder();
            foreach (var c in s.Snapshot.Slots.Where(c => c.Species is > 0)) tout.Append(c.Box).Append('/').Append(c.Slot).Append(c.Nickname).Append(c.IsLegal).Append(Lu(c.Box, c.Slot)).Append(s.GetShowdownText(c.Box, c.Slot));
            return $"{s.Snapshot.Format} gen {s.Generation}, {Occupees().Count} en boite, {Empreinte(System.Text.Encoding.UTF8.GetBytes(tout.ToString()))}";
        });

        // Création : trois espèces, une par Showdown.
        var creees = new List<(int B, int C)>();
        foreach (int espece in new[] { 1, 25, 133, 252, 447, 722, 906 }.Where(e => e <= s.MaxSpeciesId))
            Action($"creer {espece}", () =>
            {
                var v = Vides(); if (v.Count == 0) return "pas de place";
                var o = Createur.Generate(s, v[0].Box, v[0].Slot, new GenerationRequest(espece, 40, espece == 25, null, null, null, null));
                if (o.Success) creees.Add((v[0].Box, v[0].Slot));
                return $"{o.Success} {o.Message} {(o.Success ? Lu(v[0].Box, v[0].Slot) : "")}";
            });
        Action("creer par texte", () =>
        {
            var v = Vides(); if (v.Count == 0) return "pas de place";
            var o = Createur.GenerateFromShowdown(s, v[0].Box, v[0].Slot, "Gyarados\nLevel: 50\nShiny: Yes\nAdamant Nature\n- Surf\n- Bite");
            return $"{o.Success} {o.Message} {(o.Success ? Lu(v[0].Box, v[0].Slot) : "")}";
        });

        // Évolution, sur les Pokémon créés puis sur le premier du joueur qui peut évoluer.
        foreach (var (b, c) in creees.Concat(Occupees().Take(12).Select(x => (x.Box, x.Slot))).Distinct().Take(8).ToList())
            Action($"evoluer {b}/{c}", () =>
            {
                var plan = Evolueur.Plan(s, b, c, false);
                var choix = plan.Options.FirstOrDefault(o => o.Available);
                if (choix is null) return $"{plan.SpeciesName} rien {plan.Unavailable}";
                var o = Evolueur.Evolve(s, b, c, new EvolutionRequest(choix.Id, LearnIntoFreeSlots: true, MeetCondition: true));
                return $"{plan.SpeciesName} vers {choix.SpeciesName} {o.Success} {o.Message} {Lu(b, c)}";
            });

        // Déplacements, copies, Banque.
        Action("deplacer", () => { var p = Occupees()[0]; var v = Vides()[^1]; s.MoveSlot(p.Box, p.Slot, v.Box, v.Slot); return $"{p.Box}/{p.Slot} vers {v.Box}/{v.Slot} {Lu(v.Box, v.Slot)}"; });
        Action("echanger", () => { var o = Occupees(); s.MoveSlot(o[0].Box, o[0].Slot, o[^1].Box, o[^1].Slot); return Lu(o[0].Box, o[0].Slot) + Lu(o[^1].Box, o[^1].Slot); });
        Action("vers l'equipe", () => { var o = Occupees()[0]; int n = s.Snapshot.Slots.Count(c => c.Box == -1 && c.Species is > 0); return $"{n} {s.DuplicateSlot(o.Box, o.Slot, -1, n)}"; });
        Action("dupliquer", () => { var o = Occupees()[0]; var v = Vides()[0]; return $"{s.DuplicateSlot(o.Box, o.Slot, v.Box, v.Slot)} {Lu(v.Box, v.Slot)}"; });
        Action("liberer", () => { var o = Occupees()[^1]; s.ReleaseSlot(o.Box, o.Slot); return $"{o.Box}/{o.Slot}"; });
        Action("banque", () =>
        {
            var o = Occupees()[0]; var x = s.ExportSlot(o.Box, o.Slot); s.ReleaseSlot(o.Box, o.Slot);
            var v = Vides()[^1]; bool ok = BankTransfers.TryImport(s, v.Box, v.Slot, x.Data, out var refus, x.Format);
            return $"{ok} {refus} {Empreinte(x.Data)} {(ok ? Lu(v.Box, v.Slot) : "")}";
        });

        // Édition d'un Pokémon, champ par champ.
        int eb = 0, ec = 0;
        Action("editer", () =>
        {
            var o = Occupees()[0]; (eb, ec) = (o.Box, o.Slot); var d = s.ReadEntity(eb, ec);
            s.ApplyEdit(eb, ec, new EntityEdit(Nickname: "Examen", Level: 61, Nature: 3, HeldItem: 1, Friendship: 123,
                IVs: [30, 29, 28, 27, 26, 25], EVs: [4, 8, 12, 16, 20, 24]));
            return Lu(eb, ec);
        });
        Action("chromatique", () => { s.ApplyEdit(eb, ec, new EntityEdit(IsShiny: true)); return Lu(eb, ec); });
        Action("attaques", () => { s.ApplyEdit(eb, ec, new EntityEdit(Move1: 33, Move2: 45, Move3: 0, Move4: 0)); return Lu(eb, ec); });
        Action("nature", () => $"{s.RerollNatureKeepShiny(eb, ec, 10)} {Lu(eb, ec)}");
        Action("pokerus", () => { s.SetPokerus(eb, ec, PokerusStatus.Infectious); return Lu(eb, ec); });
        Action("rubans", () => { int n = 0; foreach (var r in s.GetRibbons(eb, ec).Where(r => !r.IsReadOnly).Take(5)) { s.SetRibbon(eb, ec, r.Id, r.MaxValue); n++; } return $"{n} {Lu(eb, ec)}"; });
        Action("rencontre", () => { s.ApplyMetEdit(eb, ec, new MetEdit(MetLevel: 7, MetDate: "2020-05-06")); return Lu(eb, ec); });
        Action("rendre legal", () => { var o = Createur.LegalizeSlot(s, eb, ec); return $"{o.Success} {o.Message} {Lu(eb, ec)}"; });
        Action("par lot", () => $"{s.BatchApply([".Friendship=200", ".PID=$rand", ".IV_ATK=$rand"], [Occupees()[0].Box])}");

        // Dresseur, sac, Pokédex, boîtes.
        Action("dresseur", () => { var t = s.GetTrainer(); s.SetTrainer(t with { Name = "Exam", Money = 123456, Gender = 1 - Math.Clamp(t.Gender, 0, 1) }); return s.GetTrainer().ToString(); });
        Action("temps de jeu", () => { s.SetTrainerStats(new TrainerStatsEdit(PlayTimeHours: 77, PlayTimeMinutes: 12)); return s.GetTrainerStats().ToString() ?? ""; });
        Action("sac", () =>
        {
            var r = new List<string>();
            foreach (var p in s.GetBag())
                foreach (int objet in s.GetPouchLegalItems(p.Name).Take(3)) r.Add($"{p.Name}/{objet}={s.SetItemCount(p.Name, objet, 5)}");
            return string.Join(' ', r);
        });
        Action("pokedex", () => { foreach (int e in new[] { 1, 4, 7, 25, 150 }) s.SetDexEntry(e, true, e != 150); var d = s.GetDexProgress(); return d.ToString() ?? ""; });
        Action("nom de boite", () => BoxLayoutService.SupportsNames(s) ? BoxLayoutService.Rename(s, 0, "EXAM").ToString() : "non prevu");
        Action("trier", () => $"{s.SortBoxes(SortCriteria.DexNumber)}");
        Action("echanger deux boites", () => { if (!s.CanArrangeBoxes) return "non prevu"; s.SwapBoxes(0, 1); return s.GetBoxName(0); });
        Action("pokedex complet", () => { s.CompleteDex(); return s.GetDexProgress().ToString() ?? ""; });

        // La save écrite se rouvre, et la protection de PKForge l'accepte.
        byte[] fin = s.Serialize().ToArray();
        File.WriteAllBytes(sortie, fin);
        bool valide = Moteur.Validate(fin);
        string? risque = Moteur.CheckWriteSafety(original, fin, null);
        using var relue = Moteur.OpenSession(fin.ToArray(), nom);
        bool stable = relue.Serialize().Span.SequenceEqual(fin);
        bool intact = Empreinte(File.ReadAllBytes(chemin)) == avant;
        Note($"{nom} fin : {Empreinte(fin)}, valide {valide}, relue a l'identique {stable}, original intact {intact}, protection : {risque ?? "rien a signaler"}");
        return valide && intact; // gen 1 et 2 : une réécriture diffère aussi sous .NET
    }

    // Une save vierge par jeu, quand PKHeX sait l'écrire : de quoi essayer l'épreuve sans vraie save.
    static void Vierges(string dossier)
    {
        Directory.CreateDirectory(dossier);
        Util.Fixe = new Random(1);
        foreach (var v in new[] { GameVersion.RD, GameVersion.C, GameVersion.B2, GameVersion.X, GameVersion.OR, GameVersion.SN, GameVersion.US, GameVersion.GP, GameVersion.SW, GameVersion.BD, GameVersion.PLA, GameVersion.SL, GameVersion.ZA })
            try { using var s = Moteur.OpenBlankSession(v); var b = s.Serialize().ToArray(); if (Moteur.Validate(b)) File.WriteAllBytes(dossier + v + ".sav", b); else Console.Error.WriteLine($"{v} : vierge non valide"); }
            catch (Exception e) { Console.Error.WriteLine($"{v} : {e.GetType().Name} {e.Message}"); }
    }
}
