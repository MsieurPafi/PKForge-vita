// Écrit un lanceur sans réflexion pour une suite xunit : un délégué par cas.
using System.Collections; using System.Globalization; using System.Reflection; using System.Runtime.Loader; using System.Text;
static class Gen {
 static string Nom(Type t){
  if(t.IsArray) return Nom(t.GetElementType()!)+"["+new string(',',t.GetArrayRank()-1)+"]";
  var n=Nullable.GetUnderlyingType(t); if(n!=null) return Nom(n)+"?";
  if(t.IsGenericType){ var d=t.GetGenericTypeDefinition(); var a=t.GetGenericArguments(); string full=(d.FullName??d.Name); var sb=new StringBuilder("global::"); int k=0;
   foreach(var part in full.Split('+','.')){ int q=part.IndexOf('`'); if(sb.Length>8) sb.Append('.'); if(q<0) sb.Append(part); else { int c=int.Parse(part[(q+1)..]); sb.Append(part[..q]).Append('<').Append(string.Join(",",a.Skip(k).Take(c).Select(Nom))).Append('>'); k+=c; } } return sb.ToString(); }
  return "global::"+t.FullName!.Replace('+','.'); }
 static string Ch(char c)=>c<32||c>126||c=='\\'||c=='"'||c=='\''?"\\u"+((int)c).ToString("x4"):c.ToString();
 static string Lit(object? v){ switch(v){ case null: return "null"; case string s: return "\""+string.Concat(s.Select(Ch))+"\""; case char c: return "'"+Ch(c)+"'"; case bool b: return b?"true":"false";
   case Type t: return "typeof("+Nom(t)+")"; case Enum e: return "("+Nom(e.GetType())+")("+Lit(Convert.ChangeType(e,Enum.GetUnderlyingType(e.GetType())))+")";
   case float f: return float.IsNaN(f)?"float.NaN":float.IsPositiveInfinity(f)?"float.PositiveInfinity":float.IsNegativeInfinity(f)?"float.NegativeInfinity":f.ToString("R",CultureInfo.InvariantCulture)+"f";
   case double d: return double.IsNaN(d)?"double.NaN":double.IsPositiveInfinity(d)?"double.PositiveInfinity":double.IsNegativeInfinity(d)?"double.NegativeInfinity":d.ToString("R",CultureInfo.InvariantCulture)+"d";
   case long l: return "("+l+"L)"; case ulong u: return u+"UL"; case uint u: return u+"u"; case Array a: return "new "+Nom(a.GetType())+"{"+string.Join(",",a.Cast<object?>().Select(Lit))+"}";
   default: return "(("+Nom(v.GetType())+")("+Convert.ToString(v,CultureInfo.InvariantCulture)+"))"; } }
 static object? Val(CustomAttributeTypedArgument a)=> a.Value is IReadOnlyCollection<CustomAttributeTypedArgument> c ? Tab(a.ArgumentType.GetElementType()!,c) : a.ArgumentType.IsEnum&&a.Value!=null ? Enum.ToObject(a.ArgumentType,a.Value) : a.Value;
 static Array Tab(Type t,IReadOnlyCollection<CustomAttributeTypedArgument> c){ var r=Array.CreateInstance(t,c.Count); int i=0; foreach(var x in c) r.SetValue(Val(x),i++); return r; }
 static void Main(string[] args){
  string dll=Path.GetFullPath(args[0]); string dir=Path.GetDirectoryName(dll)!; AssemblyLoadContext.Default.Resolving+=(c,n)=>{ var p=Path.Combine(dir,n.Name+".dll"); return File.Exists(p)?c.LoadFromAssemblyPath(p):null; };
  var asm=AssemblyLoadContext.Default.LoadFromAssemblyPath(dll); var o=new StringBuilder("// Généré.\n#pragma warning disable\nusing System; using System.Collections.Generic;\nstatic partial class Lanceur {\n"); int nb=0, bloc=0; var blocs=new List<string>();
  foreach(var t in asm.GetTypes().Where(t=>t.IsPublic||t.IsNestedPublic).Where(t=>!t.IsGenericTypeDefinition&&(!t.IsAbstract||t.IsSealed)).OrderBy(t=>t.FullName,StringComparer.Ordinal)){
   var ms=t.GetMethods(BindingFlags.Public|BindingFlags.Instance|BindingFlags.Static).Where(m=>m.CustomAttributes.Any(a=>a.AttributeType.Name is "FactAttribute" or "TheoryAttribute")).OrderBy(m=>m.Name,StringComparer.Ordinal).ToArray(); if(ms.Length==0) continue;
   string bn="B"+bloc++; blocs.Add(bn); o.Append($" static void {bn}() {{\n");
   foreach(var m in ms){ var fact=m.CustomAttributes.First(a=>a.AttributeType.Name is "FactAttribute" or "TheoryAttribute"); if(fact.NamedArguments.Any(n=>n.MemberName=="Skip")) continue;
    var ps=m.GetParameters(); string nom=t.FullName+"."+m.Name; if(m.IsGenericMethodDefinition){ Console.WriteLine("generique ignore "+nom); continue; }
    string Corps(string a){ var ct=t.GetConstructors().FirstOrDefault(); string cible=m.IsStatic?Nom(t):"t"; string app=$"{cible}.{m.Name}({a})"; if(m.ReturnType!=typeof(void)) app= m.ReturnType.Name.StartsWith("ValueTask")?app+".AsTask().GetAwaiter().GetResult()":app+".GetAwaiter().GetResult()";
      if(m.IsStatic) return app+";"; string ctor=$"new {Nom(t)}({string.Join(",",(ct?.GetParameters()??[]).Select(p=>"new Sortie()"))})"; return typeof(IDisposable).IsAssignableFrom(t)?$"using var t={ctor}; {app};":$"var t={ctor}; {app};"; }
    if(ps.Length==0){ o.Append($"  Essai({Lit(nom)}, static () => {{ {Corps("")} }});\n"); nb++; continue; }
    int k=0; foreach(var a in m.CustomAttributes){
     if(a.AttributeType.Name=="InlineDataAttribute"){ var v=a.ConstructorArguments[0].Value is null?new object?[]{null}:((IReadOnlyCollection<CustomAttributeTypedArgument>)a.ConstructorArguments[0].Value!).Select(Val).ToArray();
       var l=new List<string>(); for(int i=0;i<v.Length;i++){ var p=ps[Math.Min(i,ps.Length-1)]; var pt=p.ParameterType; if(i>=ps.Length-1&&p.IsDefined(typeof(ParamArrayAttribute),false)&&!(v[i]?.GetType().IsArray??false)) pt=pt.GetElementType()!; if(pt.IsByRef) pt=pt.GetElementType()!; l.Add(v[i] is null&&!pt.IsValueType?"null":$"({Nom(pt)})({Lit(v[i])})"); }
       o.Append($"  Essai({Lit(nom+"#"+k++)}, static () => {{ {Corps(string.Join(", ",l))} }});\n"); nb++; }
     else if(a.AttributeType.Name=="MemberDataAttribute"){ var mt=(a.NamedArguments.FirstOrDefault(n=>n.MemberName=="MemberType").TypedValue.Value as Type)??t; string mn=(string)a.ConstructorArguments[0].Value!; var mm=mt.GetMember(mn,BindingFlags.Public|BindingFlags.Static|BindingFlags.FlattenHierarchy)[0]; string src=Nom(mt)+"."+mn;
       if(mm is MethodInfo mi){ var pv=a.ConstructorArguments.Count>1&&a.ConstructorArguments[1].Value is IReadOnlyCollection<CustomAttributeTypedArgument> c?c.Select(Val).ToArray():[]; src+="("+string.Join(",",pv.Select((x,i)=>$"({Nom(mi.GetParameters()[i].ParameterType)})({Lit(x)})"))+")"; }
       var al=string.Join(", ",ps.Select((p,i)=>$"Arg<{Nom(p.ParameterType)}>(r[{i}])")); o.Append($"  foreach (var (r, i) in Lignes({Lit(nom+"@"+mn)}, static () => {src})) Essai({Lit(nom+"@"+mn+"#")} + i, () => {{ {Corps(al)} }});\n"); nb++; }
     else if(a.AttributeType.Name=="ClassDataAttribute") Console.WriteLine("ClassData ignore "+nom); } }
   o.Append(" }\n"); }
  o.Append(" static readonly Action[] Blocs = ["+string.Join(", ",blocs)+"];\n}\n"); File.WriteAllText(args[1],o.ToString()); Console.WriteLine($"{nb} entrees, {bloc} classes"); } }
