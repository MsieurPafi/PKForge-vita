// Pas de réseau sur la Vita (run 49) : ses fonctions natives ne sont pas compilées, et la
// première icône d'objet téléchargée figeait l'app. Cette classe passe devant celle de .NET
// dans tout PKForge.App, et répond tout de suite ce qu'Android répond hors ligne.
// Deux exceptions, livrées avec l'app : les cris (cris.pak, tools/fetch-cris.sh) et les
// portraits et animations du parc (pmd.pak, tools/fetch-pmd.sh).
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
            if (PmdLivre.Est(request.RequestUri))
                return Task.Run(() => PmdLivre.Lire(request.RequestUri!) is { } fichier
                    ? new HttpResponseMessage(HttpStatusCode.OK) { Content = new ByteArrayContent(fichier) }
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

/// <summary>
/// Les portraits et animations de pmd.pak, et leurs crédits (D50), servis à l'adresse où
/// PokeparkSpriteService les télécharge. Un fichier absent donne une erreur 404 : PKForge
/// montre alors le portrait normal, ou le sprite fixe.
/// </summary>
internal static class PmdLivre
{
    // PokeparkSpriteService.Root, qui est privé.
    private const string Racine = "https://raw.githubusercontent.com/PMDCollab/SpriteCollab/master/", Paquet = "pmd.pak";
    private static readonly bool s_livres = File.Exists(Paquet);
    // Lu à la première demande, hors du fil de l'écran : l'index a des milliers de lignes.
    private static readonly Lazy<FileSystem.Ressources> Fichiers = new(() => new(Paquet));

    internal static bool Est(Uri? adresse) => adresse?.AbsoluteUri is { } a
        && s_livres && a.StartsWith(Racine, StringComparison.Ordinal);

    internal static byte[]? Lire(Uri adresse) => Fichiers.Value.Lire(adresse.AbsoluteUri[Racine.Length..]);
}
