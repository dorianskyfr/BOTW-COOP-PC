using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text.RegularExpressions;

namespace SeamlessLauncher;

/// <summary>
/// Les versions publiées et leurs nouveautés, pour la page « Actualités ». Texte simple à lire, jamais exécuté ni suivi : ce qui
/// s'installe dépend seulement du manifeste signé (Update.cs). La dernière liste reçue est gardée pour l'affichage hors ligne.
/// </summary>
public sealed class NewsItem
{
    public string Version = "", Title = "", Text = "";
    public DateTime Date;
    public bool Beta;

    const int MaxItems = 20, MaxText = 20000;
    static string Cache => Path.Combine(AppPaths.Data, "news.json");

    /// <summary>Lit la liste des versions de GitHub, la plus récente d'abord. Brouillons et numéros illisibles sont ignorés.</summary>
    public static List<NewsItem> Parse(string json, string channel)
    {
        var all = new List<(SemVer V, NewsItem N)>();
        foreach (var r in (Json.Parse(json) as List<object> ?? new List<object>()).OfType<Dictionary<string, object>>())
        {
            var v = SemVer.Parse(r.Str("tag_name"));
            if (v == null || r.Flag("draft") || !Updater.InChannel(channel, v, r.Flag("prerelease"))) continue;
            DateTime.TryParse(r.Str("published_at"), CultureInfo.InvariantCulture, DateTimeStyles.AdjustToUniversal | DateTimeStyles.AssumeUniversal, out var date);
            var name = Plain(r.Str("name")).Replace("\n", " ");
            all.Add((v, new NewsItem { Version = r.Str("tag_name").TrimStart('v'), Title = name.Length > 120 ? name.Substring(0, 120) : name, Text = Plain(r.Str("body")), Date = date, Beta = r.Flag("prerelease") }));
        }
        return all.OrderByDescending(x => x.V).Take(MaxItems).Select(x => x.N).ToList();
    }

    /// <summary>Le Markdown des notes, rendu lisible sans mise en forme.</summary>
    public static string Plain(string md)
    {
        var t = (md ?? "").Replace("\r\n", "\n").Replace('\r', '\n');
        if (t.Length > MaxText) t = t.Substring(0, MaxText) + "…";
        t = Regex.Replace(t, @"!\[[^\]\n]*\]\([^)\n]*\)", "");
        t = Regex.Replace(t, @"\[([^\]\n]+)\]\([^)\n]*\)", "$1");
        t = Regex.Replace(t, @"</?[A-Za-z][^>\n]*>|<!--.*?-->", "", RegexOptions.Singleline);
        t = Regex.Replace(t, @"^[ ]{0,3}#{1,6}[ ]+(.+?)[ #]*$", m => m.Groups[1].Value.ToUpperInvariant(), RegexOptions.Multiline);
        t = Regex.Replace(t, @"^([ ]*)[-*+][ ]+", "$1• ", RegexOptions.Multiline);
        t = Regex.Replace(t, @"\*\*([^*\n]+)\*\*|`([^`\n]+)`", "$1$2");
        t = new string(t.Where(c => c == '\n' || !char.IsControl(c)).ToArray());
        return Regex.Replace(t, @"\n{3,}", "\n\n").Trim();
    }

    public static void Keep(string json)
    {
        try { if (!string.IsNullOrEmpty(json)) Files.WriteAtomic(Cache, json); }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { Log.Write("actualités non gardées : " + e.Message); }
    }

    /// <summary>Ce qui a été reçu la dernière fois ; vide si rien, ou si le fichier est abîmé.</summary>
    public static List<NewsItem> Kept(string channel)
    {
        try { return File.Exists(Cache) ? Parse(File.ReadAllText(Cache), channel) : new List<NewsItem>(); }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is FormatException) { return new List<NewsItem>(); }
    }

    public static DateTime KeptAt => File.Exists(Cache) ? File.GetLastWriteTimeUtc(Cache) : DateTime.MinValue;
}
