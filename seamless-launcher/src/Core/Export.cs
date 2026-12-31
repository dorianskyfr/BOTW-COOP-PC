using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;

namespace SeamlessLauncher;

/// <summary>
/// « Exporter les journaux » : une archive que le joueur transmet lui-même. Ne demande ni accord d'envoi ni serveur ;
/// tout y est nettoyé comme pour un envoi. Un fichier absent est signalé, sans erreur.
/// </summary>
public static class JournalExport
{
    public const int Days = 7;
    const long PerFile = 256L << 20;

    public static string Create(string zip, GameInstall game, Scrubber scrub, int days = Days)
    {
        var added = new List<string>();
        var missing = new List<string>();
        var full = Path.GetFullPath(zip);
        Directory.CreateDirectory(Path.GetDirectoryName(full));
        var tmp = full + ".tmp";
        try
        {
            using (var z = new ZipArchive(new FileStream(tmp, FileMode.Create, FileAccess.Write), ZipArchiveMode.Create))
            {
                void AddText(string name, string text)
                {
                    using var w = new StreamWriter(z.CreateEntry(name, CompressionLevel.Optimal).Open(), Files.Utf8);
                    w.Write(text);
                }
                void AddFile(string name, string file, Func<string, string> clean)
                {
                    try
                    {
                        if (file == null || !File.Exists(file)) { missing.Add(name); return; }
                        using var s = file.EndsWith(".gz", StringComparison.Ordinal) ? GameLogs.OpenArchived(file, PerFile) : GameLogs.Open(file);
                        long length = Math.Min(GameLogs.Complete(s), PerFile);
                        using var w = new StreamWriter(z.CreateEntry(name, CompressionLevel.Optimal).Open(), Files.Utf8, 1 << 16) { NewLine = "\n" };
                        foreach (var line in GameLogs.Lines(s, length)) w.WriteLine(clean(line));
                        added.Add(name);
                    }
                    catch (Exception e) when (e is IOException || e is InvalidDataException || e is UnauthorizedAccessException) { missing.Add(name + " (illisible)"); }
                }
                string In(string name) => game == null ? null : Path.Combine(game.PlayDir, name);

                var diag = In("diag");
                var runs = diag != null && Directory.Exists(diag)
                    ? Directory.GetFiles(diag, "run-*.jsonl").OrderByDescending(Path.GetFileName, StringComparer.Ordinal).ToList() : new List<string>();
                // La dernière partie, toujours ; les autres, si elles sont récentes.
                var since = DateTime.UtcNow.AddDays(-days);
                foreach (var f in runs.Where((f, i) => i == 0 || File.GetLastWriteTimeUtc(f) >= since).Take(20))
                    AddFile("diag/" + Path.GetFileName(f), f, scrub.Event);
                if (runs.Count == 0) missing.Add("diag/run-*.jsonl");
                AddFile("savagewind.log", In("savagewind.log"), scrub.Line);
                AddFile("savagewind.prev.log", In("savagewind.prev.log"), scrub.Line);
                if (game != null)
                    foreach (var f in GameLogs.Archived(In("logs")).Where(f => f.LastWriteTimeUtc >= since).Take(4))
                        AddFile("logs/" + Path.GetFileNameWithoutExtension(f.Name), f.FullName, scrub.Line);
                AddFile("lanceur.log", AppPaths.LogFile, scrub.Line);
                if (File.Exists(AppPaths.LogFile + ".old")) AddFile("lanceur.log.old", AppPaths.LogFile + ".old", scrub.Line);
                AddText("versions.json", Versions(game));
                added.Add("versions.json");
                var b = new StringBuilder("Journaux de BOTW Seamless Coop, créés sur ce PC le " + DateTime.Now.ToString("dd/MM/yyyy à HH:mm") + ".\r\n");
                b.Append("Rien n'est envoyé automatiquement : c'est vous qui transmettez ce fichier.\r\n");
                b.Append("Les adresses, codes, dossiers personnels, e-mails et pseudos connus y sont masqués. Ni sauvegardes, ni fichiers du jeu.\r\n");
                b.Append("(Diagnostic logs. Nothing is sent automatically. Addresses, codes, user folders, e-mails and known names are masked.)\r\n\r\n");
                b.Append("Contenu :\r\n").Append(string.Concat(added.Select(a => "  " + a + "\r\n")));
                if (missing.Count > 0) b.Append("\r\nAbsent sur ce PC :\r\n").Append(string.Concat(missing.Select(a => "  " + a + "\r\n")));
                AddText("LISEZMOI.txt", b.ToString());
            }
            if (File.Exists(full)) File.Delete(full);
            File.Move(tmp, full);
        }
        finally { if (File.Exists(tmp)) File.Delete(tmp); }
        return full;
    }

    static string Versions(GameInstall game)
    {
        string mod = "", protocol = "0", lib = "";
        bool mods = game?.ModsActive == true;
        try
        {
            if (game != null)
            {
                mod = Installer.InstalledVersion(game);
                lib = game.GameLibId;
                var m = Path.Combine(game.ModDir, "manifest.json");
                if (File.Exists(m)) protocol = (Json.Parse(File.ReadAllText(m)) as Dictionary<string, object>).Num("protocol").ToString();
            }
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is FormatException) { }
        return "{\n  \"launcher\": " + Json.Quote(Program.Version) + ",\n  \"mod\": " + Json.Quote(mod) + ",\n  \"protocol\": " + protocol
            + ",\n  \"gamelib\": " + Json.Quote(lib) + ",\n  \"mods\": " + (mods ? "true" : "false") + ",\n  \"windows\": " + Json.Quote(Environment.OSVersion.Version.ToString()) + "\n}\n";
    }
}
