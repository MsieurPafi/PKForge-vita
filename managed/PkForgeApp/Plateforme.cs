// Les services de plateforme de MAUI (Microsoft.Maui.Essentials) n'ont pas de version
// net10.0 : tous leurs appels lèvent NotImplementedInReferenceAssembly. PKForge.App est
// compilé dans l'espace de noms PKForge.App, qui passe avant les using : des classes du
// même nom, ici, prennent leur place sans toucher aux sources de PKForge.
using System.Collections.Concurrent;
using System.Globalization;
using System.Text.Json;

namespace PKForge.App;

/// <summary>Le thread de l'interface : la boucle de l'hôte (Hote/) y vide la file.</summary>
public static class MainThread
{
    private static readonly ConcurrentQueue<Action> File = new();
    private static int s_id = -1;

    public static bool IsMainThread => Environment.CurrentManagedThreadId == s_id;
    public static void Installer() => s_id = Environment.CurrentManagedThreadId;

    // Comme Android : tout de suite si on est déjà sur le thread de l'interface.
    public static void BeginInvokeOnMainThread(Action action)
    {
        if (IsMainThread) action(); else File.Enqueue(action);
    }

    public static void Poster(Action action) => File.Enqueue(action);

    /// <summary>Exécute ce qui était en file au début de l'appel (pas ce qui s'y ajoute).</summary>
    public static int Vider()
    {
        int n = File.Count, faits = 0;
        while (faits < n && File.TryDequeue(out var action)) { faits++; action(); }
        return faits;
    }

    public static Task InvokeOnMainThreadAsync(Action action) => InvokeOnMainThreadAsync(() => { action(); return true; });

    public static Task<T> InvokeOnMainThreadAsync<T>(Func<T> f)
    {
        if (IsMainThread) return Task.FromResult(f());
        var tcs = new TaskCompletionSource<T>(TaskCreationOptions.RunContinuationsAsynchronously);
        File.Enqueue(() => { try { tcs.SetResult(f()); } catch (Exception e) { tcs.SetException(e); } });
        return tcs.Task;
    }

    public static async Task InvokeOnMainThreadAsync(Func<Task> f) => await await InvokeOnMainThreadAsync<Task>(f);
    public static async Task<T> InvokeOnMainThreadAsync<T>(Func<Task<T>> f) => await await InvokeOnMainThreadAsync<Task<T>>(f);
}

/// <summary>data/ et cache/ à côté de l'app ; les ressources du paquet dans assets/.</summary>
public static class FileSystem
{
    public static string AppDataDirectory { get; } = Dossier("data");
    public static string CacheDirectory { get; } = Dossier("cache");
    public const string Ressources = "assets";

    private static string Dossier(string nom) => Directory.CreateDirectory(nom).FullName;

    public static Task<Stream> OpenAppPackageFileAsync(string nom)
    {
        var chemin = Path.Combine(Ressources, nom);
        // Une police déclarée par MauiFont est à la racine du paquet Android.
        if (!File.Exists(chemin) && nom.EndsWith(".ttf", StringComparison.Ordinal)) chemin = Path.Combine("fonts", nom);
        try { return Task.FromResult<Stream>(File.OpenRead(chemin)); }
        catch (Exception e) when (e is FileNotFoundException or DirectoryNotFoundException)
        {
            if (Absents.TryAdd(nom, 0)) PkProbe.Out.Log($"ressource absente : {nom}");
            return Task.FromException<Stream>(new FileNotFoundException(nom, nom));
        }
    }

    private static readonly ConcurrentDictionary<string, byte> Absents = new();
}

/// <summary>Les préférences, dans un fichier JSON écrit à chaque changement.</summary>
public static class Preferences
{
    public static IPreferences Default { get; } = new Fichier(Path.Combine(FileSystem.AppDataDirectory, "preferences.json"));

    private sealed class Fichier : IPreferences
    {
        private readonly string _chemin;
        private readonly Dictionary<string, string> _valeurs;

        public Fichier(string chemin)
        {
            _chemin = chemin;
            _valeurs = File.Exists(chemin) ? JsonSerializer.Deserialize<Dictionary<string, string>>(File.ReadAllText(chemin)) ?? [] : [];
        }

        private static string Cle(string key, string? sharedName) => sharedName is null ? key : $"{sharedName}/{key}";

        public bool ContainsKey(string key, string? sharedName = null) { lock (_valeurs) return _valeurs.ContainsKey(Cle(key, sharedName)); }
        public void Remove(string key, string? sharedName = null) { lock (_valeurs) if (_valeurs.Remove(Cle(key, sharedName))) Ecrire(); }
        public void Clear(string? sharedName = null) { lock (_valeurs) { _valeurs.Clear(); Ecrire(); } }

        public void Set<T>(string key, T value, string? sharedName = null)
        {
            lock (_valeurs)
            {
                if (value is null) _valeurs.Remove(Cle(key, sharedName));
                else _valeurs[Cle(key, sharedName)] = value is DateTime d ? d.ToBinary().ToString(CultureInfo.InvariantCulture)
                    : Convert.ToString(value, CultureInfo.InvariantCulture)!;
                Ecrire();
            }
        }

        public T Get<T>(string key, T defaultValue, string? sharedName = null)
        {
            lock (_valeurs)
            {
                if (!_valeurs.TryGetValue(Cle(key, sharedName), out var texte)) return defaultValue;
                if (typeof(T) == typeof(DateTime)) return (T)(object)DateTime.FromBinary(long.Parse(texte, CultureInfo.InvariantCulture));
                return (T)Convert.ChangeType(texte, typeof(T), CultureInfo.InvariantCulture);
            }
        }

        private void Ecrire()
        {
            var partiel = _chemin + ".part";
            File.WriteAllText(partiel, JsonSerializer.Serialize(_valeurs));
            File.Move(partiel, _chemin, overwrite: true);
        }
    }
}

/// <summary>
/// L'écran vu par PKForge. Il est conçu pour 1080 lignes : Densite dit combien de pixels
/// réels fait une unité de mise en page (960x544 donne donc 960/Densite unités de large).
/// </summary>
public static class DeviceDisplay
{
    public static int Largeur { get; set; } = 960;
    public static int Hauteur { get; set; } = 544;
    public static double Densite { get; set; } = 1;
    public static DisplayInfo MainDisplayInfo => new(Largeur, Hauteur, Densite, DisplayOrientation.Landscape, DisplayRotation.Rotation0, 60);
    public static Ecran Current { get; } = new();

    public sealed class Ecran
    {
        public DisplayInfo MainDisplayInfo => DeviceDisplay.MainDisplayInfo;
    }
}

public static class AppInfo
{
    public static Infos Current { get; } = new();

    public sealed class Infos
    {
        public string VersionString => "3.2.4";
        public string BuildString => "324";
        public string PackageName => "org.pkforge.vita";
    }
}
