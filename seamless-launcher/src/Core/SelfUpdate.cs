using System;
using System.Diagnostics;
using System.IO;
using System.Threading;

namespace SeamlessLauncher;

/// <summary>
/// Le lanceur se remplace lui-même, toujours au même endroit : un seul fichier, les mêmes raccourcis. Une copie de l'ancien
/// lanceur sert d'assistant : elle attend sa fermeture, échange les fichiers d'un coup, démarre le nouveau et le surveille.
/// S'il ne s'ouvre pas, elle remet l'ancien. Seul un fichier vérifié contre le manifeste signé arrive jusqu'ici.
/// </summary>
public static class SelfUpdate
{
    static string Dir => Path.Combine(AppPaths.Data, "update");
    static string StateFile => Path.Combine(Dir, "update.ini");
    static string Ready => Path.Combine(Dir, "assistant.ok");
    static string Alive => Path.Combine(Dir, "nouveau.ok");
    public static int HealthMs = 45000;

    /// <summary>La seule panne qui écarte une version : les autres (jeu ouvert, disque plein) sont passagères, elle reste proposée.</summary>
    public const string DoesNotOpen = "la nouvelle version ne s'est pas ouverte sur ce PC";

    /// <summary>Prépare l'échange et lance l'assistant ; l'appelant ferme ensuite le lanceur. Une erreur ici n'a rien changé.</summary>
    public static void Begin(string fresh, ReleaseAsset asset, string from, string to, string exe)
    {
        var probe = Path.Combine(Path.GetDirectoryName(exe), ".essai-ecriture");
        try { File.WriteAllText(probe, ""); File.Delete(probe); }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
        {
            throw new UserError("Windows refuse d'écrire dans le dossier du lanceur. Déplacez-le dans un dossier à vous (Documents, par exemple), puis recommencez.", e);
        }
        Files.DeleteTree(Dir);
        Directory.CreateDirectory(Dir);
        var helper = Path.Combine(Dir, "assistant.exe");
        File.Copy(exe, helper);
        var s = IniFile.Load(StateFile);
        using (var me = Process.GetCurrentProcess()) s["pid"] = me.Id.ToString();
        s["exe"] = exe; s["fresh"] = fresh; s["sha256"] = asset.Sha256; s["from"] = from; s["to"] = to;
        s.Save(StateFile);
        using var p = Process.Start(new ProcessStartInfo(helper, $"--update-helper \"{StateFile}\"") { UseShellExecute = false, WorkingDirectory = Dir });
        for (int i = 0; i < 150; i++)
        {
            if (File.Exists(Ready)) { Log.Write($"mise à jour du lanceur : {from} vers {to}"); return; }
            if (p.HasExited) break;
            Thread.Sleep(100);
        }
        try { if (!p.HasExited) p.Kill(); } catch (InvalidOperationException) { }
        throw new UserError("La mise à jour n'a pas pu démarrer : un antivirus bloque peut-être le lanceur. Rien n'a été changé.");
    }

    // ---- Dans l'assistant ----

    public static int Help(string stateFile)
    {
        AppPaths.Data = Path.GetDirectoryName(Path.GetDirectoryName(Path.GetFullPath(stateFile)));
        var s = IniFile.Load(StateFile);
        string exe = s["exe"], fresh = s["fresh"], incoming = exe + ".new", old = exe + ".old";
        File.WriteAllText(Ready, "");
        try
        {
            using var p = Process.GetProcessById(int.Parse(s["pid"]));
            if (!p.WaitForExit(120000)) return Result(s, "le lanceur est resté ouvert");
        }
        catch (ArgumentException) { }  // (déjà fermé)
        try
        {
            if (GameInstall.GameRunning()) throw new IOException("le jeu est ouvert");
            if (Files.Sha256(fresh) != s["sha256"]) throw new IOException("le fichier téléchargé a changé");
            File.Delete(incoming); File.Delete(old);
            File.Copy(fresh, incoming);
            if (Files.Sha256(incoming) != s["sha256"]) throw new IOException("la copie est abîmée");
            Swap(incoming, exe, old);
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
        {
            try { File.Delete(incoming); } catch (Exception x) when (x is IOException || x is UnauthorizedAccessException) { }
            Result(s, e.Message);
            Start(exe, "").Dispose();
            return 1;
        }
        if (Healthy(exe))
        {
            Result(s, "");
            Try(() => File.Delete(old));
            return 0;
        }
        var bad = exe + ".refuse";
        Try(() => File.Delete(bad));
        Swap(old, exe, bad);
        Try(() => File.Delete(bad));
        Result(s, DoesNotOpen);
        Start(exe, "").Dispose();
        return 1;
    }

    static bool Healthy(string exe)
    {
        try
        {
            using var p = Start(exe, "--after-update");
            var t = Stopwatch.StartNew();
            while (t.ElapsedMilliseconds < HealthMs)
            {
                if (File.Exists(Alive)) return true;
                if (p.HasExited) return File.Exists(Alive);  // (une autre instance était ouverte : elle répond et se ferme)
                Thread.Sleep(200);
            }
            try { p.Kill(); p.WaitForExit(5000); } catch (InvalidOperationException) { }
        }
        catch (System.ComponentModel.Win32Exception e) { Log.Write("nouveau lanceur : " + e.Message); }
        return false;
    }

    static Process Start(string exe, string args) => Process.Start(new ProcessStartInfo(exe, args) { UseShellExecute = false, WorkingDirectory = Path.GetDirectoryName(exe) });

    /// <summary>Échange d'un coup ; un antivirus peut tenir le fichier un instant.</summary>
    static void Swap(string from, string to, string keep)
    {
        for (int i = 0; ; i++)
            try { File.Replace(from, to, keep, true); return; }
            catch (Exception e) when ((e is IOException || e is UnauthorizedAccessException) && i < 20) { Thread.Sleep(500); }
    }

    static int Result(IniFile s, string error)
    {
        s["erreur"] = error; s["fini"] = "1";
        s.Save(StateFile);
        Log.Write(error == "" ? "lanceur mis à jour vers " + s["to"] : "mise à jour du lanceur annulée : " + error);
        return error == "" ? 0 : 1;
    }

    static void Try(Action a)
    {
        for (int i = 0; ; i++)
            try { a(); return; }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { if (i > 10) return; Thread.Sleep(300); }
    }

    // ---- Au démarrage du lanceur ----

    /// <summary>La fenêtre est ouverte : l'assistant peut retirer l'ancienne version.</summary>
    public static void ReportAlive() { if (Directory.Exists(Dir)) try { File.WriteAllText(Alive, ""); } catch (IOException) { } }

    /// <summary>Le résultat du dernier essai, une seule fois ; null s'il n'y en a pas. Efface les restes.</summary>
    public static (string To, string Error)? Finish(string exe)
    {
        (string, string)? r = null;
        try
        {
            if (File.Exists(StateFile))
            {
                var s = IniFile.Load(StateFile);
                if (s["fini"] == null) return null;  // (l'assistant travaille encore)
                r = (s["to"] ?? "", s["erreur"] ?? "");
                File.Delete(StateFile);
            }
            foreach (var x in new[] { ".new", ".old", ".refuse" }) File.Delete(exe + x);
            Files.DeleteTree(Dir);
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { Log.Write("restes de mise à jour gardés : " + e.Message); }
        return r;
    }

    /// <summary>« Applications installées » de Windows montre la bonne version, si ce lanceur vient de l'installateur.</summary>
    public static void RefreshRegistry()
    {
        using var k = Microsoft.Win32.Registry.CurrentUser.OpenSubKey(Uninstall.RegistryKey, true);
        if (k?.GetValue("InstallLocation") is string d && Files.Same(d, AppPaths.ExeDir) && k.GetValue("DisplayVersion") as string != Program.Version) k.SetValue("DisplayVersion", Program.Version);
    }
}
