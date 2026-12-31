// Les services de plateforme de MAUI (Microsoft.Maui.Essentials) n'ont pas de version
// net10.0 : tous leurs appels lèvent NotImplementedInReferenceAssembly. PKForge.App est
// compilé dans l'espace de noms PKForge.App, qui passe avant les using : des classes du
// même nom, ici, prennent leur place sans toucher aux sources de PKForge.
using System.Collections.Concurrent;
using System.Globalization;
using System.Text;
using System.Text.Json;

namespace PKForge.App;

/// <summary>Le thread de l'interface : la boucle de l'hôte (Hote/) y vide la file.</summary>
public static class MainThread
{
    private static readonly ConcurrentQueue<(Action Action, object Quoi)> File = new();
    /// <summary>Durée du travail en file depuis la dernière remise à zéro.</summary>
    public static double EnFileMs;
    private static int s_id = -1;

    public static bool IsMainThread => Environment.CurrentManagedThreadId == s_id;
    public static void Installer() => s_id = Environment.CurrentManagedThreadId;

    // Comme Android : tout de suite si on est déjà sur le thread de l'interface.
    public static void BeginInvokeOnMainThread(Action action)
    {
        if (IsMainThread) action(); else File.Enqueue((action, action));
    }

    public static void Poster(Action action, object? quoi = null) => File.Enqueue((action, quoi ?? action));

    /// <summary>Exécute ce qui était en file au début de l'appel (pas ce qui s'y ajoute).</summary>
    public static int Vider()
    {
        int n = File.Count, faits = 0;
        while (faits < n && File.TryDequeue(out var e)) { faits++; Chronometrer(e.Action, e.Quoi); }
        return faits;
    }

    /// <summary>Au run 61, un travail en file a bloqué l'écran 3,5 s sans que le log dise lequel.</summary>
    internal static void Chronometrer(Action action, object quoi)
    {
        long t = System.Diagnostics.Stopwatch.GetTimestamp();
        try { action(); }
        finally
        {
            double ms = System.Diagnostics.Stopwatch.GetElapsedTime(t).TotalMilliseconds;
            EnFileMs += ms;
            // Un await qui reprend : la cible du délégué est la machine d'état, son type nomme la méthode.
            if (ms > 200)
            {
                while (quoi is Delegate { Target: Delegate dedans }) quoi = dedans;
                PkProbe.Out.Log($"  travail en file de {ms:F0} ms : {(quoi is Delegate d ? $"{d.Target} {d.Method.DeclaringType}.{d.Method.Name}" : quoi)}");
            }
        }
    }

    public static Task InvokeOnMainThreadAsync(Action action) => InvokeOnMainThreadAsync(() => { action(); return true; });

    public static Task<T> InvokeOnMainThreadAsync<T>(Func<T> f)
    {
        if (IsMainThread) return Task.FromResult(f());
        var tcs = new TaskCompletionSource<T>(TaskCreationOptions.RunContinuationsAsynchronously);
        File.Enqueue((() => { try { tcs.SetResult(f()); } catch (Exception e) { tcs.SetException(e); } }, f));
        return tcs.Task;
    }

    public static async Task InvokeOnMainThreadAsync(Func<Task> f) => await await InvokeOnMainThreadAsync<Task>(f);
    public static async Task<T> InvokeOnMainThreadAsync<T>(Func<Task<T>> f) => await await InvokeOnMainThreadAsync<Task<T>>(f);
}

/// <summary>data/ et cache/ à côté de l'app ; les ressources du paquet dans assets.pak.</summary>
public static class FileSystem
{
    public static string AppDataDirectory { get; } = Dossier("data");
    public static string CacheDirectory { get; } = Dossier("cache");

    private static string Dossier(string nom) => Directory.CreateDirectory(nom).FullName;

    public static Task<Stream> OpenAppPackageFileAsync(string nom)
    {
        if (Paquet.Value.Lire(nom) is { } octets) return Task.FromResult<Stream>(new MemoryStream(octets, writable: false));
        // Une police déclarée par MauiFont est à la racine du paquet Android.
        // Les sons sont à part, en WAV (tools/appdata.sh).
        try { return Task.FromResult<Stream>(File.OpenRead(nom.StartsWith("sounds/", StringComparison.Ordinal) ? nom : Path.Combine("fonts", nom))); }
        catch (Exception e) when (e is FileNotFoundException or DirectoryNotFoundException)
        {
            if (Absents.TryAdd(nom, 0)) PkProbe.Out.Log($"ressource absente : {nom}");
            return Task.FromException<Stream>(new FileNotFoundException(nom, nom));
        }
    }

    public static Task<bool> AppPackageFileExistsAsync(string nom) => Task.FromResult(Paquet.Value.Contient(nom));

    private static readonly ConcurrentDictionary<string, byte> Absents = new();
    private static readonly Lazy<Ressources> Paquet = new(() => new Ressources("assets.pak"));

    /// <summary>Le fichier de tools/pack-assets.py : un index en texte, puis les fichiers bout à bout.</summary>
    internal sealed class Ressources
    {
        private readonly FileStream _fichier;
        private readonly Dictionary<string, (long Position, int Taille)> _index = new(StringComparer.Ordinal);

        public Ressources(string chemin)
        {
            _fichier = File.OpenRead(chemin);
            var entete = new List<byte>();
            for (int o = _fichier.ReadByte(); o is not ('\n' or -1) && entete.Count < 32; o = _fichier.ReadByte()) entete.Add((byte)o);
            var mots = Encoding.ASCII.GetString([.. entete]).Split(' ');
            if (mots is not ["PKFA1", _]) throw new InvalidDataException($"{chemin} : en-tête inconnu");
            var texte = new byte[int.Parse(mots[1], CultureInfo.InvariantCulture)];
            _fichier.ReadExactly(texte);
            long debut = _fichier.Position;
            foreach (var ligne in Encoding.UTF8.GetString(texte).Split('\n', StringSplitOptions.RemoveEmptyEntries))
            {
                var c = ligne.Split('\t');
                _index[c[0]] = (debut + long.Parse(c[1], CultureInfo.InvariantCulture), int.Parse(c[2], CultureInfo.InvariantCulture));
            }
            PkProbe.Out.Log($"{chemin} : {_index.Count} fichiers");
        }

        public bool Contient(string nom) => _index.ContainsKey(nom);

        public byte[]? Lire(string nom)
        {
            if (!_index.TryGetValue(nom, out var place)) return null;
            byte[] octets;
            try { octets = new byte[place.Taille]; }
            catch (OutOfMemoryException)
            {
                // Le tas est plein d'images que le GC n'a pas encore rendues (run 61) : on ramasse, et on réessaie une fois.
                PkProbe.Out.Log($"ERREUR : plus de place pour {nom} ({place.Taille} octets, {PkProbe.Out.ProcessMemory() >> 20} Mo pris), ramassage puis second essai");
                GC.Collect();
                GC.WaitForPendingFinalizers();
                octets = new byte[place.Taille];
            }
            lock (_index)
            {
                _fichier.Position = place.Position;
                _fichier.ReadExactly(octets);
            }
            return octets;
        }
    }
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
