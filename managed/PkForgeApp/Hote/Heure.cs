using System.Globalization;
using System.Reflection;

namespace PKForge.App.Hote;

/// <summary>
/// L'heure locale de la console (D51). .NET pour Android lit le fuseau dans le système, qui n'existe
/// pas ici, et se rabat sur UTC. La Vita ne donne qu'un écart avec UTC : host/main.c le passe dans
/// PKPROBE_DECALAGE_MIN, et on en fait le fuseau local avant que quelqu'un lise l'heure.
/// </summary>
internal static class Heure
{
    public static void Regler()
    {
        if (!int.TryParse(Environment.GetEnvironmentVariable("PKPROBE_DECALAGE_MIN"), NumberStyles.AllowLeadingSign, CultureInfo.InvariantCulture, out int minutes)) return;
        const BindingFlags prive = BindingFlags.NonPublic | BindingFlags.Static | BindingFlags.Instance;
        try
        {
            var fuseau = TimeZoneInfo.CreateCustomTimeZone("Vita", TimeSpan.FromMinutes(minutes), "Vita", "Vita");
            // Champs privés de .NET 10, version figée (règle 3) : aucune API ne fixe le fuseau local.
            var cache = typeof(TimeZoneInfo).GetField("s_cachedData", prive)!.GetValue(null)!;
            cache.GetType().GetField("_localTimeZone", prive)!.SetValue(cache, fuseau);
        }
        catch (Exception e) { PkProbe.Out.Log($"ERREUR : fuseau horaire : {e.GetBaseException().Message}"); }
        PkProbe.Out.Log($"heure de l'app : {DateTime.Now:HH:mm}, UTC {DateTime.UtcNow:HH:mm}");
    }
}
