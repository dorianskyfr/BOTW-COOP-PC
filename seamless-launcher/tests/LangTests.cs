using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace SeamlessLauncher;

/// <summary>Essais de la version anglaise : la table, les recherches, et les textes des sources qui n'y sont pas.</summary>
static class LangTests
{
    /// <summary>Littéraux des sources qui ne sont pas des textes à traduire : noms, polices, formats, fichiers, clés.</summary>
    static readonly HashSet<string> NotTexts = new()
    {
        "BOTW Seamless Coop", "BOTW-Seamless-Coop", "Segoe UI", "Segoe UI Semibold", "DarkMode_Explorer", "uxtheme.dll",
        "dwmapi.dll", "user32.dll", "kernel32.dll", "Consolas", "Ag", "explorer.exe", "savagewind.ini", "prod.keys",
        ".switch", "Co-op\\play\\save", "fr-FR", "en-US", "dd/MM/yyyy", "dd/MM/yyyy à HH:mm", "d MMMM yyyy", "dddd d MMMM yyyy, HH:mm",
        " à HH:mm", "d MMM yyyy", "d MMM yyyy 'at' HH:mm", "HH:mm", "HH:mm:ss", "yyyy-MM-dd", "Français", "English",
        "Français (Canada)", "English (US)", "English (UK)", "Deutsch", "Español", "Español (América)", "Italiano", "Nederlands",
        // (messages du journal ou marques de copies, jamais montrés tels quels)
        "manuelle", "avant-retrait", "avant-restauration", "auto-debut", "auto-fin", "Link",
        // (comparaison avec un titre, format anglais, argument de l'explorateur)
        "Ma partie", "{0}'s adventure", "/select,\"",
    };

    public static void Run()
    {
        var entries = Lang.Entries();
        Tests.Check("anglais : la table se charge", entries.Count > 700);
        var twice = entries.GroupBy(e => e.French).Where(g => g.Count() > 1).Select(g => g.Key).ToList();
        Tests.Check("anglais : aucun texte français en double " + string.Join(" | ", twice), twice.Count == 0);
        string Holes(string s) => string.Join(",", Regex.Matches(s, @"\{(\d)(?::t)?\}").Cast<Match>().Select(m => m.Groups[1].Value).Distinct().OrderBy(x => x));
        var odd = entries.Where(e => Holes(e.French) != Holes(e.English) || e.French.Contains(":t}")).Select(e => e.French).ToList();
        Tests.Check("anglais : mêmes valeurs à insérer des deux côtés " + string.Join(" | ", odd), odd.Count == 0);

        bool before = Lang.English;
        try
        {
            Lang.Set("fr");
            Tests.Check("français : texte rendu tel quel", Lang.T("Héberger une aventure") == "Héberger une aventure" && Lang.T("3 joueurs") == "3 joueurs" && Lang.T(null) == null);
            Lang.Set("en");
            void Is(string french, string english) { var got = Lang.T(french); Tests.Check("anglais : " + french.Replace("\n", " / "), got == english); if (got != english) Console.WriteLine("     reçu : " + got); }
            Is("Héberger une aventure", "Host an adventure");
            Is("Texte que personne ne connaît", "Texte que personne ne connaît");
            Is("La version 0.9.0 est disponible. Tous les joueurs doivent avoir la même.", "Version 0.9.0 is available. All players need the same one.");
            Is("Mode Expert · 13 cœurs · 42 sanctuaires\nCréatures divines : Vah Ruta", "Master Mode · 13 hearts · 42 shrines\nDivine Beasts: Vah Ruta");
            Is("Mode Survie coopérative · jouée 3 h 05, dernière fois il y a 5 min", "Co-op Survival mode · played 3 h 05, last 5 min ago");
            Is("MODE COOPÉRATION LIBRE, CHOISI PAR L'HÔTE", "FREE CO-OP MODE, CHOSEN BY THE HOST");
            Is("Recherche de la partie", "Looking for the game");
            Is("Il manque de la place sur C:\\ : 1,5 Go libres, 20,0 Go nécessaires.", "Not enough space on C:\\: 1,5 GB free, 20,0 GB needed.");
            Is("Le jeu n'est pas encore installé.\n\nL'assistant d'installation s'en occupe.", "The game is not installed yet.\n\nThe setup assistant takes care of it.");
            Is("Bloquer Accueil ?", "Block Accueil?");   // (un pseudo n'est jamais traduit)
            Is("2 joueurs connus", "2 known players");
            Is("  NON  ", "  NO  ");
        }
        finally { Lang.Set(before ? "en" : "fr"); }
        Missing(entries.Select(e => e.French).ToList());
    }

    static void Missing(List<string> keys)
    {
        var root = Environment.GetEnvironmentVariable("SEAMLESS_SOURCE");
        if (string.IsNullOrEmpty(root) || !Directory.Exists(Path.Combine(root, "src"))) { Tests.Check("anglais : sources à relire (SEAMLESS_SOURCE)", false); return; }
        var missing = new List<string>();
        int seen = 0;
        bool before = Lang.English;
        Lang.Set("en");
        foreach (var file in Directory.GetFiles(Path.Combine(root, "src", "Ui"), "*.cs").Concat(Directory.GetFiles(Path.Combine(root, "src", "Core"), "*.cs")))
        {
            var code = File.ReadAllText(file, Encoding.UTF8);
            bool ui = Path.GetFileName(Path.GetDirectoryName(file)) == "Ui";
            // Dans Core, seuls les messages d'UserError sont vérifiés ; dans Ui, tous les littéraux.
            List<(int Start, int End)> Calls(string call) => Regex.Matches(code, call).Cast<Match>().Select(m => (m.Index, Closing(code, m.Index + m.Length))).ToList();
            var spans = ui ? null : Calls(@"new UserError\(");
            var logged = Calls(@"Log\.Write\(");   // (le journal reste en français)
            foreach (var (at, text, pieced) in Literals(code))
            {
                if (spans != null && !spans.Any(s => at > s.Start && at < s.End) || logged.Any(s => at > s.Start && at < s.End)) continue;
                if (NotTexts.Contains(text)) continue;
                foreach (var fragment in Regex.Split(text, "\n| · |\x1"))
                {
                    var f = fragment.Trim();
                    // (sans lettres, ou un mot-clé : « auto », « coop_voice », « .keys »)
                    if (!Regex.IsMatch(f, @"\p{L}{2}") || Regex.IsMatch(f, @"^[a-z0-9_./-]+$") || NotTexts.Contains(f)) continue;
                    seen++;
                    // Un morceau de phrase (concaténation, interpolation) doit se retrouver dans une phrase de la table.
                    if (Lang.Knows(f) || (pieced || f.Length >= 18) && keys.Any(k => k.IndexOf(f, StringComparison.OrdinalIgnoreCase) >= 0)) continue;
                    missing.Add(Path.GetFileName(file) + " : " + f);
                }
            }
        }
        Lang.Set(before ? "en" : "fr");
        foreach (var m in missing) Console.WriteLine("     sans anglais : " + m);
        Tests.Check($"anglais : tous les textes de l'écran sont dans la table ({seen} relus)", missing.Count == 0 && seen > 500);
    }

    static int Closing(string code, int i)
    {
        for (int depth = 1; i < code.Length; i++)
        {
            if (code[i] == '"') { i = Skip(code, i); continue; }
            if (code[i] == '(') depth++;
            else if (code[i] == ')' && --depth == 0) break;
        }
        return i;
    }

    static int Skip(string code, int i)
    {
        bool verbatim = code[i - 1] == '@';
        for (i++; i < code.Length && code[i] != '"'; i++) if (!verbatim && code[i] == '\\') i++;
        return i;
    }

    /// <summary>Les littéraux chaîne d'un source C# : position, texte (trous remplacés par \x1), et s'il n'est qu'un morceau.</summary>
    static List<(int At, string Text, bool Pieced)> Literals(string code)
    {
        var found = new List<(int, string, bool)>();
        int Read(int i)   // i : le guillemet ouvrant ; rend la position du guillemet fermant
        {
            char prefix = i > 0 ? code[i - 1] : ' ', prefix2 = i > 1 ? code[i - 2] : ' ';
            bool interpolated = prefix == '$' || prefix2 == '$' && prefix == '@', verbatim = prefix == '@' || prefix2 == '@' && prefix == '$';
            int before = i - 1;
            while (before >= 0 && (char.IsWhiteSpace(code[before]) || code[before] is '$' or '@')) before--;
            var text = new StringBuilder();
            int start = i;
            for (i++; i < code.Length; i++)
            {
                char c = code[i];
                if (c == '"') { if (verbatim && i + 1 < code.Length && code[i + 1] == '"') { text.Append('"'); i++; continue; } break; }
                if (c == '\\' && !verbatim)
                {
                    char n = code[++i];
                    text.Append(n == 'n' ? '\n' : n == 'r' || n == 't' ? ' ' : n);
                    continue;
                }
                if (interpolated && (c == '{' || c == '}') && code[i + 1] == c) { text.Append(c); i++; continue; }
                if (interpolated && c == '{')
                {
                    for (int depth = 1; depth > 0;)
                    {
                        c = code[++i];
                        if (c == '"') i = Read(i);
                        else if (c is '{' or '(') depth++;
                        else if (c is '}' or ')') depth--;
                    }
                    text.Append('\x1');
                    continue;
                }
                text.Append(c);
            }
            int after = i + 1;
            while (after < code.Length && char.IsWhiteSpace(code[after])) after++;
            bool pieced = interpolated || before >= 0 && code[before] == '+' || after < code.Length && code[after] == '+';
            found.Add((start, text.ToString(), pieced));
            return i;
        }
        for (int i = 0; i < code.Length; i++)
        {
            if (code[i] == '/' && code[i + 1] == '/') while (i < code.Length - 1 && code[i] != '\n') i++;
            else if (code[i] == '/' && code[i + 1] == '*') i = code.IndexOf("*/", i + 2, StringComparison.Ordinal) + 1;
            else if (code[i] == '\'') { for (i++; code[i] != '\''; i++) if (code[i] == '\\') i++; }
            else if (code[i] == '"') i = Read(i);
        }
        return found;
    }
}
