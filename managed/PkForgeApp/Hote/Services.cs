// Ce que l'hôte fournit à MAUI et à PKForge : dispatcher, horloge des animations,
global using ILayout = Microsoft.Maui.ILayout;
global using IImage = Microsoft.Maui.IImage;
// services de plateforme, et l'enregistrement du seul handler (Noeud).
using Microsoft.Maui.Animations;
using Microsoft.Maui.Controls.Hosting;
using Microsoft.Maui.Controls.Shapes;
using Microsoft.Maui.Dispatching;
using PKForge.Domain;
using SkiaSharp.Views.Maui.Controls;
using System.Diagnostics;

namespace PKForge.App;

/// <summary>
/// MauiProgram appelle UseSkiaSharp() : cette méthode, dans l'espace de noms de l'app, passe
/// avant celle de SkiaSharp.Views.Maui. C'est là que l'hôte s'installe, sans patch.
/// </summary>
internal static class BranchementVita
{
    public static MauiAppBuilder UseSkiaSharp(this MauiAppBuilder builder)
    {
        DispatcherProvider.SetCurrent(new Hote.FournisseurDispatcher());
        builder.Services.AddSingleton<ITicker>(Hote.Horloge.Instance);
        builder.Services.AddSingleton<IAnimationManager>(_ => new AnimationManager(Hote.Horloge.Instance));
        builder.Services.AddSingleton<ISaveFileAccess, Hote.FichiersDeSave>();
        builder.Services.AddSingleton<Platforms.Android.MusicPlayer>();
        builder.Services.AddSingleton<IMusicPlayer>(sp => sp.GetRequiredService<Platforms.Android.MusicPlayer>());
        builder.Services.AddSingleton<IDocumentPicker, Hote.ChoixDeSave>();
        builder.Services.AddSingleton<IFolderPicker, Hote.PasDeDossier>();
        builder.Services.AddSingleton<IFolderFileAccess, Hote.PasDeDossier>();
        builder.Services.AddSingleton<IEmulatorDetectionService, Hote.PasDeDossier>();
        builder.Services.AddSingleton<ISecondaryDisplayHost, Hote.UnSeulEcran>();
        builder.ConfigureMauiHandlers(h =>
        {
            // Un seul handler pour tout : Noeud regarde le type de la vue pour la dessiner.
            foreach (var type in new[]
            {
                typeof(Layout), typeof(ContentView), typeof(IContentView), typeof(Border), typeof(ScrollView), typeof(Page), typeof(NavigationPage),
                typeof(Label), typeof(BoxView), typeof(Image), typeof(Button), typeof(Entry), typeof(Editor), typeof(SKCanvasView),
                typeof(ActivityIndicator), typeof(ProgressBar), typeof(Picker), typeof(CollectionView), typeof(SKGLView),
                typeof(Rectangle), typeof(RoundRectangle), typeof(Ellipse),
            })
                h.AddHandler(type, typeof(Hote.Noeud));
        });
        return builder;
    }
}

internal static class Vite
{
    public static double Ms(long depuis) => Stopwatch.GetElapsedTime(depuis).TotalMilliseconds;
}
