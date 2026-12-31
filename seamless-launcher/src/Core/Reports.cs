using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Threading;

namespace SeamlessLauncher;

public enum ReportConsent { Unasked, Yes, No }

/// <summary>Lecture des fichiers du jeu, qu'il peut être en train d'écrire.</summary>
public static class GameLogs
{
    public static FileStream Open(string path) => new(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete, 1 << 16, FileOptions.SequentialScan);

    public const int Kept = 10;
    const long KeptBytes = 200L << 20;
    /// <summary>
    /// Range un journal que la partie suivante va effacer : compressé, sur ce PC seulement, les dix derniers. Une partie
    /// coupée puis relancée deux fois perdait le sien. Un échec n'empêche jamais de jouer.
    /// </summary>
    public static void Keep(string log, string dir)
    {
        string tmp = null;
        try
        {
            var f = new FileInfo(log);
            if (!f.Exists || f.Length == 0) return;
            Directory.CreateDirectory(dir);
            var to = Path.Combine(dir, $"savagewind-{f.LastWriteTimeUtc:yyyyMMdd-HHmmss}Z.log.gz");
            if (!File.Exists(to))
            {
                tmp = to + ".tmp";
                using (var from = Open(log))
                using (var z = new System.IO.Compression.GZipStream(new FileStream(tmp, FileMode.Create, FileAccess.Write), System.IO.Compression.CompressionLevel.Fastest))
                    from.CopyTo(z, 1 << 16);
                File.Move(tmp, to);
            }
            long all = 0;
            int n = 0;
            foreach (var old in Archived(dir))
                if (++n > Kept || (all += old.Length) > KeptBytes && n > 1) old.Delete();
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { Log.Write("ancien journal du jeu non rangé"); }
        finally { try { if (tmp != null && File.Exists(tmp)) File.Delete(tmp); } catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { } }
    }

    /// <summary>Les journaux rangés, le plus récent d'abord.</summary>
    public static List<FileInfo> Archived(string dir) => !Directory.Exists(dir) ? new List<FileInfo>()
        : new DirectoryInfo(dir).GetFiles("savagewind-*.log.gz").OrderByDescending(f => f.Name, StringComparer.Ordinal).ToList();

    /// <summary>Un journal rangé, décompressé dans un fichier effacé dès qu'on le ferme.</summary>
    public static FileStream OpenArchived(string file, long most)
    {
        var s = new FileStream(Path.Combine(Path.GetTempPath(), Path.GetRandomFileName()), FileMode.CreateNew, FileAccess.ReadWrite, FileShare.None, 1 << 16, FileOptions.DeleteOnClose);
        try
        {
            using var z = new System.IO.Compression.GZipStream(Open(file), System.IO.Compression.CompressionMode.Decompress);
            var b = new byte[1 << 16];
            for (int n; s.Length < most && (n = z.Read(b, 0, b.Length)) > 0;) s.Write(b, 0, n);
            return s;
        }
        catch { s.Dispose(); throw; }
    }

    /// <summary>Nombre d'octets jusqu'à la fin de la dernière ligne complète.</summary>
    public static long Complete(Stream s)
    {
        var b = new byte[1 << 16];
        for (long end = s.Length; end > 0;)
        {
            int n = (int)Math.Min(b.Length, end);
            s.Position = end - n;
            for (int got = 0; got < n;)
            {
                int r = s.Read(b, got, n - got);
                if (r <= 0) return 0;
                got += r;
            }
            for (int i = n - 1; i >= 0; i--) if (b[i] == '\n') return end - n + i + 1;
            end -= n;
        }
        return 0;
    }

    /// <summary>Les lignes des « length » premiers octets.</summary>
    public static IEnumerable<string> Lines(Stream s, long length)
    {
        s.Position = 0;
        using var r = new StreamReader(new Head(s, length), Files.Utf8, true, 1 << 16, true);
        for (var line = r.ReadLine(); line != null; line = r.ReadLine()) yield return line;
    }

    sealed class Head : Stream
    {
        readonly Stream _s; long _left;
        public Head(Stream s, long length) { _s = s; _left = length; }
        public override int Read(byte[] b, int o, int n)
        {
            int r = _s.Read(b, o, (int)Math.Min(n, _left));
            _left -= r;
            return r;
        }
        public override bool CanRead => true;
        public override bool CanSeek => false;
        public override bool CanWrite => false;
        public override long Length => throw new NotSupportedException();
        public override long Position { get => throw new NotSupportedException(); set => throw new NotSupportedException(); }
        public override void Flush() { }
        public override long Seek(long o, SeekOrigin w) => throw new NotSupportedException();
        public override void SetLength(long v) => throw new NotSupportedException();
        public override void Write(byte[] b, int o, int n) => throw new NotSupportedException();
    }
}

/// <summary>
/// Les rapports de diagnostic (telemetry/CONTRACT.md) : accord du joueur, file d'envoi compressée dans le dossier du lanceur,
/// nouveaux essais, liste de ce qui a été envoyé. Rien ne part sans un « oui » explicite et une adresse de serveur.
/// </summary>
public sealed class ReportCenter
{
    public const long QueueLimit = 200L << 20;
    public const long MaxBody = 16L << 20, MaxPlain = 256L << 20;
    static readonly int[] Delays = { 1, 5, 15, 60 };   // (minutes, puis toutes les 6 h)
    const int GiveUpDays = 14, ForgetDays = 60;

    readonly LauncherSettings _s;
    readonly Func<string> _url, _key, _playDir;
    public Func<DateTime> Clock = () => DateTime.UtcNow;
    public Func<bool> GameRunning = GameInstall.GameRunning;
    public Func<IEnumerable<string>> Names = () => Enumerable.Empty<string>();
    public Func<IEnumerable<string>> Secrets = () => Enumerable.Empty<string>();
    public long Limit = QueueLimit;
    internal bool Manual = false;   // (essais : sans le fil d'arrière-plan)

    readonly object _work = new(), _state = new(), _meta = new();
    readonly ConcurrentQueue<(string Dir, string Reason, int? Exit)> _asks = new();
    readonly AutoResetEvent _wake = new(false);
    readonly ManualResetEventSlim _closed = new(false);
    volatile bool _closing;
    Thread _thread;
    HttpWebRequest _sending;
    DateTime _interval = DateTime.MinValue;

    public ReportCenter(LauncherSettings s, Func<string> url, Func<string> key, Func<string> playDir)
    {
        _s = s; _url = url; _key = key; _playDir = playDir;
    }

    public static string Folder => Path.Combine(AppPaths.Data, "report-queue");
    static string StateFile => Path.Combine(AppPaths.Data, "report-state.ini");

    /// <summary>https seulement (http accepté vers ce PC, pour les essais) ; vide si l'adresse ne convient pas.</summary>
    public static string CleanUrl(string url)
    {
        if (!Uri.TryCreate((url ?? "").Trim(), UriKind.Absolute, out var u)) return "";
        bool ok = u.Scheme == Uri.UriSchemeHttps || u.Scheme == Uri.UriSchemeHttp && u.IsLoopback;
        return ok && u.UserInfo == "" && u.Query == "" && u.Fragment == "" ? u.AbsoluteUri.TrimEnd('/') : "";
    }

    public static string CleanKey(string key)
    {
        var k = (key ?? "").Trim();
        return k.Length <= 200 && k.All(c => c > ' ' && c < 127) ? k : "";
    }

    public string Url => _url() ?? "";

    // ---- Accord ----

    /// <summary>Un « oui » vaut pour l'adresse montrée au joueur : si elle change, la question est reposée.</summary>
    public ReportConsent Consent => _s.ReportConsent == "no" ? ReportConsent.No
        : _s.ReportConsent == "yes" && _s.ReportConsentFor == Url ? ReportConsent.Yes : ReportConsent.Unasked;

    public bool Sending => Url != "" && Consent == ReportConsent.Yes;
    public bool ShouldAsk => Url != "" && Consent == ReportConsent.Unasked;

    public void SetConsent(bool yes)
    {
        bool was = Sending;
        if (yes)
        {
            if (was) return;
            CancelQueue();   // (rien de ce qui attendait sous un autre accord ne part)
            _s.ReportConsentFor = Url;
            _s.ReportSince = Unix(Clock()).ToString(CultureInfo.InvariantCulture);
            _s.ReportConsent = "yes";
            _s.Save();
            Start();
        }
        else
        {
            _s.ReportConsent = "no";
            _s.ReportConsentFor = "";
            _s.Save();
            CancelQueue();
        }
        Log.Write("rapports de diagnostic : " + (yes ? "activés" : "désactivés"));
    }

    void CancelQueue()
    {
        lock (_meta)
        {
            try { _sending?.Abort(); } catch (NotSupportedException) { }
            if (!Directory.Exists(Folder)) return;
            foreach (var f in Directory.GetFiles(Folder))
                if (!f.EndsWith(".lock", StringComparison.Ordinal)) Delete(f);
        }
    }

    // ---- Déclenchements ----

    /// <summary>Demande, sans attendre, de ramasser les journaux. reason : quit, leave, launcher, lost, interval.</summary>
    public void Request(string reason, int? exitCode = null)
    {
        if (!Sending) return;
        _asks.Enqueue((_playDir(), reason, exitCode));
        Start();
        _wake.Set();
    }

    public void Start()
    {
        lock (_asks)
        {
            if (_thread != null || Manual || !Sending) return;
            _thread = new Thread(Loop) { IsBackground = true, Priority = ThreadPriority.BelowNormal, Name = "rapports" };
            _thread.Start();
        }
    }

    /// <summary>À la fermeture du lanceur : une courte chance de partir ; le reste attendra le prochain démarrage.</summary>
    public void Close(int graceMs)
    {
        if (!Sending) return;
        Request("launcher");
        _closing = true;
        _wake.Set();
        _closed.Wait(graceMs);
    }

    void Loop()
    {
        for (;;)
        {
            try
            {
                Gather();
                Interval();
                Pump();
            }
            catch (Exception e) when (!(e is OutOfMemoryException)) { Log.Write("rapports : " + e.GetType().Name + " " + e.Message); }
            if (_closing && _asks.IsEmpty) { _closed.Set(); return; }
            if (_asks.IsEmpty) _wake.WaitOne(30000);
        }
    }

    void Gather()
    {
        while (_asks.TryDequeue(out var a)) Collect(a.Dir, a.Reason, a.Exit);
    }

    internal void Interval()
    {
        int minutes = _s.ReportInterval;
        if (minutes <= 0 || !GameRunning() || _interval == DateTime.MinValue) { _interval = Clock(); return; }
        if (Clock() - _interval < TimeSpan.FromMinutes(Math.Max(15, minutes))) return;
        _interval = Clock();
        Collect(_playDir(), "interval");
    }

    // ---- Ramassage ----

    FileStream Lock(int waitMs)
    {
        Directory.CreateDirectory(Folder);
        for (var end = DateTime.UtcNow.AddMilliseconds(waitMs); ; Thread.Sleep(100))
            try { return new FileStream(Path.Combine(Folder, ".lock"), FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None); }
            catch (IOException) { if (DateTime.UtcNow >= end) return null; }
    }

    /// <summary>Met dans la file ce qui est nouveau : évènements et journal texte nettoyé de chaque lancement du jeu.</summary>
    public void Collect(string playDir, string reason, int? exitCode = null)
    {
        if (!Sending || string.IsNullOrEmpty(playDir)) return;
        var diag = Path.Combine(playDir, "diag");
        lock (_work)
        {
            using var held = Lock(2000);
            if (held == null || !Directory.Exists(diag)) return;
            foreach (var f in Directory.GetFiles(Folder, "*.tmp")) Delete(f);
            var runs = Directory.GetFiles(diag, "run-*.jsonl").OrderByDescending(Path.GetFileName, StringComparer.Ordinal).ToList();
            long since = long.TryParse(_s.ReportSince, out var v) ? v : long.MaxValue;
            var scrub = Scrubber.For(_s, Names(), Secrets());
            var state = IniFile.Load(StateFile);
            Prune(state, runs);
            for (int i = 0; i < runs.Count && Sending; i++)
            {
                try
                {
                    // (seuls les lancements d'après l'accord ; « 2 » : le nom du fichier s'arrête à la seconde)
                    if (Started(runs[i]) is not { } began || Unix(began) < since - 2) continue;
                    bool live = i == 0 && exitCode == null && GameRunning();
                    if (!Head(runs[i], out var run, out var player, out long length, out bool ended) || state["gone." + run] != null) continue;
                    var why = !live && (!ended || i == 0 && exitCode is int c && c != 0) ? "crash" : reason;
                    Queue(state, run, "events", player, runs[i], length, !live, why, scrub.Event);
                    if (i > 1) continue;
                    var log = Path.Combine(playDir, i == 0 ? "savagewind.log" : "savagewind.prev.log");
                    var info = new FileInfo(log);
                    if (!info.Exists || !live && info.LastWriteTimeUtc < began.AddSeconds(-10)) continue;
                    if (i == 1 && Started(runs[0]) is { } next && info.LastWriteTimeUtc > next.AddSeconds(10)) continue;
                    long size;
                    using (var s = GameLogs.Open(log)) size = GameLogs.Complete(s);
                    Queue(state, run, "log", player, log, size, !live, why, scrub.Line);
                }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { Log.Write("rapport non préparé : " + e.Message); }
            }
            Trim();
        }
    }

    static DateTime? Started(string file)
    {
        var n = Path.GetFileName(file);
        return n.Length > 19 && DateTime.TryParseExact(n.Substring(4, 15), "yyyyMMdd-HHmmss", CultureInfo.InvariantCulture, DateTimeStyles.AssumeUniversal | DateTimeStyles.AdjustToUniversal, out var d) ? d : null;
    }

    static bool IsHex(string s, int length) => s != null && s.Length == length && s.All(Uri.IsHexDigit);

    static Dictionary<string, object> Parse(string line)
    {
        try { return Json.Parse(line) as Dictionary<string, object>; }
        catch (Exception e) when (e is FormatException || e is OverflowException) { return null; }
    }

    static bool Head(string file, out string run, out string player, out long length, out bool ended)
    {
        run = player = ""; ended = false;
        using var s = GameLogs.Open(file);
        length = GameLogs.Complete(s);
        if (length == 0) return false;
        var head = Parse(GameLogs.Lines(s, Math.Min(length, 4096)).FirstOrDefault() ?? "");
        run = head.Str("run"); player = head.Str("player");
        if (head.Str("k") != "head" || !IsHex(run, 32) || !IsHex(player, 16)) return false;
        var tail = new byte[(int)Math.Min(length, 4096)];
        s.Position = length - tail.Length;
        int n = 0;
        for (int r; n < tail.Length && (r = s.Read(tail, n, tail.Length - n)) > 0;) n += r;
        var last = Files.Utf8.GetString(tail, 0, n).TrimEnd('\r', '\n');
        ended = Parse(last.Substring(last.LastIndexOf('\n') + 1)).Str("k") == "end";
        return true;
    }

    void Queue(IniFile state, string run, string part, string player, string source, long length, bool final, string reason, Func<string, string> clean)
    {
        if (length <= 0) return;
        var done = (state["done." + run + "." + part] ?? "").Split(',');
        if (done.Length == 2 && long.TryParse(done[0], out var had) && had >= length && (!final || done[1] == "1")) return;
        if (length > MaxPlain) { Mark(run, part, length, final); return; }

        var path = Path.Combine(Folder, run + "." + part + ".gz");
        var tmp = path + ".tmp";
        using (var s = GameLogs.Open(source))
        using (var file = new FileStream(tmp, FileMode.Create, FileAccess.Write))
        using (var gz = new GZipStream(file, CompressionLevel.Optimal))
        using (var w = new StreamWriter(gz, Files.Utf8, 1 << 16) { NewLine = "\n" })
            foreach (var line in GameLogs.Lines(s, length)) w.WriteLine(clean(line));
        var size = new FileInfo(tmp).Length;
        if (size > MaxBody) { Delete(tmp); Mark(run, part, length, final); Log.Write("rapport trop gros, non envoyé"); return; }

        lock (_meta)
        {
            if (!Sending) { Delete(tmp); return; }
            var meta = Path.ChangeExtension(path, ".ini");
            var m = IniFile.Load(meta);   // (les attentes d'un envoi précédent restent)
            Delete(path);
            File.Move(tmp, path);
            m["player"] = player; m["final"] = final ? "1" : "0"; m["reason"] = reason;
            m["sha"] = Files.Sha256(path);
            m["created"] = Unix(Clock()).ToString(CultureInfo.InvariantCulture);
            m.Save(meta);
        }
        Mark(run, part, length, final);
        state["done." + run + "." + part] = length + "," + (final ? "1" : "0");
    }

    // ---- État ----

    void State(Action<IniFile> change)
    {
        lock (_state)
        {
            var ini = IniFile.Load(StateFile);
            change(ini);
            ini.Save(StateFile);
        }
    }

    void Mark(string run, string part, long length, bool final) => State(i => i["done." + run + "." + part] = length + "," + (final ? "1" : "0"));

    /// <summary>Oublie ce qui ne peut plus servir : journaux effacés par le jeu, envois que le serveur ne garde plus.</summary>
    void Prune(IniFile seen, List<string> runs)
    {
        var old = Unix(Clock()) - ForgetDays * 86400L;
        var here = runs.Select(Path.GetFileName).ToList();
        var stale = seen.All().Select(p => p.Key).Where(k =>
        {
            var parts = k.Split('.');
            if (parts[0] == "sent") return long.TryParse((seen[k] ?? "").Split('|').Last(), out var t) && t < old;
            if (parts[0] is not ("done" or "gone")) return false;
            return parts.Length > 1 && !here.Any(f => f.IndexOf(parts[1], StringComparison.Ordinal) >= 0);
        }).ToList();
        // (le nom du fichier ne porte pas toujours l'identifiant entier : on ne fait le ménage que s'il y en a beaucoup)
        if (seen.All().Count() < 400 || stale.Count == 0) return;
        State(i => { foreach (var k in stale) i[k] = null; });
    }

    IEnumerable<(string Path, IniFile Meta, long Created)> Entries()
    {
        if (!Directory.Exists(Folder)) yield break;
        foreach (var f in Directory.GetFiles(Folder, "*.gz"))
        {
            IniFile m;
            try { m = IniFile.Load(Path.ChangeExtension(f, ".ini")); }
            catch (IOException) { continue; }
            yield return (f, m, long.TryParse(m["created"], out var c) ? c : 0);
        }
    }

    public int Pending => Entries().Count();

    static void Delete(string file)
    {
        try { File.Delete(file); }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { }
    }

    static void Drop(string gz) { Delete(gz); Delete(Path.ChangeExtension(gz, ".ini")); }

    /// <summary>La file ne dépasse pas sa taille : le plus ancien part en premier.</summary>
    void Trim()
    {
        var all = Entries().Select(e => (e.Path, e.Created, Size: new FileInfo(e.Path).Length)).OrderBy(e => e.Created).ToList();
        long total = all.Sum(e => e.Size);
        foreach (var e in all)
        {
            if (total <= Limit) break;
            Drop(e.Path);
            total -= e.Size;
        }
    }

    // ---- Envoi ----

    static long Unix(DateTime d) => new DateTimeOffset(d.ToUniversalTime()).ToUnixTimeSeconds();

    /// <summary>Envoie ce qui est dû, un fichier à la fois (le verrou empêche deux envois, même de deux lanceurs).</summary>
    public void Pump()
    {
        if (!Sending) return;
        lock (_work)
        {
            using var held = Lock(0);
            if (held == null) return;
            foreach (var e in Entries().OrderBy(e => e.Created).ToList())
            {
                if (!Sending) return;
                long now = Unix(Clock());
                if (now - e.Created > GiveUpDays * 86400L) { Drop(e.Path); continue; }
                var meta = Path.ChangeExtension(e.Path, ".ini");
                var m = IniFile.Load(meta);   // (relu : un « Retry-After » a pu reculer les autres)
                if (long.TryParse(m["next"], out var next) && next > now) continue;
                Send(e.Path, m);
                if (!_asks.IsEmpty) return;   // (ramasser d'abord : les envois peuvent attendre)
            }
        }
    }

    void Send(string gz, IniFile m)
    {
        var name = Path.GetFileNameWithoutExtension(gz).Split('.');
        if (name.Length != 2 || !IsHex(name[0], 32) || name[1] is not ("events" or "log") || !File.Exists(gz)) { Drop(gz); return; }
        string run = name[0], url = Url, token = Token(run), sha = m["sha"] ?? "";
        int status = 0, retryAfter = 0;
        try
        {
            var r = Request("POST", $"{url}/v1/reports/{run}/{name[1]}", _key());
            r.ContentType = "application/gzip";
            r.Headers["X-Report-Sha256"] = sha;
            r.Headers["X-Report-Player"] = m["player"] ?? "";
            r.Headers["X-Report-Final"] = m["final"] == "1" ? "1" : "0";
            r.Headers["X-Report-Reason"] = m["reason"] ?? "quit";
            r.Headers["X-Report-Delete-Hash"] = Hash(token);
            // (noté avant l'envoi : si la réponse se perd, le joueur peut quand même reprendre son rapport)
            State(i => i["sent." + run] = url + "|" + Unix(Clock()));
            using var file = new FileStream(gz, FileMode.Open, FileAccess.Read, FileShare.Read | FileShare.Delete);
            r.ContentLength = file.Length;
            r.AllowWriteStreamBuffering = false;
            lock (_meta)
            {
                if (!Sending) return;
                _sending = r;
            }
            using (var to = r.GetRequestStream()) file.CopyTo(to, 1 << 16);
            using var answer = (HttpWebResponse)r.GetResponse();
            status = (int)answer.StatusCode;
        }
        catch (WebException e)
        {
            if (e.Response is HttpWebResponse bad)
                using (bad)
                {
                    status = (int)bad.StatusCode;
                    retryAfter = RetryAfter(bad.Headers["Retry-After"]);
                }
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is InvalidOperationException || e is ProtocolViolationException) { Log.Write("rapport non envoyé : " + e.Message); }
        finally { lock (_meta) _sending = null; }

        lock (_meta)
        {
            var meta = Path.ChangeExtension(gz, ".ini");
            if (!File.Exists(gz) || !Sending) return;   // (annulé pendant l'envoi)
            if (status is 200 or 201) { Drop(gz); Log.Write("rapport de diagnostic envoyé"); return; }
            if (status is 400 or 413) { Drop(gz); Log.Write("rapport refusé par le serveur (" + status + "), abandonné"); return; }
            int tries = int.TryParse(m["attempts"], out var a) ? a : 0;
            long wait = retryAfter > 0 ? retryAfter : (tries < Delays.Length ? Delays[tries] : 360) * 60L;
            long next = Unix(Clock()) + wait;
            m["attempts"] = (tries + 1).ToString(CultureInfo.InvariantCulture);
            m["next"] = next.ToString(CultureInfo.InvariantCulture);
            m.Save(meta);
            if (status == 429)   // (la limite vaut pour tout ce que nous avons à envoyer)
                foreach (var other in Entries().ToList())
                    if (!long.TryParse(other.Meta["next"], out var was) || was < next)
                    {
                        other.Meta["next"] = next.ToString(CultureInfo.InvariantCulture);
                        other.Meta.Save(Path.ChangeExtension(other.Path, ".ini"));
                    }
            Log.Write("rapport gardé pour plus tard" + (status == 0 ? " (serveur injoignable)" : " (réponse " + status + ")"));
        }
    }

    int RetryAfter(string header)
    {
        if (string.IsNullOrEmpty(header)) return 0;
        double s = int.TryParse(header, out var n) ? n
            : DateTimeOffset.TryParse(header, CultureInfo.InvariantCulture, DateTimeStyles.None, out var at) ? (at.UtcDateTime - Clock()).TotalSeconds : 0;
        return (int)Math.Max(0, Math.Min(s, GiveUpDays * 86400));
    }

    static HttpWebRequest Request(string method, string url, string key)
    {
        ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
        var r = (HttpWebRequest)WebRequest.Create(url);
        r.Method = method;
        r.AllowAutoRedirect = false;   // (jamais vers une autre adresse que celle acceptée)
        r.UserAgent = "BOTW-Seamless-Coop-Launcher";
        r.Timeout = 30000;
        r.ReadWriteTimeout = 30000;
        r.KeepAlive = false;
        if (!string.IsNullOrEmpty(key)) r.Headers["X-Report-Key"] = key;
        return r;
    }

    static string Hash(string token)
    {
        using var h = SHA256.Create();
        return Files.Hex(h.ComputeHash(Files.Utf8.GetBytes(token)));
    }

    string Token(string run)
    {
        lock (_state)
        {
            var i = IniFile.Load(StateFile);
            if (i["token." + run] is { Length: 64 } t) return t;
            var b = new byte[32];
            using (var r = RandomNumberGenerator.Create()) r.GetBytes(b);
            i["token." + run] = Files.Hex(b);
            i.Save(StateFile);
            return Files.Hex(b);
        }
    }

    // ---- Reprendre ses rapports ----

    /// <summary>Les lancements dont quelque chose a été envoyé, et pas encore repris.</summary>
    public int SentCount
    {
        get { lock (_state) return IniFile.Load(StateFile).All().Count(p => p.Key.StartsWith("sent.", StringComparison.Ordinal)); }
    }

    /// <summary>Demande au serveur d'effacer tout ce qui a été envoyé. Fonctionne même si l'envoi est désactivé.</summary>
    public (int Removed, int Failed) DeleteSent()
    {
        using var held = Lock(40000);
        if (held == null) throw new UserError("Un envoi est en cours. Réessayez dans un instant.");
        int removed = 0, failed = 0;
        var ini = IniFile.Load(StateFile);
        foreach (var p in ini.All().Where(p => p.Key.StartsWith("sent.", StringComparison.Ordinal)).ToList())
        {
            var run = p.Key.Substring(5);
            var url = CleanUrl(p.Value.Split('|')[0]);
            if (!IsHex(run, 32) || url == "" || ini["token." + run] is not { } token) continue;
            // (plus rien de ce lancement ne partira, même si le serveur ne répond pas maintenant)
            State(i => i["gone." + run] = "1");
            foreach (var part in new[] { "events", "log" }) Drop(Path.Combine(Folder, run + "." + part + ".gz"));
            int status = 0;
            try
            {
                var r = Request("DELETE", $"{url}/v1/reports/{run}", url == Url ? _key() : "");
                r.Headers["X-Report-Delete"] = token;
                using var answer = (HttpWebResponse)r.GetResponse();
                status = (int)answer.StatusCode;
            }
            catch (WebException e) { if (e.Response is HttpWebResponse bad) using (bad) status = (int)bad.StatusCode; }
            if (status is >= 200 and < 300 || status == 404)
            {
                State(i => { i["sent." + run] = null; i["token." + run] = null; });
                removed++;
            }
            else failed++;
        }
        return (removed, failed);
    }
}
