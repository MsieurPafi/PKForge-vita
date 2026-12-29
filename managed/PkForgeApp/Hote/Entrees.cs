// La manette, le tactile et le clavier, rendus aux vues de PKForge comme le fait Android.
using System.Diagnostics;
using System.Reflection;
using Android.Views;
using View = Microsoft.Maui.Controls.View;
using PKForge.App.Services;
using SkiaSharp;
using SkiaSharp.Views.Maui;

namespace PKForge.App
{
    /// <summary>Le clavier vu par PKForge : ces extensions passent avant celles de MAUI, qui lèvent une exception sans plateforme.</summary>
    public static class SoftInputExtensions
    {
        public static bool IsSoftInputShowing(this ITextInput champ) => ReferenceEquals(Hote.Clavier.Champ, champ);
        public static Task<bool> ShowSoftInputAsync(this ITextInput champ, CancellationToken jeton) => Task.FromResult(Hote.Clavier.Ouvrir(champ));
        public static Task<bool> HideSoftInputAsync(this ITextInput champ, CancellationToken jeton) => Task.FromResult(Hote.Clavier.Fermer(champ));
    }
}

namespace PKForge.App.Hote
{
    /// <summary>Le clavier de la Vita (host/entrees.c), pour un champ à la fois.</summary>
    public static class Clavier
    {
        /// <summary>Le champ que le clavier remplit, ou null quand il est fermé.</summary>
        public static ITextInput? Champ { get; private set; }

        /// <summary>Tout le texte est sélectionné et rien n'est encore tapé : la frappe le remplace.</summary>
        public static bool Remplace { get; private set; }

        private static bool s_aOuvrir;

        public static bool Ouvrir(ITextInput champ)
        {
            if (ReferenceEquals(Champ, champ)) return true;
            if (Champ is { } avant) Fermer(avant);
            Champ = champ;
            ((IView)champ).IsFocused = true;
            // Au prochain tour : PKForge choisit la sélection juste après avoir demandé le clavier.
            s_aOuvrir = true;
            Redessiner(champ);
            return true;
        }

        public static bool Fermer(ITextInput champ)
        {
            if (!ReferenceEquals(Champ, champ)) return false;
            Champ = null;
            if (!s_aOuvrir) PkProbe.Native.KeyboardClose();
            s_aOuvrir = Remplace = false;
            ((IView)champ).IsFocused = false;
            Hauteur(DeviceDisplay.Hauteur);
            Redessiner(champ);
            return true;
        }

        /// <summary>Une fois par tour de boucle.</summary>
        public static void Image()
        {
            if (Champ is not { } champ || !PkProbe.Out.OnMono) return;
            if (s_aOuvrir)
            {
                s_aOuvrir = false;
                string texte = champ.Text ?? "";
                Remplace = texte.Length > 0 && champ.SelectionLength >= texte.Length;
                bool nombre = champ.Keyboard == Keyboard.Numeric;
                if (PkProbe.Native.KeyboardOpen(Remplace ? "" : texte, nombre ? 1 : 0, champ is IEditor ? 1 : 0, champ.MaxLength) < 0)
                {
                    s_aOuvrir = true; // rien à refermer
                    Fermer(champ);
                }
                return;
            }
            int etat = PkProbe.Native.KeyboardPoll();
            if ((etat & 8) != 0)
            {
                // Comme AdjustResize sur Android : la page se tient au-dessus du clavier.
                int haut = etat >> 16;
                Hauteur(haut >= 150 && haut < DeviceDisplay.Hauteur ? haut : DeviceDisplay.Hauteur);
            }
            if ((etat & 1) != 0)
            {
                Remplace = false;
                champ.Text = PkProbe.Native.KeyboardText();
                Redessiner(champ);
            }
            if ((etat & 2) != 0 && champ is IEntry entree)
            {
                Fermer(champ);
                entree.Completed();
            }
            else if ((etat & 4) != 0)
            {
                Fermer(champ);
                if (champ is IEditor editeur) editeur.Completed();
            }
        }

        private static void Hauteur(int utile)
        {
            if (Ecran.HauteurUtile == utile) return;
            Ecran.HauteurUtile = utile;
            Ecran.PlacementAFaire = true;
        }

        private static void Redessiner(ITextInput champ) => ((champ as IView)?.Handler as Noeud)?.Rafraichir();
    }

    /// <summary>Un doigt à la fois, avec les règles d'Android : la vue du dessus d'abord, et un défilement qui prend la main.</summary>
    public static class Tactile
    {
        private const float Seuil = 8; // en dp, comme ViewConfiguration.getScaledTouchSlop

        private static Noeud? s_cible;    // la vue qui a pris l'appui
        private static Noeud? s_defile;   // la vue défilante au-dessus d'elle
        private static bool s_glisse;     // le défilement a pris la main
        private static bool s_bouge;
        private static SKPoint s_depart, s_dernier;
        private static long s_quand;
        private static float s_vitesse;   // en pixels par ms
        private static Noeud? s_elan;

        /// <summary>Un bouton : l'élan s'arrête, et ce que ce bouton change s'affiche tout de suite.</summary>
        public static void Arreter()
        {
            s_elan = null;
            Decor.Oublier();
        }

        public static void Poser(int doigt, float x, float y)
        {
            s_elan = null;
            (s_depart, s_dernier, s_quand, s_vitesse) = (new(x, y), new(x, y), Stopwatch.GetTimestamp(), 0);
            (s_glisse, s_bouge) = (false, false);
            s_cible = Ecran.Racine.Toucher(s_depart, n => Prendre(n, doigt));
            s_defile = null;
            for (var n = s_cible; n is not null; n = n.Parent)
                if (n.Vue is IScrollView) { s_defile = n; break; }
        }

        private static bool Prendre(Noeud n, int doigt)
        {
            if (!n.Vue.IsEnabled) return n.Vue is IButton;
            if (n.EstToile) return n.EnvoyerToucher(doigt, SKTouchAction.Pressed, s_depart);
            if (n.Ecoutee is not null) { Envoyer(n, MotionEventActions.Down, s_depart); return true; }
            switch (n.Vue)
            {
                case IButton bouton: bouton.Pressed(); return true;
                case ITextInput or IScrollView: return true;
            }
            return Gestes(n).Any();
        }

        /// <summary>Le flux d'Android, pour les vues qui l'écoutent.</summary>
        private static bool Envoyer(Noeud? n, MotionEventActions action, SKPoint p)
        {
            if (n?.Ecoutee is not { } vue) return false;
            var q = n.Dans(p) ?? p;
            vue.Envoyer(action, q.X - n.Pixels.Left, q.Y - n.Pixels.Top);
            return true;
        }

        private static IEnumerable<TapGestureRecognizer> Gestes(Noeud n) =>
            n.Vue is View vue ? vue.GestureRecognizers.OfType<TapGestureRecognizer>() : [];

        public static void Deplacer(int doigt, float x, float y)
        {
            var p = new SKPoint(x, y);
            float seuil = Seuil * (float)DeviceDisplay.Densite;
            if (!s_bouge && SKPoint.Distance(p, s_depart) > seuil)
            {
                s_bouge = true;
                if (s_defile is { } vue && vue.PeutDefiler(p.X - s_depart.X, p.Y - s_depart.Y))
                {
                    s_glisse = true;
                    if (s_cible is { EstToile: true } toile) toile.EnvoyerToucher(doigt, SKTouchAction.Cancelled, p);
                    else if (!Envoyer(s_cible, MotionEventActions.Cancel, p)) (s_cible?.Vue as IButton)?.Released();
                    s_cible = null;
                }
            }
            if (s_glisse) { Decor.Defiler(s_defile!); s_defile!.DefilerDe(s_dernier.X - p.X, s_dernier.Y - p.Y); }
            else if (s_cible is { EstToile: true } toile) toile.EnvoyerToucher(doigt, SKTouchAction.Moved, p);
            else Envoyer(s_cible, MotionEventActions.Move, p);
            double ms = Vite.Ms(s_quand);
            if (ms > 0) s_vitesse = 0.6f * (float)((s_dernier.Y - p.Y) / Math.Max(4, ms)) + 0.4f * s_vitesse;
            (s_dernier, s_quand) = (p, Stopwatch.GetTimestamp());
        }

        public static void Lever(int doigt, float x, float y)
        {
            var p = new SKPoint(x, y);
            var cible = s_cible;
            s_cible = null;
            if (s_glisse)
            {
                if (Vite.Ms(s_quand) < 80 && Math.Abs(s_vitesse) > 0.1f) s_elan = s_defile;
                s_quand = Stopwatch.GetTimestamp();
                return;
            }
            if (cible is null) return;
            if (cible.EstToile) { cible.EnvoyerToucher(doigt, SKTouchAction.Released, p); return; }
            if (Envoyer(cible, MotionEventActions.Up, p)) return;
            bool dedans = cible.Contient(p);
            switch (cible.Vue)
            {
                case IButton bouton:
                    bouton.Released();
                    if (dedans) bouton.Clicked();
                    return;
                case ITextInput champ when dedans && !s_bouge:
                    Clavier.Ouvrir(champ);
                    return;
            }
            if (s_bouge || !dedans) return;
            foreach (var geste in Gestes(cible).ToArray())
            {
                if (geste.NumberOfTapsRequired > 1) { Absent.Dire("double appui sur une vue"); continue; }
                Taper(geste, (View)cible.Vue, ou => Position(ou, p));
            }
        }

        // Interne à MAUI : c'est ce qu'appellent ses gestes sur Android.
        private static readonly Action<TapGestureRecognizer, View, Func<IElement?, Point?>> Taper =
            typeof(TapGestureRecognizer).GetMethod("SendTapped", BindingFlags.Instance | BindingFlags.NonPublic)!
                .CreateDelegate<Action<TapGestureRecognizer, View, Func<IElement?, Point?>>>();

        private static Point? Position(IElement? ou, SKPoint p)
        {
            double d = DeviceDisplay.Densite;
            if (ou is null) return new Point(p.X / d, p.Y / d);
            if (ou.Handler is not Noeud n || n.Dans(p) is not { } q) return null;
            return new Point((q.X - n.Pixels.Left) / d, (q.Y - n.Pixels.Top) / d);
        }

        /// <summary>L'élan après un lâcher, à chaque tour de boucle.</summary>
        public static void Image()
        {
            if (s_elan is not { } vue) return;
            float ms = Math.Min(100, (float)Vite.Ms(s_quand));
            s_quand = Stopwatch.GetTimestamp();
            Decor.Defiler(vue);
            bool avance = vue.DefilerDe(0, s_vitesse * ms);
            s_vitesse *= MathF.Pow(0.95f, ms / 16);
            if (!avance || Math.Abs(s_vitesse) < 0.02f) s_elan = null;
        }
    }

    /// <summary>La file des entrées, dans l'ordre où elles sont arrivées.</summary>
    public static class Entrees
    {
        // SceCtrlButtons -> boutons de PKForge (croix = A, rond = B, comme la confirmation en Europe).
        private static readonly (uint Masque, PadButton Bouton)[] Boutons =
        [
            (0x4000, PadButton.A), (0x2000, PadButton.B), (0x8000, PadButton.X), (0x1000, PadButton.Y),
            (0x0008, PadButton.Start), (0x0001, PadButton.Select), (0x0100, PadButton.L), (0x0200, PadButton.R),
            (0x0010, PadButton.Up), (0x0040, PadButton.Down), (0x0080, PadButton.Left), (0x0020, PadButton.Right),
        ];
        private const uint Repetables = 0x0010 | 0x0040 | 0x0080 | 0x0020;

        private static uint s_tenus, s_boutons, s_stick; // tout, les boutons seuls, le stick gauche en croix
        private static long s_repete;
        public static int Appuis { get; private set; }

        /// <summary>Distribue ce qui vient d'être appuyé ou lâché. Faux quand START et SELECT sont tenus ensemble.</summary>
        private static bool Tenir(GamepadRouter manette)
        {
            uint tenus = s_boutons | s_stick, nouveaux = tenus & ~s_tenus, relaches = s_tenus & ~tenus;
            s_tenus = tenus;
            if ((s_tenus & 0x9) == 0x9) return false;
            if (nouveaux != 0) Tactile.Arreter();
            if (nouveaux != 0) s_repete = Stopwatch.GetTimestamp() + Stopwatch.Frequency * 2 / 5;
            foreach (var (masque, bouton) in Boutons)
            {
                if ((nouveaux & masque) != 0) { Appuis++; Garde.Essayer($"bouton {bouton}", () => manette.Dispatch(bouton)); }
                if ((relaches & masque) != 0) Garde.Essayer($"bouton {bouton}", () => manette.DispatchRelease(bouton));
            }
            return true;
        }

        /// <summary>Rend faux quand START et SELECT sont tenus ensemble.</summary>
        public static unsafe bool Traiter(GamepadRouter manette)
        {
            int* e = stackalloc int[4];
            while (PkProbe.Native.InputNext((nint)e) != 0)
            {
                switch (e[0])
                {
                    case 1:
                        s_boutons = (uint)e[1];
                        if (!Tenir(manette)) return false;
                        break;
                    case 5:
                        // Le Poképark lit les sticks lui-même ; ailleurs, le gauche fait la croix, comme sur Android.
                        float gx = (e[2] >> 16) / 8f, gy = (short)e[2] / 8f, dx = (e[3] >> 16) / 8f, dy = (short)e[3] / 8f;
                        bool lu = false;
                        Garde.Essayer("sticks", () => lu = manette.DispatchStick(gx, gy, dx, dy));
                        s_stick = lu ? 0 : Math.Abs(gx) > Math.Abs(gy) ? gx > 0.5f ? 0x0020u : gx < -0.5f ? 0x0080u : 0 : gy > 0.5f ? 0x0040u : gy < -0.5f ? 0x0010u : 0;
                        if (!Tenir(manette)) return false;
                        break;
                    case 2: float x = e[2], y = e[3]; int doigt = e[1]; Garde.Essayer("toucher", () => Tactile.Poser(doigt, x, y)); break;
                    case 3: x = e[2]; y = e[3]; doigt = e[1]; Garde.Essayer("glisser", () => Tactile.Deplacer(doigt, x, y)); break;
                    case 4: x = e[2]; y = e[3]; doigt = e[1]; Garde.Essayer("lever", () => Tactile.Lever(doigt, x, y)); break;
                }
                // Ce que cette entrée a mis en file (ouvrir un menu) passe avant la suivante.
                Garde.Essayer("suite", () => MainThread.Vider());
            }
            // Une direction (ou L/R sur un écran qui tourne ses pages) tenue se répète, comme sur Android.
            uint tenus = s_tenus & (Repetables | (manette.TopPagesWithShoulders ? 0x0300u : 0));
            if (tenus != 0 && Stopwatch.GetTimestamp() > s_repete)
            {
                s_repete = Stopwatch.GetTimestamp() + Stopwatch.Frequency / 12;
                Tactile.Arreter();
                foreach (var (masque, bouton) in Boutons)
                    if ((tenus & masque) != 0) Garde.Essayer($"bouton {bouton}", () => manette.Dispatch(bouton));
            }
            return true;
        }
    }

    /// <summary>
    /// Une erreur dans un écran ne ferme pas l'app (run 48) : elle est loguée en entier, puis comptée.
    /// </summary>
    public static class Garde
    {
        private static readonly Dictionary<string, int> Vues = [];
        public static int Erreurs { get; private set; }

        public static void Essayer(string quoi, Action action)
        {
            try { action(); }
            catch (Exception erreur)
            {
                Erreurs++;
                string cle = $"{quoi} : {erreur.GetType().Name} {erreur.Message}";
                Vues[cle] = Vues.GetValueOrDefault(cle) + 1;
                if (Vues[cle] == 1) PkProbe.Out.Log($"ERREUR ({quoi}) : {erreur}");
                else if (Vues[cle] % 100 == 0) PkProbe.Out.Log($"ERREUR ({Vues[cle]} fois) {cle}");
            }
        }
    }
}
