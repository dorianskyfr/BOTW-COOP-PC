using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Text.RegularExpressions;

namespace SeamlessLauncher;

/// <summary>
/// Nettoie un texte avant qu'il ne quitte le PC (envoi ou export) : adresses, codes, dossiers de l'utilisateur, e-mails,
/// mots de passe et pseudos connus. Ligne par ligne, pour ne jamais tenir un gros fichier en mémoire.
/// </summary>
public sealed class Scrubber
{
    readonly List<(Regex Match, string By)> _known = new();

    const string SessionAlphabet = "[A-HJ-NP-Z2-9]";
    static readonly Regex Profile = new(@"[A-Za-z]:(?:\\|/)+(?:Users|Utilisateurs|Documents and Settings)(?:\\|/)+[^\\/""'<>|:*?\r\n]+", RegexOptions.IgnoreCase | RegexOptions.Compiled);
    static readonly Regex UnixHome = new(@"(?<![\w.])/(?:home|Users)/[^/\\""'\s:]+", RegexOptions.Compiled);
    static readonly Regex Mail = new(@"[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]{2,}", RegexOptions.Compiled);
    static readonly Regex LongCode = new(@"SEAM-[A-Z0-9-]{4,}", RegexOptions.IgnoreCase | RegexOptions.Compiled);
    static readonly Regex ShortCode = new(@"(?<![A-Za-z0-9])" + SessionAlphabet + "{6}-" + SessionAlphabet + "{5}-" + SessionAlphabet + "{5}(?![A-Za-z0-9])", RegexOptions.IgnoreCase | RegexOptions.Compiled);
    static readonly Regex Ipv4 = new(@"(?<![\d.])(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d)(?!\.?\d)", RegexOptions.Compiled);
    static readonly Regex Ipv6 = new(@"(?<![\w:.])[0-9A-Fa-f]{0,4}(?::[0-9A-Fa-f]{0,4}){2,7}(?:%\w+)?(?![\w:])", RegexOptions.Compiled);
    // (dans le journal des évènements, seuls les textes libres sont relus : les clés et les nombres restent intacts)
    static readonly Regex FreeText = new(@"(""(?:msg|text|detail|reason)""\s*:\s*"")((?:\\.|[^""\\])*)("")", RegexOptions.Compiled);

    /// <param name="folders">Dossiers de ce PC à remplacer par un nom neutre.</param>
    /// <param name="secrets">Mots de passe, codes, adresses saisies.</param>
    /// <param name="names">Pseudos et noms connus : remplacés seulement en mots entiers.</param>
    public Scrubber(IEnumerable<(string Path, string By)> folders, IEnumerable<string> secrets, IEnumerable<string> names)
    {
        const RegexOptions o = RegexOptions.IgnoreCase | RegexOptions.CultureInvariant;
        foreach (var (path, by) in folders.Where(f => !string.IsNullOrWhiteSpace(f.Path) && f.Path.Trim().Length > 3).OrderByDescending(f => f.Path.Length))
        {
            // (le même dossier s'écrit avec « \ », « / » ou « \\ » selon le journal)
            var parts = path.Trim().Split(new[] { '\\', '/' }, StringSplitOptions.RemoveEmptyEntries).Select(Regex.Escape);
            _known.Add((new Regex(string.Join(@"(?:\\|/)+", parts), o), by));
        }
        foreach (var s in secrets.Where(s => !string.IsNullOrWhiteSpace(s) && s.Trim().Length >= 3).Select(s => s.Trim()).Distinct().OrderByDescending(s => s.Length))
            _known.Add((new Regex(Regex.Escape(s), o), "<secret>"));
        foreach (var n in names.Where(n => !string.IsNullOrWhiteSpace(n) && n.Trim().Length >= 2).Select(n => n.Trim()).Distinct(StringComparer.OrdinalIgnoreCase).OrderByDescending(n => n.Length))
            _known.Add((new Regex(@"(?<![\p{L}\p{N}])" + Regex.Escape(n) + @"(?![\p{L}\p{N}])", o), "<nom>"));
    }

    /// <summary>Le nettoyeur de ce PC : réglages, dossiers, compte Windows et noms des joueurs connus.</summary>
    public static Scrubber For(LauncherSettings s, IEnumerable<string> moreNames = null, IEnumerable<string> moreSecrets = null)
    {
        var folders = new List<(string, string)>
        {
            (Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "%PROFIL%"),
            (s.GameDir, "%JEU%"),
            (AppPaths.Data, "%LANCEUR%"),
        };
        var secrets = new List<string> { s.Password, s.LastCode, s.JoinAddress };
        secrets.AddRange(moreSecrets ?? Enumerable.Empty<string>());
        var names = new List<string> { s.Nickname, Environment.UserName, Environment.MachineName };
        names.AddRange(moreNames ?? Enumerable.Empty<string>());
        return new Scrubber(folders, secrets, names);
    }

    public string Line(string text)
    {
        if (string.IsNullOrEmpty(text)) return text;
        foreach (var (match, by) in _known) text = match.Replace(text, _ => by);
        text = Profile.Replace(text, "%PROFIL%");
        text = UnixHome.Replace(text, "%PROFIL%");
        text = Mail.Replace(text, "<e-mail>");
        text = LongCode.Replace(text, "<code>");
        text = ShortCode.Replace(text, "<code>");
        text = Ipv4.Replace(text, m => m.Value.StartsWith("127.", StringComparison.Ordinal) || m.Value.StartsWith("0.", StringComparison.Ordinal) ? m.Value : "<ip>");
        return Ipv6.Replace(text, m =>
            m.Value.Any(Uri.IsHexDigit) && IPAddress.TryParse(m.Value, out var ip) && ip.AddressFamily == AddressFamily.InterNetworkV6 && !IPAddress.IsLoopback(ip) ? "<ip>" : m.Value);
    }

    /// <summary>Une ligne du journal des évènements : reste du JSON valide.</summary>
    public string Event(string line) => FreeText.Replace(line, m => m.Groups[1].Value + Line(m.Groups[2].Value) + m.Groups[3].Value);
}
