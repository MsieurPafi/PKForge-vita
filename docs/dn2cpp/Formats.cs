using System; using System.Collections.Generic; using System.Globalization;
enum Couleur { Rouge=1, Bleu=2 }
struct Pt : IFormattable { public int X; public override string ToString()=>"pt"+X; public string ToString(string f, IFormatProvider p)=>$"<{f}:{X}>"; }
static class Formats { static string G<T>(T v)=>$"{v:F1}|{v,8:F2}|{v}";
 public static void Executer(){
 object o = 0.0206514285, i = 1234, dt = new DateTime(2026,12,29,1,2,3), m = 12.345m, f = 3.14159f, l = 255L, e = Couleur.Bleu, p = new Pt{X=5}, n = null, s="abc", g = new TimeSpan(1,2,3), b=(byte)200, id=new Guid("00112233-4455-6677-8899-aabbccddeeff");
 Console.WriteLine($"{o:F1}|{i:N0}|{dt:yyyy}|{o,8:F2}|{m:F2}|{f:F2}|{l:X4}|{e:D}|{p:zz}|{n:F1}|{s:F1}|{s,6}|{s,-6}|{g:hh\\:mm}|{b:X2}|{id:N}");
 IFormattable q = 42; IComparable c = 7; ValueType v = 3.5;
 Console.WriteLine($"{q:D5}|{c:D3}|{v:F3}|{i,-8:X}|{o}");
 Console.WriteLine(G<object>(1.25)+" "+G<object>(null)+" "+G(2.5)+" "+G<IFormattable>(9.75));
 Console.WriteLine(string.Create(CultureInfo.InvariantCulture, $"{o:F3} {i:N0}"));
 var sb=new System.Text.StringBuilder(); sb.Append($"{o:F1}|{i,8:N0}|{dt:yyyy}"); Console.WriteLine(sb);
 Console.WriteLine(FormattableString.Invariant($"{o:F2} {i:X}"));
}}
