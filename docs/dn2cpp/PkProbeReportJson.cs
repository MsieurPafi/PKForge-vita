using System.Collections.Generic; using System.Text.Json.Serialization;
namespace PkProbe;
[JsonSerializable(typeof(Dictionary<string, object>)), JsonSerializable(typeof(string)), JsonSerializable(typeof(double)), JsonSerializable(typeof(bool)), JsonSerializable(typeof(int)), JsonSerializable(typeof(long))]
internal partial class ReportJson : JsonSerializerContext;
