// Le strict nécessaire de FluentAssertions pour les tests de PKHeX.
using System; using System.Collections; using System.Collections.Generic; using System.Linq; using Xunit;
namespace FluentAssertions {
 public static class Fa { public static Val<T> Should<T>(this T v) => new(v); public static Suite<T> Should<T>(this IEnumerable<T> v) => new(v); public static Suite<T> Should<T>(this T[] v) => new(v); public static Suite<T> Should<T>(this List<T> v) => new(v); public static Val<string> Should(this string v) => new(v);
  public static void BeTrue(this Val<bool> v, string b = "", params object[] a) => Assert.True(v.V, b); public static void BeFalse(this Val<bool> v, string b = "", params object[] a) => Assert.False(v.V, b);
  public static void BeNullOrEmpty(this Val<string> v) => Assert.True(string.IsNullOrEmpty(v.V)); public static void NotBeNullOrEmpty(this Val<string> v, string b = "", params object[] a) => Assert.False(string.IsNullOrEmpty(v.V), b); }
 public readonly struct Val<T>(T v) { public T V => v; public And<Val<T>> Be(T x, string b = "", params object[] a) { Assert.True(EqualityComparer<T>.Default.Equals(v, x), $"{v} attendu {x} {b}"); return new(this); }
  public And<Val<T>> NotBe(T x, string b = "", params object[] a) { Assert.False(EqualityComparer<T>.Default.Equals(v, x), $"{v} {b}"); return new(this); }
  public And<Val<T>> NotBeNull(string b = "", params object[] a) { Assert.True(v is not null, b); return new(this); } public And<Val<T>> BeNull(string b = "", params object[] a) { Assert.True(v is null, b); return new(this); }
  static int C(T x, T y) => Comparer<T>.Default.Compare(x, y);
  public void BeGreaterThan(T x, string b = "", params object[] a) => Assert.True(C(v, x) > 0, $"{v} > {x} {b}"); public void BeGreaterThanOrEqualTo(T x, string b = "", params object[] a) => Assert.True(C(v, x) >= 0, b); public void BeLessThanOrEqualTo(T x, string b = "", params object[] a) => Assert.True(C(v, x) <= 0, b);
  public void BeInRange(T x, T y, string b = "", params object[] a) => Assert.True(C(v, x) >= 0 && C(v, y) <= 0, $"{v} {b}"); public void BeEquivalentTo(T x, string b = "", params object[] a) => Assert.True(EqualityComparer<T>.Default.Equals(v, x), b); }
 public readonly struct And<T>(T v) { public T AndV => v; public T And2 => v; }
 public readonly struct Suite<T>(IEnumerable<T> v) { public void BeEmpty(string b = "", params object[] a) => Assert.False(v.Any(), b); public void NotBeEmpty(string b = "", params object[] a) => Assert.True(v.Any(), b);
  public void NotBeNull(string b = "", params object[] a) => Assert.True(v is not null, b); public void Contain(T x, string b = "", params object[] a) => Assert.Contains(x, v); public void BeEquivalentTo(IEnumerable<T> x, string b = "", params object[] a) { var r = x.ToList(); foreach (var e in v) Assert.True(r.Remove(e), $"{e} {b}"); Assert.Empty(r); }
  public void Be(IEnumerable<T> x, string b = "", params object[] a) => Assert.True(ReferenceEquals(v, x), b); public void NotBeNullOrEmpty(string b = "", params object[] a) => Assert.True(v is not null && v.Any(), b); } }
