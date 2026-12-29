// Pas de réseau sur la Vita (run 49) : ses fonctions natives ne sont pas compilées, et la
// première icône d'objet téléchargée figeait l'app. Cette classe passe devant celle de .NET
// dans tout PKForge.App, et répond tout de suite ce qu'Android répond hors ligne.
// Seule exception, les cris livrés avec l'app (cris.pak, tools/fetch-cris.sh).
using System.Net;
using System.Net.Http;
using PKForge.Domain;

namespace PKForge.App;

public sealed class HttpClient() : System.Net.Http.HttpClient(new HorsLigne())
{
    private sealed class HorsLigne : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancellationToken)
        {
            // À part, comme une vraie réponse : la lecture et la suite ne figent pas l'écran.
            if (CrisLivres.Est(request.RequestUri))
                return Task.Run(() => CrisLivres.Lire(request.RequestUri) is { } cri
                    ? new HttpResponseMessage(HttpStatusCode.OK) { Content = new ByteArrayContent(cri) }
                    : new HttpResponseMessage(HttpStatusCode.NotFound), cancellationToken);
            Absent.Dire($"reseau ({request.RequestUri?.Host})");
            return Task.FromException<HttpResponseMessage>(new HttpRequestException("There is no network on this device."));
        }
    }
}

/// <summary>
/// Les cris de cris.pak, servis à l'adresse où CryService les télécharge. Dans ce fichier-là
/// seulement, cette classe s'appelle aussi Connectivity : il se croit connecté si le paquet est là.
/// </summary>
public sealed class CrisLivres
{
    private const string Paquet = "cris.pak";
    private static readonly Lazy<FileSystem.Ressources?> Cris = new(() => File.Exists(Paquet) ? new FileSystem.Ressources(Paquet) : null);

    public static CrisLivres Current { get; } = new();
    public NetworkAccess NetworkAccess => Cris.Value is null ? NetworkAccess.None : NetworkAccess.Internet;

    internal static bool Est(Uri? adresse) => adresse?.AbsoluteUri.StartsWith(PokemonCries.RemoteRoot, StringComparison.Ordinal) == true;

    /// <summary>Le cri à cette adresse, ou null.</summary>
    internal static byte[]? Lire(Uri? adresse) =>
        adresse?.AbsoluteUri is { } a && a.StartsWith(PokemonCries.RemoteRoot, StringComparison.Ordinal)
            ? Cris.Value?.Lire(a[PokemonCries.RemoteRoot.Length..]) : null;
}
