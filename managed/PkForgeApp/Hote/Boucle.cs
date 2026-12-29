using System.Diagnostics;
using Microsoft.Maui.Animations;
using Microsoft.Maui.Dispatching;
using PKForge.Domain;

namespace PKForge.App.Hote;

/// <summary>Le dispatcher de l'unique thread d'interface : la file de MainThread, plus des échéances.</summary>
public sealed class DispatcherVita : IDispatcher
{
    public static DispatcherVita Instance { get; } = new();
    private readonly PriorityQueue<Action, long> _echeances = new();

    public bool IsDispatchRequired => !MainThread.IsMainThread;
    public bool Dispatch(Action action) { MainThread.Poster(action); return true; }

    public bool DispatchDelayed(TimeSpan delay, Action action)
    {
        long quand = Stopwatch.GetTimestamp() + (long)(delay.TotalSeconds * Stopwatch.Frequency);
        lock (_echeances) _echeances.Enqueue(action, quand);
        return true;
    }

    public IDispatcherTimer CreateTimer() => new Minuterie(this);

    /// <summary>Exécute les échéances passées, à chaque tour de boucle.</summary>
    public int Echeances()
    {
        int n = 0;
        long maintenant = Stopwatch.GetTimestamp();
        while (true)
        {
            Action? action;
            lock (_echeances)
            {
                if (!_echeances.TryPeek(out action, out long quand) || quand > maintenant) return n;
                _echeances.Dequeue();
            }
            n++;
            MainThread.Chronometrer(action, action);
        }
    }

    private sealed class Minuterie(DispatcherVita dispatcher) : IDispatcherTimer
    {
        private int _tour;
        public TimeSpan Interval { get; set; }
        public bool IsRepeating { get; set; } = true;
        public bool IsRunning { get; private set; }
        public event EventHandler? Tick;

        public void Start()
        {
            if (IsRunning) return;
            IsRunning = true;
            Armer(++_tour, Interval);
        }

        public void Stop() { IsRunning = false; _tour++; }

        private void Armer(int tour, TimeSpan delai) => dispatcher.DispatchDelayed(delai, () =>
        {
            if (tour != _tour || !IsRunning) return;
            if (!IsRepeating) IsRunning = false;
            Tick?.Invoke(this, EventArgs.Empty);
            if (!IsRunning || tour != _tour) return;
            // Une décoration qui bat plus vite que l'écran ne se dessine prendrait tout le temps
            // de l'app (run 50 : le curseur de l'équipe, 45 ms pour des images de 42) : elle en
            // laisse les deux tiers aux boutons.
            double images = 3 * Ecran.DerniereMs;
            Armer(tour, IsRepeating && Interval.TotalMilliseconds < images ? TimeSpan.FromMilliseconds(Math.Min(images, 250)) : Interval);
        });
    }
}

public sealed class FournisseurDispatcher : IDispatcherProvider
{
    // Null hors du thread d'interface, comme sur Android.
    public IDispatcher? GetForCurrentThread() => MainThread.IsMainThread ? DispatcherVita.Instance : null;
}

/// <summary>Les await de PKForge reprennent sur le thread d'interface, comme sous Android.</summary>
public sealed class ContexteInterface : SynchronizationContext
{
    public override void Post(SendOrPostCallback d, object? state) => MainThread.Poster(() => d(state), state is Delegate ? state : d);
    public override void Send(SendOrPostCallback d, object? state)
    {
        if (MainThread.IsMainThread) d(state);
        else MainThread.InvokeOnMainThreadAsync(() => d(state)).GetAwaiter().GetResult();
    }
    public override SynchronizationContext CreateCopy() => this;
}

/// <summary>L'horloge des animations MAUI : un battement par image de l'hôte.</summary>
public sealed class Horloge : ITicker
{
    public static Horloge Instance { get; } = new();
    public bool IsRunning { get; private set; }
    public bool SystemEnabled => true;
    public int MaxFps { get; set; } = 60;
    public Action? Fire { get; set; }
    public void Start() => IsRunning = true;
    public void Stop() => IsRunning = false;
    public void Image() { if (IsRunning) Fire?.Invoke(); }
}

public sealed class UnSeulEcran : ISecondaryDisplayHost
{
    public bool IsAvailable => false;
    public ValueTask ShowAsync(CancellationToken cancellationToken = default) => default;
    public ValueTask DismissAsync(CancellationToken cancellationToken = default) => default;
}
