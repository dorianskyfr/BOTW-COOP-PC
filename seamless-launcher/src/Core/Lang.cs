using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;

namespace SeamlessLauncher;

/// <summary>
/// Langue des textes à l'écran. Le code garde ses textes en français (logique, journaux, ligne de commande) ; T les traduit
/// au moment de les montrer, d'après la table src/en.txt. Un texte absent de la table reste en français.
/// Ne jamais passer à T ce que le joueur a écrit (pseudo, nom d'aventure, chemin).
/// </summary>
static class Lang
{
    public static bool English { get; private set; }

    /// <summary>Pour les dates : noms des mois et des jours dans la langue affichée.</summary>
    public static CultureInfo Culture => CultureInfo.GetCultureInfo(English ? "en-US" : "fr-FR");

    static readonly ConcurrentDictionary<string, string> Cache = new();

    /// <summary>« fr » ou « en » ; autre chose (« auto ») : le français si Windows est en français, sinon l'anglais.</summary>
    public static void Set(string choice)
    {
        English = WouldBeEnglish(choice);
        Cache.Clear();
    }

    public static bool WouldBeEnglish(string choice) => choice == "en" || choice != "fr" && CultureInfo.CurrentUICulture.TwoLetterISOLanguageName != "fr";

    public static string T(string french)
    {
        if (!English || string.IsNullOrEmpty(french)) return french;
        if (Cache.TryGetValue(french, out var known)) return known;
        var result = Find(french) ?? french;
        if (Cache.Count > 4000) Cache.Clear();   // (les textes de progression changent sans cesse)
        return Cache[french] = result;
    }

    internal static bool Knows(string french) => Find(french) != null;

    /// <summary>Le texte anglais même si l'affichage est en français : la question posée en changeant de langue.</summary>
    public static string InEnglish(string french) => Find(french) ?? french;

    /// <summary>Date seule ; en français, comme avant.</summary>
    public static string Day(DateTime d) => English ? d.ToString("d MMM yyyy", Culture) : d.ToString("dd/MM/yyyy");

    /// <summary>Date et heure.</summary>
    public static string When(DateTime d) => English ? d.ToString("d MMM yyyy 'at' HH:mm", Culture) : d.ToString("dd/MM/yyyy à HH:mm");

    // ---- Table ----

    static readonly Regex Hole = new(@"\{(\d)(:t)?\}");

    /// <summary>Les couples de la ressource en.txt : « français TAB anglais », un par ligne ; # ouvre un commentaire.</summary>
    internal static List<(string French, string English)> Entries()
    {
        using var s = Assembly.GetExecutingAssembly().GetManifestResourceStream("en.txt");
        using var r = new StreamReader(s, Encoding.UTF8);
        var o = new List<(string, string)>();
        for (var line = r.ReadLine(); line != null; line = r.ReadLine())
        {
            int tab = line.IndexOf('\t');
            if (line.StartsWith("#", StringComparison.Ordinal) || tab < 0) continue;
            o.Add((line.Substring(0, tab).Replace("\\n", "\n"), line.Substring(tab + 1).Replace("\\n", "\n")));
        }
        return o;
    }

    sealed class Table
    {
        public readonly Dictionary<string, string> Exact = new(StringComparer.Ordinal), AnyCase = new(StringComparer.CurrentCultureIgnoreCase);
        public readonly List<(Regex Match, int[] Holes, string English)> Patterns = new();

        public Table()
        {
            var patterns = new List<(int Length, Regex, int[], string)>();
            foreach (var (french, english) in Entries())
            {
                if (!Hole.IsMatch(french))
                {
                    Exact[french] = english;
                    if (!AnyCase.ContainsKey(french)) AnyCase[french] = english;
                    continue;
                }
                var regex = new StringBuilder("^");
                var holes = new List<int>();
                int at = 0, literal = 0;
                foreach (Match m in Hole.Matches(french))
                {
                    regex.Append(Regex.Escape(french.Substring(at, m.Index - at)));
                    literal += m.Index - at;
                    // Un trou ne franchit ni une ligne ni un « · » : les textes composés sont traduits morceau par morceau.
                    regex.Append(@"([^\n·]*?)");
                    holes.Add(m.Groups[1].Value[0] - '0');
                    at = m.Index + m.Length;
                }
                literal += french.Length - at;
                regex.Append(Regex.Escape(french.Substring(at))).Append('$');
                patterns.Add((literal, new Regex(regex.ToString(), RegexOptions.Compiled), holes.ToArray(), english));
            }
            foreach (var p in patterns.OrderByDescending(p => p.Length)) Patterns.Add((p.Item2, p.Item3, p.Item4));
        }
    }

    static readonly Lazy<Table> Words = new(() => new Table());

    static string Direct(string s)
    {
        var t = Words.Value;
        if (t.Exact.TryGetValue(s, out var exact)) return exact;
        foreach (var (match, holes, english) in t.Patterns)
        {
            var m = match.Match(s);
            if (!m.Success) continue;
            return Hole.Replace(english, h =>
            {
                int i = Array.IndexOf(holes, h.Groups[1].Value[0] - '0');
                var value = i < 0 ? h.Value : m.Groups[i + 1].Value;
                return h.Groups[2].Success ? Find(value) ?? value : value;
            });
        }
        return null;
    }

    /// <summary>null si rien n'est connu.</summary>
    static string Find(string s)
    {
        if (s.Length == 0) return null;
        var trimmed = s.Trim();
        if (trimmed.Length != s.Length)
        {
            var core = trimmed.Length == 0 ? null : Find(trimmed);
            return core == null ? null : s.Substring(0, s.IndexOf(trimmed, StringComparison.Ordinal)) + core + s.Substring(s.IndexOf(trimmed, StringComparison.Ordinal) + trimmed.Length);
        }
        if (Direct(s) is { } direct) return direct;
        foreach (var separator in new[] { "\n", " · " })
        {
            if (s.IndexOf(separator, StringComparison.Ordinal) < 0) continue;
            var parts = s.Split(new[] { separator }, StringSplitOptions.None);
            bool any = false;
            for (int i = 0; i < parts.Length; i++)
                if (Find(parts[i]) is { } part) { parts[i] = part; any = true; }
            return any ? string.Join(separator, parts) : null;
        }
        // Le même texte avec une majuscule ou un point en plus ou en moins, ou tout en capitales.
        if (s.EndsWith(".", StringComparison.Ordinal) && Direct(s.Substring(0, s.Length - 1)) is { } dotless) return dotless + ".";
        if (!s.EndsWith(".", StringComparison.Ordinal) && Direct(s + ".") is { } dotted) return dotted.TrimEnd('.');
        var swapped = (char.IsUpper(s[0]) ? char.ToLower(s[0]) : char.ToUpper(s[0])) + s.Substring(1);
        if (swapped != s && Direct(swapped) is { } other && other.Length > 0)
            return (char.IsUpper(s[0]) ? char.ToUpper(other[0]) : char.ToLower(other[0])) + other.Substring(1);
        if (s.Any(char.IsLetter) && !s.Any(char.IsLower) && Words.Value.AnyCase.TryGetValue(s, out var caps)) return caps.ToUpperInvariant();
        return null;
    }
}
