// « --banque » : six Pokémon de l'équipe de la save dans la Banque avant le scénario de l'accueil. Sans eux,
// la Banque et le Poképark sont vides, et la moitié de leur code (index, portraits, animations) ne tourne pas.
using PKForge.Domain;

namespace PKForge.App.Hote;

public static partial class Programme
{
    private static void RemplirBanque(IServiceProvider services)
    {
        var banque = services.GetRequiredService<IBankService>();
        if (banque.Count > 0) return;
        var moteur = services.GetRequiredService<ISaveEngine>();
        string save = Directory.GetFiles(Explorateur.Saves).Order(StringComparer.Ordinal).First(f => !Coffre.EstSortie(f));
        var partie = moteur.OpenSession(File.ReadAllBytes(save), Path.GetFileName(save));
        var depots = new List<BankDeposit>();
        foreach (var s in partie.Snapshot.Slots.Where(s => s.Box < 0 && s.Species is > 0))
        {
            var e = partie.ExportSlot(s.Box, s.Slot);
            if (e is not null && moteur.TryDescribeEntity(e.Data, Path.GetFileName(save), e.Format) is { } info) depots.Add(new(e.Data, info));
        }
        banque.AddMany(depots);
        PkProbe.Out.Log($"banque : {banque.Count} Pokemon deposes");
    }
}
