// G3 et G4 (PLAN.md §5, phase 5) : détection d'une save, dump de la boîte 1,
// round-trip à l'octet près et LegalityAnalysis, avec mesures.
//
// Usage : PkProbe <save.sav>       une vraie save (jamais réécrite : sortie dans *.out.sav)
//         PkProbe --synthetic      save Émeraude vierge remplie par PKHeX, en mémoire (G0, sans save
//                                  de Côme). Une save Gen 3 vierge de PKHeX n'a pas de secteurs valides :
//                                  détection et round-trip ne sont donc pas testés dans ce mode.
//                                  Écrit aussi box1.pk3 (30 × 100 octets).
//         PkProbe --pk3 box1.pk3   même chose, avec les Pokémon de box1.pk3 : sert à comparer
//                                  Mono et CoreCLR sur exactement les mêmes données (PID aléatoires).
//         PkProbe <save.sav> --pk3 box1.pk3
//                                  les deux dans le même lancement (run console : G3, G4 et G5).
//
// Rapport : report.json (report-jit.json en JIT complet, PKPROBE_JIT=1 dans app.txt).
//
// Le même programme tourne sous CoreCLR (oracle) : les sorties doivent être identiques.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text.Json;
using PKHeX.Core;

namespace PkProbe;

public static class Program
{
    const int French = (int)LanguageID.French;

    public static int Main(string[] args)
    {
        var report = new Dictionary<string, object>();
        double t0 = Out.UptimeMs();
        report["runtime"] = Out.OnMono ? "mono" : "coreclr";
        report["uptime_at_main_ms"] = t0;
        Out.Log($"PkProbe : debut ({report["runtime"]}), memoire {Mb(Out.ProcessMemory())} Mo");

        // Chargement de PKHeX.Core : premier type touché.
        var sw = Stopwatch.StartNew();
        var asm = typeof(SaveFile).Assembly;
        report["pkhex_load_ms"] = sw.Elapsed.TotalMilliseconds;
        Out.Log($"PKHeX.Core charge en {sw.Elapsed.TotalMilliseconds:F1} ms ({asm.GetName().Version})");

        // Arguments : [save] [--pk3 box1.pk3 | --synthetic]. Avec une save et --pk3, les deux
        // passent dans le même lancement (un run console coûte cher, CLAUDE.md règle 2) :
        // la save pour G3 et G5, la boîte de box1.pk3 pour les 30 analyses de G4.
        string? input = args.FirstOrDefault(a => !a.StartsWith("--", StringComparison.Ordinal) && !a.EndsWith(".pk3", StringComparison.Ordinal));
        int pk3At = Array.IndexOf(args, "--pk3");
        string? pk3 = pk3At >= 0 && pk3At + 1 < args.Length ? args[pk3At + 1] : null;
        bool synthetic = args.Contains("--synthetic");
        if (input == null && pk3 == null && !synthetic)
        {
            Out.Log("usage : PkProbe [<save.sav>] [--pk3 box1.pk3 | --synthetic]");
            return 2;
        }
        report["exec"] = AppContext.GetData("PKPROBE_EXEC") as string ?? (Out.OnMono ? "?" : "coreclr");

        var legality = new List<double>();
        bool ok = true;
        bool g5 = true;
        if (input != null)
        {
            // 1. Détection.
            byte[] original = File.ReadAllBytes(input);
            sw.Restart();
            if (!SaveUtil.TryGetSaveFile(original.ToArray(), out var sav, input))
            {
                Out.Log($"G3: ECHEC, save non reconnue ({original.Length} octets)");
                return 1;
            }
            report["detect_ms"] = sw.Elapsed.TotalMilliseconds;
            Out.Log($"save : {sav.GetType().Name}, {sav.Version}, OT {sav.OT}, {original.Length} octets, detectee en {sw.Elapsed.TotalMilliseconds:F1} ms");

            // 2. Équipe et boîte 1.
            var mons = ListMons(sav, withParty: true);

            // 3. Round-trip sans modification, jamais par-dessus l'original.
            sw.Restart();
            byte[] written = sav.Write().ToArray();
            report["write_ms"] = sw.Elapsed.TotalMilliseconds;
            string outPath = Path.ChangeExtension(input, ".out.sav");
            File.WriteAllBytes(outPath, written);
            int firstDiff = FirstDifference(original, written);
            bool identical = firstDiff < 0;
            report["roundtrip_identical"] = identical;
            Out.Log(identical
                ? $"round-trip : identique a l'octet pres ({written.Length} octets) -> {outPath}"
                : $"round-trip : DIFFERENT (tailles {original.Length}/{written.Length}, premier ecart a 0x{firstDiff:X})");

            // 3 bis. Écriture avec modification : le premier Pokémon de l'équipe est copié dans
            // le dernier slot de la boîte 1, puis la save écrite est relue et vérifiée.
            bool edited = sav.PartyData.Count == 0 || EditRoundTrip(original, input, report);

            // 4. LegalityAnalysis : le premier Pokémon paie le chargement à froid des tables.
            report["save_legality_valid"] = Legality(mons, legality);
            report["save_mons"] = mons.Count;

            // 5. G5 : le même travail par le moteur de PKForge (D13).
            g5 = PkForgeEngine(original, Path.ChangeExtension(input, ".edit.out.sav"), report);
            ok = mons.Count > 0 && identical && edited;
            Out.Log(ok ? "G3: OK" : "G3: ECHEC");
            Out.Log(g5 ? "G5: OK" : "G5: ECHEC");
        }

        if (pk3 != null || synthetic)
        {
            // G4 : 30 Pokémon dans la boîte 1. box1.pk3 vient de --synthetic sous CoreCLR :
            // Mono et l'oracle analysent exactement les mêmes données.
            sw.Restart();
            var box = pk3 != null ? LoadPk3Box(pk3) : MakeSyntheticSave();
            report["synthetic_build_ms"] = sw.Elapsed.TotalMilliseconds;
            var mons = ListMons(box, withParty: false);
            int before = legality.Count;
            int valid = Legality(mons, legality);
            report["box_legality_valid"] = valid;
            report["box_mons"] = mons.Count;
            bool boxOk = mons.Count > 0 && valid == mons.Count;
            ok &= boxOk;
            if (before > 0 && mons.Count > 0)
                report["box_legality_avg_ms"] = legality.Skip(before).Average();
            Out.Log(boxOk ? "boite G4 : OK" : "boite G4 : ECHEC");
        }

        if (legality.Count > 0)
        {
            // Premier = à froid (tables de légalité et d'encounters), puis moyenne des suivants.
            report["legality_first_ms"] = legality[0];
            report["legality_warm_avg_ms"] = legality.Count > 1 ? legality.Skip(1).Average() : legality[0];
            report["legality_count"] = legality.Count;
            Out.Log($"legalite : {legality.Count} analyses, premiere (a froid) {legality[0]:F1} ms, moyenne a chaud {report["legality_warm_avg_ms"]:F1} ms");
        }

        report["gc_heap_mb"] = Mb(GC.GetTotalMemory(false));
        report["process_mb"] = Mb(Out.ProcessMemory());
        report["total_ms"] = Out.UptimeMs() - t0;
        File.WriteAllText(report["exec"] as string == "jit" ? "report-jit.json" : "report.json", JsonSerializer.Serialize(report, new JsonSerializerOptions { WriteIndented = true }));
        Out.Log($"memoire : GC {report["gc_heap_mb"]} Mo, processus {report["process_mb"]} Mo ; rapport ecrit");

        Out.Log(ok && g5 ? "PkProbe : OK" : "PkProbe : ECHEC");
        return ok && g5 ? 0 : 1;
    }

    // Save Émeraude vierge, boîte 1 remplie de Pokémon que PKHeX génère depuis
    // ses propres tables d'encounters (donc censés être légaux).
    static SaveFile MakeSyntheticSave()
    {
        var sav = BlankSaveFile.Get(GameVersion.E, "PROBE", LanguageID.French);
        // 30 espèces de Hoenn, de Arcko (252) à Nirondelle (276) et quelques autres.
        ushort[] species = Enumerable.Range(252, 25).Select(i => (ushort)i)
            .Concat(new ushort[] { 280, 283, 285, 287, 293 }).ToArray();
        int slot = 0;
        foreach (var s in species)
        {
            var template = new PK3 { Species = s };
            var enc = EncounterMovesetGenerator.GenerateEncounters(template, sav, ReadOnlyMemory<ushort>.Empty, GameVersion.E).FirstOrDefault();
            if (enc == null) { Out.Log($"  pas d'encounter pour {s}"); continue; }
            var pk = enc.ConvertToPKM(sav);
            sav.SetBoxSlotAtIndex(pk, 0, slot++);
        }
        Out.Log($"save synthetique : {sav.GetType().Name}, {slot} Pokemon dans la boite 1");
        var raw = new byte[slot * 100];
        for (int i = 0; i < slot; i++)
            sav.GetBoxSlotAtIndex(0, i).WriteEncryptedDataParty(raw.AsSpan(i * 100, 100));
        File.WriteAllBytes("box1.pk3", raw);
        return sav;
    }

    static SaveFile LoadPk3Box(string path)
    {
        var sav = BlankSaveFile.Get(GameVersion.E, "PROBE", LanguageID.French);
        var raw = File.ReadAllBytes(path);
        for (int i = 0; i < raw.Length / 100; i++)
            sav.SetBoxSlotAtIndex(new PK3(raw.AsMemory(i * 100, 100).ToArray()), 0, i);
        Out.Log($"save synthetique : {sav.GetType().Name}, {raw.Length / 100} Pokemon lus dans {path}");
        return sav;
    }

    static List<(string Where, PKM Pk)> ListMons(SaveFile sav, bool withParty)
    {
        var mons = new List<(string, PKM)>();
        int party = 0;
        if (withParty)
        {
            var data = sav.PartyData;
            for (int i = 0; i < data.Count; i++) AddMon(mons, $"equipe {i + 1}", data[i]);
            party = mons.Count;
        }
        var box = sav.GetBoxData(0);
        for (int i = 0; i < box.Length; i++) AddMon(mons, $"boite 1, slot {i + 1,2}", box[i]);
        Out.Log(withParty ? $"equipe : {party} Pokemon, boite 1 : {mons.Count - party} Pokemon" : $"boite 1 : {mons.Count} Pokemon");
        return mons;
    }

    static int Legality(List<(string Where, PKM Pk)> mons, List<double> timings)
    {
        var sw = new Stopwatch();
        int valid = 0;
        foreach (var (where, pk) in mons)
        {
            sw.Restart();
            var la = new LegalityAnalysis(pk);
            double ms = sw.Elapsed.TotalMilliseconds;
            timings.Add(ms);
            if (la.Valid) valid++;
            Out.Log($"  legalite {where} : {(la.Valid ? "legal" : "ILLEGAL")} en {ms:F1} ms");
        }
        return valid;
    }

    static void AddMon(List<(string, PKM)> mons, string where, PKM pk)
    {
        if (pk.Species == 0) return;
        mons.Add((where, pk));
        Out.Log($"  {where} : {SpeciesName.GetSpeciesName(pk.Species, French),-12} niv. {pk.CurrentLevel,3}  PID {pk.PID:X8}  OT {pk.OriginalTrainerName}");
    }

    static bool EditRoundTrip(byte[] original, string input, Dictionary<string, object> report)
    {
        var sw = Stopwatch.StartNew();
        // On repart des octets d'origine : la session précédente reste intacte.
        if (!SaveUtil.TryGetSaveFile(original.ToArray(), out var sav, input)) return false;
        var pk = sav.PartyData[0].Clone();
        int last = sav.BoxSlotCount - 1;
        sav.SetBoxSlotAtIndex(pk, 0, last);
        byte[] written = sav.Write().ToArray();
        string editPath = Path.ChangeExtension(input, ".edit.out.sav");
        File.WriteAllBytes(editPath, written);
        if (!SaveUtil.TryGetSaveFile(File.ReadAllBytes(editPath), out var back, editPath)) { Out.Log("edition : save ecrite non reconnue"); return false; }
        var got = back.GetBoxSlotAtIndex(0, last);
        bool ok = got.Species == pk.Species && got.PID == pk.PID && got.OriginalTrainerName == pk.OriginalTrainerName
            && back.PartyData.Count == sav.PartyData.Count;
        report["edit_roundtrip_ok"] = ok;
        report["edit_roundtrip_ms"] = sw.Elapsed.TotalMilliseconds;
        Out.Log(ok
            ? $"edition : {SpeciesName.GetSpeciesName(pk.Species, French)} copie en boite 1 slot {last + 1}, relu a l'identique -> {editPath}"
            : $"edition : ECHEC (relu {got.Species}/{got.PID:X8}, attendu {pk.Species}/{pk.PID:X8})");
        return ok;
    }

    static bool PkForgeEngine(byte[] original, string editedPath, Dictionary<string, object> report)
    {
        var sw = Stopwatch.StartNew();
        var engine = new PKForge.Engine.SaveEngine();
        var snap = engine.Open(original, "emerald");
        double openMs = sw.Elapsed.TotalMilliseconds;
        int filled = snap.Slots.Count(x => x.Species != null);
        Out.Log($"PKForge : SaveEngine.Open -> {snap.Format}, Gen {snap.Generation}, {snap.Slots.Count} slots, {filled} occupes, en {openMs:F1} ms");

        sw.Restart();
        using var session = engine.OpenSession(original, "emerald");
        var serialized = session.Serialize().ToArray();
        bool same = FirstDifference(original, serialized) < 0;
        Out.Log($"PKForge : session.Serialize {(same ? "identique a l'original" : "DIFFERENT de l'original")} en {sw.Elapsed.TotalMilliseconds:F1} ms");

        // La save éditée par PkProbe : PKForge doit voir le Pokémon copié, et le juger légal.
        var edited = engine.Open(File.ReadAllBytes(editedPath), "edit");
        var copied = edited.Slots.FirstOrDefault(x => x.Box == 0 && x.Species != null);
        Out.Log(copied != null
            ? $"PKForge : save editee, boite 1 slot {copied.Slot + 1} = {SpeciesName.GetSpeciesName((ushort)copied.Species!.Value, French)}, {(copied.IsLegal ? "legal" : "ILLEGAL")}"
            : "PKForge : save editee, aucun Pokemon en boite 1");
        report["pkforge_open_ms"] = openMs;
        report["pkforge_serialize_identical"] = same;
        return same && filled == 0 && copied != null && copied.IsLegal;
    }

    static int FirstDifference(byte[] a, byte[] b)
    {
        int n = Math.Min(a.Length, b.Length);
        for (int i = 0; i < n; i++) if (a[i] != b[i]) return i;
        return a.Length == b.Length ? -1 : n;
    }

    static long Mb(long bytes) => bytes < 0 ? -1 : bytes / 1024 / 1024;
}
