// Ce que PKForge.App prend à Android (Platforms/Android et les fichiers exclus par
// PkForgeApp.csproj). Rien n'est silencieux : une fonction absente de la Vita le logue une
// fois (CLAUDE.md, règle 6) et rend la réponse « indisponible » que PKForge sait traiter.
using System.Collections.Concurrent;
using System.Diagnostics;
using System.Text.Json;
using PKForge.App.Services;
using PKForge.Domain;
using PKForge.Infrastructure;

namespace PKForge.App
{
    internal static class Absent
    {
        private static readonly ConcurrentDictionary<string, byte> Dits = new();
        public static void Dire(string quoi)
        {
            if (Dits.TryAdd(quoi, 0)) PkProbe.Out.Log($"non disponible sur la Vita : {quoi}");
        }
    }

    public sealed record LastSave(string DocumentId, string Name);

    /// <summary>Les widgets de l'écran d'accueil d'Android : il n'y en a pas sur la Vita.</summary>
    public static class HomeWidgetStore
    {
        public static HomeWidgetSettings Settings { get; private set; } = new();
        public static void Save(HomeWidgetSettings settings) => Settings = settings;
        public static LastSave? Last => null;
        public static Dictionary<string, EggWidgetSnapshot> Eggs => [];
    }

    public static class PokeparkWidgetPublisher
    {
        public static bool HasActiveWidgets() => false;
        public static Task RefreshAsync(TimeSpan _) => Task.CompletedTask;
    }

    public static class HomeWidgets
    {
        public static bool HasAny(HomeWidgetKind kind) => false;
        public static void Refresh(HomeWidgetKind kind) { }
        public static void Refresh(WidgetSlot slot) { }
        public static void RefreshAll() { }
        public static Task CaptureOpenSaveAsync() => Task.CompletedTask;
        public static Task SetPartnerAsync(PartnerChoice? partner)
        {
            HomeWidgetStore.Save(HomeWidgetStore.Settings with { Partner = partner });
            return Task.CompletedTask;
        }
        public static PartnerChoice? PartnerFrom(byte[] data, string? format, string origin, Guid? bankId, string? documentId)
        {
            var engine = IPlatformApplication.Current?.Services.GetService<ISaveEngine>();
            if (engine?.TryDescribeEntity(data, origin, format) is not { } info) return null;
            return new PartnerChoice(info.Nickname, info.Species, info.Form, info.Shiny, info.Level, origin, bankId, documentId,
                info.Format ?? format, Convert.ToBase64String(data));
        }
    }
}

namespace PKForge.App.Services
{
    /// <summary>Un pas par image de l'hôte, sur le thread de l'interface (le Choreographer d'Android).</summary>
    public sealed class VsyncLoop(Func<float, bool> step)
    {
        private static readonly List<VsyncLoop> Actives = [];
        private long _last;

        public bool IsRunning { get; private set; }

        public void Start()
        {
            if (IsRunning) return;
            IsRunning = true;
            _last = Stopwatch.GetTimestamp();
            Actives.Add(this);
        }

        public void Stop()
        {
            IsRunning = false;
            Actives.Remove(this);
        }

        /// <summary>Appelé par l'hôte une fois par image.</summary>
        public static void Image()
        {
            foreach (var boucle in Actives.ToArray())
            {
                if (!boucle.IsRunning) continue;
                var maintenant = Stopwatch.GetTimestamp();
                var ecoule = Math.Min((float)Stopwatch.GetElapsedTime(boucle._last, maintenant).TotalMilliseconds, 50f);
                boucle._last = maintenant;
                bool encore;
                try { encore = step_(boucle, ecoule); }
                catch (Exception error)
                {
                    AppLog.Error("frame", "An animation step failed; it was stopped", error);
                    encore = false;
                }
                if (!encore) boucle.Stop();
            }
        }

        private static bool step_(VsyncLoop boucle, float ms) => boucle.Pas(ms);
        private bool Pas(float ms) => step(ms);
    }

    public sealed class GameSound
    {
        public static GameSound Achievement { get; } = new("achievement_sound");
        public static GameSound Evolution { get; } = new("evolution_sound");
        private readonly string _key;
        private GameSound(string key) => _key = key;

        public bool IsOn
        {
            get => Preferences.Default.Get(_key, true);
            set => Preferences.Default.Set(_key, value);
        }

        public Task PlayAsync() { Absent.Dire("sons"); return Task.CompletedTask; }
        public Task<Task?> StartAsync() { Absent.Dire("sons"); return Task.FromResult<Task?>(null); }
        public void Stop() { }
        public static void PauseForBackground() { }
        public static void ResumeFromBackground() { }
    }
}

namespace PKForge.App.Platforms.Android
{
    /// <summary>Le lecteur de musique : une bibliothèque toujours vide, jamais de son.</summary>
    public sealed class MusicPlayer : IMusicPlayer
    {
        public IReadOnlyList<MusicTrack> Library => [];
        public bool IsPlaying => false;
        public bool IsOn => false;
        public int? CurrentIndex => null;
        public MusicOrder Order => default;
        public MusicPlace Place { get; private set; }
        public int Add(IReadOnlyList<PickedDocument> documents) { Absent.Dire("musique"); return 0; }
        public void Remove(int index) { }
        public void Clear() { }
        public void Play() => Absent.Dire("musique");
        public void Pause() { }
        public void Skip() { }
        public void SetOrder(MusicOrder order) { }
        public void SetAutostart(bool on) { }
        public bool Autostart => false;
        public MusicSource SourceFor(MusicPlace place) => MusicSource.Parse("");
        public void SetSource(MusicPlace place, MusicSource source) => Absent.Dire("musique");
        public void EnterPlace(MusicPlace place) => Place = place;
        public int Volume => 0;
        public void SetVolume(int volume) { }
        public void MaybeAutostart() { }
        public void PauseForBackground() { }
        public void ResumeFromBackground() { }
        public string? LastError => null;
    }
}

namespace PKForge.App.Services
{
    /// <summary>Pas de mise à jour depuis l'app : la Vita ne joint pas GitHub et n'installe pas d'APK.</summary>
    public sealed class AppUpdateService
    {
        public string SkippedVersion => "";
        public static bool CanInstallUpdates() => false;
        public Task<AppUpdateCheck> CheckAsync(CancellationToken cancellationToken = default)
        {
            Absent.Dire("mises à jour");
            return Task.FromResult(new AppUpdateCheck(false, null, "Updates are not available on this device."));
        }
        public bool ShouldPromptAutomatically(AvailableAppUpdate update) => false;
        public void DontRemindMe(AvailableAppUpdate update) { }
        public Task<AppUpdateInstallResult> DownloadAndInstallAsync(AvailableAppUpdate update, Action<long, long> onProgress, CancellationToken cancellationToken) =>
            throw new NotSupportedException("Updates are not available on this device.");
        public static void OpenInstallPermissionSettings() => Absent.Dire("mises à jour");
    }

    public static class UpdateInstallReceiver
    {
        public static event Action<string>? Failed { add { } remove { } }
    }

    /// <summary>Le transfert des données vers un autre appareil : pas dans cet essai.</summary>
    public static class AppDataTransfer
    {
        private static NotSupportedException Non() => new("Moving data is not available on this device.");
        public static string SafetyFolder => Path.Combine(FileSystem.AppDataDirectory, "data-safety");
        public static void ApplyPreferences(IReadOnlyList<PreferenceValue> values) => throw Non();
        public static DataArchiveManifest ExportTo(string path) => throw Non();
        public static string ExportForSharing() => throw Non();
        public static string WriteSafetyArchive() => throw Non();
        public static IReadOnlyList<WatchedRoot> ToRelink => [];
        public static void SetToRelink(IReadOnlyList<WatchedRoot> roots) { }
        public static Task<(DataArchiveReader Reader, Stream File)> OpenAsync(FileResult pick) => throw Non();
    }
}

namespace PKForge.App.Views
{
    public enum HomeWidgetTab { Pokepark, Walker, Partner, Egg }

    public static class WidgetMenu
    {
        public static Task ShowAsync(Grid host, HomeWidgetTab start) { Absent.Dire("widgets"); return Task.CompletedTask; }
        public static Task<bool> OfferOnceAsync(Grid host, HomeWidgetKind kind, string line) => Task.FromResult(false);
    }

    public static class BadAppleEgg
    {
        public static Task PlayAsync(Grid host) { Absent.Dire("Bad Apple"); return Task.CompletedTask; }
    }
}

// Quelques lignes de PKForge nomment des types d'Android hors de #if ANDROID : les vues
// natives, les journaux et les exceptions Java.
namespace Android.Util
{
    public static class Log
    {
        public static void Info(string tag, string message) => PkProbe.Out.Log($"{tag} : {message}");
        public static void Warn(string tag, string message) => PkProbe.Out.Log($"{tag} : {message}");
        public static void Error(string tag, string message) => PkProbe.Out.Log($"{tag} : {message}");
    }
}

namespace Java.Lang
{
    public class Exception : System.Exception;
}

namespace Android.Views
{
    public enum MotionEventActions { Down, Up, Move, Cancel }
    public enum FeedbackConstants { LongPress }

    public sealed class MotionEvent(MotionEventActions action, float x, float y)
    {
        public MotionEventActions ActionMasked => action;
        public float GetX() => x;
        public float GetY() => y;
    }

    public sealed class TouchEventArgs(MotionEvent? motion) : EventArgs
    {
        public MotionEvent? Event { get; } = motion;
        public bool Handled { get; set; }
    }

    /// <summary>La « vue native » d'un nœud (Hote/Noeud.cs) : ce que PKForge en touche directement.</summary>
    public sealed class View
    {
        public bool Focusable { get; set; }
        public bool FocusableInTouchMode { get; set; }
        public object? Context => null;
        public event EventHandler<TouchEventArgs>? Touch;
        public bool EcouteLeToucher => Touch is not null;
        public bool PerformHapticFeedback(FeedbackConstants kind) { PKForge.App.Absent.Dire("vibration"); return false; }

        /// <summary>Appelé par Tactile, en pixels depuis le coin de la vue.</summary>
        public void Envoyer(MotionEventActions action, float x, float y) => Touch?.Invoke(this, new TouchEventArgs(new MotionEvent(action, x, y)));
    }

    public sealed class ViewConfiguration
    {
        public static ViewConfiguration Get(object? context) => new();
        public int ScaledTouchSlop => (int)Math.Ceiling(8 * PKForge.App.DeviceDisplay.Densite);
        public static int LongPressTimeout => 500;
    }
}
