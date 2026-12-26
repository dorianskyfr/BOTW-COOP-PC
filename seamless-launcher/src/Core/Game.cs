using System;
using System.Collections;
using System.Collections.Generic;
using System.ComponentModel;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Management;
using System.Net;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.Win32.SafeHandles;

namespace SeamlessLauncher;

/// <summary>Prépare les fichiers du mod à partir du jeu du joueur, puis lance le jeu.</summary>
public static class GameRunner
{
    /// <summary>
    /// « Savage Wind Co-op.exe -Prepare » fait le travail (figures, mods, dossier play) sans fenêtre ; on lit son avancement.
    /// La première fois dure plusieurs minutes, ensuite c'est immédiat.
    /// </summary>
    public static async Task PrepareAsync(GameInstall game, Action<int, string> progress, CancellationToken stop)
    {
        if (GameInstall.GameRunning()) throw new UserError("Le jeu est déjà ouvert.");
        var local = Path.Combine(game.ModDir, "local");
        string setupLog = Path.Combine(local, "overlay-setup.log"), prepareLog = Path.Combine(local, "prepare.log");
        var began = DateTime.UtcNow.AddSeconds(-2);
        var info = new ProcessStartInfo(game.PrepareExe, "-Prepare") { UseShellExecute = false, WorkingDirectory = game.ModDir, CreateNoWindow = true };
        using var p = Process.Start(info);
        progress(1, "Préparation");
        while (!p.HasExited)
        {
            if (stop.IsCancellationRequested)
            {
                try { p.Kill(); } catch (InvalidOperationException) { }  // (son « job » arrête aussi ses programmes)
                p.WaitForExit(5000);
                throw new OperationCanceledException(stop);
            }
            await Task.Delay(300).ConfigureAwait(false);
            if (File.Exists(setupLog) && File.GetLastWriteTimeUtc(setupLog) >= began)
            {
                var m = Regex.Matches(Tail(setupLog, 20000), @"PROGRESS (\d+) ([^\r\n]*)");
                if (m.Count > 0) progress(Math.Min(99, int.Parse(m[m.Count - 1].Groups[1].Value)), "Préparation à partir de vos fichiers du jeu : " + m[m.Count - 1].Groups[2].Value);
            }
        }
        if (p.ExitCode != 0)
        {
            var why = File.Exists(prepareLog) ? Tail(prepareLog, 3000).Trim() : "";
            Log.Write($"préparation échouée (code {p.ExitCode})");
            throw new UserError("La préparation du mod a échoué.\n\n" + (why == "" ? "Aucun détail." : why));
        }
        progress(100, "Prêt");
    }

    public static string Tail(string path, int max)
    {
        using var f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
        if (f.Length > max) f.Seek(-max, SeekOrigin.End);
        using var r = new StreamReader(f, Encoding.UTF8);
        return r.ReadToEnd();
    }

    /// <summary>Variables que le jeu lit ; celles d'une ancienne session sont retirées d'abord.</summary>
    public static Dictionary<string, string> BuildEnvironment(GameInstall game, LauncherSettings s, SessionInfo join)
    {
        var env = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        foreach (DictionaryEntry e in Environment.GetEnvironmentVariables())
        {
            var k = (string)e.Key;
            if (!k.StartsWith("SAVAGEWIND_", StringComparison.OrdinalIgnoreCase) && !k.StartsWith("SWMM_", StringComparison.OrdinalIgnoreCase)) env[k] = (string)e.Value;
        }
        env["SAVAGEWIND_DATA_ROOT"] = game.PlayDir;
        env["SAVAGEWIND_DEFAULT_SAVE_DIR"] = game.SaveDir;
        env["SAVAGEWIND_SETTINGS"] = Path.Combine(game.PlayDir, "savagewind.ini");
        env["SAVAGEWIND_GAME_LIB"] = Path.Combine(game.Extracted, "swgame.dll");
        env["SAVAGEWIND_DLL_DIR"] = game.Dir;
        env["SAVAGEWIND_NO_LAUNCHER"] = "1";
        env["SAVAGEWIND_ROMFS_OVERLAY"] = Path.Combine(game.ModDir, "local", "overlay");
        env["SWMM_MODS"] = "0";
        env["PATH"] = game.Dir + ";" + (env.TryGetValue("PATH", out var path) ? path : "");
        string On(bool b) => b ? "1" : "0";
        env["SAVAGEWIND_COOP_ONEWORLD"] = On(s.SharedLoot);
        env["SAVAGEWIND_COOP_INVITE"] = On(s.FightInvites);
        env["SAVAGEWIND_COOP_BLOODMOON"] = On(s.BloodMoon);
        env["SAVAGEWIND_COOP_ZELDACALL"] = On(s.StoryVoices);
        var name = LauncherSettings.CleanName(s.Nickname);
        if (name != "") env["SAVAGEWIND_COOP_NAME"] = name;
        if (s.Role == Role.Host)
        {
            env["SAVAGEWIND_COOP_PORT"] = s.Port.ToString();
            env["SAVAGEWIND_COOP_CODE"] = s.Password;
            env["SAVAGEWIND_COOP_MAX_PLAYERS"] = s.MaxPlayers.ToString();
        }
        else if (s.Role == Role.Join)
        {
            if (join == null) throw new UserError("Indiquez l'adresse de l'hôte ou son code de session.");
            var host = join.Addresses.Count > 0 ? join.Addresses[0].ToString() : join.HostName;
            env["SAVAGEWIND_COOP_PEER"] = host + ":" + join.Port;
            env["SAVAGEWIND_COOP_CODE"] = join.Password != "" ? join.Password : s.Password;
        }
        return env;
    }

    /// <summary>
    /// Une partie du lanceur : la sauvegarde est celle de l'aventure et le jeu ne parle qu'à ce PC ; la liaison chiffrée fait le reste.
    /// L'hôte enregistre pour tout le monde : le monde et les personnages restent du même instant.
    /// </summary>
    public static Dictionary<string, string> SessionEnvironment(GameInstall game, LauncherSettings s, Rules rules, string saveDir, bool host, int port, string code, int max)
    {
        var solo = new LauncherSettings { Role = Role.Solo, Nickname = s.Nickname, SharedLoot = rules.SharedLoot, FightInvites = rules.FightInvites, BloodMoon = rules.BloodMoon, StoryVoices = rules.StoryVoices };
        var env = BuildEnvironment(game, solo, null);
        Directory.CreateDirectory(saveDir);
        env["SAVAGEWIND_SAVE_DIR"] = saveDir;
        env["SAVAGEWIND_COOP_UPNP"] = "0";
        env["SAVAGEWIND_COOP_CODE"] = code;
        if (rules.Expert is { } hard) env["SAVAGEWIND_COOP_DIFFICULTY"] = hard ? "expert" : "normal";
        if (!rules.Progress)
        {
            // Chacun son histoire (coop_ownstory.h) : ni étapes, ni coffres, ni scènes d'un joueur chez l'autre. Le monde et les ennemis restent communs.
            env["SAVAGEWIND_COOP_OWNSTORY"] = "1";
            foreach (var k in new[] { "STORY", "MONK", "SEAMLESS_PROGRESS", "TALKSYNC", "CHESTEARLY", "CHESTSHUT", "ONEWORLD" }) env["SAVAGEWIND_COOP_" + k] = "0";
        }
        if (host)
        {
            env["SAVAGEWIND_COOP_PORT"] = port.ToString();
            env["SAVAGEWIND_COOP_BIND"] = "127.0.0.1";
            env["SAVAGEWIND_COOP_MAX_PLAYERS"] = max.ToString();
            env["SAVAGEWIND_COOP_HOSTSAVE"] = "1";
        }
        else env["SAVAGEWIND_COOP_PEER"] = "127.0.0.1:" + port;
        return env;
    }

    /// <summary>Lance le jeu, détaché : il continue si le lanceur est fermé, et son journal s'écrit sans passer par nous.</summary>
    public static Process Start(GameInstall game, Dictionary<string, string> env)
    {
        if (GameInstall.GameRunning()) throw new UserError("Le jeu est déjà ouvert.");
        string log = Path.Combine(game.PlayDir, "savagewind.log"), prev = Path.Combine(game.PlayDir, "savagewind.prev.log");
        if (File.Exists(log)) { File.Delete(prev); File.Move(log, prev); }
        var sa = new SecurityAttributes { Length = Marshal.SizeOf<SecurityAttributes>(), Inherit = 1 };
        using var err = CreateFile(log, 0x40000000, 3, ref sa, 2, 0x80, IntPtr.Zero);
        using var stdout = CreateFile(Path.Combine(game.PlayDir, "stdout.log"), 0x40000000, 3, ref sa, 2, 0x80, IntPtr.Zero);
        using var nul = CreateFile("NUL", 0x80000000, 3, ref sa, 3, 0, IntPtr.Zero);
        if (err.IsInvalid || stdout.IsInvalid || nul.IsInvalid) throw new UserError("Impossible d'écrire le journal du jeu dans " + game.PlayDir);
        var si = new StartupInfo { Size = Marshal.SizeOf<StartupInfo>(), Flags = 0x100, StdIn = nul.DangerousGetHandle(), StdOut = stdout.DangerousGetHandle(), StdErr = err.DangerousGetHandle() };
        var block = new StringBuilder();
        foreach (var kv in env.OrderBy(k => k.Key, StringComparer.OrdinalIgnoreCase)) block.Append(kv.Key).Append('=').Append(kv.Value).Append('\0');
        block.Append('\0');
        var envPtr = Marshal.StringToHGlobalUni(block.ToString());
        try
        {
            var cmd = new StringBuilder($"\"{game.GameExe}\" \"{game.Extracted}\" --play");
            // CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT
            if (!CreateProcess(game.GameExe, cmd, IntPtr.Zero, IntPtr.Zero, true, 0x08000000 | 0x400, envPtr, game.PlayDir, ref si, out var pi))
                throw new UserError("Windows n'a pas pu démarrer le jeu : " + new Win32Exception(Marshal.GetLastWin32Error()).Message);
            CloseHandle(pi.Thread);
            // (la poignée est prise tout de suite : sans elle, le code de sortie d'un jeu planté serait perdu)
            try { var p = Process.GetProcessById(pi.Pid); _ = p.Handle; return p; }
            catch (InvalidOperationException) { throw new UserError("Le jeu s'est fermé tout de suite. Son journal : " + log); }
            catch (ArgumentException) { throw new UserError("Le jeu s'est fermé tout de suite. Son journal : " + log); }
            finally { CloseHandle(pi.Process); }
        }
        finally { Marshal.FreeHGlobal(envPtr); }
    }

    [StructLayout(LayoutKind.Sequential)] struct SecurityAttributes { public int Length; public IntPtr Descriptor; public int Inherit; }
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct StartupInfo
    {
        public int Size; public string Reserved, Desktop, Title; public int X, Y, XSize, YSize, XChars, YChars, Fill, Flags;
        public short ShowWindow, Reserved2; public IntPtr Reserved3, StdIn, StdOut, StdErr;
    }
    [StructLayout(LayoutKind.Sequential)] struct ProcessInformation { public IntPtr Process, Thread; public int Pid, Tid; }
    [DllImport("kernel32.dll", EntryPoint = "CreateFileW", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern SafeFileHandle CreateFile(string name, uint access, uint share, ref SecurityAttributes sa, uint creation, uint flags, IntPtr template);
    [DllImport("kernel32.dll", EntryPoint = "CreateProcessW", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool CreateProcess(string app, StringBuilder cmd, IntPtr pa, IntPtr ta, bool inherit, uint flags, IntPtr env, string cwd, ref StartupInfo si, out ProcessInformation pi);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
}

/// <summary>Rapport de bug local : le joueur choisit de l'envoyer ou non. Noms, mots de passe et adresses sont masqués.</summary>
public static class BugReport
{
    public static string Create(GameInstall game, LauncherSettings s)
    {
        Directory.CreateDirectory(AppPaths.Reports);
        var path = Path.Combine(AppPaths.Reports, $"rapport_{DateTime.Now:yyyy-MM-dd_HH-mm-ss}.zip");
        using var z = ZipFile.Open(path, ZipArchiveMode.Create);
        void Add(string name, string text)
        {
            using var w = new StreamWriter(z.CreateEntry(name).Open(), Files.Utf8);
            w.Write(Redact(text, s));
        }
        void AddFile(string name, string file)
        {
            try { if (File.Exists(file)) Add(name, GameRunner.Tail(file, 4 << 20)); }
            catch (IOException e) { Add(name + ".erreur.txt", e.Message); }
        }
        Add("systeme.txt", SystemInfo(game));
        AddFile("lanceur.log", AppPaths.LogFile);
        if (game != null)
        {
            AddFile("jeu.log", Path.Combine(game.PlayDir, "savagewind.log"));
            AddFile("jeu-precedent.log", Path.Combine(game.PlayDir, "savagewind.prev.log"));
            AddFile("preparation.log", Path.Combine(game.ModDir, "local", "overlay-setup.log"));
            AddFile("preparation-resultat.log", Path.Combine(game.ModDir, "local", "prepare.log"));
            var ini = Path.Combine(game.PlayDir, "savagewind.ini");
            if (File.Exists(ini))
                Add("reglages.ini", string.Join("\r\n", File.ReadAllLines(ini).Where(l => !Regex.IsMatch(l, @"^\s*coop_(name|host|code|steam_host|voice_mic)\s*=", RegexOptions.IgnoreCase))));
        }
        return path;
    }

    static string SystemInfo(GameInstall game)
    {
        var b = new StringBuilder();
        b.AppendLine($"lanceur {Program.Version} ({(AppPaths.Portable ? "portable" : "installé")})");
        b.AppendLine($"mod {(game == null ? "?" : Installer.InstalledVersion(game))}, bibliothèque du jeu {game?.GameLibId}");
        b.AppendLine($"Windows {Environment.OSVersion.Version}, 64 bits : {Environment.Is64BitOperatingSystem}");
        void Q(string cls, string prop, string label)
        {
            try
            {
                using var q = new ManagementObjectSearcher($"SELECT {prop} FROM {cls}");
                foreach (ManagementBaseObject o in q.Get()) b.AppendLine($"{label} : {o[prop]}");
            }
            catch (Exception e) when (e is ManagementException || e is COMException || e is UnauthorizedAccessException) { b.AppendLine($"{label} : illisible"); }
        }
        Q("Win32_Processor", "Name", "processeur");
        Q("Win32_VideoController", "Name", "carte graphique");
        Q("Win32_VideoController", "DriverVersion", "pilote");
        Q("Win32_ComputerSystem", "TotalPhysicalMemory", "mémoire (octets)");
        return b.ToString();
    }

    public static string Redact(string text, LauncherSettings s)
    {
        void Hide(string what, string by)
        {
            if (!string.IsNullOrWhiteSpace(what) && what.Trim().Length >= 3) text = Regex.Replace(text, Regex.Escape(what.Trim()), by, RegexOptions.IgnoreCase);
        }
        Hide(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "%PROFIL%");
        Hide(s.Password, "<mot de passe>");
        Hide(s.Nickname, "<pseudo>");
        Hide(s.JoinAddress, "<adresse de l'hôte>");
        Hide(Environment.UserName, "<utilisateur>");
        Hide(Environment.MachineName, "<pc>");
        text = Regex.Replace(text, @"SEAM-[A-Z0-9-]+", "<code de session>", RegexOptions.IgnoreCase);
        return Regex.Replace(text, @"\b(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})\b(?!\.)", m =>
            IPAddress.TryParse(m.Value, out var ip) && !IPAddress.IsLoopback(ip) && m.Groups[1].Value != "0" ? m.Groups[1].Value + ".x.x.x" : m.Value);
    }
}
