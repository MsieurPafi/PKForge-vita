// Les dossiers de la Vita, vus par PKForge comme ceux d'Android.
//
// Sur Android, PKForge passe par le sélecteur de fichiers du système et par des URI de
// documents. Ici un URI est un chemin. Ses deux classes qui parcourent les dossiers
// (AndroidEmulatorScanner et AndroidFolderFileAccess) sont compilées telles quelles sur les
// quelques types d'Android ci-dessous.
//
// Une save n'est jamais réécrite (CLAUDE.md, règle 9). C'est Coffre qui le garantit, pour
// tous les chemins d'écriture : les octets vont dans « x.out.sav », à côté, qui est ensuite
// lu à la place de l'original, tant que celui-ci n'est pas plus récent (partie continuée dans
// l'émulateur).
using PKForge.App.Views;
using PKForge.Domain;
using PKForge.Infrastructure;

namespace PKForge.App.Hote
{
    public static class Coffre
    {
        private const string Suffixe = ".out.sav";

        /// <summary>Où vont les écritures d'une save : a.sav donne a.out.sav, a.srm donne a.srm.out.sav (pas le même fichier).</summary>
        public static string Sortie(string save) =>
            EstSortie(save) ? save
            : Path.GetExtension(save).Equals(".sav", StringComparison.OrdinalIgnoreCase) ? Path.ChangeExtension(save, Suffixe)
            : save + Suffixe;

        public static bool EstSortie(string chemin) => chemin.EndsWith(Suffixe, StringComparison.OrdinalIgnoreCase);

        /// <summary>Un fichier que PKForge pourrait lire comme une save : il n'est ni réécrit, ni effacé.</summary>
        public static bool EstSave(string chemin) => EmulatorSaveHeuristics.IsCandidateFileName(Path.GetFileName(chemin));

        /// <summary>Le fichier à lire : la version écrite par PKForge, sauf si l'original a changé depuis.</summary>
        public static string ALire(string chemin) =>
            EstSave(chemin) && !EstSortie(chemin) && Sortie(chemin) is var sortie && File.Exists(sortie) && !Depassee(chemin, sortie) ? sortie : chemin;

        /// <summary>Le fichier où écrire. Un fichier neuf (absent ou vide) s'écrit sous son nom.</summary>
        public static string AEcrire(string chemin)
        {
            if (!EstSave(chemin) || new FileInfo(chemin) is not { Exists: true, Length: > 0 }) return chemin;
            var sortie = Sortie(chemin);
            Garder(chemin, sortie);
            return sortie;
        }

        /// <summary>
        /// À appeler avant d'écrire la sortie. Si l'original est plus récent, c'est lui qui a été lu :
        /// la sortie d'avant contient d'autres changements, et elle est mise de côté.
        /// </summary>
        public static void Garder(string save, string sortie)
        {
            if (sortie == save || !File.Exists(sortie) || !File.Exists(save) || !Depassee(save, sortie)) return;
            Ecarter(sortie);
        }

        /// <summary>Renomme un fichier pour qu'il ne soit plus une save, ni un fichier à synchroniser (caché).</summary>
        public static void Ecarter(string chemin)
        {
            string dossier = Path.GetDirectoryName(chemin)!, nom = $".{Path.GetFileName(chemin)}.{DateTime.Now:yyyyMMdd-HHmmss}", vers = Path.Combine(dossier, nom + ".old");
            for (int n = 2; File.Exists(vers); n++) vers = Path.Combine(dossier, $"{nom}-{n}.old");
            File.Move(chemin, vers);
            PkProbe.Out.Log($"save mise de cote : {Path.GetFileName(vers)}");
        }

        private static bool Depassee(string save, string sortie) => File.GetLastWriteTimeUtc(save) > File.GetLastWriteTimeUtc(sortie);
    }

    /// <summary>Lecture et écriture d'une save par son chemin.</summary>
    public sealed class FichiersDeSave : ISaveFileAccess
    {
        public ValueTask<ReadOnlyMemory<byte>> ReadAsync(string documentId, CancellationToken cancellationToken = default) =>
            new(File.ReadAllBytes(Coffre.ALire(documentId)));

        public ValueTask WriteAtomicallyAsync(string documentId, ReadOnlyMemory<byte> bytes, CancellationToken cancellationToken = default)
        {
            var sortie = Coffre.Sortie(documentId);
            File.WriteAllBytes(sortie + ".part", bytes.ToArray());
            Coffre.Garder(documentId, sortie);
            File.Move(sortie + ".part", sortie, overwrite: true);
            PkProbe.Out.Log($"save ecrite dans {Path.GetFileName(sortie)} ({bytes.Length} octets), original intact");
            return default;
        }
    }

    /// <summary>
    /// Le sélecteur de fichiers et de dossiers, avec les menus de PKForge. <see cref="Chemin"/>
    /// le remplace par une réponse toute faite (la save donnée à l'app en argument).
    /// </summary>
    public sealed class Explorateur : IDocumentPicker, IFolderPicker
    {
        private const string Cle = "vita_dossier", Ici = "Use this folder", Remonter = "Up one folder", Tous = "All the files here";
        private static readonly string[] Volumes = ["/ux0:/", "/uma0:/", "/imc0:/", "/xmc0:/", "/ur0:/"];

        public static string? Chemin { get; set; }

        /// <summary>Le dossier de l'app où poser ses saves.</summary>
        public static string Saves => Path.GetFullPath("saves");

        public async ValueTask<PickedDocument?> PickSaveAsync(CancellationToken cancellationToken = default)
        {
            if (Chemin is not null) return new PickedDocument(Chemin, Path.GetFileNameWithoutExtension(Chemin));
            var choix = await Choisir("Choose a save file", n => Coffre.EstSave(n), plusieurs: false);
            return choix.Count == 0 ? null : choix[0];
        }

        public async ValueTask<IReadOnlyList<PickedDocument>> PickManyAsync(CancellationToken cancellationToken = default) =>
            await Choisir("Choose a file", _ => true, plusieurs: true);

        public async ValueTask<PickedFolder?> PickFolderAsync(CancellationToken cancellationToken = default) =>
            await Parcourir("Choose a folder", null, false) is [var dossier] ? new PickedFolder(dossier, Nom(dossier)) : null;

        private static async Task<IReadOnlyList<PickedDocument>> Choisir(string titre, Func<string, bool> garder, bool plusieurs) =>
            [.. (await Parcourir(titre, garder, plusieurs)).Select(f => new PickedDocument(f, Path.GetFileName(f)))];

        /// <summary>Les chemins choisis, ou rien. Sans <paramref name="garder"/>, on choisit un dossier.</summary>
        private static async Task<IReadOnlyList<string>> Parcourir(string titre, Func<string, bool>? garder, bool plusieurs)
        {
            if (Ecran.Racine?.Vue is not NavigationPage { CurrentPage: ContentPage { Content: Grid hote } })
            {
                Absent.Dire("choix de fichier sur cet écran");
                return [];
            }
            string? dossier = Preferences.Default.Get(Cle, Saves);
            if (!Directory.Exists(dossier)) dossier = null;
            while (true)
            {
                var options = new List<PadOption>();
                var chemins = new Dictionary<string, string?>(StringComparer.Ordinal);
                string[] fichiers = [];
                void Ajouter(string nom, string icone, string? chemin, string? detail = null)
                {
                    if (chemins.TryAdd(nom, chemin)) options.Add(new PadOption(nom, IconPath: icone, Detail: detail));
                }
                if (dossier is null)
                {
                    if (Directory.Exists(Saves)) Ajouter("PKForge saves", "sdcard", Saves, Saves.TrimStart('/'));
                    foreach (var volume in Volumes.Where(Directory.Exists).DefaultIfEmpty("/")) // "/" : la machine de dev
                        Ajouter(volume == "/" ? volume : volume.Trim('/'), "storage", volume);
                }
                else
                {
                    if (garder is null) Ajouter(Ici, "check", null);
                    Ajouter(Remonter, "back", null);
                    try
                    {
                        var ou = new DirectoryInfo(dossier);
                        foreach (var d in ou.EnumerateDirectories().OrderBy(d => d.Name, StringComparer.OrdinalIgnoreCase)) Ajouter(d.Name, "storage", d.FullName + "/");
                        if (garder is not null)
                            fichiers = [.. ou.EnumerateFiles().Select(f => f.FullName).Where(f => garder(f) && !Coffre.EstSortie(f)).Order(StringComparer.OrdinalIgnoreCase)];
                    }
                    catch (Exception e) when (e is IOException or UnauthorizedAccessException) { PkProbe.Out.Log($"dossier illisible : {dossier} ({e.Message})"); }
                    if (plusieurs && fichiers.Length > 1) Ajouter(Tous, "all", null, $"{fichiers.Length} files");
                    foreach (var f in fichiers) Ajouter(Path.GetFileName(f), "file", f);
                }
                var choix = await PadMenu.ShowAsync(hote, titre, dossier?.TrimStart('/') ?? "Storage", [.. options]);
                if (choix is null) return [];
                if (dossier is not null) Preferences.Default.Set(Cle, dossier);
                if (chemins[choix] is { } chemin)
                {
                    if (fichiers.Contains(chemin)) return [chemin];
                    dossier = chemin;
                }
                else if (choix == Ici) return [dossier!];
                else if (choix == Tous) return fichiers;
                else dossier = Dessus(dossier!);
            }
        }

        private static string Nom(string dossier) => Path.GetFileName(dossier.TrimEnd('/')) is { Length: > 0 } nom ? nom : dossier;

        /// <summary>Le dossier du dessus, ou null pour la liste des volumes.</summary>
        private static string? Dessus(string dossier) =>
            Path.GetDirectoryName(dossier.TrimEnd('/')) is { Length: > 1 } parent ? parent + "/" : null;
    }
}

// ── Ce qu'AndroidEmulatorScanner et AndroidFolderFileAccess demandent à Android ─────────────

namespace PKForge.App
{
    public static class Platform
    {
        public static Android.Content.Context AppContext { get; } = new();
    }
}

namespace Java.Lang
{
    public class IllegalArgumentException : Exception;
}

namespace Android.Net
{
    /// <summary>Un chemin.</summary>
    public sealed class Uri
    {
        private readonly string _chemin;
        private Uri(string chemin) => _chemin = chemin;
        public static Uri Parse(string chemin) => new(chemin);
        public override string ToString() => _chemin;
    }
}

namespace Android.Database
{
    public interface ICursor : IDisposable
    {
        bool IsClosed { get; }
        void Close();
        bool MoveToFirst();
        bool MoveToNext();
        int GetColumnIndex(string colonne);
        bool IsNull(int colonne);
        string? GetString(int colonne);
        long GetLong(int colonne);
    }
}

namespace Android.Provider
{
    using Android.Content;
    using Android.Net;

    public static class IOpenableColumns
    {
        public const string DisplayName = DocumentsContract.Document.ColumnDisplayName;
    }

    public static class DocumentsContract
    {
        public static class Document
        {
            public const string ColumnDocumentId = "document_id", ColumnDisplayName = "_display_name", ColumnMimeType = "mime_type",
                ColumnLastModified = "last_modified", ColumnSize = "_size", MimeTypeDir = "vnd.android.document/directory";
        }

        // L'identifiant d'un document est son chemin ; le dossier d'un fichier est celui qui le contient.
        public static string GetDocumentId(Uri uri) => uri.ToString();
        public static bool IsDocumentUri(Context contexte, Uri uri) => true;
        public static string GetTreeDocumentId(Uri uri)
        {
            var chemin = uri.ToString();
            return File.Exists(chemin) ? Path.GetDirectoryName(chemin)! : chemin;
        }
        public static Uri BuildDocumentUriUsingTree(Uri dossier, string id) => Uri.Parse(id);
        public static Uri BuildChildDocumentsUriUsingTree(Uri dossier, string id) => Uri.Parse(id);

        public static Uri CreateDocument(ContentResolver resolver, Uri parent, string type, string nom)
        {
            var chemin = Path.Combine(parent.ToString(), nom);
            if (type == Document.MimeTypeDir) Directory.CreateDirectory(chemin);
            else using (new FileStream(chemin, FileMode.CreateNew)) { }
            return Uri.Parse(chemin);
        }

        public static bool DeleteDocument(ContentResolver resolver, Uri uri)
        {
            var chemin = uri.ToString();
            if (PKForge.App.Hote.Coffre.EstSave(chemin))
            {
                PKForge.App.Hote.Coffre.Ecarter(chemin); // jamais effacée, et PKForge ne la voit plus
                return true;
            }
            File.Delete(chemin);
            return true;
        }
    }
}

namespace Android.Content
{
    using Android.Database;
    using Android.Net;
    using Android.Provider;
    using PKForge.App.Hote;

    public sealed class Context
    {
        public ContentResolver ContentResolver { get; } = new();
        public PackageManager PackageManager { get; } = new();
        public const string AudioService = "audio";
        public object? GetSystemService(string nom) => nom == AudioService ? new Android.Media.AudioManager() : null;
        public string PackageName => "org.pkforge.vita";
    }

    public sealed class PackageManager
    {
        public sealed record PackageInfo(long LastUpdateTime);

        /// <summary>Le cache des saves déjà lues est refait à chaque nouvelle version de l'app, comme sur Android.</summary>
        public PackageInfo GetPackageInfo(string nom, int options) =>
            new(BitConverter.ToInt64(typeof(PackageManager).Module.ModuleVersionId.ToByteArray()) & long.MaxValue);
    }

    public sealed class ContentResolver
    {
        public Stream OpenInputStream(Uri uri) => File.OpenRead(Coffre.ALire(uri.ToString()));

        public Stream OpenOutputStream(Uri uri, string mode) => File.Create(Coffre.AEcrire(uri.ToString()));

        /// <summary>Le contenu d'un dossier, ou la ligne d'un seul fichier.</summary>
        public ICursor? Query(Uri uri, string[] colonnes, object? a, object? b, object? c)
        {
            var chemin = uri.ToString();
            if (!Directory.Exists(chemin)) return new Lignes(File.Exists(chemin) ? [new FileInfo(chemin)] : [], colonnes);
            var tout = new DirectoryInfo(chemin).EnumerateFileSystemInfos().ToList();
            // La version écrite par PKForge se lit à travers son original : elle n'est pas une save de plus.
            var sorties = tout.Where(e => e is FileInfo && !Coffre.EstSortie(e.Name)).Select(e => Coffre.Sortie(e.FullName)).ToHashSet(StringComparer.Ordinal);
            return new Lignes([.. tout.Where(e => !sorties.Contains(e.FullName) && !e.Name.EndsWith(".part", StringComparison.Ordinal))], colonnes);
        }

        private sealed class Lignes(IReadOnlyList<FileSystemInfo> lignes, string[] colonnes) : ICursor
        {
            private int _ligne = -1;
            public bool IsClosed { get; private set; }
            public void Close() => IsClosed = true;
            public void Dispose() => IsClosed = true;
            public bool MoveToFirst() { _ligne = 0; return lignes.Count > 0; }
            public bool MoveToNext() => ++_ligne < lignes.Count;
            public int GetColumnIndex(string colonne) => Array.IndexOf(colonnes, colonne);
            public bool IsNull(int colonne) => false;

            public string? GetString(int colonne) => colonnes[colonne] switch
            {
                DocumentsContract.Document.ColumnDocumentId => lignes[_ligne].FullName,
                DocumentsContract.Document.ColumnDisplayName => lignes[_ligne].Name,
                DocumentsContract.Document.ColumnMimeType => lignes[_ligne] is DirectoryInfo ? DocumentsContract.Document.MimeTypeDir : "application/octet-stream",
                var autre => throw new NotSupportedException($"colonne {autre}"),
            };

            public long GetLong(int colonne) => colonnes[colonne] switch
            {
                DocumentsContract.Document.ColumnLastModified => Modifie(lignes[_ligne]),
                DocumentsContract.Document.ColumnSize => lignes[_ligne] is FileInfo f ? f.Length : 0,
                var autre => throw new NotSupportedException($"colonne {autre}"),
            };

            private static long Modifie(FileSystemInfo e)
            {
                if (e is DirectoryInfo) return 0; // personne ne lit la date d'un dossier, et chaque stat coûte sur la Vita
                return new DateTimeOffset(File.GetLastWriteTimeUtc(Coffre.ALire(e.FullName))).ToUnixTimeMilliseconds();
            }
        }
    }
}
