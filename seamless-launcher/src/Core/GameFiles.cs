using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

/// <summary>Avancement détaillé de l'installation : étape, pourcentage, volume, vitesse et temps restant.</summary>
public sealed class Meter
{
    readonly Action<int, string> _out; readonly string _what; readonly long _total; readonly int _from, _to;
    readonly Stopwatch _t = Stopwatch.StartNew(); long _done, _skipped; double _last = -1;
    public Meter(Action<int, string> o, string what, long total, int from, int to) { _out = o; _what = what; _total = Math.Max(1, total); _from = from; _to = to; Show(); }
    /// <param name="already">Déjà fait lors d'une installation interrompue : ne compte pas dans la vitesse.</param>
    public void Add(long n, bool already = false)
    {
        lock (_t) Count(n, already);
    }
    void Count(long n, bool already)
    {
        _done += n;
        if (already) _skipped += n;
        if (_t.Elapsed.TotalSeconds - _last >= .3 || _done >= _total) Show();
    }
    void Show()
    {
        double s = _last = _t.Elapsed.TotalSeconds, speed = s > 1 ? (_done - _skipped) / s : 0;
        var left = speed > 0 ? TimeSpan.FromSeconds((_total - _done) / speed) : TimeSpan.Zero;
        string rest = speed <= 0 || _done >= _total ? "" : $" · {Files.Size((long)speed)}/s · reste {(left.TotalMinutes >= 1 ? (int)Math.Ceiling(left.TotalMinutes) + " min" : Math.Max(1, (int)left.TotalSeconds) + " s")}";
        _out(_from + (int)((_to - _from) * Math.Min(1.0, (double)_done / _total)), $"{_what} : {Files.Size(_done)} sur {Files.Size(_total)}{rest}");
    }
}

/// <summary>Les fichiers du jeu fournis par le joueur, reconnus et prêts à être extraits.</summary>
public sealed class GameFilesSet : IDisposable
{
    public readonly List<GamePack> Packs = new();
    public readonly List<string> Ignored = new();
    public GamePack this[PackKind k] => Packs.FirstOrDefault(p => p.Kind == k);
    // Plusieurs contenus peuvent encore lire le même fichier après le remplacement d'un doublon.
    readonly List<FileSource> _files = new();
    public void Dispose() { foreach (var file in _files) file.Dispose(); }

    internal void Add(GamePack pack)
    {
        var same = this[pack.Kind];
        if (same != null)
        {
            bool supported = pack.Kind == PackKind.Update && pack.Version == GamePack.Supported;
            if (pack.Kind == PackKind.Update && same.Version == GamePack.Supported) return;
            if (!supported && same.Version >= pack.Version) return;
            Packs.Remove(same);
        }
        Packs.Add(pack);
    }

    static readonly string[] Extensions = { ".nsp", ".xci", ".nsz", ".xcz" };

    /// <summary>Dossiers ou fichiers déposés : cherche les copies du jeu, deux niveaux au plus.</summary>
    public static List<string> Candidates(IEnumerable<string> dropped)
    {
        var o = new List<string>();
        void Dir(string d, int depth)
        {
            try
            {
                o.AddRange(Directory.GetFiles(d).Where(f => Extensions.Contains(Path.GetExtension(f).ToLowerInvariant())));
                if (depth > 0) foreach (var s in Directory.GetDirectories(d)) Dir(s, depth - 1);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { }
        }
        foreach (var p in dropped) if (Directory.Exists(p)) Dir(p, 2); else if (File.Exists(p)) o.Add(Path.GetFullPath(p));
        return o.Distinct(StringComparer.OrdinalIgnoreCase).ToList();
    }

    public static GameFilesSet Open(IEnumerable<string> files, ConsoleKeys keys)
    {
        var o = new GameFilesSet();
        foreach (var f in files.Distinct(StringComparer.OrdinalIgnoreCase))
        {
            try
            {
                if (Path.GetExtension(f).ToLowerInvariant() is ".nsz" or ".xcz")
                    throw new UserError($"« {Path.GetFileName(f)} » est compressé. Décompressez-le en NSP d'abord.");
                var file = new FileSource(f);
                try { GamePack.ReadAll(f, file, keys, o); }
                finally
                {
                    if (o.Packs.Any(p => p.FilePath == f)) o._files.Add(file);
                    else file.Dispose();
                }
            }
            catch (UserError e) { o.Ignored.Add(e.Message); }
            catch (Exception e) { o.Ignored.Add($"« {Path.GetFileName(f)} » est illisible : {e.Message}"); }
        }
        return o;
    }

    /// <summary>null si l'installation peut commencer, sinon ce qui manque.</summary>
    public string Problem()
    {
        var why = Ignored.Count > 0 ? "\n\n" + string.Join("\n", Ignored.Take(6)) : "";
        if (this[PackKind.Base] == null) return "Il manque le jeu de base (Breath of the Wild, NSP ou XCI)." + why;
        var u = this[PackKind.Update];
        if (u == null) return "Il manque la mise à jour 1.9.0 du jeu (NSP)." + why;
        if (u.Version != GamePack.Supported) return $"La mise à jour fournie ({u.VersionName}) n'est pas prise en charge : il faut la 1.9.0.";
        if (!u.Main.IsPatch) return "Le fichier de mise à jour est inattendu : utilisez la mise à jour 1.9.0 d'origine.";
        return null;
    }

    public string Warning() => (this[PackKind.Dlc1] == null) == (this[PackKind.Dlc2] == null) ? null : "Un seul des deux DLC est fourni : le jeu n'active leur contenu que si les deux sont présents.";

    public long Bytes => Packs.GroupBy(p => p.FilePath, StringComparer.OrdinalIgnoreCase).Sum(g => g.First().ContainerSize);

    /// <summary>
    /// Écrit exefs, romfs (base et mise à jour réunies), aoc1 et aoc2. Reprend là où une installation s'est arrêtée : un
    /// fichier porte son nom définitif seulement une fois entier. Les fichiers du joueur ne sont que lus.
    /// </summary>
    /// <returns>Les musiques ou vidéos abîmées dans la copie du joueur ; tout autre défaut est refusé.</returns>
    public List<string> Extract(string to, Action<int, string> progress, int from, int until, CancellationToken stop)
    {
        var problem = Problem();
        if (problem != null) throw new UserError(problem);
        var work = new List<(string Path, Source Data, int Group)>();
        int group = 0;
        void Add(string dir, List<Entry> all) { foreach (var e in all) work.Add((Installer.SafeJoin(Path.Combine(to, dir), e.Name.Replace('/', '\\')), e.Data, group)); group++; }
        progress(from, "Lecture du contenu du jeu");
        Add("exefs", this[PackKind.Update].Main.Inside());
        Add("romfs", this[PackKind.Update].Main.RomFs(this[PackKind.Base].Main));
        if (this[PackKind.Dlc1] is { } a) Add("aoc1", a.Main.RomFs());
        if (this[PackKind.Dlc2] is { } b) Add("aoc2", b.Main.RomFs());
        work = work.OrderBy(w => w.Group).ThenBy(w => w.Data.Order).ToList();  // (dans l'ordre du fichier : chaque bloc n'est lu et vérifié qu'une fois)
        var meter = new Meter(progress, "Préparation des fichiers du jeu", work.Sum(w => w.Data.Length), from, until);
        var buf = new byte[Small];
        foreach (var dir in work.Select(w => Path.GetDirectoryName(w.Path)).Distinct(StringComparer.OrdinalIgnoreCase)) Directory.CreateDirectory(dir);
        var damaged = new List<string>();
        // Un seul lecteur, dans l'ordre du disque ; plusieurs écrivains, car créer 48 000 petits fichiers est le plus long.
        using var room = new SemaphoreSlim(24);
        Exception failed = null;
        var writing = new List<Task>();
        void Check(string path, Source data)
        {
            if (!data.Damaged(0, data.Length)) return;
            var name = Files.Relative(to, path);
            damaged.Add(name);
            if (!Harmless(name)) throw new UserError($"Votre copie du jeu est abîmée : « {name} » ne correspond pas à l'original, et le jeu en a besoin. Refaites la copie depuis votre console.");
        }
        try
        {
            foreach (var (path, data, _) in work)
            {
                stop.ThrowIfCancellationRequested();
                if (failed != null) break;
                var have = new FileInfo(path);
                if (have.Exists && have.Length == data.Length) { meter.Add(data.Length, true); continue; }
                if (data.Length <= Small)
                {
                    var small = new byte[data.Length];
                    data.Read(0, small, 0, small.Length);
                    Check(path, data);
                    room.Wait(stop);
                    writing.RemoveAll(t => t.IsCompleted);
                    writing.Add(Task.Run(() =>
                    {
                        try { File.WriteAllBytes(path, small); meter.Add(small.Length); }
                        catch (Exception e) { failed = e; }
                        finally { room.Release(); }
                    }));
                    continue;
                }
                var part = path + ".part";
                using (var f = new FileStream(part, FileMode.Create, FileAccess.Write, FileShare.None, 4096))
                    for (long at = 0; at < data.Length;)
                    {
                        stop.ThrowIfCancellationRequested();
                        int n = (int)Math.Min(buf.Length, data.Length - at);
                        data.Read(at, buf, 0, n);
                        f.Write(buf, 0, n);
                        at += n; meter.Add(n);
                    }
                Check(path, data);
                if (have.Exists) File.Delete(path);
                File.Move(part, path);
            }
        }
        finally { Task.WaitAll(writing.ToArray()); }
        if (failed != null) throw failed is IOException ? new UserError("Écriture impossible : " + failed.Message, failed) : failed;
        return damaged;
    }

    const int Small = 4 << 20;

    /// <summary>Musiques et cinématiques : un défaut s'entend ou se voit un instant, sans danger pour la partie.</summary>
    static bool Harmless(string name) => name.StartsWith(@"romfs\Movie\", StringComparison.OrdinalIgnoreCase) || name.StartsWith(@"romfs\Sound\Resource\Stream\", StringComparison.OrdinalIgnoreCase)
        || name.StartsWith(@"aoc1\Movie\", StringComparison.OrdinalIgnoreCase) || name.StartsWith(@"aoc1\Sound\Resource\Stream\", StringComparison.OrdinalIgnoreCase);
}
