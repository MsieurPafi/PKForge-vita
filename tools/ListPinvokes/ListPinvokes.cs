// Phase 0, étape 2 : liste les P/Invoke des assemblies d'un runtime pack,
// regroupés par bibliothèque native.
// Usage : dotnet run tools/ListPinvokes/ListPinvokes.cs -- <dossier_des_dll>
using System.Reflection;
using System.Reflection.Metadata;
using System.Reflection.PortableExecutable;

var dir = args.Length > 0 ? args[0] : ".";
var byLib = new SortedDictionary<string, SortedSet<string>>(StringComparer.OrdinalIgnoreCase);
foreach (var path in Directory.GetFiles(dir, "*.dll").OrderBy(p => p))
{
    using var fs = File.OpenRead(path);
    using var pe = new PEReader(fs);
    if (!pe.HasMetadata) continue;
    var md = pe.GetMetadataReader();
    string asm = Path.GetFileNameWithoutExtension(path);
    foreach (var h in md.MethodDefinitions)
    {
        var m = md.GetMethodDefinition(h);
        if ((m.Attributes & MethodAttributes.PinvokeImpl) == 0) continue;
        var imp = m.GetImport();
        if (imp.Module.IsNil) continue;
        string lib = md.GetString(md.GetModuleReference(imp.Module).Name);
        string entry = imp.Name.IsNil ? md.GetString(m.Name) : md.GetString(imp.Name);
        if (!byLib.TryGetValue(lib, out var set)) byLib[lib] = set = new();
        set.Add($"{entry} ({asm})");
    }
}
foreach (var (lib, set) in byLib)
{
    Console.WriteLine($"## {lib} : {set.Count} points d'entrée");
    foreach (var s in set) Console.WriteLine("  " + s);
}
