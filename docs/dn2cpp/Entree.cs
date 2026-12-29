// Trois essais dans un seul lancement console : la copie de la save de Côme, la save
// synthétique dont l'oracle est livré, puis les formats de nombres (format.patch).
using System; using System.IO;
namespace PkProbe;
static class Entree
{
    // Vide sur PC, "ux0:data/pkdn/" sur la Vita : un chemin relatif y donnerait app0:/.
    public static string Dossier = "";
    static int Main(string[] args)
    {
        if (args.Length > 0) Dossier = args[0];
        int echecs = 0;
        foreach (string save in new[] { "emerald.sav", "etude.sav" })
        {
            Console.WriteLine($"=== {save}");
            if (!File.Exists(Dossier + save)) { Console.WriteLine($"{save} : absente, essai saute"); echecs += save == "etude.sav" ? 1 : 0; continue; }
            try { if (Program.Main(new[] { Dossier + save, "--pk3", Dossier + "box1.pk3" }) != 0) echecs++; }
            catch (Exception e) { echecs++; Console.WriteLine("EXCEPTION " + e); }
            Console.WriteLine($"GC : tas {GC.GetTotalMemory(false) / 1048576.0:F1} Mo, {GC.CollectionCount(0)} ramassages");
        }
        Console.WriteLine("=== formats");
        try { Formats.Executer(); } catch (Exception e) { echecs++; Console.WriteLine("EXCEPTION " + e); }
        Console.WriteLine("=== fin");
        Console.WriteLine(echecs == 0 ? "PKDN: OK" : $"PKDN: ECHEC ({echecs})");
        return echecs;
    }
}
