using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

/// <summary>
/// Le moteur Savage Wind dont le mod a besoin : une version précise, prise chez son auteur, jamais redistribuée par nous.
/// Une autre version crée une autre bibliothèque du jeu, que le mod refuse ; on ne propose donc que celle qui est essayée.
/// </summary>
public static class SavageWind
{
    public const string Version = "0.7.2-beta.1";
    public static readonly ReleaseAsset Asset = new() { Name = "SavageWind-0.7.2-beta.1-windows.zip", Size = 131291711, Sha256 = "df66d68b10c3732bfeb4ad87ca6f04315300acba776fd9f36d7d1bc61c606073" };
    public const string Base = "https://github.com/Revivedx/SavageWindRecomp/releases/download/v0.7.2-beta.1/";
    /// <summary>Début du SHA-256 de savagewind.exe dans cette archive : le moteur en place est-il le bon ?</summary>
    public const string ExeSha256 = "1c19b18c";
    public static readonly string[] GameLibs = { "2d9ceb7fd82e381e", "d1e240a454f570cd" };
}

/// <summary>Arrête aussi tous les programmes lancés par celui qu'on arrête (compilateur du jeu).</summary>
sealed class ProcessGroup : IDisposable
{
    IntPtr _job = CreateJobObject(IntPtr.Zero, null);
    public ProcessGroup()
    {
        var info = new byte[144];                        // (JOBOBJECT_EXTENDED_LIMIT_INFORMATION, 64 bits)
        BitConverter.GetBytes(0x2000).CopyTo(info, 16);  // (JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE)
        SetInformationJobObject(_job, 9, info, info.Length);
    }
    public void Add(Process p) => AssignProcessToJobObject(_job, p.Handle);
    public void Dispose() { if (_job != IntPtr.Zero) CloseHandle(_job); _job = IntPtr.Zero; }
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr CreateJobObject(IntPtr sa, string name);
    [DllImport("kernel32.dll")] static extern bool SetInformationJobObject(IntPtr job, int cls, byte[] info, int size);
    [DllImport("kernel32.dll")] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
}

/// <summary>
/// Installation complète à partir des fichiers du joueur : moteur, fichiers du jeu, code du jeu, mod, première préparation.
/// Chaque étape vérifie d'abord si elle est déjà faite : relancer après une coupure reprend là où elle s'est arrêtée.
/// </summary>
public sealed class GameSetup
{
    public readonly string Dir;
    readonly Engine _e;
    public string[] Sources = new string[0];    // NSP, XCI ou dossiers du joueur (jamais modifiés)
    public string Keys = "";                    // son prod.keys (lu sur ce PC, jamais copié)

    const string Marker = "installe-par-seamless-coop.txt";
    const long GameBytes = 15_200_000_000, BuildBytes = 5L << 30, EngineBytes = 900L << 20;

    public GameSetup(Engine e, string dir) { _e = e; Dir = Path.GetFullPath(dir); }
    GameInstall Game => new(Dir);
    string Extracted => Path.Combine(Dir, "extracted");
    string DamagedList => Path.Combine(Dir, "fichiers-abimes.txt");
    /// <summary>Le dossier du moteur a été créé par ce lanceur : il peut le mettre à niveau.</summary>
    public static bool Ours(string dir) => File.Exists(Path.Combine(dir, Marker));

    // ---- mise à niveau du moteur d'un jeu déjà installé

    const string OldLib = ".jeu-ancien";
    static readonly string[] Lib = { "swgame.dll", "swgame.dll.id" };

    /// <summary>
    /// Passe un jeu installé au moteur attendu, sans redemander les fichiers du joueur. « allowed » : il a accepté, dans la
    /// fenêtre, que son propre Savage Wind soit mis à niveau. Arrêtée en route, la mise à niveau reprend au prochain essai ;
    /// la bibliothèque du jeu en place reste utilisable jusqu'au bout.
    /// </summary>
    public async Task UpgradeAsync(bool allowed, Action<int, string> progress, CancellationToken stop)
    {
        if (GameInstall.GameRunning()) throw new UserError("Le jeu est ouvert. Fermez-le avant de mettre à jour.");
        if (!allowed && !Ours(Dir)) throw new UserError("Ce Savage Wind n'a pas été installé par ce lanceur : ouvrez « Mises à jour » pour accepter sa mise à niveau.");
        if (!EngineOk() || !SavageWind.GameLibs.Contains(Game.GameLibId))
        {
            long free = Free(Dir), need = BuildBytes + EngineBytes;
            if (free < need) throw new UserError($"Il manque de la place sur {Path.GetPathRoot(Dir)} : {Files.Size(free)} libres, {Files.Size(need)} nécessaires.");
        }
        await EngineAsync((p, t) => progress(p, t), stop, allowed).ConfigureAwait(false);
        if (SavageWind.GameLibs.Contains(Game.GameLibId)) return;
        var kept = Path.Combine(Dir, OldLib);
        Directory.CreateDirectory(kept);
        foreach (var f in Lib) if (File.Exists(Path.Combine(Extracted, f))) File.Copy(Path.Combine(Extracted, f), Path.Combine(kept, f), true);
        try { await BuildAsync("--build-game-code", (p, t) => progress(8 + (p - 55) * 92 / 33, t), stop).ConfigureAwait(false); }
        finally { RecoverLib(Dir); }
        Files.DeleteTree(kept);
        Log.Write("moteur mis à niveau : Savage Wind " + SavageWind.Version);
    }

    /// <summary>Une mise à niveau coupée au mauvais moment : l'ancienne bibliothèque du jeu est remise si elle manque.</summary>
    public static void RecoverLib(string dir)
    {
        if (GameInstall.GameRunning()) return;  // (le jeu tient sa bibliothèque : au prochain démarrage)
        var kept = Path.Combine(dir, OldLib);
        if (!File.Exists(Path.Combine(kept, Lib[0])) || File.Exists(Path.Combine(dir, "extracted", Lib[0])) && File.Exists(Path.Combine(dir, "extracted", Lib[1]))) return;
        foreach (var f in Lib) if (File.Exists(Path.Combine(kept, f))) File.Copy(Path.Combine(kept, f), Path.Combine(dir, "extracted", f), true);
        Log.Write("mise à niveau du moteur interrompue : l'ancienne bibliothèque du jeu est remise");
    }

    /// <summary>Après l'installation : les défauts sans gravité trouvés dans la copie du joueur ; null s'il n'y en a pas.</summary>
    public string Warning()
    {
        if (!File.Exists(DamagedList)) return null;
        var l = File.ReadAllLines(DamagedList).Distinct().ToList();
        return $"Votre copie du jeu a {(l.Count == 1 ? "un petit défaut" : l.Count + " petits défauts")}, sans danger pour la partie : un son ou une image peut sauter. Pour le corriger, refaites la copie depuis votre console.\n\n" + string.Join("\n", l.Take(8).Select(Path.GetFileName));
    }
    static string StateFile => Path.Combine(AppPaths.Data, "installation.ini");

    /// <summary>Une installation commencée et pas finie : ses choix, pour la reprendre sans tout redemander.</summary>
    public static (string Dir, string[] Sources, string Keys)? Unfinished()
    {
        var s = IniFile.Load(StateFile);
        if (string.IsNullOrEmpty(s["dossier"])) return null;
        return (s["dossier"], (s["fichiers"] ?? "").Split(new[] { '|' }, StringSplitOptions.RemoveEmptyEntries), s["cles"] ?? "");
    }

    public static long Needed(long gameBytes) => (gameBytes > 0 ? gameBytes : GameBytes) + BuildBytes + EngineBytes;

    /// <summary>Le disque de données du lanceur s'il a la place, sinon celui qui en a le plus.</summary>
    public static string DefaultDir()
    {
        var home = Path.Combine(AppPaths.Data, "jeu", "Savage Wind");
        try
        {
            if (Free(home) > Needed(0) + (10L << 30)) return home;
            var best = DriveInfo.GetDrives().Where(d => d.DriveType == DriveType.Fixed && d.IsReady && d.DriveFormat == "NTFS").OrderByDescending(d => d.AvailableFreeSpace).FirstOrDefault();
            if (best != null && best.AvailableFreeSpace > Free(home)) return Path.Combine(best.RootDirectory.FullName, "Jeux", "BOTW Seamless Coop", "Savage Wind");
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is ArgumentException) { }
        return home;
    }

    static long Free(string dir)
    {
        var root = Path.GetPathRoot(Path.GetFullPath(dir));
        return root.StartsWith(@"\\", StringComparison.Ordinal) ? long.MaxValue : new DriveInfo(root).AvailableFreeSpace;
    }

    /// <summary>Ce qui empêche d'installer sur ce PC ou dans ce dossier ; null si tout va bien.</summary>
    public string Obstacle(long gameBytes)
    {
        if (!Environment.Is64BitOperatingSystem) return "Il faut un Windows 64 bits.";
        if (!File.Exists(Path.Combine(Environment.SystemDirectory, "vulkan-1.dll")))
            return "Vulkan est absent de ce PC. Installez le dernier pilote de votre carte graphique (NVIDIA, AMD ou Intel), puis réessayez.";
        try
        {
            var root = Path.GetPathRoot(Dir);
            if (root.StartsWith(@"\\", StringComparison.Ordinal)) return "Choisissez un dossier sur un disque de ce PC, pas sur le réseau.";
            if (!new DriveInfo(root).IsReady) return "Ce disque n'est pas prêt : " + root;
            bool ours = File.Exists(Path.Combine(Dir, Marker)), exists = Directory.Exists(Dir);
            if (exists && !ours && !GameInstall.LooksLike(Dir) && Directory.EnumerateFileSystemEntries(Dir).Any())
                return "Ce dossier contient déjà autre chose. Choisissez un dossier vide ou nouveau.";
            long have = Directory.Exists(Extracted) ? new DirectoryInfo(Extracted).EnumerateFiles("*", SearchOption.AllDirectories).Sum(f => f.Length) : 0;
            long need = Math.Max(0, gameBytes - have) + BuildBytes + (ours && GameInstall.LooksLike(Dir) ? 0 : EngineBytes), free = Free(Dir);
            if (free < need) return $"Il manque de la place sur {root} : {Files.Size(free)} libres, {Files.Size(need)} nécessaires.";
            Directory.CreateDirectory(Dir);
            var probe = Path.Combine(Dir, ".essai-ecriture");
            File.WriteAllText(probe, "");
            File.Delete(probe);
            if (!exists) Directory.Delete(Dir);
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is ArgumentException) { return "Impossible d'écrire dans ce dossier : " + e.Message; }
        return null;
    }

    bool FilesReady => Game.Problem() == null && SavageWind.GameLibs.Contains(Game.GameLibId);

    public async Task RunAsync(Action<int, string> progress, CancellationToken stop)
    {
        if (GameInstall.GameRunning()) throw new UserError("Le jeu est ouvert. Fermez-le avant l'installation.");
        var clock = Stopwatch.StartNew();
        progress(0, "Vérification du PC et de vos fichiers");
        if (FilesReady) Log.Write("installation : jeu déjà préparé, réutilisé");
        else
        {
            using var set = await Task.Run(() => GameFilesSet.Open(GameFilesSet.Candidates(Sources), ConsoleKeys.Load(Keys)), stop).ConfigureAwait(false);
            var why = set.Problem() ?? await Task.Run(() => Obstacle(set.Bytes), stop).ConfigureAwait(false);
            if (why != null) throw new UserError(why);
            var state = IniFile.Load(StateFile);
            state["dossier"] = Dir; state["fichiers"] = string.Join("|", Sources); state["cles"] = Keys;
            state.Save(StateFile);
            Log.Write("installation : " + string.Join(", ", set.Packs.Select(p => p.Label)));
            await EngineAsync(progress, stop).ConfigureAwait(false);
            await Task.Run(() => FilesFrom(set, progress, stop), stop).ConfigureAwait(false);
            await BuildAsync(progress, stop).ConfigureAwait(false);
        }
        var problem = Game.Problem();
        if (problem != null) throw new UserError(problem);
        if (!Files.Same(_e.Settings.GameDir, Dir)) { _e.Settings.GameDir = Dir; _e.Settings.Save(); }
        if (_e.Installed == "") await _e.InstallAsync((p, t) => progress(88 + p * 5 / 100, t), stop).ConfigureAwait(false);
        await GameRunner.PrepareAsync(Game, (p, t) => progress(93 + p * 6 / 100, t), stop).ConfigureAwait(false);
        File.Delete(StateFile);
        Log.Write($"installation terminée en {(int)clock.Elapsed.TotalMinutes} min {clock.Elapsed.Seconds} s");
        progress(100, "Prêt à jouer");
    }

    bool EngineOk()
    {
        var exe = Path.Combine(Dir, "savagewind.exe");
        return File.Exists(exe) && Game.MissingDlls().Count == 0 && File.Exists(Path.Combine(Dir, "zig", "zig.exe")) && File.Exists(Path.Combine(Dir, "swgen", "swgen.exe"))
            && Files.Sha256(exe).StartsWith(SavageWind.ExeSha256, StringComparison.Ordinal);
    }

    async Task EngineAsync(Action<int, string> progress, CancellationToken stop, bool allowed = false)
    {
        if (EngineOk()) return;
        // Un Savage Wind installé par le joueur n'est jamais remplacé dans son dos.
        if (!allowed && File.Exists(Path.Combine(Dir, "savagewind.exe")) && !Ours(Dir))
            throw new UserError("Ce dossier contient un autre Savage Wind (version différente ou incomplète). Choisissez un dossier nouveau : le vôtre reste intact.");
        string zip;
        using (var u = new Updater(_e.TestFeed))
            zip = await u.DownloadAsync(_e.TestFeed == null ? SavageWind.Base : _e.TestFeed.TrimEnd('/') + "/engine/", SavageWind.Asset, Path.Combine(AppPaths.Data, "downloads"),
                (p, t) => progress(1 + p * 5 / 100, "Moteur Savage Wind " + SavageWind.Version + " · " + t), stop).ConfigureAwait(false);
        await Task.Run(() =>
        {
            Directory.CreateDirectory(Dir);
            if (!allowed || Ours(Dir)) File.WriteAllText(Path.Combine(Dir, Marker), "Dossier créé par BOTW Seamless Coop. Savage Wind " + SavageWind.Version + ", téléchargé chez son auteur.\r\n", Files.Utf8);
            var tmp = Path.Combine(Dir, ".moteur-nouveau");
            Files.DeleteTree(tmp);
            Installer.Extract(zip, tmp, p => progress(6 + p * 2 / 100, "Installation du moteur"), stop);
            foreach (var entry in Directory.GetFileSystemEntries(tmp))
            {
                var name = Path.GetFileName(entry);
                if (name.Equals("extracted", StringComparison.OrdinalIgnoreCase)) continue;
                var live = Path.Combine(Dir, name);
                if (Directory.Exists(live)) Files.DeleteTree(live); else File.Delete(live);
                if (Directory.Exists(entry)) Directory.Move(entry, live); else File.Move(entry, live);
            }
            Files.DeleteTree(tmp);
        }, stop).ConfigureAwait(false);
        if (!EngineOk()) throw new UserError("Le moteur n'est pas complet après l'installation. Un antivirus a peut-être retiré un fichier : regardez son historique, puis réessayez.");
        Log.Write("moteur Savage Wind " + SavageWind.Version + " installé");
    }

    void FilesFrom(GameFilesSet set, Action<int, string> progress, CancellationToken stop)
    {
        var damaged = set.Extract(Extracted, progress, 8, 55, stop);
        if (damaged.Count > 0) File.AppendAllLines(DamagedList, damaged);
        Log.Write("fichiers du jeu préparés");
    }

    /// <summary>Savage Wind transforme le programme du jeu en bibliothèque pour ce PC : la seule étape longue, faite une fois.</summary>
    async Task BuildAsync(Action<int, string> progress, CancellationToken stop)
    {
        // Les fichiers ont déjà été vérifiés un par un pendant leur préparation. Un petit défaut (un son, une image) est
        // signalé au joueur mais n'empêche pas de jouer ; « --prepare » s'arrêterait là. Le programme du jeu, lui, est
        // reconnu par son identifiant au chargement de la bibliothèque.
        try { await BuildAsync(File.Exists(DamagedList) ? "--build-game-code" : $"--prepare --game \"{Extracted}\"", progress, stop).ConfigureAwait(false); }
        catch (UserError e) when (!File.Exists(DamagedList) && e.Message.Contains(DamagedLine))
        {
            Log.Write("défauts trouvés dans les fichiers du jeu : adaptation sans ce contrôle");
            await BuildAsync("--build-game-code", progress, stop).ConfigureAwait(false);
        }
    }
    const string DamagedLine = "[launcher] game files: ";

    async Task BuildAsync(string command, Action<int, string> progress, CancellationToken stop)
    {
        // Rien d'autre à télécharger ni à calculer à cette étape : le mod a ses propres réglages.
        var ini = IniFile.Load(Path.Combine(Dir, "savagewind.ini"));
        foreach (var k in new[] { "precompile_shaders", "dlss_download", "xess_download" }) ini[k] = "0";
        ini.Save(Path.Combine(Dir, "savagewind.ini"));
        var info = new ProcessStartInfo(Path.Combine(Dir, "savagewind.exe"), command)
        {
            UseShellExecute = false, CreateNoWindow = true, WorkingDirectory = Dir, RedirectStandardOutput = true, RedirectStandardError = true,
            StandardOutputEncoding = Files.Utf8, StandardErrorEncoding = Files.Utf8,
        };
        foreach (var k in info.EnvironmentVariables.Keys.Cast<string>().ToList())
            if (k.StartsWith("SAVAGEWIND_", StringComparison.OrdinalIgnoreCase) || k.StartsWith("SWMM_", StringComparison.OrdinalIgnoreCase)) info.EnvironmentVariables.Remove(k);
        info.EnvironmentVariables["SAVAGEWIND_DATA_ROOT"] = Dir;
        var tail = new Queue<string>();
        double done = 0;
        void Line(string l)
        {
            if (string.IsNullOrWhiteSpace(l)) return;
            var m = Regex.Match(l, @"^progress ([0-9.]+) ?(.*)$");
            var b = Regex.Match(l, @"^\[gamebuild\]\s+(\d+)% ");
            lock (tail)
            {
                if (b.Success) done = Math.Min(1, int.Parse(b.Groups[1].Value) / 100.0);
                else if (m.Success && double.TryParse(m.Groups[1].Value, NumberStyles.Float, CultureInfo.InvariantCulture, out var v)) done = Math.Min(1, v);
                else { tail.Enqueue(l); while (tail.Count > 12) tail.Dequeue(); }
            }
        }
        using var group = new ProcessGroup();
        using var p = new Process { StartInfo = info };
        p.OutputDataReceived += (_, a) => Line(a.Data);
        p.ErrorDataReceived += (_, a) => Line(a.Data);
        p.Start();
        group.Add(p);
        try { p.PriorityClass = ProcessPriorityClass.BelowNormal; } catch (InvalidOperationException) { }
        p.BeginOutputReadLine();
        p.BeginErrorReadLine();
        var clock = Stopwatch.StartNew();
        while (!p.HasExited)
        {
            if (stop.IsCancellationRequested) { group.Dispose(); p.WaitForExit(5000); throw new OperationCanceledException(stop); }
            await Task.Delay(500).ConfigureAwait(false);
            double v;
            lock (tail) v = done;
            var spent = clock.Elapsed;
            progress(55 + (int)(v * 33), $"Adaptation du jeu à ce PC : {v * 100:0} % · {(int)spent.TotalMinutes} min {spent.Seconds:00} s écoulées (étape longue, une seule fois)");
        }
        p.WaitForExit();
        if (p.ExitCode == 0 && SavageWind.GameLibs.Contains(Game.GameLibId)) { Log.Write($"code du jeu préparé en {(int)clock.Elapsed.TotalMinutes} min"); return; }
        string why;
        lock (tail) why = string.Join("\n", tail);
        Log.Write($"préparation du jeu échouée (code {p.ExitCode}) : {why}");
        throw new UserError("La préparation du jeu a échoué. Ce qui est déjà fait est gardé : vous pouvez réessayer.\n\n" + why);
    }
}
