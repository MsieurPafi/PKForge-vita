// Assertions minimales sans réflexion, à la place de xunit.assert.
#nullable disable
using System; using System.Collections; using System.Collections.Generic; using System.Linq; using System.Threading.Tasks;
using System.Diagnostics.CodeAnalysis;
namespace Xunit {
 public class AssertException(string m) : Exception(m);
 public static class Assert {
  [DoesNotReturn] static void Non(string m) => throw new AssertException(m);
  static string S(object o) => o switch { null => "null", string s => "\"" + s + "\"", IEnumerable e => "[" + string.Join(", ", e.Cast<object>().Take(12).Select(S)) + "]", _ => o.ToString() };
  static bool Eq(object a, object b) {
   if (a is null || b is null) return a is null && b is null;
   if (ReferenceEquals(a, b)) return true;
   if (a is string || b is string || a is not IEnumerable x || b is not IEnumerable y) return a.Equals(b);
   if (a.Equals(b)) return true;
   var l = x.Cast<object>().ToList(); var m = y.Cast<object>().ToList(); if (l.Count != m.Count) return false;
   if (a is IDictionary || Ens(a) || Ens(b)) { foreach (var e in l) { int i = m.FindIndex(f => Paire(e, f)); if (i < 0) return false; m.RemoveAt(i); } return true; }
   for (int i = 0; i < l.Count; i++) if (!Eq(l[i], m[i])) return false; return true; }
  static bool Paire(object a, object b) => Eq(a, b);
  static bool Ens(object o) => o is ISet<int> or ISet<ushort> or ISet<byte> or ISet<string> or IReadOnlySet<int> or IReadOnlySet<ushort> or IReadOnlySet<string> || o.GetType().Name.Contains("Set`");
  public static void Equal<T>(T e, T a) { if (!Eq(e, a)) Non($"attendu {S(e)}, obtenu {S(a)}"); }
  public static void Equal<T>(T[] e, T[] a) { if (!Eq(e, a)) Non($"attendu {S(e)}, obtenu {S(a)}"); }
  public static void Equal<T>(IEnumerable<T> e, IEnumerable<T> a) { if (!Eq(e, a)) Non($"attendu {S(e)}, obtenu {S(a)}"); }
  [System.Runtime.CompilerServices.OverloadResolutionPriority(-1)] public static void Equal<T>(ReadOnlySpan<T> e, ReadOnlySpan<T> a) => Equal(e.ToArray(), a.ToArray());
  public static void Equal<T>(IEnumerable<T> e, IEnumerable<T> a, IEqualityComparer<T> c) { if (!e.SequenceEqual(a, c)) Non($"attendu {S(e)}, obtenu {S(a)}"); }
  public static void Equal<T>(T e, T a, IEqualityComparer<T> c) { if (!c.Equals(e, a)) Non($"attendu {S(e)}, obtenu {S(a)}"); }
  public static void Equal(string e, string a) { if (!string.Equals(e, a, StringComparison.Ordinal)) Non($"attendu {S(e)}, obtenu {S(a)}"); }
  public static void Equal(string e, string a, bool ignoreCase) { if (!string.Equals(e, a, ignoreCase ? StringComparison.OrdinalIgnoreCase : StringComparison.Ordinal)) Non($"attendu {S(e)}, obtenu {S(a)}"); }
  public static void Equal(float e, float a, int p) { if (Math.Round((double)e, p) != Math.Round((double)a, p)) Non($"attendu {e}, obtenu {a}"); }
  public static void Equal(double e, double a, int p) { if (Math.Round(e, p) != Math.Round(a, p)) Non($"attendu {e}, obtenu {a}"); }
  public static void Equal(double e, double a, double t) { if (!(Math.Abs(e - a) <= t)) Non($"attendu {e}, obtenu {a}"); }
  public static void Equal(float e, float a, float t) { if (!(Math.Abs(e - a) <= t)) Non($"attendu {e}, obtenu {a}"); }
  public static void NotEqual<T>(T e, T a) { if (Eq(e, a)) Non($"egaux {S(e)}"); }
  public static void NotEqual<T>(IEnumerable<T> e, IEnumerable<T> a) { if (Eq(e, a)) Non($"egaux {S(e)}"); }
  public static void True([DoesNotReturnIf(false)] bool v, string m) { if (!v) Non(m ?? "faux"); }
  public static void False([DoesNotReturnIf(true)] bool v, string m) { if (v) Non(m ?? "vrai"); }
  public static void True([DoesNotReturnIf(false)] bool? v, string m = null) { if (v != true) Non(m ?? "faux"); }
  public static void False([DoesNotReturnIf(true)] bool? v, string m = null) { if (v != false) Non(m ?? "vrai"); }
  public static void True([DoesNotReturnIf(false)] bool v) { if (!v) Non("faux"); }
  public static void False([DoesNotReturnIf(true)] bool v) { if (v) Non("vrai"); }
  public static void Null(object o) { if (o is not null) Non($"non nul : {S(o)}"); }
  public static void NotNull([NotNull] object o) { if (o is null) Non("nul"); }
  public static void Same(object e, object a) { if (!ReferenceEquals(e, a)) Non("references differentes"); }
  public static void NotSame(object e, object a) { if (ReferenceEquals(e, a)) Non("meme reference"); }
  [DoesNotReturn] public static void Fail(string m = null) => Non(m ?? "Fail");
  public static void Contains(string e, string a) { if (a is null || !a.Contains(e, StringComparison.Ordinal)) Non($"{S(e)} absent de {S(a)}"); }
  public static void Contains(string e, string a, StringComparison c) { if (a is null || !a.Contains(e, c)) Non($"{S(e)} absent de {S(a)}"); }
  public static void DoesNotContain(string e, string a) { if (a is not null && a.Contains(e, StringComparison.Ordinal)) Non($"{S(e)} present dans {S(a)}"); }
  public static void DoesNotContain(string e, string a, StringComparison c) { if (a is not null && a.Contains(e, c)) Non($"{S(e)} present dans {S(a)}"); }
  public static void Contains<T>(T e, IEnumerable<T> a) { if (!a.Contains(e) && !a.Any(x => Eq(e, x))) Non($"{S(e)} absent de {S(a)}"); }
  public static void Contains<T>(T e, IEnumerable<T> a, IEqualityComparer<T> c) { if (!a.Contains(e, c)) Non($"{S(e)} absent"); }
  public static void Contains<T>(IEnumerable<T> a, Predicate<T> p) { if (!a.Any(x => p(x))) Non($"aucun element dans {S(a)}"); }
  public static V Contains<K, V>(K e, IReadOnlyDictionary<K, V> a) { if (!a.TryGetValue(e, out var v)) Non($"cle {S(e)} absente"); return v; }
  public static V Contains<K, V>(K e, IDictionary<K, V> a) { if (!a.TryGetValue(e, out var v)) Non($"cle {S(e)} absente"); return v; }
  public static V Contains<K, V>(K e, Dictionary<K, V> a) { if (!a.TryGetValue(e, out var v)) Non($"cle {S(e)} absente"); return v; }
  public static void DoesNotContain<T>(T e, IEnumerable<T> a) { if (a.Contains(e) || a.Any(x => Eq(e, x))) Non($"{S(e)} present dans {S(a)}"); }
  public static void DoesNotContain<T>(T e, IEnumerable<T> a, IEqualityComparer<T> c) { if (a.Contains(e, c)) Non($"{S(e)} present"); }
  public static void DoesNotContain<T>(IEnumerable<T> a, Predicate<T> p) { foreach (var x in a) if (p(x)) Non($"{S(x)} present"); }
  public static void DoesNotContain<K, V>(K e, IReadOnlyDictionary<K, V> a) { if (a.ContainsKey(e)) Non($"cle {S(e)} presente"); }
  public static void DoesNotContain<K, V>(K e, Dictionary<K, V> a) { if (a.ContainsKey(e)) Non($"cle {S(e)} presente"); }
  public static T Single<T>(IEnumerable<T> a) { var l = a.ToList(); if (l.Count != 1) Non($"{l.Count} elements au lieu d'un : {S(l)}"); return l[0]; }
  public static T Single<T>(IEnumerable<T> a, Predicate<T> p) { var l = a.Where(x => p(x)).ToList(); if (l.Count != 1) Non($"{l.Count} elements au lieu d'un"); return l[0]; }
  public static void Single<T>(IEnumerable<T> a, T e) { var n = a.Count(x => Eq(x, e)); if (n != 1) Non($"{n} elements au lieu d'un"); }
  public static void All<T>(IEnumerable<T> a, Action<T> t) { int i = 0; foreach (var x in a) { try { t(x); } catch (Exception e) { Non($"[{i}] {S(x)} : {e.Message}"); } i++; } }
  public static void All<T>(IEnumerable<T> a, Action<T, int> t) { int i = 0; foreach (var x in a) { t(x, i); i++; } }
  public static void Empty(IEnumerable a) { foreach (var x in a) Non($"non vide : {S(a)}"); }
  public static void NotEmpty(IEnumerable a) { foreach (var x in a) return; Non("vide"); }
  public static void InRange<T>(T a, T l, T h) where T : IComparable { if (a.CompareTo(l) < 0 || a.CompareTo(h) > 0) Non($"{a} hors de {l}..{h}"); }
  public static void StartsWith(string e, string a, StringComparison c = StringComparison.Ordinal) { if (a is null || !a.StartsWith(e, c)) Non($"{S(a)} ne commence pas par {S(e)}"); }
  public static void EndsWith(string e, string a, StringComparison c = StringComparison.Ordinal) { if (a is null || !a.EndsWith(e, c)) Non($"{S(a)} ne finit pas par {S(e)}"); }
  public static void Matches(string e, string a) { if (a is null || !System.Text.RegularExpressions.Regex.IsMatch(a, e)) Non($"{S(a)} ne correspond pas a {e}"); }
  public static void Matches(System.Text.RegularExpressions.Regex e, string a) { if (a is null || !e.IsMatch(a)) Non($"{S(a)} ne correspond pas a {e}"); }
  static T Leve<T>(Exception x, bool exact) where T : Exception { if (x is not T t || exact && x.GetType() != typeof(T)) { Non($"attendu {typeof(T).Name}, obtenu {(x is null ? "rien" : x.GetType().Name + " " + x.Message)}"); return null; } return t; }
  public static T Throws<T>(Action f) where T : Exception { Exception x = null; try { f(); } catch (Exception e) { x = e; } return Leve<T>(x, true); }
  public static T Throws<T>(Func<object> f) where T : Exception { Exception x = null; try { f(); } catch (Exception e) { x = e; } return Leve<T>(x, true); }
  public static T Throws<T>(string p, Action f) where T : ArgumentException { var t = Throws<T>(f); Equal(p, t.ParamName); return t; }
  public static T ThrowsAny<T>(Action f) where T : Exception { Exception x = null; try { f(); } catch (Exception e) { x = e; } return Leve<T>(x, false); }
  public static T ThrowsAny<T>(Func<object> f) where T : Exception { Exception x = null; try { f(); } catch (Exception e) { x = e; } return Leve<T>(x, false); }
  public static async Task<T> ThrowsAsync<T>(Func<Task> f) where T : Exception { Exception x = null; try { await f(); } catch (Exception e) { x = e; } return Leve<T>(x, true); }
  public static async Task<T> ThrowsAnyAsync<T>(Func<Task> f) where T : Exception { Exception x = null; try { await f(); } catch (Exception e) { x = e; } return Leve<T>(x, false); }
  public static T IsType<T>(object o) { if (o is null || o.GetType() != typeof(T)) Non($"attendu {typeof(T).Name}, obtenu {o?.GetType().Name}"); return (T)o; }
  public static void IsType(Type t, object o) { if (o is null || o.GetType() != t) Non($"attendu {t.Name}, obtenu {o?.GetType().Name}"); }
  public static void IsNotType<T>(object o) { if (o is not null && o.GetType() == typeof(T)) Non($"type {typeof(T).Name}"); }
  public static T IsAssignableFrom<T>(object o) { if (o is not T) Non($"attendu {typeof(T).Name}, obtenu {o?.GetType().Name}"); return (T)o; }
 } }
