using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Windows.Forms;

namespace SeamlessLauncher;

/// <summary>
/// Installateur : pose le lanceur et le paquet du mod dans un dossier du joueur (sans droits d'administrateur), crée les
/// raccourcis et la ligne de désinstallation. Savage Wind n'est pas touché ici : c'est le lanceur qui demande, ensuite.
/// Sans fenêtre : BOTW-Seamless-Coop-Setup.exe /S [/D=dossier].
/// </summary>
static class SetupProgram
{
    static string Version => Assembly.GetExecutingAssembly().GetCustomAttribute<AssemblyInformationalVersionAttribute>().InformationalVersion;
    static string DefaultDir => Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "Programs", "BOTW Seamless Coop");
    const string Exe = "BOTW-Seamless-Coop.exe";

    [STAThread]
    static int Main(string[] args)
    {
        if (args.Contains("/S"))
        {
            var d = args.FirstOrDefault(a => a.StartsWith("/D=", StringComparison.Ordinal))?.Substring(3).Trim('"') ?? DefaultDir;
            try { Install(d, !args.Contains("/NOSHORTCUTS"), false, _ => { }); return 0; }
            catch (Exception e) { Console.Error.WriteLine(e.Message); return 1; }
        }
        Lang.Set("auto");   // (pas encore de réglages : la langue de Windows)
        Application.EnableVisualStyles();
        Application.SetCompatibleTextRenderingDefault(false);
        Application.Run(new SetupForm());
        return 0;
    }

    public static void Install(string dir, bool shortcuts, bool desktop, Action<int> progress)
    {
        dir = Path.GetFullPath(dir);
        foreach (var p in Process.GetProcessesByName("BOTW-Seamless-Coop")) { p.Dispose(); throw new IOException("Le lanceur est ouvert : fermez-le, puis recommencez."); }
        foreach (var p in Process.GetProcessesByName("savagewind")) { p.Dispose(); throw new IOException("Le jeu est déjà ouvert. Sauvegardez dans le jeu, fermez-le, puis recommencez. Rien n'a été changé."); }
        if (Directory.Exists(dir) && Directory.EnumerateFileSystemEntries(dir).Any() && !File.Exists(Path.Combine(dir, Exe)))
            throw new IOException("Ce dossier contient déjà autre chose. Choisissez un dossier vide ou nouveau.");
        Directory.CreateDirectory(dir);
        var files = new List<string>();
        using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream("payload.zip"))
        using (var z = new ZipArchive(s, ZipArchiveMode.Read))
        {
            long total = z.Entries.Sum(e => e.Length), done = 0;
            // Un ancien paquet « mod » ne doit pas rester à côté du nouveau.
            var oldMod = Path.Combine(dir, "mod");
            if (Directory.Exists(oldMod)) foreach (var f in Directory.GetFiles(oldMod)) File.Delete(f);
            foreach (var e in z.Entries.Where(e => !e.FullName.EndsWith("/", StringComparison.Ordinal)))
            {
                var rel = e.FullName.Replace('/', '\\');
                var path = Path.GetFullPath(Path.Combine(dir, rel));
                if (!path.StartsWith(dir.TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase)) throw new InvalidDataException("contenu inattendu");
                Directory.CreateDirectory(Path.GetDirectoryName(path));
                e.ExtractToFile(path, true);
                files.Add(rel);
                done += e.Length;
                progress((int)(done * 100 / Math.Max(1, total)));
            }
        }
        File.WriteAllLines(Path.Combine(dir, "installed-files.txt"), files, new UTF8Encoding(false));
        if (!shortcuts) return;
        var exe = Path.Combine(dir, Exe);
        Shortcut(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Programs), "BOTW Seamless Coop.lnk"), exe);
        if (desktop) Shortcut(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), "BOTW Seamless Coop.lnk"), exe);
        using var k = Microsoft.Win32.Registry.CurrentUser.CreateSubKey(@"Software\Microsoft\Windows\CurrentVersion\Uninstall\BOTW-Seamless-Coop");
        k.SetValue("DisplayName", "BOTW Seamless Coop (lanceur)");
        k.SetValue("DisplayVersion", Version);
        k.SetValue("Publisher", "BOTW-COOP-PC");
        k.SetValue("DisplayIcon", exe);
        k.SetValue("InstallLocation", dir);
        k.SetValue("UninstallString", $"\"{exe}\" --uninstall");
        k.SetValue("NoModify", 1);
        k.SetValue("NoRepair", 1);
    }

    static void Shortcut(string lnk, string exe)
    {
        dynamic shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
        dynamic s = shell.CreateShortcut(lnk);
        s.TargetPath = exe;
        s.WorkingDirectory = Path.GetDirectoryName(exe);
        s.Description = "BOTW Seamless Coop";
        s.Save();
    }

    sealed class SetupForm : Form
    {
        public SetupForm()
        {
            float k;
            using (var g = Graphics.FromHwnd(IntPtr.Zero)) k = g.DpiX / 96f;
            int S(int v) => (int)Math.Round(v * k);
            Text = Lang.T("Installation de BOTW Seamless Coop");
            BackColor = Theme.Bg; ForeColor = Theme.Text; Font = Theme.Font(10f);
            FormBorderStyle = FormBorderStyle.FixedSingle; MaximizeBox = false; StartPosition = FormStartPosition.CenterScreen;
            ClientSize = new Size(S(640), S(410));
            Icon = Icon.ExtractAssociatedIcon(Assembly.GetExecutingAssembly().Location);
            var hero = new Hero { Icon = Logo.Draw(256), Subtitle = "Breath of the Wild à plusieurs, sur PC", Badge = "version " + Version };
            hero.SetBounds(0, 0, ClientSize.Width, S(136));
            var info = new Label { Text = Lang.T("Installe le lanceur pour votre compte Windows, sans droits d'administrateur. Savage Wind et votre propre copie du jeu sont nécessaires pour jouer ; aucun fichier du jeu n'est fourni ici."), ForeColor = Theme.Muted };
            info.SetBounds(S(28), S(146), S(584), S(44));
            var dir = new InputBox { Text = DefaultDir, Placeholder = "Dossier d'installation" };
            dir.SetBounds(S(28), S(200), S(464), S(38));
            var browse = new FlatButton { Text = "Parcourir…" };
            browse.SetBounds(S(500), S(200), S(112), S(38));
            browse.Click += (_, _) => { using var d = new FolderBrowserDialog(); if (d.ShowDialog(this) == DialogResult.OK) dir.Text = Path.Combine(d.SelectedPath, "BOTW Seamless Coop"); };
            var desk = new Toggle { Text = "Raccourci sur le bureau", On = true };
            desk.SetBounds(S(28), S(250), S(400), S(30));
            var bar = new ThinProgress();
            bar.SetBounds(S(28), S(296), S(584), S(4));
            var state = new Label { ForeColor = Theme.Muted, Font = Theme.Font(9f) };
            state.SetBounds(S(28), S(306), S(584), S(36));
            var go = new FlatButton { Kind = FlatButton.Kinds.Primary, Text = "Installer", Radius = 10 };
            go.SetBounds(S(412), S(348), S(200), S(46));
            bool done = false;
            string target = "";
            go.Click += async (_, _) =>
            {
                if (done) { Process.Start(new ProcessStartInfo(Path.Combine(target, Exe)) { UseShellExecute = true, WorkingDirectory = target }); Close(); return; }
                go.Enabled = false;
                try
                {
                    target = dir.Text.Trim();
                    bool d = desk.On;
                    await System.Threading.Tasks.Task.Run(() => Install(target, true, d, p => BeginInvoke(new Action(() => bar.Value = p))));
                    done = true;
                    state.Text = Lang.T("Installé. Le lanceur va chercher Savage Wind, puis vous proposer d'installer le mod.");
                    go.Text = "Ouvrir le lanceur";
                }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is ArgumentException || e is NotSupportedException) { state.Text = Lang.T(e.Message); }
                go.Enabled = true;
            };
            Controls.AddRange(new Control[] { hero, info, dir, browse, desk, bar, state, go });
            HandleCreated += (_, _) => Theme.DarkTitleBar(Handle);
        }
    }
}
