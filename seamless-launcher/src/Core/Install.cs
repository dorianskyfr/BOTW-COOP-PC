using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Threading;

namespace SeamlessLauncher;

/// <summary>Une installation de Savage Wind, et le dossier du mod à l'intérieur. Rien d'autre n'y est modifié.</summary>
public sealed class GameInstall
{
    public readonly string Dir;
    public GameInstall(string dir) => Dir = Path.GetFullPath(dir);

    /// <summary>Dossier à part : un éventuel « Co-op » d'origine reste intact, avec ses sauvegardes.</summary>
    public string ModDir => Path.Combine(Dir, AppPaths.ModFolder);
    public string PlayDir => Path.Combine(ModDir, "play");
    public string SaveDir => Path.Combine(PlayDir, "save");

    /// <summary>Vrai si la dernière préparation a mis des mods dans le jeu (empreinte écrite par build_overlay.py).</summary>
    public bool ModsActive
    {
        get
        {
            try
            {
                var f = Path.Combine(ModDir, "local", "overlay", "coop_mods_stamp.txt");
                return File.Exists(f) && File.ReadAllText(f).Trim() is var s && s != "" && s != "none";
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { return false; }
        }
    }
    public string GameExe => Path.Combine(ModDir, "savagewind.exe");
    public string PrepareExe => Path.Combine(ModDir, "Savage Wind Co-op.exe");
    public string Extracted => Path.Combine(Dir, "extracted");
    public string LegacySave => Path.Combine(Dir, "Co-op", "play", "save");

    static readonly string[] Dlls =
    {
        "SDL3.dll", "avcodec-63.dll", "avformat-63.dll", "avutil-61.dll", "swscale-10.dll", "libgcc_s_seh-1.dll",
        "libstdc++-6.dll", "libwinpthread-1.dll", "libshaderc_shared.dll", "libiconv-2.dll",
    };

    public static bool LooksLike(string dir)
    {
        try { return !string.IsNullOrEmpty(dir) && File.Exists(Path.Combine(dir, "savagewind.exe")) && File.Exists(Path.Combine(dir, "SDL3.dll")); }
        catch (ArgumentException) { return false; }
    }

    public List<string> MissingDlls() => Dlls.Where(d => !File.Exists(Path.Combine(Dir, d))).ToList();
    public bool HasGameFiles => File.Exists(Path.Combine(Extracted, "romfs", "Pack", "TitleBG.pack")) && File.Exists(Path.Combine(Extracted, "swgame.dll"));
    /// <summary>Le mode Expert vient avec les deux DLC : le jeu n'active leur contenu que si les deux sont là.</summary>
    public bool HasDlc => new[] { "aoc1", "aoc2" }.All(d => Directory.Exists(Path.Combine(Extracted, d)) && Directory.EnumerateFileSystemEntries(Path.Combine(Extracted, d)).Any());
    public bool ModInstalled => File.Exists(GameExe) && File.Exists(PrepareExe);

    static string[] Tokens(string file) => File.Exists(file) ? File.ReadAllText(file).Split((char[])null, StringSplitOptions.RemoveEmptyEntries) : new string[0];

    /// <summary>Identifiant de la bibliothèque du jeu, écrit par Savage Wind ; vide pour les très anciennes versions.</summary>
    public string GameLibId => Tokens(Path.Combine(Extracted, "swgame.dll.id")).FirstOrDefault() ?? "";

    /// <summary>null si compatible, sinon l'explication.</summary>
    public string Incompatibility(IEnumerable<string> accepted)
    {
        var have = GameLibId;
        var list = accepted.ToList();
        if (have == "" || list.Count == 0 || list.Any(a => string.Equals(a, have, StringComparison.OrdinalIgnoreCase))) return null;
        return $"Votre version de Savage Wind n'est pas compatible (bibliothèque {have} ; le mod attend {string.Join(" ou ", list)}). "
            + "Mettez Savage Wind à jour, démarrez-le une fois, puis réessayez.";
    }

    public IEnumerable<string> InstalledAccepted() => Tokens(Path.Combine(ModDir, "gamelib.id")).Concat(Tokens(Path.Combine(ModDir, "gamelib-compat.id")));

    /// <summary>Ce qui empêche d'installer ou de jouer, en clair ; null si tout est là.</summary>
    public string Problem()
    {
        if (!LooksLike(Dir)) return "Ce dossier ne contient pas Savage Wind (savagewind.exe).";
        var missing = MissingDlls();
        if (missing.Count > 0) return "Savage Wind est incomplet : il manque " + string.Join(", ", missing) + ". Réinstallez-le depuis son archive d'origine.";
        if (!HasGameFiles) return "Savage Wind n'a pas encore vos fichiers du jeu. Ouvrez-le une fois : il vous demandera votre propre copie de Breath of the Wild (1.9.0) et préparera ses fichiers.";
        return null;
    }

    public static bool IgnoreRunning;  // (essais automatiques, sur de faux jeux)
    internal static Func<bool> RunningProbe = null;  // (essais : un jeu « ouvert » sans en lancer un)
    public const string AlreadyOpen = "Le jeu est déjà ouvert. Sauvegardez dans le jeu, fermez-le, puis recommencez. Rien n'a été changé.";
    const string FileBusy = "Un fichier est utilisé par un autre programme (antivirus, synchronisation de fichiers…). Fermez-le, puis recommencez.";

    public static void RequireClosed()
    {
        if (GameRunning()) throw new UserError(AlreadyOpen);
    }

    /// <summary>
    /// L'erreur brute de Windows « fichier utilisé par un autre processus » (ou un accès refusé pendant que le jeu tourne),
    /// dite en clair ; null pour toute autre erreur. Le jeu n'est jamais arrêté par le lanceur.
    /// </summary>
    public static string Explain(Exception e)
    {
        for (; e != null; e = e.InnerException)
        {
            if (e is UserError) return null;
            bool busy = e is IOException && (e.HResult & 0xFFFF) is 32 or 33;  // (partage ou verrou refusé)
            if (busy || e is UnauthorizedAccessException) return GameRunning() ? AlreadyOpen : busy ? FileBusy : null;
        }
        return null;
    }

    public static bool GameRunning()
    {
        if (RunningProbe != null) return RunningProbe();
        if (IgnoreRunning) return false;
        var all = Process.GetProcessesByName("savagewind");
        foreach (var p in all) p.Dispose();
        return all.Length > 0;
    }

    /// <summary>Cherche dans les endroits habituels, deux niveaux au plus ; jamais dans tout le disque.</summary>
    public static List<string> Find(CancellationToken stop)
    {
        var found = new List<string>();
        void Add(string d) { if (LooksLike(d) && !found.Any(f => Files.Same(f, d))) found.Add(Path.GetFullPath(d)); }
        for (var d = new DirectoryInfo(AppPaths.ExeDir); d != null; d = d.Parent) Add(d.FullName);
        var roots = new List<string>
        {
            Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments),
            Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Downloads"),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs"),
        };
        foreach (var drive in DriveInfo.GetDrives().Where(d => d.DriveType == DriveType.Fixed && d.IsReady))
            roots.AddRange(new[] { "", "Games", "Jeux" }.Select(n => Path.Combine(drive.RootDirectory.FullName, n)));
        foreach (var r in roots) Scan(r, 2);
        return found;

        void Scan(string dir, int depth)
        {
            if (stop.IsCancellationRequested) return;
            Add(dir);
            if (depth == 0) return;
            string[] subs;
            try { subs = Directory.GetDirectories(dir); }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { return; }
            foreach (var s in subs)
            {
                try { if ((File.GetAttributes(s) & (FileAttributes.ReparsePoint | FileAttributes.System)) != 0) continue; }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { continue; }
                Scan(s, depth - 1);
            }
        }
    }
}

/// <summary>
/// Installe, répare et retire le mod. Tout est vérifié et décompressé à côté, puis échangé ; chaque remplacement est
/// noté dans un journal : une panne au milieu est annulée au prochain démarrage. « local » et « play* » ne sont jamais touchés.
/// </summary>
public static class Installer
{
    public const string ListFile = "seamless-files.txt";
    const string Staging = ".install-new", Backup = ".install-old", Journal = ".install-journal";

    static bool IsProtected(string name) => name.Equals("local", StringComparison.OrdinalIgnoreCase)
        || name.Equals("play", StringComparison.OrdinalIgnoreCase) || name.StartsWith("play-", StringComparison.OrdinalIgnoreCase)
        || name == Staging || name == Backup || name == Journal;

    public static void Install(GameInstall game, string zip, ReleaseInfo release, Action<int, string> progress, CancellationToken stop)
    {
        RequireClosed();
        var problem = game.Problem() ?? game.Incompatibility(release.GameLib);
        if (problem != null) throw new UserError(problem);
        progress(2, "Vérification de l'archive");
        if (new FileInfo(zip).Length != release.Mod.Size || Files.Sha256(zip) != release.Mod.Sha256)
            throw new UserError("L'archive du mod est abîmée ou modifiée (somme SHA-256 différente). Rien n'a été changé.");
        var mod = game.ModDir;
        try
        {
            Recover(game);
            Directory.CreateDirectory(mod);
            CheckSpace(mod, release.Mod.Size * 5);
            var staging = Path.Combine(mod, Staging);
            Files.DeleteTree(staging);
            Extract(zip, staging, (p) => progress(5 + p * 65 / 100, "Décompression"), stop);
            VerifyInner(staging);
            foreach (var need in new[] { "savagewind.exe", "Savage Wind Co-op.exe", "build_overlay.py", "gamelib.id", "manifest.json", "py\\python.exe" })
                if (!File.Exists(Path.Combine(staging, need))) throw new UserError("L'archive du mod est incomplète (" + need + "). Rien n'a été changé.");
            progress(75, "Liste de contrôle");
            WriteList(staging, release.Version);
            stop.ThrowIfCancellationRequested();
            RequireClosed();
            progress(90, "Mise en place");
            Swap(mod);
            progress(100, "Mod installé");
        }
        catch (UnauthorizedAccessException e)
        {
            throw new UserError($"Windows refuse l'écriture dans « {mod} ». Déplacez Savage Wind dans un dossier à vous (Documents, par exemple) ou corrigez les droits de ce dossier.", e);
        }
        finally
        {
            try { Files.DeleteTree(Path.Combine(mod, Staging)); } catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { }
        }
        Log.Write($"mod {release.Version} installé");
    }

    static void RequireClosed()
    {
        if (GameInstall.GameRunning()) throw new UserError("Le jeu est ouvert. Fermez-le avant d'installer, de mettre à jour ou de réparer.");
    }

    static void CheckSpace(string dir, long need)
    {
        var root = Path.GetPathRoot(Path.GetFullPath(dir));
        if (root.StartsWith(@"\\", StringComparison.Ordinal)) return;
        var free = new DriveInfo(root).AvailableFreeSpace;
        if (free < need) throw new UserError($"Espace disque insuffisant sur {root} : {Files.Size(free)} libres, {Files.Size(need)} nécessaires.");
    }

    /// <summary>L'archive a un seul dossier racine « Co-op ». Aucun chemin ne peut en sortir.</summary>
    internal static void Extract(string zip, string to, Action<int> progress, CancellationToken stop)
    {
        Directory.CreateDirectory(to);
        using var a = OpenZip(zip);
        long total = Math.Max(1, a.Entries.Sum(e => e.Length)), done = 0;
        if (total > 2L << 30) throw new UserError("Archive anormalement grande : installation refusée.");
        foreach (var e in a.Entries)
        {
            stop.ThrowIfCancellationRequested();
            var name = e.FullName.Replace('/', '\\');
            int cut = name.IndexOf('\\');
            if (cut < 0) throw new UserError("Archive du mod inattendue. Rien n'a été changé.");
            name = name.Substring(cut + 1);
            if (name == "") continue;
            var path = SafeJoin(to, name);
            if (name.EndsWith("\\", StringComparison.Ordinal)) { Directory.CreateDirectory(path); continue; }
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            using (var src = e.Open())
            using (var dst = new FileStream(path, FileMode.CreateNew))
                src.CopyTo(dst, 1 << 18);
            done += e.Length;
            progress((int)(done * 100 / total));
        }
    }

    public static ZipArchive OpenZip(string path)
    {
        try { return ZipFile.OpenRead(path); }
        catch (InvalidDataException e) { throw new UserError("Archive illisible : " + Path.GetFileName(path), e); }
    }

    public static string SafeJoin(string root, string name)
    {
        if (name.IndexOf(':') >= 0 || name.StartsWith("\\", StringComparison.Ordinal) || name.Split('\\').Any(p => p == ".."))
            throw new UserError("Archive refusée : elle contient un chemin interdit.");
        var full = Path.GetFullPath(Path.Combine(root, name));
        Files.Relative(root, name.EndsWith("\\", StringComparison.Ordinal) ? full.TrimEnd('\\') : full);
        return full;
    }

    static void VerifyInner(string dir)
    {
        var file = Path.Combine(dir, "manifest.json");
        if (!File.Exists(file)) return;
        var files = (Json.Parse(File.ReadAllText(file)) as Dictionary<string, object>).Obj("files");
        foreach (var kv in files ?? new Dictionary<string, object>())
        {
            var p = SafeJoin(dir, kv.Key);
            if (!File.Exists(p) || !string.Equals(Files.Sha256(p), kv.Value as string, StringComparison.OrdinalIgnoreCase))
                throw new UserError("Fichier abîmé dans l'archive : " + kv.Key + ". Rien n'a été changé.");
        }
    }

    static void WriteList(string dir, string version)
    {
        var lines = new List<string> { "version " + version };
        foreach (var f in Directory.GetFiles(dir, "*", SearchOption.AllDirectories).OrderBy(x => x, StringComparer.OrdinalIgnoreCase))
        {
            var rel = Files.Relative(dir, f);
            if (!IsProtected(rel.Split('\\')[0])) lines.Add(Files.Sha256(f) + " " + rel);
        }
        File.WriteAllLines(Path.Combine(dir, ListFile), lines, Files.Utf8);
    }

    static void Swap(string mod)
    {
        string staging = Path.Combine(mod, Staging), backup = Path.Combine(mod, Backup), journal = Path.Combine(mod, Journal);
        Files.DeleteTree(backup);
        Directory.CreateDirectory(backup);
        var names = Directory.GetFileSystemEntries(staging).Select(Path.GetFileName).Where(n => !IsProtected(n)).ToList();
        // Le journal est écrit en entier avant le premier déplacement : « o » = il y avait un ancien, « n » = nouveau.
        Files.WriteAtomic(journal, string.Join("\n", names.Select(n => (Exists(Path.Combine(mod, n)) ? "o " : "n ") + n)) + "\nfin\n");
        try
        {
            foreach (var n in names)
            {
                var live = Path.Combine(mod, n);
                if (Exists(live)) Move(live, Path.Combine(backup, n));
                Move(Path.Combine(staging, n), live);
            }
            File.Delete(journal);
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
        {
            Undo(mod);
            throw new UserError("Un fichier du mod est utilisé par un autre programme. L'ancienne version a été remise en place.", e);
        }
        try { Files.DeleteTree(backup); } catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { Log.Write("ancienne version à nettoyer plus tard"); }
    }

    static bool Exists(string p) => File.Exists(p) || Directory.Exists(p);
    // Un antivirus qui lit un fichier tout juste écrit le tient une seconde ou deux : ce n'est pas un refus.
    static void Move(string a, string b)
    {
        for (int left = 8; ; left--)
            try { if (Directory.Exists(a)) Directory.Move(a, b); else File.Move(a, b); return; }
            catch (Exception e) when (left > 0 && (e is IOException || e is UnauthorizedAccessException) && Exists(a) && !Exists(b)) { System.Threading.Thread.Sleep(250); }
    }
    static void Delete(string p) { if (Directory.Exists(p)) Files.DeleteTree(p); else if (File.Exists(p)) File.Delete(p); }

    /// <summary>Annule un échange interrompu. Sans danger si on l'appelle deux fois.</summary>
    static void Undo(string mod)
    {
        var journal = Path.Combine(mod, Journal);
        if (!File.Exists(journal)) return;
        foreach (var line in File.ReadAllLines(journal))
        {
            if (line.Length < 3 || line == "fin") continue;
            var name = line.Substring(2);
            string live = Path.Combine(mod, name), old = Path.Combine(mod, Backup, name);
            if (line[0] == 'o')
            {
                if (!Exists(old)) continue;  // (pas encore déplacé, ou déjà remis)
                Delete(live);
                Move(old, live);
            }
            else Delete(live);
        }
        File.Delete(journal);
    }

    /// <summary>À appeler au démarrage : vrai si une installation interrompue vient d'être annulée.</summary>
    public static bool Recover(GameInstall game)
    {
        if (!File.Exists(Path.Combine(game.ModDir, Journal))) return false;
        if (GameInstall.GameRunning()) return false;
        Undo(game.ModDir);
        Files.DeleteTree(Path.Combine(game.ModDir, Staging));
        Files.DeleteTree(Path.Combine(game.ModDir, Backup));
        Log.Write("une installation interrompue a été annulée : ancienne version remise en place");
        return true;
    }

    public static string InstalledVersion(GameInstall game)
    {
        var list = Path.Combine(game.ModDir, ListFile);
        if (!game.ModInstalled || !File.Exists(list)) return "";
        var first = File.ReadLines(list).FirstOrDefault() ?? "";
        return first.StartsWith("version ", StringComparison.Ordinal) ? first.Substring(8).Trim() : "";
    }

    /// <summary>Relit tous les fichiers du mod ; renvoie ceux qui manquent ou ont changé.</summary>
    public static List<string> Verify(GameInstall game, Action<int, string> progress, CancellationToken stop)
    {
        var bad = new List<string>();
        var list = Path.Combine(game.ModDir, ListFile);
        if (!File.Exists(list)) { bad.Add(ListFile); return bad; }
        var lines = File.ReadAllLines(list, Files.Utf8).Skip(1).Where(l => l.Length > 65).ToArray();
        for (int i = 0; i < lines.Length; i++)
        {
            stop.ThrowIfCancellationRequested();
            var name = lines[i].Substring(65);
            var p = SafeJoin(game.ModDir, name);
            if (!File.Exists(p) || Files.Sha256(p) != lines[i].Substring(0, 64)) bad.Add(name);
            if (i % 20 == 0) progress(i * 100 / lines.Length, "Vérification des fichiers");
        }
        progress(100, "Vérification terminée");
        return bad;
    }

    /// <summary>Retire le programme du mod. Les sauvegardes co-op (play*) restent, sauf demande contraire ailleurs.</summary>
    public static void Uninstall(GameInstall game)
    {
        RequireClosed();
        foreach (var e in Directory.GetFileSystemEntries(game.ModDir))
        {
            var n = Path.GetFileName(e);
            if (n.Equals("play", StringComparison.OrdinalIgnoreCase) || n.StartsWith("play-", StringComparison.OrdinalIgnoreCase)) continue;
            Delete(e);
        }
        if (!Directory.EnumerateFileSystemEntries(game.ModDir).Any()) Directory.Delete(game.ModDir);
        Log.Write("mod retiré ; sauvegardes gardées");
    }
}

/// <summary>Sauvegardes du profil co-op : une archive par copie, dans les données du lanceur.</summary>
public static class Backups
{
    public static string Create(GameInstall game, string reason)
    {
        if (!Directory.Exists(game.SaveDir)) return null;
        GameInstall.RequireClosed();  // (le jeu écrit dans son profil : la copie serait à moitié faite)
        Directory.CreateDirectory(AppPaths.Backups);
        var name = $"{DateTime.Now:yyyy-MM-dd_HH-mm-ss-fff}_{reason}.zip";
        string path = Path.Combine(AppPaths.Backups, name), tmp = path + ".part";
        using (var z = ZipFile.Open(tmp, ZipArchiveMode.Create))
        {
            foreach (var top in new[] { "save", "seamless", "save-profiles" })
            {
                var dir = Path.Combine(game.PlayDir, top);
                if (!Directory.Exists(dir)) continue;
                foreach (var f in Directory.GetFiles(dir, "*", SearchOption.AllDirectories))
                    if (!f.EndsWith(".lock", StringComparison.OrdinalIgnoreCase)) z.CreateEntryFromFile(f, Files.Relative(game.PlayDir, f).Replace('\\', '/'), CompressionLevel.Fastest);
            }
            foreach (var f in new[] { "savagewind.ini", "save_profile.txt" })
                if (File.Exists(Path.Combine(game.PlayDir, f))) z.CreateEntryFromFile(Path.Combine(game.PlayDir, f), f);
        }
        File.Move(tmp, path);
        // Les copies automatiques sont limitées à 10 ; celles demandées par le joueur ne sont jamais effacées.
        foreach (var old in List().Where(f => !f.EndsWith("_manuelle.zip", StringComparison.Ordinal)).Skip(10)) File.Delete(old);
        Log.Write("sauvegarde du profil : " + name);
        return path;
    }

    public static List<string> List() => Directory.Exists(AppPaths.Backups)
        ? Directory.GetFiles(AppPaths.Backups, "*.zip").OrderByDescending(f => Path.GetFileName(f), StringComparer.Ordinal).ToList() : new List<string>();

    /// <summary>Le profil actuel est d'abord copié, puis remplacé ; en cas d'échec il revient à sa place.</summary>
    public static void Restore(GameInstall game, string zip)
    {
        if (GameInstall.GameRunning()) throw new UserError("Fermez le jeu avant de restaurer une sauvegarde.");
        var staging = Path.Combine(game.PlayDir, ".restore-new");
        Files.DeleteTree(staging);
        Directory.CreateDirectory(staging);
        using (var a = Installer.OpenZip(zip))
        {
            if (!a.Entries.Any(e => e.FullName.StartsWith("save/", StringComparison.Ordinal))) { Files.DeleteTree(staging); throw new UserError("Cette archive ne contient pas de sauvegarde co-op."); }
            foreach (var e in a.Entries)
            {
                var p = Installer.SafeJoin(staging, e.FullName.Replace('/', '\\'));
                if (e.FullName.EndsWith("/", StringComparison.Ordinal)) { Directory.CreateDirectory(p); continue; }
                Directory.CreateDirectory(Path.GetDirectoryName(p));
                e.ExtractToFile(p);
            }
        }
        Replace(game, staging);
        Log.Write("profil restauré : " + Path.GetFileName(zip));
    }

    /// <summary>Copie les sauvegardes d'un autre dossier « save » (l'ancien Co-op) ; la source n'est pas modifiée.</summary>
    public static void Import(GameInstall game, string saveDir)
    {
        if (GameInstall.GameRunning()) throw new UserError("Fermez le jeu avant d'importer une sauvegarde.");
        if (!Directory.Exists(saveDir) || !Directory.EnumerateFiles(saveDir, "game_data.sav", SearchOption.AllDirectories).Any())
            throw new UserError("Ce dossier ne contient pas de sauvegarde du jeu (game_data.sav).");
        var staging = Path.Combine(game.PlayDir, ".restore-new");
        Files.DeleteTree(staging);
        Files.CopyTree(saveDir, Path.Combine(staging, "save"));
        var seamless = Path.Combine(Path.GetDirectoryName(saveDir.TrimEnd('\\')), "seamless");
        if (Directory.Exists(seamless)) Files.CopyTree(seamless, Path.Combine(staging, "seamless"));
        Replace(game, staging);
        Log.Write("sauvegarde importée");
    }

    static void Replace(GameInstall game, string staging)
    {
        Create(game, "avant-restauration");
        var done = new List<string>();
        var old = Path.Combine(game.PlayDir, ".restore-old");
        Files.DeleteTree(old);
        Directory.CreateDirectory(old);
        try
        {
            foreach (var e in Directory.GetFileSystemEntries(staging))
            {
                var n = Path.GetFileName(e);
                var live = Path.Combine(game.PlayDir, n);
                if (Directory.Exists(live)) Directory.Move(live, Path.Combine(old, n));
                else if (File.Exists(live)) File.Move(live, Path.Combine(old, n));
                done.Add(n);
                if (Directory.Exists(e)) Directory.Move(e, live); else File.Move(e, live);
            }
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
        {
            foreach (var n in done)
            {
                string live = Path.Combine(game.PlayDir, n), b = Path.Combine(old, n);
                if (Directory.Exists(b)) { Files.DeleteTree(live); Directory.Move(b, live); }
                else if (File.Exists(b)) { File.Delete(live); File.Move(b, live); }
            }
            throw new UserError("La restauration a échoué ; votre profil actuel a été remis en place.", e);
        }
        finally { Files.DeleteTree(staging); }
        Files.DeleteTree(old);
    }
}
