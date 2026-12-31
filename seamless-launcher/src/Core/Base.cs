using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;

namespace SeamlessLauncher;

/// <summary>Erreur destinée au joueur : son message est affiché tel quel.</summary>
public sealed class UserError : Exception
{
    public UserError(string message) : base(message) { }
    public UserError(string message, Exception inner) : base(message, inner) { }
}

/// <summary>Où le lanceur range ses propres données. Mode portable : à côté de l'exécutable.</summary>
public static class AppPaths
{
    public const string AppName = "BOTW Seamless Coop";
    public const string ModFolder = "BOTW-Seamless-Coop";
    public const string PortableMarker = "portable.txt";

    public static string Exe => System.Reflection.Assembly.GetExecutingAssembly().Location;
    public static string ExeDir => Path.GetDirectoryName(Exe) ?? ".";
    public static bool Portable => File.Exists(Path.Combine(ExeDir, PortableMarker));

    static string _data;
    public static string Data
    {
        get
        {
            if (_data == null)
            {
                var forced = Environment.GetEnvironmentVariable("SEAMLESS_LAUNCHER_DATA");
                _data = !string.IsNullOrEmpty(forced) ? forced
                    : Portable ? Path.Combine(ExeDir, "data")
                    : Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), ModFolder);
            }
            Directory.CreateDirectory(_data);
            return _data;
        }
        set => _data = value;
    }

    public static string SettingsFile => Path.Combine(Data, "launcher.ini");
    public static string LogFile => Path.Combine(Data, "launcher.log");
    public static string Versions => Path.Combine(Data, "versions");
    public static string Backups => Path.Combine(Data, "backups");
    public static string Reports => Path.Combine(Data, "reports");
}

/// <summary>Version « 0.9.0-beta.1 », comparée selon semver (une bêta précède la version finale).</summary>
public sealed class SemVer : IComparable<SemVer>
{
    public readonly int Major, Minor, Patch;
    public readonly string Pre;
    SemVer(int a, int b, int c, string pre) { Major = a; Minor = b; Patch = c; Pre = pre; }

    public static SemVer Parse(string text)
    {
        var t = (text ?? "").Trim();
        if (t.StartsWith("v", StringComparison.OrdinalIgnoreCase)) t = t.Substring(1);
        string pre = "";
        int dash = t.IndexOf('-');
        if (dash >= 0) { pre = t.Substring(dash + 1); t = t.Substring(0, dash); }
        var p = t.Split('.');
        if (p.Length != 3 || pre.Any(c => !(char.IsLetterOrDigit(c) || c == '.' || c == '-')) || (dash >= 0 && pre == "")) return null;
        var n = new int[3];
        for (int i = 0; i < 3; i++)
            if (!int.TryParse(p[i], NumberStyles.None, CultureInfo.InvariantCulture, out n[i])) return null;
        return new SemVer(n[0], n[1], n[2], pre);
    }

    public int CompareTo(SemVer o)
    {
        if (o == null) return 1;
        int c = Major.CompareTo(o.Major);
        if (c == 0) c = Minor.CompareTo(o.Minor);
        if (c == 0) c = Patch.CompareTo(o.Patch);
        if (c != 0 || Pre == o.Pre) return c;
        if (Pre == "") return 1;
        if (o.Pre == "") return -1;
        string[] a = Pre.Split('.'), b = o.Pre.Split('.');
        for (int i = 0; i < Math.Min(a.Length, b.Length); i++)
        {
            bool na = int.TryParse(a[i], out var x), nb = int.TryParse(b[i], out var y);
            c = na && nb ? x.CompareTo(y) : na ? -1 : nb ? 1 : string.CompareOrdinal(a[i], b[i]);
            if (c != 0) return c;
        }
        return a.Length.CompareTo(b.Length);
    }

    public override string ToString() => $"{Major}.{Minor}.{Patch}{(Pre == "" ? "" : "-" + Pre)}";
}

/// <summary>Journal du lanceur (fichier + abonnés) ; jamais de mot de passe ni de pseudonyme.</summary>
public static class Log
{
    static readonly object Gate = new();
    public static event Action<string> Line;

    public static void Write(string text)
    {
        lock (Gate)
        {
            try
            {
                var f = new FileInfo(AppPaths.LogFile);
                if (f.Exists && f.Length > 1024 * 1024)
                {
                    var old = AppPaths.LogFile + ".old";
                    File.Delete(old);
                    f.MoveTo(old);
                }
                File.AppendAllText(AppPaths.LogFile, $"{DateTime.UtcNow:yyyy-MM-dd HH:mm:ss}Z {text}{Environment.NewLine}", new UTF8Encoding(false));
            }
            catch (IOException) { }
            catch (UnauthorizedAccessException) { }
        }
        Line?.Invoke(text);
    }
}

public static class Files
{
    public static readonly UTF8Encoding Utf8 = new(false);

    /// <summary>Écrit à côté puis échange : une coupure laisse l'ancien fichier entier.</summary>
    public static void WriteAtomic(string path, string text)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(path));
        var tmp = path + ".new";
        File.WriteAllText(tmp, text, Utf8);
        if (File.Exists(path)) File.Replace(tmp, path, null);
        else File.Move(tmp, path);
    }

    public static string Sha256(string path)
    {
        using var s = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read, 1 << 20, FileOptions.SequentialScan);
        using var h = SHA256.Create();
        return Hex(h.ComputeHash(s));
    }

    public static string Hex(byte[] b) => string.Concat(b.Select(x => x.ToString("x2")));

    public static void DeleteTree(string path)
    {
        if (!Directory.Exists(path)) return;
        foreach (var f in Directory.EnumerateFiles(path, "*", SearchOption.AllDirectories))
        {
            var a = File.GetAttributes(f);
            if ((a & FileAttributes.ReadOnly) != 0) File.SetAttributes(f, a & ~FileAttributes.ReadOnly);
        }
        Directory.Delete(path, true);
    }

    public static void CopyTree(string from, string to)
    {
        Directory.CreateDirectory(to);
        foreach (var d in Directory.GetDirectories(from, "*", SearchOption.AllDirectories))
            Directory.CreateDirectory(Path.Combine(to, Relative(from, d)));
        foreach (var f in Directory.GetFiles(from, "*", SearchOption.AllDirectories))
            File.Copy(f, Path.Combine(to, Relative(from, f)), true);
    }

    public static string Relative(string root, string path)
    {
        var r = Path.GetFullPath(root).TrimEnd('\\') + "\\";
        var p = Path.GetFullPath(path);
        if (!p.StartsWith(r, StringComparison.OrdinalIgnoreCase)) throw new IOException("Chemin hors du dossier : " + path);
        return p.Substring(r.Length);
    }

    public static bool Same(string a, string b) => !string.IsNullOrEmpty(a) && !string.IsNullOrEmpty(b)
        && string.Equals(Path.GetFullPath(a).TrimEnd('\\'), Path.GetFullPath(b).TrimEnd('\\'), StringComparison.OrdinalIgnoreCase);

    public static string Size(long n) => n >= 1L << 30 ? $"{n / 1073741824.0:0.0} Go" : n >= 1 << 20 ? $"{n / 1048576.0:0.0} Mo" : $"{Math.Max(1, n / 1024)} Ko";
}

/// <summary>Fichier « clé = valeur ». Les lignes inconnues, les commentaires et l'ordre sont conservés.</summary>
public sealed class IniFile
{
    readonly List<string> _lines = new();

    public static IniFile Load(string path)
    {
        var ini = new IniFile();
        if (File.Exists(path)) ini._lines.AddRange(File.ReadAllLines(path, Files.Utf8));
        return ini;
    }

    static bool Split(string line, out string key, out string value)
    {
        key = value = null;
        var t = line.Trim();
        int eq = t.IndexOf('=');
        if (eq <= 0 || t[0] == '#' || t[0] == ';') return false;
        key = t.Substring(0, eq).Trim();
        value = t.Substring(eq + 1).Trim();
        return true;
    }

    public string this[string key]
    {
        get
        {
            string found = null;
            foreach (var l in _lines)
                if (Split(l, out var k, out var v) && k == key) found = v;  // (le jeu garde la dernière)
            return found;
        }
        set
        {
            if (value != null && value.IndexOfAny(new[] { '\r', '\n', '\0' }) >= 0) throw new ArgumentException("valeur sur plusieurs lignes");
            bool done = false;
            for (int i = _lines.Count - 1; i >= 0; i--)
            {
                if (!Split(_lines[i], out var k, out _) || k != key) continue;
                if (value == null || done) _lines.RemoveAt(i);
                else _lines[i] = $"{key} = {value}";
                done = true;
            }
            if (!done && value != null) _lines.Add($"{key} = {value}");
        }
    }

    public IEnumerable<KeyValuePair<string, string>> All()
    {
        foreach (var l in _lines)
            if (Split(l, out var k, out var v)) yield return new KeyValuePair<string, string>(k, v);
    }

    public void Save(string path) => Files.WriteAtomic(path, string.Join("\r\n", _lines) + "\r\n");
}

/// <summary>Petit lecteur JSON strict (objets, listes, textes, nombres) : évite de charger une grosse bibliothèque.</summary>
public static class Json
{
    public static object Parse(string text)
    {
        int i = 0;
        var v = Value(text, ref i, 0);
        Space(text, ref i);
        if (i != text.Length) throw new FormatException("JSON : texte après la fin");
        return v;
    }

    static void Space(string s, ref int i) { while (i < s.Length && " \t\r\n".IndexOf(s[i]) >= 0) i++; }

    static object Value(string s, ref int i, int depth)
    {
        if (depth > 32) throw new FormatException("JSON : trop profond");
        Space(s, ref i);
        if (i >= s.Length) throw new FormatException("JSON : fin inattendue");
        char c = s[i];
        if (c == '{')
        {
            var o = new Dictionary<string, object>();
            i++; Space(s, ref i);
            if (i < s.Length && s[i] == '}') { i++; return o; }
            for (;;)
            {
                Space(s, ref i);
                var k = Text(s, ref i);
                Space(s, ref i); Expect(s, ref i, ':');
                o[k] = Value(s, ref i, depth + 1);
                Space(s, ref i);
                if (i < s.Length && s[i] == ',') { i++; continue; }
                Expect(s, ref i, '}');
                return o;
            }
        }
        if (c == '[')
        {
            var a = new List<object>();
            i++; Space(s, ref i);
            if (i < s.Length && s[i] == ']') { i++; return a; }
            for (;;)
            {
                a.Add(Value(s, ref i, depth + 1));
                Space(s, ref i);
                if (i < s.Length && s[i] == ',') { i++; continue; }
                Expect(s, ref i, ']');
                return a;
            }
        }
        if (c == '"') return Text(s, ref i);
        foreach (var (w, val) in new (string, object)[] { ("true", true), ("false", false), ("null", null) })
            if (string.CompareOrdinal(s, i, w, 0, w.Length) == 0) { i += w.Length; return val; }
        int st = i;
        while (i < s.Length && "+-.eE0123456789".IndexOf(s[i]) >= 0) i++;
        if (st == i || !double.TryParse(s.Substring(st, i - st), NumberStyles.Float, CultureInfo.InvariantCulture, out var d))
            throw new FormatException("JSON : valeur illisible");
        return d;
    }

    static void Expect(string s, ref int i, char c)
    {
        if (i >= s.Length || s[i] != c) throw new FormatException("JSON : « " + c + " » attendu");
        i++;
    }

    static string Text(string s, ref int i)
    {
        Expect(s, ref i, '"');
        var b = new StringBuilder();
        while (i < s.Length && s[i] != '"')
        {
            char c = s[i++];
            if (c != '\\') { b.Append(c); continue; }
            if (i >= s.Length) break;
            c = s[i++];
            int k = "nrtbf".IndexOf(c);
            if (k >= 0) b.Append("\n\r\t\b\f"[k]);
            else if (c == 'u' && i + 4 <= s.Length) { b.Append((char)int.Parse(s.Substring(i, 4), NumberStyles.HexNumber, CultureInfo.InvariantCulture)); i += 4; }
            else b.Append(c);
        }
        Expect(s, ref i, '"');
        return b.ToString();
    }

    public static string Quote(string s)
    {
        var b = new StringBuilder("\"");
        foreach (var c in s ?? "")
            if (c == '"' || c == '\\') b.Append('\\').Append(c);
            else if (c < ' ') b.Append("\\u").Append(((int)c).ToString("x4"));
            else b.Append(c);
        return b.Append('"').ToString();
    }

    public static string Str(this Dictionary<string, object> o, string key) => o != null && o.TryGetValue(key, out var v) ? v as string ?? "" : "";
    public static long Num(this Dictionary<string, object> o, string key) => o != null && o.TryGetValue(key, out var v) && v is double d ? (long)d : 0;
    public static bool Flag(this Dictionary<string, object> o, string key) => o != null && o.TryGetValue(key, out var v) && v is bool b && b;
    public static Dictionary<string, object> Obj(this Dictionary<string, object> o, string key) => o != null && o.TryGetValue(key, out var v) ? v as Dictionary<string, object> : null;
    public static List<object> Arr(this Dictionary<string, object> o, string key) => o != null && o.TryGetValue(key, out var v) && v is List<object> l ? l : new List<object>();
}
