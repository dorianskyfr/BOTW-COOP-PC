using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace SeamlessLauncher;

public static class Program
{
    public static string Version => Assembly.GetExecutingAssembly().GetCustomAttribute<AssemblyInformationalVersionAttribute>().InformationalVersion;
    static Mutex _single;

    public static void ReleaseSingleInstance()
    {
        if (_single == null) return;
        _single.ReleaseMutex();
        _single.Dispose();
        _single = null;
    }

    [STAThread]
    static int Main(string[] args)
    {
#if TEST_CRASH
        if (args.Contains("--after-update")) return 3;                    // (essai : une version qui ne s'ouvre pas)
#elif TEST_HANG
        if (args.Contains("--after-update")) Thread.Sleep(Timeout.Infinite);  // (essai : une version qui se fige)
#endif
        string Opt(string name) { int i = Array.IndexOf(args, name); return i >= 0 && i + 1 < args.Length ? args[i + 1] : null; }
        if (args.Length == 2 && args[0] == "--write-icon") { Logo.WriteIcon(args[1]); return 0; }
        if (args.Length == 2 && args[0] == "--uninstall-from") return Uninstall.Finish(args[1]);
        if (args.Length == 2 && args[0] == "--update-helper") return SelfUpdate.Help(args[1]);
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        // (la ligne de commande reste en français)
        if (Opt("--cli") is { } command) return Cli(command, Opt("--feed"), args);
        // Avant tout message : la langue choisie, ou celle de Windows si les réglages sont illisibles.
        try { Lang.Set(IniFile.Load(AppPaths.SettingsFile)["language"]); }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { Lang.Set("auto"); }
        if (args.Contains("--uninstall")) return Uninstall.Ask();

        bool test = Opt("--selftest") != null;
        if (!test)
        {
            _single = new Mutex(true, @"Local\BOTW-Seamless-Coop-Launcher", out var first);
            if (!first)
            {
                // (relancé par la mise à jour alors qu'une fenêtre est déjà ouverte : la nouvelle version marche, il ne faut pas la défaire)
                if (args.Contains("--after-update")) { SelfUpdate.ReportAlive(); return 0; }
                MessageBox.Show(Lang.T("Le lanceur est déjà ouvert."), AppPaths.AppName, MessageBoxButtons.OK, MessageBoxIcon.Information);
                return 1;
            }
        }
        Application.ThreadException += (_, e) => Crash(e.Exception);
        AppDomain.CurrentDomain.UnhandledException += (_, e) => Crash(e.ExceptionObject as Exception);
        LauncherSettings settings;
        try { settings = LauncherSettings.Load(); }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
        {
            MessageBox.Show(Lang.T("Le lanceur ne peut pas écrire ses réglages dans :") + "\n" + (AppPaths.Portable ? AppPaths.ExeDir : "AppData") + "\n\n" + e.Message, AppPaths.AppName, MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
        Log.Write("lanceur " + Version + " ouvert");
        var engine = new Engine(settings) { TestFeed = Opt("--feed") };
        var form = new MainForm(engine);
        if (test) return SelfTest(form, Opt("--selftest"));
        bool updated = args.Contains("--after-update");
        form.Shown += async (_, _) => { if (updated) SelfUpdate.ReportAlive(); await form.StartupAsync(updated); };
        Application.Run(form);
        ReleaseSingleInstance();
        engine.Reports.Close(2000);   // (fenêtre déjà fermée ; ce qui n'est pas parti attendra le prochain démarrage)
        return 0;
    }

    static void Crash(Exception e)
    {
        Log.Write("ERREUR " + e);
        MessageBox.Show(Lang.T("Le lanceur a rencontré une erreur :") + "\n\n" + Lang.T(e?.Message) + "\n\n" + Lang.T("Le détail est dans launcher.log."), AppPaths.AppName, MessageBoxButtons.OK, MessageBoxIcon.Error);
    }

    [System.Runtime.InteropServices.DllImport("user32.dll")]
    static extern bool PrintWindow(IntPtr window, IntPtr dc, uint flags);

    /// <summary>Ouvre la vraie fenêtre, passe chaque page et en enregistre l'image : preuve que l'exécutable s'affiche.</summary>
    static int SelfTest(MainForm form, string dir)
    {
        Directory.CreateDirectory(dir);
        int code = 1;
        form.Shown += async (_, _) =>
        {
            foreach (var p in form.PageNames.ToList())
            {
                form.ShowPage(p);
                await Task.Delay(400);
                using var b = new Bitmap(form.Width, form.Height);
                using (var g = Graphics.FromImage(b))
                {
                    var dc = g.GetHdc();
                    PrintWindow(form.Handle, dc, 2);  // (PW_RENDERFULLCONTENT : ce que l'écran montre vraiment)
                    g.ReleaseHdc(dc);
                }
                b.Save(Path.Combine(dir, p.Replace("è", "e") + ".png"), ImageFormat.Png);
            }
            if (form.ReportsUrl != "")   // (la question des rapports, seulement quand un serveur est configuré)
            {
                using var ask = form.ConsentForm(form.ReportsUrl);
                ask.StartPosition = FormStartPosition.Manual;
                ask.Location = form.Location;
                ask.Show(form);
                await Task.Delay(500);
                using var b = new Bitmap(ask.Width, ask.Height);
                using (var g = Graphics.FromImage(b))
                {
                    var dc = g.GetHdc();
                    PrintWindow(ask.Handle, dc, 2);
                    g.ReleaseHdc(dc);
                }
                b.Save(Path.Combine(dir, "consentement.png"), ImageFormat.Png);
            }
            code = 0;
            form.Close();
        };
        Application.Run(form);
        return code;
    }

    /// <summary>
    /// Mêmes actions que la fenêtre, sans fenêtre, pour les essais : --cli status|check|install|verify|repair|rollback|
    /// prepare|play|test|diagnose|backup|report|export-logs [--feed http://127.0.0.1:port]. Résultat sur la sortie standard.
    /// </summary>
    static int Cli(string command, string feed, string[] args)
    {
        var o = new StreamWriter(Console.OpenStandardOutput(), new UTF8Encoding(false)) { AutoFlush = true };
        try
        {
            var e = new Engine(LauncherSettings.Load()) { TestFeed = feed };
            int last = -10;
            void P(int p, string t) { if (p >= last + 10 || p == 100 || p < last) { last = p; o.WriteLine($"  {p,3} % {t}"); } }
            var none = CancellationToken.None;
            // Essais à deux jeux sur un même PC, chacun dans son dossier : la fenêtre normale ne le permet jamais.
            if (Environment.GetEnvironmentVariable("SEAMLESS_TEST_TWO") == "1") GameInstall.IgnoreRunning = true;
            string Arg(string n) { int i = Array.IndexOf(args, n); return i >= 0 && i + 1 < args.Length ? args[i + 1] : throw new UserError("il manque " + n); }
            Task.Run(async () =>
            {
                switch (command)
                {
                    case "status":
                        o.WriteLine($"lanceur {Version} portable={AppPaths.Portable}");
                        o.WriteLine("jeu : " + (e.Game == null ? "dossier non indiqué" : e.Game.Problem() ?? "prêt"));
                        o.WriteLine("mod : " + (e.Installed == "" ? "absent" : e.Installed) + ", précédente : " + (e.CanRollback ? e.Settings.PreviousVersion : "aucune"));
                        break;
                    case "setup":
                        var setup = new GameSetup(e, Arg("--to")) { Sources = new[] { Arg("--files") }, Keys = Arg("--keys") };
                        await setup.RunAsync(P, none);
                        o.WriteLine(setup.Warning() ?? "aucun défaut");
                        break;
                    case "packs":
                        using (var set = GameFilesSet.Open(GameFilesSet.Candidates(new[] { Arg("--files") }), ConsoleKeys.Load(Arg("--keys"))))
                        {
                            foreach (var x in set.Packs) o.WriteLine($"{x.Label} ({x.TitleId:x16}, {Files.Size(x.Size)})");
                            foreach (var x in set.Ignored) o.WriteLine("ignoré : " + x);
                            o.WriteLine(set.Problem() ?? "complet");
                            if (args.Contains("--to")) { set.Extract(Arg("--to"), P, 0, 100, none); o.WriteLine("extrait"); }
                        }
                        break;
                    case "find": foreach (var d in GameInstall.Find(none)) o.WriteLine(d); break;
                    case "check": await e.CheckAsync(none); o.WriteLine(e.Latest == null ? "aucune version publiée" : $"publiée {e.Latest.Version}, mise à jour : {e.UpdateAvailable}"); break;
                    case "install": try { await e.CheckAsync(none); } catch (UserError off) when (feed == null) { o.WriteLine(off.Message); } await e.InstallAsync(P, none); o.WriteLine($"installé {e.Installed}, lanceur à mettre à jour : {e.LauncherUpdate}"); break;
                    case "update-launcher": await e.CheckAsync(none); if (!e.LauncherUpdate) throw new UserError("lanceur à jour"); await e.UpdateLauncherAsync(P, none); o.WriteLine("assistant lancé"); break;
                    case "verify": var bad = await e.VerifyAsync(P, none); o.WriteLine(bad.Count == 0 ? "fichiers corrects" : "à réparer : " + string.Join(", ", bad)); if (bad.Count > 0) throw new UserError("fichiers à réparer"); break;
                    case "repair": await e.RepairAsync(P, none); o.WriteLine("réparé " + e.Installed); break;
                    case "rollback": await e.RollbackAsync(P, none); o.WriteLine("version " + e.Installed); break;
                    case "prepare": await GameRunner.PrepareAsync(e.NeedGame(), P, none); o.WriteLine("prêt"); break;
                    case "play":
                        SessionInfo s = null;
                        if (e.Settings.Role == Role.Join)
                        {
                            var (found, probe) = await e.FindHostAsync(none);
                            o.WriteLine(probe.Answered ? $"hôte : {probe.Players}/{probe.Max}, protocole {probe.Protocol}, {probe.Ms} ms" : "hôte : pas de réponse");
                            if (e.WhyNotJoin(probe) is { } why) throw new UserError(why);
                            s = found;
                        }
                        using (var p = await e.PlayAsync(s, P, none)) o.WriteLine("jeu lancé, pid " + p.Id);
                        break;
                    case "adventures": foreach (var a in Adventure.All()) o.WriteLine($"{a.Id}  {a.Name}  {a.Players.Count + 1} joueur(s)  {SaveSummary.Latest(a.World)?.Text ?? "vide"}"); break;
                    case "new-adventure": o.WriteLine(Adventure.Create(Arg("--name"), args.Contains("--expert")).Id); break;
                    case "import-save": o.WriteLine(Adventure.FromSave(Arg("--name"), Arg("--from")).Id); break;
                    case "host": case "join": await SessionAsync(e, command == "host", args, o, P, Arg); break;
                    case "test": var (_, r) = await e.FindHostAsync(none); o.WriteLine(r.Answered ? $"réponse {r.Ms} ms, {r.Players}/{r.Max}, protocole {r.Protocol}, mot de passe {r.NeedsPassword} ; {e.WhyNotJoin(r) ?? "rejoignable"}" : "pas de réponse"); break;
                    case "diagnose": foreach (var (l, t) in await Net.DiagnoseAsync(e.Game?.GameExe, e.Settings.Port, none)) o.WriteLine($"{l,-5} {t}"); break;
                    case "backup": o.WriteLine(Backups.Create(e.NeedGame(), "manuelle") ?? "rien à sauvegarder"); break;
                    case "restore": Backups.Restore(e.NeedGame(), args[Array.IndexOf(args, "--file") + 1]); o.WriteLine("restauré"); break;
                    case "restore-adventure": Adventure.Open(Path.Combine(Adventure.Root, Arg("--adventure"))).Restore(Arg("--file")); o.WriteLine("aventure restaurée"); break;
                    case "uninstall": Installer.Uninstall(e.NeedGame()); o.WriteLine("mod retiré"); break;
                    case "export-logs":   // export-logs <archive.zip> [--days N]
                        o.WriteLine(e.ExportJournals(Arg(command), args.Contains("--days") && int.TryParse(Arg("--days"), out var days) && days > 0 ? days : JournalExport.Days));
                        break;
                    case "report": o.WriteLine(e.CreateBugReport()); break;
                    default: throw new UserError("commande inconnue : " + command);
                }
            }).GetAwaiter().GetResult();
            return 0;
        }
        catch (Exception e) { var plain = e is UserError ? e.Message : GameInstall.Explain(e); o.WriteLine(plain != null ? "REFUS : " + plain : "ERREUR : " + e.GetType().Name + " " + e.Message); return 2; }
    }

    /// <summary>--cli host --adventure ID | join --code CODE : [--password P] [--no-game] [--stop FICHIER]. S'arrête avec le jeu, ou quand le fichier existe.</summary>
    static async Task SessionAsync(Engine e, bool host, string[] args, StreamWriter o, Action<int, string> p, Func<string, string> arg)
    {
        bool game = !args.Contains("--no-game");
        string stop = args.Contains("--stop") ? arg("--stop") : null, pass = args.Contains("--password") ? arg("--password") : "";
        if (host)
        {
            var a = Adventure.Open(Path.Combine(Adventure.Root, arg("--adventure")));
            a.Password = pass;
            e.HostAdventure(a);
            for (int i = 0; i < 50 && !e.Session.Host.ServerAnswers && e.Rendezvous != ""; i++) await Task.Delay(100);
            o.WriteLine("code " + e.Session.Host.Code(null));
        }
        else
        {
            await e.JoinAsync(arg("--code"), pass, _ => true, t => o.WriteLine("  " + t), CancellationToken.None);
            o.WriteLine("personnage reçu : " + (SaveSummary.Latest(e.Session.Guest.SaveDir)?.Text ?? "nouvelle partie"));
        }
        var s = e.Session;
        var over = new TaskCompletionSource<bool>();
        s.Ended += (t, code, safe) => { o.WriteLine($"jeu fermé : code {code}, {(int)t.TotalSeconds} s, sauvegarde confirmée : {safe}"); over.TrySetResult(true); };
        string last = "";
        bool launched = !game;
        while (!over.Task.IsCompleted && !(stop != null && File.Exists(stop) && s.Game == null))
        {
            if (!launched && s.CanLaunch) { launched = true; await s.LaunchAsync(p, CancellationToken.None); o.WriteLine("jeu lancé, pid " + s.Game?.Id); }
            var now = string.Join(" | ", s.Members.Select(m => $"{m.Name} : {m.State}{(m.Host ? "" : m.Relayed ? ", relais" : ", direct")}")) + (s.Guest?.Lost == true ? " [liaison perdue : " + s.Guest.State + "]" : "");
            if (now != last) { last = now; o.WriteLine($"{DateTime.Now:HH:mm:ss} {now}"); }
            await Task.WhenAny(over.Task, Task.Delay(1000));
        }
        e.LeaveSession();
        e.Reports.Close(2000);
        o.WriteLine("partie quittée");
    }
}

/// <summary>Désinstallation depuis « Applications installées » de Windows. Les sauvegardes et le mod restent, sauf demande.</summary>
static class Uninstall
{
    public const string RegistryKey = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\BOTW-Seamless-Coop";

    public static int Ask()
    {
        if (MessageBox.Show(Lang.T("Désinstaller le lanceur BOTW Seamless Coop ?\n\nLe mod et vos sauvegardes co-op, dans le dossier de Savage Wind, sont gardés. Pour retirer aussi le mod, utilisez d'abord « Retirer le mod » dans Maintenance."), AppPaths.AppName, MessageBoxButtons.OKCancel, MessageBoxIcon.Question) != DialogResult.OK) return 1;
        // Un programme ne peut pas s'effacer lui-même : une copie temporaire finit le travail.
        var copy = Path.Combine(Path.GetTempPath(), "BOTW-Seamless-Coop-uninstall.exe");
        File.Copy(AppPaths.Exe, copy, true);
        System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(copy, $"--uninstall-from \"{AppPaths.ExeDir}\"") { UseShellExecute = false });
        return 0;
    }

    public static int Finish(string dir)
    {
        // Seulement un dossier posé par notre installateur, et seulement les fichiers qu'il y a mis.
        var list = Path.Combine(dir, "installed-files.txt");
        if (!File.Exists(list)) return 1;
        Thread.Sleep(1500);
        foreach (var rel in File.ReadAllLines(list, Files.Utf8))
        {
            if (rel.Trim() == "") continue;
            try { File.Delete(Installer.SafeJoin(dir, rel)); } catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is UserError) { }
        }
        try
        {
            File.Delete(list);
            foreach (var d in Directory.GetDirectories(dir, "*", SearchOption.AllDirectories).OrderByDescending(d => d.Length).Concat(new[] { dir }))
                if (!Directory.EnumerateFileSystemEntries(d).Any()) Directory.Delete(d);
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { }
        foreach (var f in new[] { Environment.SpecialFolder.DesktopDirectory, Environment.SpecialFolder.Programs })
            try { File.Delete(Path.Combine(Environment.GetFolderPath(f), AppPaths.AppName + ".lnk")); } catch (IOException) { }
        Microsoft.Win32.Registry.CurrentUser.DeleteSubKeyTree(RegistryKey, false);
        return 0;
    }
}
