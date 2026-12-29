using System; using System.Collections; using System.Collections.Generic; using System.Diagnostics;
static partial class Lanceur {
 static string filtre = ""; static int debut, fin = int.MaxValue, n, ok, ko; static bool bavard;
 static T Arg<T>(object o) => o is T t ? t : o is null ? default : typeof(T).IsEnum ? (T)Enum.ToObject(typeof(T), o) : (T)Convert.ChangeType(o, typeof(T));
 static IEnumerable<(object[], int)> Lignes(string nom, Func<IEnumerable> f) {
  if (filtre.Length > 0 && !nom.Contains(filtre, StringComparison.Ordinal)) yield break;
  var l = new List<object[]>(); try { foreach (object r in f()) l.Add((object[])r); } catch (Exception e) { Console.WriteLine($"DONNEES {nom} : {e.GetType().FullName}: {Court(e)}"); ko++; }
  for (int i = 0; i < l.Count; i++) yield return (l[i], i); }
 static string Court(Exception e) => bavard ? e.ToString() : e.Message.Replace("\r", "").Replace('\n', '|') is var s && s.Length > 300 ? s[..300] : s;
 static void Essai(string nom, Action a) {
  n++; if (n <= debut || n > fin || filtre.Length > 0 && !nom.Contains(filtre, StringComparison.Ordinal)) return;
  if (suivi) { Console.Error.WriteLine($"{n} {nom}"); }
  try { a(); ok++; Console.WriteLine("ok    " + nom); }
  catch (Exception e) { ko++; Console.WriteLine($"ECHEC {nom} : {e.GetType().FullName}: {Court(e)}"); } }
 static bool suivi;
 static partial void AvecCorpus(string dir);
 static int Main(string[] args) {
  if (args is ["--corpus", var rep]) { AvecCorpus(rep); return 0; }
  foreach (string a in args) { if (a == "-v") bavard = true; else if (a == "-s") suivi = true; else if (a.StartsWith("+")) fin = debut + int.Parse(a.AsSpan(1)); else if (int.TryParse(a, out int d)) debut = d; else filtre = a; }
  var sw = Stopwatch.StartNew(); foreach (var b in Blocs) b();
  Console.WriteLine($"TOTAL {ok} ok, {ko} echecs"); Console.Error.WriteLine($"{sw.ElapsedMilliseconds} ms"); return ko == 0 ? 0 : 1; } }
sealed class Sortie : Xunit.Abstractions.ITestOutputHelper { public void WriteLine(string m) { } public void WriteLine(string f, params object[] a) { } }
