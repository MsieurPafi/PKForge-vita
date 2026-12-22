// U1 (PLAN.md, phase 6.3) : SkiaSharp managé, sur le Mono de la piste runtime, peint une
// vraie vue de PKForge.Chrome (la vue d'ensemble des boîtes, BankOverviewPaint) dans un
// buffer 960×544, que l'hôte affiche (vita2d sur la Vita, rien en G0).
//
// Mesures : chargement de la police et des icônes, première peinture (à froid), images
// par seconde sur une vue statique et pendant un défilement, coût du raster seul, mémoire.
// Repères (PLAN.md) : ≥ 30 i/s en statique, ≥ 20 i/s en animation.
//
// Données (copiées par tools/build-host.sh, voir appdata.txt) : fonts/, ui/icons.png,
// ui/wallpaper.png. Sorties : frame.png (première image) et skia.json.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Text.Json;
using PKForge.Chrome;
using SkiaSharp;

namespace PkProbe;

public static class Program
{
    const int Width = 960, Height = 544;
    const int Boxes = 12;

    public static int Main(string[] args)
    {
        var report = new Dictionary<string, object>();
        double t0 = Out.UptimeMs();
        Out.Log($"SkiaProbe : debut ({(Out.OnMono ? "mono" : "coreclr")}), memoire {Mb(Out.ProcessMemory())} Mo");

        // 1. SkiaSharp lui-même : premier P/Invoke, version du natif.
        var sw = Stopwatch.StartNew();
        string native = SkiaSharpVersion.Native.ToString();
        report["skiasharp_init_ms"] = sw.Elapsed.TotalMilliseconds;
        Out.Log($"SkiaSharp {typeof(SKCanvas).Assembly.GetName().Version}, natif {native}, en {sw.Elapsed.TotalMilliseconds:F1} ms");

        // 2. Ressources à froid : police (FreeType) et planche d'icônes (PNG).
        sw.Restart();
        using var face = SKTypeface.FromFile(Path.Combine("fonts", "MPLUSRounded1c-Bold.ttf"));
        report["font_ms"] = sw.Elapsed.TotalMilliseconds;
        if (face == null) { Out.Log("U1: ECHEC, police illisible"); return 1; }
        Out.Log($"police : {face.FamilyName}, en {sw.Elapsed.TotalMilliseconds:F1} ms");

        sw.Restart();
        using var sheetBitmap = SKBitmap.Decode(Path.Combine("ui", "icons.png"));
        using var wallBitmap = SKBitmap.Decode(Path.Combine("ui", "wallpaper.png"));
        report["png_decode_ms"] = sw.Elapsed.TotalMilliseconds;
        if (sheetBitmap == null || wallBitmap == null) { Out.Log("U1: ECHEC, PNG illisible"); return 1; }
        Out.Log($"PNG : icones {sheetBitmap.Width}x{sheetBitmap.Height}, fond {wallBitmap.Width}x{wallBitmap.Height}, decodes en {sw.Elapsed.TotalMilliseconds:F1} ms");

        // 3. La scène : 12 boîtes de 30 icônes (40×30), comme une Bank remplie.
        sw.Restart();
        using var sheet = SKImage.FromBitmap(sheetBitmap);
        using var wallpaper = SKImage.FromBitmap(wallBitmap);
        int perRow = sheet.Width / 40, iconCount = perRow * (sheet.Height / 30);
        var icons = new List<SKImage>();
        for (int i = 0; i < Boxes * 30; i++)
        {
            int n = 1 + (i * 7) % (iconCount - 1);
            icons.Add(sheet.Subset(new SKRectI(n % perRow * 40, n / perRow * 30, n % perRow * 40 + 40, n / perRow * 30 + 30)));
        }
        double subsetMs = sw.Elapsed.TotalMilliseconds;
        // La couleur moyenne du fond, une fois (PKForge la met en cache par fond).
        var avgSw = Stopwatch.StartNew();
        var wallAverage = StoragePaint.AverageColor(wallBitmap);
        report["average_color_ms"] = avgSw.Elapsed.TotalMilliseconds;
        report["subsets_ms"] = subsetMs;
        Out.Log($"scene : {icons.Count} sous-images en {subsetMs:F1} ms, AverageColor {wallBitmap.Width}x{wallBitmap.Height} en {avgSw.Elapsed.TotalMilliseconds:F1} ms");
        var cards = Enumerable.Range(0, Boxes).Select(b => new BankOverviewCard(
            b, $"Boite {b + 1}", 30 - b, Locked: false, LivingDex: b == 0,
            Icons: icons.Skip(b * 30).Take(30).Select(x => (SKImage?)x).ToList(),
            Wallpaper: b % 3 == 0 ? wallpaper : null,
            WallpaperAverage: wallAverage,
            Tone: SKColor.FromHsl(b * 30 % 360, 55, 45))).ToList();
        var runs = new List<BankOverviewRun> { new("Kanto", Enumerable.Range(0, 4).ToList()), new(null, Enumerable.Range(4, Boxes - 4).ToList()) };
        var layout = BankOverviewPaint.Layout(runs, new SKSizeI(Width, Height));
        float maxScroll = Math.Max(0, layout.ContentHeight - layout.Viewport.Height);
        BankOverviewScene Scene(int cursor, float scroll) => SceneOf(cards, cursor, scroll);
        BankOverviewScene SceneOf(List<BankOverviewCard> cs, int cursor, float scroll) => new(cs, runs, "All boxes", true, cursor, scroll, null, false,
            $"{Boxes} boites", new List<(string, string)> { ("A", "Open"), ("Y", "Move"), ("B", "Back") }, StoragePaint.WallpaperStyle.Veiled, null);
        report["scene_ms"] = sw.Elapsed.TotalMilliseconds;
        Out.Log($"scene : {Boxes} boites, {icons.Count} icones, defilement max {maxScroll:F0}, preparee en {sw.Elapsed.TotalMilliseconds:F1} ms");

        // Run 23 : le cache de glyphes CPU de Skia (2 Mo par défaut). S'il est
        // purgé à chaque image, Skia réécrit l'atlas du GPU à chaque image.
        if (int.TryParse(Environment.GetEnvironmentVariable("PKPROBE_FONT_CACHE_MB"), out int fontMb))
            SKGraphics.SetFontCacheLimit(fontMb * 1024L * 1024);
        Out.Log($"cache de glyphes CPU : {SKGraphics.GetFontCacheUsed() / 1024} Ko utilises sur {SKGraphics.GetFontCacheLimit() / 1024} Ko");
        var info = new SKImageInfo(Width, Height, SKColorType.Rgba8888, SKAlphaType.Premul);
        // U2 : au GPU si l'hôte a un contexte GLES2 (PKPROBE_GPU=1, build GPU),
        // sinon en raster, affiché par vita2d.
        GRContext? gr = null;
        GRBackendRenderTarget? rt = null;
        SKSurface? surface = null;
        if (Out.OnMono && Native.GpuInit() == 0)
        {
            sw.Restart();
            using var glInterface = GRGlInterface.Create();
            // Même réglage que le banc C : PKPROBE_GLYPH_ATLAS_KB. Par défaut 256 Ko,
            // soit 512x512 : le pilote relit tout l'atlas à chaque ajout de texte (D32).
            var options = new GRContextOptions { GlyphCacheTextureMaximumBytes = 256 * 1024 };
            if (int.TryParse(Environment.GetEnvironmentVariable("PKPROBE_GLYPH_ATLAS_KB"), out int kb))
                options.GlyphCacheTextureMaximumBytes = kb * 1024;
            Out.Log($"atlas de glyphes : {options.GlyphCacheTextureMaximumBytes / 1024} Ko max");
            gr = glInterface == null ? null : GRContext.CreateGl(glInterface, options);
            if (gr == null) { Out.Log("U2: ECHEC, GRContext.CreateGl a echoue"); return 1; }
            rt = new GRBackendRenderTarget(Width, Height, 0, 8, new GRGlFramebufferInfo(0, 0x8058 /* GL_RGBA8_OES */));
            surface = SKSurface.Create(gr, rt, GRSurfaceOrigin.BottomLeft, SKColorType.Rgba8888);
            if (surface == null) { Out.Log("U2: ECHEC, SKSurface.Create sur le framebuffer 0 a echoue"); return 1; }
            report["gpu"] = 1;
            s_gpu = true;
            report["gpu_context_ms"] = sw.Elapsed.TotalMilliseconds;
            Out.Log($"rendu : GPU (Ganesh GLES2), contexte en {sw.Elapsed.TotalMilliseconds:F1} ms");
        }
        else
        {
            surface = SKSurface.Create(info);
            if (surface == null) { Out.Log("U1: ECHEC, SKSurface.Create raster a echoue"); return 1; }
            report["gpu"] = 0;
            Out.Log("rendu : raster (CPU)");
        }
        var canvas = surface.Canvas;
        using var pixmap = gr == null ? surface.PeekPixels() : null;
        // Fin d'image. GPU : envoi des commandes (compté dans la peinture) puis swap EGL.
        Func<double> present = gr == null
            ? () => Present(pixmap!)
            : () =>
            {
                var t = Stopwatch.StartNew();
                gr.Flush();
                double flush = t.Elapsed.TotalMilliseconds;
                gr.Submit(true); // attendre le GPU : le reste est le travail du GPU lui-même
                double submit = t.Elapsed.TotalMilliseconds - flush;
                Native.GpuSwap();
                s_flushMs += flush; s_submitMs += submit;
                return t.Elapsed.TotalMilliseconds;
            };

        // Run 20 (K1 de love-vita) : le pilote n'a qu'environ 31 synchros pour
        // les textures, et une texture créée après n'en a pas. Avec
        // PKPROBE_GPU_WARMUP=1, une peinture sans icônes ni fond crée les atlas
        // de Skia (texte, masques) avant les textures des images.
        if (gr != null && Environment.GetEnvironmentVariable("PKPROBE_GPU_WARMUP") != null)
        {
            sw.Restart();
            var bare = cards.Select(c => c with { Icons = new List<SKImage?>(), Wallpaper = null }).ToList();
            canvas.Clear(SKColors.Black);
            BankOverviewPaint.Paint(canvas, info, SceneOf(bare, 0, 0), face);
            gr.Flush(true);
            Native.GpuStats(1);
            Out.Log($"prechauffage (vue sans icones ni fond) : {sw.Elapsed.TotalMilliseconds:F1} ms");
        }

        // Run 21 : la vue sans icônes ni fond d'abord, tant que peu de textures
        // existent (K1). Si elle est rapide, la lenteur vient du nombre de
        // textures, et une planche d'icônes unique la règle.
        if (gr != null && Environment.GetEnvironmentVariable("PKPROBE_BARE_FIRST") != null)
        {
            var bareCards = cards.Select(c => c with { Icons = new List<SKImage?>(), Wallpaper = null }).ToList();
            Frames("statique (sans icones ni fond)", 30, 20000, i => { canvas.Clear(SKColors.Black); BankOverviewPaint.Paint(canvas, info, SceneOf(bareCards, 0, 0), face); }, present);
        }

        // D31 : du texte jamais vu, en défilement, avant toute autre passe : l'atlas de Skia est
        // vide. Au run 39, chaque morceau ajouté à un atlas déjà utilisé figeait l'écran 3,6 s.
        // Tous les 5 images, le titre et un nom de boîte prennent des caractères nouveaux.
        if (gr != null && Environment.GetEnvironmentVariable("PKPROBE_NEW_TEXT") != null)
        {
            const string pool = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789éèàçôûïäöñ!?&@#%+=<>[]{}()/*;:,.アイウエオカキクケコサシスセソタチツテトナニヌネノハヒフヘホマミムメモヤユヨラリルレロワンガギグゲゴザジズゼゾダデドバビブベボパピプペポ";
            string Fresh(int k, int n) => new(Enumerable.Range(0, n).Select(j => pool[(k * n + j) % pool.Length]).ToArray());
            Frames("texte neuf", 200, 40000, i =>
            {
                int k = i / 5;
                float t = (i % 60) / 59f;
                var changed = cards.ToList();
                changed[k % 4] = changed[k % 4] with { Name = Fresh(k + 7, 6) };
                canvas.Clear(SKColors.Black);
                BankOverviewPaint.Paint(canvas, info, SceneOf(changed, 0, t * maxScroll) with { Title = Fresh(k, 8), Status = Fresh(k + 3, 10) }, face);
            }, present);
            // L'image doit rester juste après tous ces remplacements de texture.
            canvas.Clear(SKColors.Black);
            BankOverviewPaint.Paint(canvas, info, SceneOf(cards, 0, 0) with { Title = Fresh(3, 8), Status = Fresh(11, 10) }, face);
            using var check = new SKBitmap(info);
            if (surface.ReadPixels(info, check.GetPixels(), check.RowBytes, 0, 0))
                using (var png = check.Encode(SKEncodedImageFormat.Png, 100))
                    File.WriteAllBytes("texte.png", png.ToArray());
            present();
            if (Environment.GetEnvironmentVariable("PKPROBE_NEW_TEXT") == "only") return 0;
        }

        // 4. Première peinture, à froid (JIT/interpréteur, caches de glyphes de Skia).
        sw.Restart();
        canvas.Clear(SKColors.Black);
        BankOverviewPaint.Paint(canvas, info, Scene(0, 0), face);
        canvas.Flush();
        gr?.Flush(true);
        double first = sw.Elapsed.TotalMilliseconds;
        report["first_paint_ms"] = first;
        Out.Log($"premiere peinture : {first:F1} ms");
        // L'image relue avant le swap (au GPU : glReadPixels du framebuffer).
        using (var frame = new SKBitmap(info))
        {
            if (!surface.ReadPixels(info, frame.GetPixels(), frame.RowBytes, 0, 0))
                Out.Log("ERREUR : relecture de l'image impossible, pas de frame.png");
            else
                using (var png = frame.Encode(SKEncodedImageFormat.Png, 100))
                    File.WriteAllBytes("frame.png", png.ToArray());
        }
        present();

        // 5. Vue statique : la même scène repeinte, 60 images ou 20 s au plus.
        var stat = Frames("statique", 60, 20000, i => { canvas.Clear(SKColors.Black); BankOverviewPaint.Paint(canvas, info, Scene(0, 0), face); }, present);
        report["static_fps"] = stat.Fps; report["static_paint_ms"] = stat.Paint; report["present_ms"] = stat.Present;

        // 6. Animation : défilement de haut en bas, le curseur suit, 120 images ou 30 s au plus.
        var anim = Frames("defilement", 120, 30000, i =>
        {
            float t = (i % 60) / 59f;
            canvas.Clear(SKColors.Black);
            BankOverviewPaint.Paint(canvas, info, Scene((int)(t * (Boxes - 1)), t * maxScroll), face);
        }, present);
        report["anim_fps"] = anim.Fps; report["anim_paint_ms"] = anim.Paint;

        // 7. Raster seul, presque sans code managé : dégradé plein écran et image mise à l'échelle.
        using var grad = new SKPaint { Shader = SKShader.CreateLinearGradient(new SKPoint(0, 0), new SKPoint(Width, Height),
            new[] { SKColors.MidnightBlue, SKColors.Teal }, SKShaderTileMode.Clamp) };
        var raster = Frames("raster seul", 60, 15000, i =>
        {
            canvas.DrawRect(0, 0, Width, Height, grad);
            canvas.DrawImage(wallpaper, new SKRect(i % 40, 0, Width - 40 + i % 40, Height), new SKSamplingOptions(SKFilterMode.Linear));
        }, present);
        report["raster_fps"] = raster.Fps; report["raster_paint_ms"] = raster.Paint;

        // 8. U2 : les icônes et le fond déjà en textures (envoyés une fois au GPU), au
        // lieu d'images raster renvoyées à chaque image (run 15 : 3,6 s d'affichage).
        if (gr != null)
        {
            sw.Restart();
            var texIcons = icons.Select(x => x.ToTextureImage(gr)).ToList();
            using var texWall = wallpaper.ToTextureImage(gr);
            int uploaded = texIcons.Count(x => x != null);
            var texCards = cards.Select((c, b) => c with
            {
                Icons = texIcons.Skip(b * 30).Take(30).Select(x => (SKImage?)x).ToList(),
                Wallpaper = c.Wallpaper == null ? null : texWall,
            }).ToList();
            gr.Flush(true);
            report["texture_upload_ms"] = sw.Elapsed.TotalMilliseconds;
            Out.Log($"textures : {uploaded}/{texIcons.Count} icones et le fond envoyes au GPU en {sw.Elapsed.TotalMilliseconds:F1} ms");
            var texStat = Frames("statique (textures)", 60, 20000, i => { canvas.Clear(SKColors.Black); BankOverviewPaint.Paint(canvas, info, SceneOf(texCards, 0, 0), face); }, present);
            report["tex_static_fps"] = texStat.Fps; report["tex_static_paint_ms"] = texStat.Paint; report["tex_present_ms"] = texStat.Present;
            var texAnim = Frames("defilement (textures)", 120, 30000, i =>
            {
                float t = (i % 60) / 59f;
                canvas.Clear(SKColors.Black);
                BankOverviewPaint.Paint(canvas, info, SceneOf(texCards, (int)(t * (Boxes - 1)), t * maxScroll), face);
            }, present);
            report["tex_anim_fps"] = texAnim.Fps; report["tex_anim_paint_ms"] = texAnim.Paint;

            // Run 24 : à chaque image, StoragePaint.Chevron crée un SKPath neuf pour les
            // chevrons de l'en-tête. Ganesh range son masque dans l'atlas A8 sous l'identité
            // du chemin, le rate à chaque image et le renvoie (2,4 s d'attente du pilote).
            // Une SKPicture enregistrée une fois rejoue les mêmes chemins : si l'atlas ne
            // bouge plus, la cause est confirmée, et on mesure le plafond côté GPU.
            if (Environment.GetEnvironmentVariable("PKPROBE_PICTURE") != null)
            {
                using var recorder = new SKPictureRecorder();
                var rec = recorder.BeginRecording(new SKRect(0, 0, Width, Height));
                BankOverviewPaint.Paint(rec, info, SceneOf(texCards, 0, 0), face);
                using var picture = recorder.EndRecording();
                var pic = Frames("statique (image enregistree)", 60, 20000, i => { canvas.Clear(SKColors.Black); canvas.DrawPicture(picture); }, present);
                report["picture_fps"] = pic.Fps; report["picture_paint_ms"] = pic.Paint; report["picture_present_ms"] = pic.Present;
            }

            // D29 : la vraie vue, avec les 360 icônes dans une seule texture (patch PKForge
            // 0002). Une texture par icône oblige Ganesh à faire un dessin par icône.
            sw.Restart();
            const int sheetColumns = 20;
            using var packed = SKSurface.Create(new SKImageInfo(sheetColumns * 40, (icons.Count + sheetColumns - 1) / sheetColumns * 30, SKColorType.Rgba8888, SKAlphaType.Premul));
            SKRect Cell(int i) => SKRect.Create(i % sheetColumns * 40, i / sheetColumns * 30, 40, 30);
            packed.Canvas.Clear(SKColors.Transparent);
            for (int i = 0; i < icons.Count; i++) packed.Canvas.DrawImage(icons[i], Cell(i).Left, Cell(i).Top);
            using var packedImage = packed.Snapshot();
            using var texSheet = packedImage.ToTextureImage(gr);
            if (texSheet == null) { Out.Log("ERREUR : planche d'icones non envoyee au GPU"); return 1; }
            var sheetCards = texCards.Select((c, b) => c with
            {
                Sheet = texSheet,
                SheetCells = Enumerable.Range(b * 30, 30).Select(i => (SKRect?)Cell(i)).ToList(),
            }).ToList();
            gr.Flush(true);
            Out.Log($"planche : {icons.Count} icones dans une texture {packedImage.Width}x{packedImage.Height}, en {sw.Elapsed.TotalMilliseconds:F1} ms");
            var sheetStat = Frames("statique (planche)", 120, 20000, i => { canvas.Clear(SKColors.Black); BankOverviewPaint.Paint(canvas, info, SceneOf(sheetCards, 0, 0), face); }, present);
            report["sheet_static_fps"] = sheetStat.Fps; report["sheet_static_paint_ms"] = sheetStat.Paint; report["sheet_present_ms"] = sheetStat.Present;
            var sheetAnim = Frames("defilement (planche)", 240, 30000, i =>
            {
                float t = (i % 60) / 59f;
                canvas.Clear(SKColors.Black);
                BankOverviewPaint.Paint(canvas, info, SceneOf(sheetCards, (int)(t * (Boxes - 1)), t * maxScroll), face);
            }, present);
            report["sheet_anim_fps"] = sheetAnim.Fps; report["sheet_anim_paint_ms"] = sheetAnim.Paint;
            // Même image que la vue normale : les deux chemins doivent dessiner pareil.
            Out.Log($"planche : {DiffPixels(surface, info, canvas, () => BankOverviewPaint.Paint(canvas, info, SceneOf(texCards, 0, 0), face), () => BankOverviewPaint.Paint(canvas, info, SceneOf(sheetCards, 0, 0), face))} pixels differents de la vue normale");
            foreach (var x in texIcons) x?.Dispose();
        }

        report["gc_heap_mb"] = Mb(GC.GetTotalMemory(false));
        report["process_mb"] = Mb(Out.ProcessMemory());
        report["total_ms"] = Out.UptimeMs() - t0;
        File.WriteAllText("skia.json", JsonSerializer.Serialize(report, new JsonSerializerOptions { WriteIndented = true }));
        Out.Log($"memoire : GC {report["gc_heap_mb"]} Mo, processus {report["process_mb"]} Mo ; rapport dans skia.json, image dans frame.png");
        bool ok = stat.Fps >= 30 && anim.Fps >= 20;
        string gate = gr == null ? "U1" : "U2";
        Out.Log(ok ? $"{gate}: OK" : $"{gate}: LENT (statique {stat.Fps:F1} i/s, defilement {anim.Fps:F1} i/s ; reperes 30 et 20)");
        surface.Dispose();
        rt?.Dispose();
        gr?.Dispose();
        return 0;
    }

    record struct Result(double Fps, double Paint, double Present);

    // U2 : découpe de l'affichage au GPU, flush (préparation des commandes par Ganesh,
    // côté CPU) et attente du GPU (submit synchrone).
    static double s_flushMs, s_submitMs;
    static bool s_gpu;

    static Result Frames(string name, int maxFrames, double maxMs, Action<int> paint, Func<double> present)
    {
        if (s_gpu) Native.GpuStats(0); // remise à zéro (logue ce qui précède : préparation, première image)
        var total = Stopwatch.StartNew();
        var sw = new Stopwatch();
        double paintMs = 0, presentMs = 0, worst = 0;
        int n = 0, frozen = 0;
        while (n < maxFrames && total.Elapsed.TotalMilliseconds < maxMs)
        {
            sw.Restart();
            paint(n);
            double p = sw.Elapsed.TotalMilliseconds, d = present();
            paintMs += p;
            presentMs += d;
            worst = Math.Max(worst, p + d);
            if (p + d > 200) frozen++;
            n++;
        }
        double fps = n * 1000.0 / total.Elapsed.TotalMilliseconds;
        if (s_flushMs + s_submitMs > 0)
        {
            Out.Log($"  {name} : flush {s_flushMs / n:F1} ms, attente du GPU {s_submitMs / n:F1} ms par image");
            Native.GpuStats(n);
        }
        s_flushMs = s_submitMs = 0;
        Out.Log($"  {name} : cache de glyphes CPU {SKGraphics.GetFontCacheUsed() / 1024} Ko sur {SKGraphics.GetFontCacheLimit() / 1024} Ko, {SKGraphics.GetFontCacheCountUsed()} entrees");
        Out.Log($"{name} : {n} images en {total.Elapsed.TotalMilliseconds:F0} ms, {fps:F1} i/s (peinture {paintMs / n:F1} ms, affichage {presentMs / n:F1} ms par image ; pire image {worst:F0} ms, {frozen} de plus de 200 ms)");
        return new Result(fps, paintMs / n, presentMs / n);
    }

    /// <summary>Peint les deux versions d'une image et compte les pixels différents ; -1 si la relecture échoue.</summary>
    static int DiffPixels(SKSurface surface, SKImageInfo info, SKCanvas canvas, Action a, Action b)
    {
        byte[]? Grab(Action paint)
        {
            canvas.Clear(SKColors.Black);
            paint();
            using var frame = new SKBitmap(info);
            return surface.ReadPixels(info, frame.GetPixels(), frame.RowBytes, 0, 0) ? frame.GetPixelSpan().ToArray() : null;
        }
        if (Grab(a) is not { } x || Grab(b) is not { } y) return -1;
        int n = 0;
        for (int i = 0; i < x.Length; i += 4)
            if (x[i] != y[i] || x[i + 1] != y[i + 1] || x[i + 2] != y[i + 2]) n++;
        return n;
    }

    static double Present(SKPixmap pixmap) =>
        Out.OnMono ? Native.Present(pixmap.GetPixels(), pixmap.Width, pixmap.Height, pixmap.RowBytes) : 0;

    static long Mb(long bytes) => bytes < 0 ? -1 : bytes / 1024 / 1024;
}
