// Le lecteur audio d'Android, pour les sons de PKForge (D45). GameSound, CryService et
// MusicPlayer sont compilés tels quels sur ces quelques types ; host/son.c décode et joue.
using Android.Content;

namespace Java.Lang
{
    public class Exception(string? message = null) : System.Exception(message);
    public class IllegalStateException(string? message = null) : Exception(message);
}

namespace Android.App
{
    public static class Application
    {
        public static Context Context => PKForge.App.Platform.AppContext;
    }
}

namespace Android.Media
{
    public enum AudioUsageKind { Media, Game }
    public enum AudioContentType { Music, Sonification }
    public enum Stream { Music }

    /// <summary>Le genre de son : la Vita n'en fait rien, tout sort par le même volume.</summary>
    public sealed class AudioAttributes
    {
        public sealed class Builder
        {
            public Builder SetUsage(AudioUsageKind usage) => this;
            public Builder SetContentType(AudioContentType contenu) => this;
            public AudioAttributes Build() => new();
        }
    }

    public sealed class AudioManager
    {
        /// <summary>Le volume se règle avec les boutons de la console, que l'app ne lit pas : jamais « muet ».</summary>
        public int GetStreamVolume(Stream flux) => 1;
    }

    public sealed class MediaPlayer
    {
        public sealed class ErrorEventArgs : EventArgs { public bool Handled { get; set; } }

        // Ceux qui jouent : leur fin s'annonce sur le fil principal, comme sur Android.
        private static readonly List<MediaPlayer> EnMarche = [];
        private static long s_prochain;

        private string? _chemin;
        private int _son = -1;
        private float _volume = 1;

        public event EventHandler? Completion;
        public event EventHandler<ErrorEventArgs>? Error;

        public void SetAudioAttributes(AudioAttributes attributs) { }
        public void SetDataSource(string chemin) => _chemin = chemin;
        public void SetDataSource(Context contexte, Net.Uri uri) => _chemin = uri.ToString();

        public void Prepare()
        {
            _son = PkProbe.Out.OnMono ? PkProbe.Native.SoundOpen(_chemin!) : -4;
            if (_son < 0)
                throw new IOException($"{Path.GetFileName(_chemin)}: " + _son switch
                {
                    -1 => "the file cannot be read.",
                    -3 => "this audio format is not supported (WAV, MP3, FLAC and Ogg Vorbis are).",
                    _ => "no sound here.",
                });
            PkProbe.Native.SoundVolume(_son, _volume);
        }

        public void SetVolume(float gauche, float droite)
        {
            _volume = Math.Max(gauche, droite);
            if (_son >= 0) PkProbe.Native.SoundVolume(_son, _volume);
        }

        public bool IsPlaying => _son >= 0 && PkProbe.Native.SoundState(_son) == 1;
        public int CurrentPosition => _son >= 0 ? PkProbe.Native.SoundPosition(_son) : 0;
        public void SeekTo(int ms) { if (_son >= 0) PkProbe.Native.SoundSeek(_son, ms); }

        public void Start()
        {
            if (_son < 0) throw new Java.Lang.IllegalStateException("not prepared");
            if (PkProbe.Native.SoundPlay(_son, 1) != 0) PkProbe.Out.Log($"son : {Path.GetFileName(_chemin)}");
            // Même refusé par la console, il finira tout de suite : PKForge n'attend pas pour rien.
            lock (EnMarche) if (!EnMarche.Contains(this)) EnMarche.Add(this);
        }

        public void Pause()
        {
            if (_son < 0) throw new Java.Lang.IllegalStateException("not prepared");
            PkProbe.Native.SoundPlay(_son, 0);
        }

        public void Stop()
        {
            if (_son < 0) throw new Java.Lang.IllegalStateException("not prepared");
            PkProbe.Native.SoundPlay(_son, 0);
            lock (EnMarche) EnMarche.Remove(this);
        }

        public void Release()
        {
            lock (EnMarche) EnMarche.Remove(this);
            if (_son >= 0) PkProbe.Native.SoundClose(_son);
            _son = -1;
        }

        /// <summary>À chaque tour de boucle : annonce les sons finis.</summary>
        public static void Image()
        {
            if (EnMarche.Count == 0 || Environment.TickCount64 < s_prochain) return;
            s_prochain = Environment.TickCount64 + 40;
            MediaPlayer[] finis;
            lock (EnMarche)
            {
                finis = [.. EnMarche.Where(m => m._son < 0 || PkProbe.Native.SoundState(m._son) == 2)];
                foreach (var m in finis) EnMarche.Remove(m);
            }
            foreach (var m in finis) m.Completion?.Invoke(m, EventArgs.Empty);
        }
    }
}
