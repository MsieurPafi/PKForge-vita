// Comparaison octet par octet : chaque ligne doit être la même sous .NET et sous dn2cpp.
using PKHeX.Core; using System.Security.Cryptography;
static class Corpus {
 static string H(ReadOnlySpan<byte> b) => Convert.ToHexString(SHA256.HashData(b))[..16];
 static void L(string s) => Console.WriteLine(s.Replace("\r", "").Replace("\n", "|"));
 static void Essai(string n, Func<string> f) { Util.Fixe = new Random(1234); string r; try { r = f(); } catch (Exception e) { r = "EXC " + e.GetType().Name; if (Environment.GetEnvironmentVariable("PILE") != null) Console.Error.WriteLine(n + e); } L(n + " " + r); }
 static string Sur(Func<string> f) { try { return f(); } catch (Exception e) { return e.GetType().Name; } }
 static byte[] Ecrit(SaveFile s) { try { return s.Write().ToArray(); } catch (ArgumentOutOfRangeException) { var m = new MemoryStream(); if (s.HasBox) foreach (var p in s.BoxData) m.Write(Oct(p, true)); if (s.HasParty) foreach (var p in s.PartyData) m.Write(Oct(p, true)); return m.ToArray(); } }
 static readonly Type[] Types = [typeof(PK1), typeof(PK2), typeof(SK2), typeof(PK3), typeof(CK3), typeof(XK3), typeof(PK4), typeof(BK4), typeof(RK4), typeof(PK5), typeof(PK6), typeof(PK7), typeof(PB7), typeof(PK8), typeof(PA8), typeof(PB8), typeof(PK9), typeof(PA9)];
 static byte[] Oct(PKM p, bool c) { var b = new byte[p.SIZE_PARTY]; if (c) p.WriteEncryptedDataParty(b); else p.WriteDecryptedDataParty(b); return b; }
 static string Pk(PKM p) => $"{p.GetType().Name} {p.Species}-{p.Form} {H(Oct(p, true))} {H(Oct(p, false))} ck={p.ChecksumValid} {p.PID:X8} {p.EncryptionConstant:X8} {p.Nickname}/{p.OriginalTrainerName} {string.Join(',', p.Moves)} {p.IV_HP}.{p.IV_ATK}.{p.IV_DEF}.{p.IV_SPA}.{p.IV_SPD}.{p.IV_SPE} {p.EXP} {p.CurrentLevel} {p.MetDate} {p.FileName}";
 public static void Lancer(string dir) {
  EntityConverter.AllowIncompatibleConversion = EntityCompatibilitySetting.AllowIncompatibleSane;
  var tous = new List<PKM>();
  foreach (var f in Directory.EnumerateFiles(dir, "*", SearchOption.AllDirectories).Where(f => !f.Contains("/bin/") && !f.Contains("/obj/")).Order(StringComparer.Ordinal)) {
   var x = Path.GetExtension(f); if (x.Length != 4 || x[1] is not ('p' or 'c' or 'x' or 'b')) continue; var n = Path.GetFileName(f); var d = File.ReadAllBytes(f);
   PKM p = null; Essai("LU " + n, () => { p = EntityFormat.GetFromBytes(d, EntityFileExtension.GetContextFromExtension(x)); return p is null ? "nul" : Pk(p); });
   if (p is null) continue; tous.Add(p);
   Essai("LEG " + n, () => { var la = new LegalityAnalysis(p); return la.Valid + " " + la.Report(true); });
   foreach (var lang in new[] { "fr", "ja" }) Essai($"LEG-{lang} " + n, () => new LegalityAnalysis(p).Report(lang, true));
   Essai("SHOW " + n, () => ShowdownParsing.GetShowdownText(p));
   Essai("SET " + n, () => { var s = new ShowdownSet(ShowdownParsing.GetShowdownText(p)); return s.Text; });
   foreach (var t in Types) Essai($"CONV {t.Name} " + n, () => { var c = EntityConverter.ConvertToType(p.Clone(), t, out var r); return r + " " + (c is null ? "nul" : Pk(c)); });
  }
  foreach (var v in Enum.GetValues<GameVersion>()) Essai("SAVE " + v, () => {
   var s = BlankSaveFile.Get(v, "Test", LanguageID.English); var a = Ecrit(s); int mis = 0;
   foreach (var p in tous) { if (mis >= 60 || !s.HasBox) break; var c = p.GetType() == s.PKMType ? p.Clone() : null; if (c is null) continue; s.SetBoxSlotAtIndex(c, mis++); }
   if (s.HasParty && tous.FirstOrDefault(p => p.GetType() == s.PKMType) is { } q) s.SetPartySlotAtIndex(q.Clone(), 0);
   var b = Ecrit(s); if (Environment.GetEnvironmentVariable("SORTIE") is { } so && v is GameVersion.GP) File.WriteAllBytes(so, b); string relu = "?";
   try { relu = SaveUtil.TryGetSaveFile(b.ToArray(), out var r) ? $"{r.GetType().Name} {r.Version} ck={r.ChecksumsValid} {H(r.Write().ToArray())}" : "non reconnue"; } catch (Exception e) { relu = "EXC " + e.GetType().Name; }
   return $"{s.GetType().Name} {a.Length} {H(a)} mis={mis} {H(b)} {Sur(() => s.ChecksumsValid.ToString())} {Sur(() => s.ChecksumInfo.Length.ToString())} {s.OT} {Sur(() => s.PlayTimeString)} relu: {relu}"; });
 } }
partial class Lanceur { static partial void AvecCorpus(string dir) => Corpus.Lancer(dir); }
