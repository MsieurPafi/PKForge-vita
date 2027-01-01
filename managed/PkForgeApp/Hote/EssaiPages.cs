// --pages-gardees : la page des boîtes faite d'avance montre-t-elle la même chose qu'une page neuve ?
//
// Chaque save de l'étagère est ouverte tour à tour, avec une page construite pendant que la
// précédente était encore ouverte, puis avec une page construite sur elle. Les deux arbres de vues
// doivent être identiques : textes, couleurs, visibilité et places, avant et après la sélection
// d'un Pokémon. Rien n'est écrit.
using System.Text;
using PKForge.App.Services;
using PKForge.App.ViewModels;
using PKForge.App.Views;

namespace PKForge.App.Hote;

public static class EssaiPages
{
    /// <param name="attendre">Fait tourner la boucle jusqu'à la fin d'une tâche.</param>
    public static bool Lancer(IServiceProvider services, IMauiContext contexte, Action<Task> attendre)
    {
        var etagere = services.GetRequiredService<SavePickerViewModel>();
        var boites = services.GetRequiredService<BoxBrowserViewModel>();
        bool bon = true;
        var saves = etagere.Saves.ToArray();
        // Deux tours : chaque save passe aussi après la dernière.
        foreach (var save in saves.Concat(saves))
        {
            // Mise en page sur la save précédente, comme Avance ; puis donnée à celle-ci.
            Avance.MettreEnPage(BoxBrowserPage.BuildAhead(services), contexte);
            attendre(etagere.OpenAsync(save));
            if (!etagere.OpenedSave) { PkProbe.Out.Log($"ERREUR : {save.FileName} ne s'ouvre pas : {etagere.Status}"); bon = false; continue; }
            var gardee = BoxBrowserPage.ForOpenedSave(services);
            var neuve = BoxBrowserPage.ForOpenedSave(services);
            foreach (int slot in (int[])[-1, 0, 1])
            {
                if (slot >= 0) boites.SelectSlot(slot);
                attendre(Task.Delay(300));
                string a = Decrire(gardee), b = Decrire(neuve);
                bool pareil = a == b && a.Length > 2000;
                bon &= pareil;
                PkProbe.Out.Log($"pages gardees : {save.FileName}, case {slot}, {a.Count(c => c == '\n')} vues, {(pareil ? "identiques" : "DIFFERENTES")}");
                if (pareil) continue;
                string[] la = a.Split('\n'), lb = b.Split('\n');
                for (int i = 0, dites = 0; i < Math.Min(la.Length, lb.Length) && dites < 8; i++)
                    if (la[i] != lb[i]) { dites++; PkProbe.Out.Log($"  gardee {la[i]}\n  neuve  {lb[i]}"); }
            }
            foreach (var page in (BoxBrowserPage[])[gardee, neuve])
            {
                typeof(BoxBrowserPage).GetMethod("DetachFromViewModel", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic)!.Invoke(page, null);
                page.DisconnectHandlers();
            }
        }
        return bon && saves.Length > 0;

        string Decrire(Page page)
        {
            Avance.MettreEnPage(page, contexte);
            var texte = new StringBuilder();
            Suivre(page, 0);
            return texte.ToString();

            void Suivre(IVisualTreeElement e, int rang)
            {
                texte.Append(' ', rang).Append(e.GetType().Name);
                if (e is VisualElement v) texte.Append($" visible={v.IsVisible} place={v.Bounds} fond={v.BackgroundColor?.ToArgbHex()} actif={v.IsEnabled}");
                if (e is Label l) texte.Append($" « {l.Text} » {l.TextColor?.ToArgbHex()}");
                if (e is Entry s) texte.Append($" « {s.Text} »");
                if (e is Button b) texte.Append($" « {b.Text} » {b.TextColor?.ToArgbHex()} {b.BorderColor?.ToArgbHex()}");
                texte.Append('\n');
                foreach (var enfant in e.GetVisualChildren()) Suivre(enfant, rang + 1);
            }
        }
    }
}
