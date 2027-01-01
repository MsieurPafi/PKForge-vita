// Qui retient un objet qui aurait dû partir ? On remonte des champs statiques jusqu'à lui, par réflexion.
// Sert à --fiabilite sur la machine de dev (PKPROBE_FUITES=1) : bien trop lent pour la Vita.
// Limite : une racine sur la pile ou dans du code natif n'a pas de chemin ici.
using System.Reflection;
using System.Runtime;
using System.Runtime.CompilerServices;

namespace PKForge.App.Hote;

internal static class Fuites
{
    private static readonly Dictionary<Type, FieldInfo[]> s_champs = [];

    /// <summary>Le chemin le plus court d'un champ statique à <paramref name="cible"/>, ou null.</summary>
    public static string? Chemin(object cible)
    {
        var vus = new HashSet<object>(ReferenceEqualityComparer.Instance);
        var file = new Queue<Maillon>();
        foreach (var type in AppDomain.CurrentDomain.GetAssemblies().SelectMany(Types))
        {
            if (type.ContainsGenericParameters || type == typeof(Fuites)) continue;
            foreach (var champ in type.GetFields(BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
            {
                if (champ.IsLiteral || Neutre(champ.FieldType)) continue;
                try { Ajouter(champ.GetValue(null), null, $"{type.FullName}.{champ.Name}"); } catch { /* type qui ne s'initialise pas */ }
            }
        }
        while (file.TryDequeue(out var m))
        {
            if (ReferenceEquals(m.Objet, cible)) return Ecrire(m);
            Suivre(m.Objet, m);
        }
        return null;

        void Ajouter(object? o, Maillon? parent, string nom)
        {
            if (o is null or string or Type or WeakReference or DependentHandle or Pointer || Neutre(o.GetType())) return;
            if (o.GetType() is { IsValueType: true }) { Suivre(o, new Maillon(o, parent, nom)); return; }
            if (vus.Add(o)) file.Enqueue(new Maillon(o, parent, nom));
        }

        void Suivre(object o, Maillon m)
        {
            var type = o.GetType();
            if (type.IsGenericType && type.GetGenericTypeDefinition() is var g && (g == typeof(ConditionalWeakTable<,>) || g == typeof(WeakReference<>))) return;
            if (o is Array tableau)
            {
                if (Neutre(type.GetElementType()!)) return;
                int i = 0;
                foreach (var e in tableau) Ajouter(e, m, $"[{i++}]");
                return;
            }
            foreach (var champ in Champs(type))
                try { Ajouter(champ.GetValue(o), m, $"{champ.Name}"); } catch { /* ref struct, pointeur */ }
        }
    }

    private sealed record Maillon(object Objet, Maillon? Parent, string Nom);

    private static string Ecrire(Maillon? m)
    {
        var morceaux = new List<string>();
        for (; m is not null; m = m.Parent) morceaux.Add($"{m.Nom} ({m.Objet.GetType().Name})");
        morceaux.Reverse();
        return string.Join("\n      ", morceaux);
    }

    private static bool Neutre(Type t) => t.IsPrimitive || t.IsEnum || t.IsPointer || t.IsByRef || t.IsByRefLike || t == typeof(string) || t == typeof(decimal);

    private static FieldInfo[] Champs(Type type)
    {
        if (s_champs.TryGetValue(type, out var champs)) return champs;
        var liste = new List<FieldInfo>();
        for (Type? t = type; t is not null; t = t.BaseType)
            liste.AddRange(t.GetFields(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly).Where(c => !Neutre(c.FieldType)));
        return s_champs[type] = [.. liste];
    }

    private static Type[] Types(Assembly a)
    {
        try { return a.GetTypes(); } catch (ReflectionTypeLoadException e) { return e.Types.OfType<Type>().ToArray(); }
    }
}
