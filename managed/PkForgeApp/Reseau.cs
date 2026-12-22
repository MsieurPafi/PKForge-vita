// Pas de réseau sur la Vita (run 49) : ses fonctions natives ne sont pas compilées, et la
// première icône d'objet téléchargée figeait l'app. Cette classe passe devant celle de .NET
// dans tout PKForge.App, et répond tout de suite ce qu'Android répond hors ligne.
using System.Net.Http;

namespace PKForge.App;

public sealed class HttpClient() : System.Net.Http.HttpClient(new HorsLigne())
{
    private sealed class HorsLigne : HttpMessageHandler
    {
        protected override Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancellationToken)
        {
            Absent.Dire($"reseau ({request.RequestUri?.Host})");
            return Task.FromException<HttpResponseMessage>(new HttpRequestException("There is no network on this device."));
        }
    }
}
