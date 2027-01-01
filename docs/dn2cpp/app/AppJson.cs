using System.Runtime.CompilerServices;
using System.Text.Json.Serialization;
using PKForge.App.Services;
using PKForge.Domain;
namespace PKForge.App;

[JsonSerializable(typeof(AndroidEmulatorScanner.ScanCache.CacheFile)), JsonSerializable(typeof(PkforgeFolder.Stored)), JsonSerializable(typeof(ParkCareState[])), JsonSerializable(typeof(PokeparkDaycareService.State)),
 JsonSerializable(typeof(ParkSocialState)), JsonSerializable(typeof(ParkWildFriend[])), JsonSerializable(typeof(ParkWeatherReading)), JsonSerializable(typeof(ParkPlace)),
 JsonSerializable(typeof(ProtectionStore.DocumentProtection)), JsonSerializable(typeof(List<TrainerProfile>)), JsonSerializable(typeof(WalkerBackgroundSettings)),
 JsonSerializable(typeof(PokeparkSettings)), JsonSerializable(typeof(ParkPokemon[])), JsonSerializable(typeof(bool)), JsonSerializable(typeof(bool?)),
 JsonSerializable(typeof(IReadOnlyList<WatchedRoot>)), JsonSerializable(typeof(IReadOnlyList<ParkWildFriend>)), JsonSerializable(typeof(IReadOnlyList<ParkPokemon>)), JsonSerializable(typeof(IReadOnlyList<TrainerProfile>)), JsonSerializable(typeof(Dictionary<string, string>)),
 JsonSerializable(typeof(Dictionary<string, object>)), JsonSerializable(typeof(double)), JsonSerializable(typeof(int)), JsonSerializable(typeof(long)), JsonSerializable(typeof(string))]
internal partial class AppJson : JsonSerializerContext
{
#pragma warning disable CA2255
    [ModuleInitializer] internal static void Enregistrer() => PKForge.JsonSerializer.Register(Default);
}
