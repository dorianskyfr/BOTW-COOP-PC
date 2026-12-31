using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Threading;

namespace SeamlessLauncher;

/// <summary>Essais des rapports de diagnostic : faux journaux, faux serveur sur ce PC, horloge réglable.</summary>
static class ReportsTests
{
    static Action<string, bool> _check;
    static void Check(string n, bool ok) => _check("rapports : " + n, ok);

    sealed class Seen
    {
        public string Method, Path; public Dictionary<string, string> Headers = new(StringComparer.OrdinalIgnoreCase); public byte[] Body;
        public string Text
        {
            get
            {
                using var r = new StreamReader(new GZipStream(new MemoryStream(Body), CompressionMode.Decompress), Encoding.UTF8);
                return r.ReadToEnd();
            }
        }
    }

    sealed class Stub : IDisposable
    {
        public readonly int Port;
        public string Url => "http://127.0.0.1:" + Port;
        public readonly List<Seen> Got = new();
        public int Status = 201, Delay;
        public string RetryAfter;
        HttpListener _l;

        public Stub()
        {
            var t = new TcpListener(IPAddress.Loopback, 0);
            t.Start(); Port = ((IPEndPoint)t.LocalEndpoint).Port; t.Stop();
            Up();
        }

        public void Up()
        {
            var l = _l = new HttpListener();
            l.Prefixes.Add(Url + "/");
            l.Start();
            new Thread(() =>
            {
                for (;;)
                {
                    try
                    {
                        var c = l.GetContext();
                        var s = new Seen { Method = c.Request.HttpMethod, Path = c.Request.Url.AbsolutePath };
                        foreach (string k in c.Request.Headers) s.Headers[k] = c.Request.Headers[k];
                        var m = new MemoryStream();
                        c.Request.InputStream.CopyTo(m);
                        s.Body = m.ToArray();
                        lock (Got) Got.Add(s);
                        if (Delay > 0) Thread.Sleep(Delay);
                        c.Response.StatusCode = Status;
                        if (RetryAfter != null) c.Response.AddHeader("Retry-After", RetryAfter);
                        c.Response.Close();
                    }
                    catch (Exception e) when (e is HttpListenerException || e is ObjectDisposedException || e is InvalidOperationException || e is IOException) { if (!l.IsListening) return; }
                }
            }) { IsBackground = true }.Start();
        }

        public void Down() => _l.Close();
        public void Dispose() => Down();
    }

    const string Player = "00112233445566aa";

    /// <summary>Un PC d'essai neuf : données du lanceur, dossier du jeu, réglages, horloge.</summary>
    sealed class Pc
    {
        public string Data, Play, Url;
        public LauncherSettings S;
        public DateTime Now = DateTime.UtcNow;
        public bool Running;

        public Pc(string root, string url, bool consent = true)
        {
            var dir = Path.Combine(root, "rapports " + Guid.NewGuid().ToString("N").Substring(0, 6));
            Data = Path.Combine(dir, "lanceur");
            Play = Path.Combine(dir, "jeu");
            Directory.CreateDirectory(Path.Combine(Play, "diag"));
            AppPaths.Data = Data;
            Directory.CreateDirectory(Data);
            Url = url;
            S = new LauncherSettings { Nickname = "Zelie", Password = "SECRET88", GameDir = Path.Combine(dir, "Savage") };
            if (consent) { S.ReportConsent = "yes"; S.ReportConsentFor = url; S.ReportSince = Stamp(Now.AddHours(-1)); }
        }

        static string Stamp(DateTime d) => new DateTimeOffset(d).ToUnixTimeSeconds().ToString();

        public ReportCenter Center() => new(S, () => Url, () => "cle-essai", () => Play)
        {
            Clock = () => Now, GameRunning = () => Running, Manual = true,
        };

        /// <summary>Un journal comme celui du jeu ; rend l'identifiant du lancement.</summary>
        public string Journal(bool end = true, int minutesAgo = 5, string tail = "")
        {
            var run = Guid.NewGuid().ToString("N");
            var text = "{\"k\":\"head\",\"v\":1,\"ts\":1,\"run\":\"" + run + "\",\"player\":\"" + Player + "\"}\n"
                + "{\"k\":\"log\",\"n\":1,\"msg\":\"C:\\\\Users\\\\Jean Dupont\\\\x joined from 203.0.113.9 as Zelie\"}\n"
                + (end ? "{\"k\":\"end\",\"n\":2,\"reason\":\"quit\"}\n" : "") + tail;
            var file = Path.Combine(Play, "diag", "run-" + Now.AddMinutes(-minutesAgo).ToString("yyyyMMdd-HHmmss") + "-" + run + ".jsonl");
            File.WriteAllText(file, text, Files.Utf8);
            return run;
        }

        public string JournalFile(string run) => Directory.GetFiles(Path.Combine(Play, "diag"), "*" + run + ".jsonl")[0];
        public void Log(string text, string name = "savagewind.log") => File.WriteAllText(Path.Combine(Play, name), text, Files.Utf8);
    }

    static string Sha(byte[] b) { using var h = SHA256.Create(); return Files.Hex(h.ComputeHash(b)); }

    public static void Run(Action<string, bool> check, string root)
    {
        _check = check;
        var before = AppPaths.Data;
        try
        {
            Cleaning();
            Addresses(root);
            Sending(root);
            Failures(root);
            Crashes(root);
            Live(root);
            Queue(root);
            Export(root);
            Closing(root);
        }
        finally { AppPaths.Data = before; }
    }

    static void Cleaning()
    {
        var c = new Scrubber(new[] { (@"D:\Jeux\Savage", "%JEU%") }, new[] { "SECRET88" }, new[] { "Zelie", "PC-DE-JEAN" });
        string Is(string s) => c.Line(s);
        Check("adresses IPv4 effacées, boucle locale et versions gardées", Is("peer 192.168.1.20:47000 via 8.8.8.8, 127.0.0.1, v 0.6.9.5, driver 31.0.15.3623") == "peer <ip>:47000 via <ip>, 127.0.0.1, v 0.6.9.5, driver 31.0.15.3623");
        Check("adresses IPv6 effacées, heures et « :: » gardés", Is("[2001:db8::1]:47000 fe80::1c2:3%12 at 12:34:56 std::vector ::1") == "[<ip>]:47000 <ip> at 12:34:56 std::vector ::1");
        Check("codes de partie effacés", Is("SEAM-ABCD-EFGH-1234 et ABC234-DEFGH-JKLMN, secret88") == "<code> et <code>, <secret>");
        Check("dossiers de l'utilisateur et du jeu effacés", Is(@"C:\Users\Jean Dupont\AppData\a.txt C:/Users/marie/x d:/jeux/savage/y /home/bob/z") == @"%PROFIL%\AppData\a.txt %PROFIL%/x %JEU%/y %PROFIL%/z");
        Check("e-mails et pseudos effacés, en mots entiers", Is("jean.d@example.org : zelie, PC-DE-JEAN, Zelies") == "<e-mail> : <nom>, <nom>, Zelies");
        Check("pseudo d'un joueur inconnu du lanceur, dit par le jeu", Is("[coop] player 0 is called \"Tom (x)\"") == "[coop] player 0 is called \"<nom>\"" && Is("Tom (x) est là") == "<nom> est là"
            && Is("[seamless] identity: player 2 (Lea B) is 0123456789abcdef0123456789abcdef, as") == "[seamless] identity: player 2 (<nom>) is <id>, as"
            && Is("[seamless] identity: 0123456789abcdef0123456789abcdef (Max)") == "[seamless] identity: <id> (<nom>)" && Is("Lea B, Max") == "<nom>, <nom>");
        var e = c.Event("{\"k\":\"log\",\"n\":3,\"msg\":\"a \\\"b\\\" C:\\\\Users\\\\x\\\\y 10.0.0.1\",\"name\":\"Zelie_Actor\"}");
        var o = Json.Parse(e) as Dictionary<string, object>;
        Check("journal nettoyé toujours lisible", o.Str("msg") == "a \"b\" %PROFIL%\\y <ip>" && o.Str("name") == "Zelie_Actor");
    }

    static void Addresses(string root)
    {
        Check("adresse : https, ou http vers ce PC", ReportCenter.CleanUrl("https://r.example.org/") == "https://r.example.org" && ReportCenter.CleanUrl("http://127.0.0.1:8/") == "http://127.0.0.1:8"
            && new[] { "http://r.example.org", "ftp://x", "https://u:p@x", "https://x/?a=1", "x", "", null }.All(u => ReportCenter.CleanUrl(u) == ""));
        var pc = new Pc(root, "", consent: false);
        var r = pc.Center();
        Check("sans serveur : aucune question, rien d'envoyé", !r.ShouldAsk && !r.Sending && r.Consent == ReportConsent.Unasked);
        pc.Url = "https://a.example.org";
        Check("avec serveur : la question est à poser", r.ShouldAsk && !r.Sending);
        r.SetConsent(true);
        var saved = LauncherSettings.Load();
        Check("accord gardé", saved.ReportConsent == "yes" && saved.ReportConsentFor == pc.Url && saved.ReportSince != "");
        pc.Url = "https://b.example.org";
        Check("autre adresse : la question est reposée", r.ShouldAsk && !r.Sending);
        r.SetConsent(false);
        Check("un refus reste un refus", r.Consent == ReportConsent.No && !r.ShouldAsk && LauncherSettings.Load().ReportConsent == "no");
        saved.ReportInterval = 3; saved.Save();
        Check("intervalle : 15 minutes au moins", LauncherSettings.Load().ReportInterval == 15);
        var json = "{\"schema\":1,\"version\":\"1.0.0\",\"mod\":{\"name\":\"m.zip\",\"size\":1,\"sha256\":\"" + new string('a', 64) + "\"},\"reports\":";
        Check("manifeste : adresse https seulement", ReleaseInfo.Parse(json + "\"https://r.example.org\"}").Reports == "https://r.example.org" && ReleaseInfo.Parse(json + "\"http://127.0.0.1:1\"}").Reports == "");
    }

    static void Sending(string root)
    {
        using var server = new Stub();
        var pc = new Pc(root, server.Url, consent: false);
        var run = pc.Journal();
        pc.Log("[coop] 203.0.113.9 Zelie SECRET88\nincomplete");
        var r = pc.Center();
        r.Collect(pc.Play, "quit"); r.Pump();
        pc.S.ReportConsent = "no";
        r.Collect(pc.Play, "quit"); r.Pump(); r.Request("quit"); r.Close(100);
        Check("sans accord (pas demandé ou refusé) : rien ne part, rien n'est mis en file", server.Got.Count == 0 && r.Pending == 0);

        pc.S.ReportConsent = "yes"; pc.S.ReportConsentFor = server.Url; pc.S.ReportSince = "0";
        r.Collect(pc.Play, "quit"); r.Collect(pc.Play, "leave"); r.Collect(pc.Play, "launcher");
        Check("un même rapport n'est mis en file qu'une fois", r.Pending == 2);
        r.Pump(); r.Collect(pc.Play, "launcher"); r.Pump();
        Check("avec accord : envoyé une seule fois", server.Got.Count == 2 && r.Pending == 0);
        var ev = server.Got.FirstOrDefault(g => g.Path == $"/v1/reports/{run}/events");
        var log = server.Got.FirstOrDefault(g => g.Path == $"/v1/reports/{run}/log");
        Check("deux parties : évènements et journal", ev != null && log != null && ev.Method == "POST");
        if (ev == null || log == null) return;
        Check("en-têtes du contrat", ev.Headers["Content-Type"] == "application/gzip" && ev.Headers["X-Report-Sha256"] == Sha(ev.Body) && ev.Headers["X-Report-Player"] == Player
            && ev.Headers["X-Report-Final"] == "1" && ev.Headers["X-Report-Reason"] == "quit" && ev.Headers["X-Report-Key"] == "cle-essai" && ev.Headers["X-Report-Delete-Hash"].Length == 64);
        Check("contenu nettoyé, lignes complètes", log.Text == "[coop] <ip> <nom> <secret>\n" && ev.Text.Contains("\"k\":\"end\"") && !ev.Text.Contains("203.0.113.9") && !ev.Text.Contains("Dupont") && !ev.Text.Contains("Zelie"));

        var again = pc.Center();
        Check("liste des envois gardée", again.SentCount == 1);
        server.Status = 500;
        var fail = again.DeleteSent();
        Check("suppression refusée : gardée pour plus tard", fail.Failed == 1 && again.SentCount == 1);
        server.Status = 204;
        var ok = again.DeleteSent();
        var del = server.Got.Last();
        Check("suppression : DELETE avec le jeton annoncé", ok.Removed == 1 && again.SentCount == 0 && del.Method == "DELETE" && del.Path == "/v1/reports/" + run
            && Sha(Encoding.ASCII.GetBytes(del.Headers["X-Report-Delete"])) == ev.Headers["X-Report-Delete-Hash"]);
        File.AppendAllText(pc.JournalFile(run), "{\"k\":\"net\"}\n");
        again.Collect(pc.Play, "quit");
        Check("un rapport repris ne repart pas", again.Pending == 0);

        var old = new Pc(root, server.Url);
        old.Journal(minutesAgo: 120);
        var o = old.Center();
        o.Collect(old.Play, "quit");
        Check("les lancements d'avant l'accord ne partent pas", o.Pending == 0);
    }

    static void Failures(string root)
    {
        using var server = new Stub();
        var pc = new Pc(root, server.Url);
        pc.Journal();
        server.Down();
        var r = pc.Center();
        r.Collect(pc.Play, "quit"); r.Pump();
        Check("hors ligne : gardé", r.Pending == 1);
        server.Up();
        var restarted = pc.Center();
        restarted.Pump();
        Check("après un redémarrage, l'attente est respectée", server.Got.Count == 0 && restarted.Pending == 1);
        pc.Now = pc.Now.AddSeconds(61);
        restarted.Pump();
        Check("de retour en ligne : envoyé", server.Got.Count == 1 && restarted.Pending == 0);

        server.Got.Clear(); server.Status = 503;
        pc.Journal(minutesAgo: 1);
        r.Collect(pc.Play, "quit");
        r.Pump();
        bool paced = server.Got.Count == 1;
        foreach (var minutes in new[] { 1, 5, 15, 60, 360, 360 })
        {
            int had = server.Got.Count;
            pc.Now = pc.Now.AddMinutes(minutes).AddSeconds(-2); r.Pump();   // (un peu trop tôt : rien)
            paced &= server.Got.Count == had;
            pc.Now = pc.Now.AddSeconds(2); r.Pump();
            paced &= server.Got.Count == had + 1;
        }
        Check("erreurs 5xx : 1, 5, 15, 60 min puis toutes les 6 h", paced);
        pc.Now = pc.Now.AddDays(15); server.Got.Clear();
        r.Pump();
        Check("abandonné après 14 jours", r.Pending == 0 && server.Got.Count == 0);

        pc = new Pc(root, server.Url);
        pc.Journal(); pc.Journal(minutesAgo: 2);
        server.Status = 429; server.RetryAfter = "7200";
        r = pc.Center();
        r.Collect(pc.Play, "quit"); r.Pump();
        Check("429 : tout attend", server.Got.Count == 1 && r.Pending == 2);
        server.Status = 201; server.RetryAfter = null;
        pc.Now = pc.Now.AddSeconds(7100); r.Pump();
        bool early = server.Got.Count == 1;
        pc.Now = pc.Now.AddSeconds(101); r.Pump();
        Check("429 : Retry-After respecté", early && server.Got.Count == 3 && r.Pending == 0);

        foreach (var status in new[] { 400, 413 })
        {
            server.Got.Clear(); server.Status = status;
            pc = new Pc(root, server.Url);
            pc.Journal();
            r = pc.Center();
            r.Collect(pc.Play, "quit"); r.Pump();
            pc.Now = pc.Now.AddDays(1); r.Collect(pc.Play, "launcher"); r.Pump();
            Check(status + " : jamais renvoyé", server.Got.Count == 1 && r.Pending == 0);
        }
    }

    static void Crashes(string root)
    {
        using var server = new Stub();
        string Reason(bool end, int? exit, string trigger = "quit")
        {
            server.Got.Clear();
            var pc = new Pc(root, server.Url);
            pc.Journal(end);
            var r = pc.Center();
            r.Collect(pc.Play, trigger, exit); r.Pump();
            return server.Got.Count == 1 ? server.Got[0].Headers["X-Report-Reason"] + server.Got[0].Headers["X-Report-Final"] : "?";
        }
        Check("fin normale", Reason(true, 0) == "quit1");
        Check("plantage : pas de ligne « end »", Reason(false, null, "launcher") == "crash1");
        Check("plantage : code de sortie", Reason(true, -1073741819) == "crash1");
    }

    static void Live(string root)
    {
        using var server = new Stub();
        var pc = new Pc(root, server.Url);
        pc.S.ReportInterval = 15;
        var r = pc.Center();
        r.Interval();   // (jeu fermé : le compte commencera à son ouverture)
        var run = pc.Journal(end: false, tail: "{\"k\":\"net\",\"n\":3");
        pc.Log("ligne un\nen cours");
        pc.Running = true;
        using (new FileStream(pc.JournalFile(run), FileMode.Open, FileAccess.Write, FileShare.ReadWrite))
        {
            pc.Now = pc.Now.AddMinutes(14); r.Interval();
            bool early = r.Pending == 0;
            pc.Now = pc.Now.AddMinutes(2); r.Interval(); r.Pump();
            var ev = server.Got.FirstOrDefault(g => g.Path.EndsWith("/events", StringComparison.Ordinal));
            Check("envoi en cours de partie : après l'intervalle, fichier encore ouvert", early && server.Got.Count == 2 && ev != null
                && ev.Headers["X-Report-Final"] == "0" && ev.Headers["X-Report-Reason"] == "interval" && ev.Text.EndsWith("Zelie\"}\n", StringComparison.Ordinal) == false && !ev.Text.Contains("\"net\""));
        }
        pc.Running = false;
        File.AppendAllText(pc.JournalFile(run), "}\n{\"k\":\"end\",\"n\":4}\n");
        server.Got.Clear();
        r.Collect(pc.Play, "quit", 0); r.Pump();
        var last = server.Got.FirstOrDefault(g => g.Path.EndsWith("/events", StringComparison.Ordinal));
        Check("puis l'envoi final, plus long", last != null && last.Headers["X-Report-Final"] == "1" && last.Headers["X-Report-Reason"] == "quit" && last.Text.Contains("\"end\""));
    }

    static void Queue(string root)
    {
        using var server = new Stub();
        var pc = new Pc(root, server.Url);
        pc.Journal(minutesAgo: 9);
        var r = pc.Center();
        r.Collect(pc.Play, "quit");
        r.SetConsent(false);
        r.Pump();
        Check("désactiver annule la file", r.Pending == 0 && server.Got.Count == 0);

        pc = new Pc(root, server.Url);
        var first = pc.Journal(minutesAgo: 9);
        r = pc.Center();
        r.Collect(pc.Play, "quit");
        pc.Now = pc.Now.AddMinutes(1);
        var second = pc.Journal(minutesAgo: 0);
        r.Limit = Directory.GetFiles(ReportCenter.Folder, "*.gz").Sum(f => new FileInfo(f).Length) + 10;
        r.Collect(pc.Play, "quit");
        var left = Directory.GetFiles(ReportCenter.Folder, "*.gz").Select(Path.GetFileName).ToList();
        Check("file trop grosse : le plus ancien part", left.Count == 1 && left[0].StartsWith(second, StringComparison.Ordinal) && first != second);
    }

    static void Export(string root)
    {
        var pc = new Pc(root, "", consent: false);
        pc.Journal(end: false, tail: "{\"k\":\"net\"");
        pc.Log("peer 203.0.113.9 Zelie\n");
        Log.Write("essai 198.51.100.4 SECRET88");
        var game = new GameInstall(Path.Combine(Path.GetDirectoryName(pc.Data), "absent"));
        var diag = Path.Combine(game.PlayDir, "diag");
        Directory.CreateDirectory(diag);
        foreach (var f in Directory.GetFiles(Path.Combine(pc.Play, "diag"))) File.Copy(f, Path.Combine(diag, Path.GetFileName(f)));
        File.Copy(Path.Combine(pc.Play, "savagewind.log"), Path.Combine(game.PlayDir, "savagewind.log"));
        var zip = JournalExport.Create(Path.Combine(pc.Data, "export", "j.zip"), game, Scrubber.For(pc.S));
        using var z = ZipFile.OpenRead(zip);
        string Read(string name) { var e = z.GetEntry(name); if (e == null) return ""; using var s = new StreamReader(e.Open()); return s.ReadToEnd(); }
        var journal = z.Entries.FirstOrDefault(e => e.FullName.StartsWith("diag/run-", StringComparison.Ordinal))?.FullName;
        Check("export : contenu, sans accord ni serveur", journal != null && Read("savagewind.log") == "peer <ip> <nom>\n" && Read("versions.json").Contains("\"launcher\"") && Read("lanceur.log").Contains("essai <ip> <secret>"));
        Check("export : journal nettoyé, lignes complètes", journal != null && !Read(journal).Contains("203.0.113.9") && !Read(journal).Contains("\"net\""));
        Check("export : les absents sont signalés", Read("LISEZMOI.txt").Contains("Absent sur ce PC") && Read("LISEZMOI.txt").Contains("savagewind.prev.log"));
        // les journaux d'avant : rangés avant d'être effacés, dix au plus, joints à l'export et nettoyés
        var logs = Path.Combine(game.PlayDir, "logs");
        var prev = Path.Combine(game.PlayDir, "savagewind.prev.log");
        for (int i = 0; i < GameLogs.Kept + 3; i++)
        {
            File.WriteAllText(prev, "partie " + i + " peer 203.0.113.9 Zelie\n");
            File.SetLastWriteTimeUtc(prev, DateTime.UtcNow.AddMinutes(i - 60));
            GameLogs.Keep(prev, logs);
            GameLogs.Keep(prev, logs);
        }
        var kept = GameLogs.Archived(logs);
        Check("journaux rangés : les dix derniers", kept.Count == GameLogs.Kept && Directory.GetFiles(logs).Length == GameLogs.Kept);
        GameLogs.Keep(Path.Combine(game.PlayDir, "absent.log"), logs);
        File.WriteAllText(AppPaths.LogFile + ".old", "avant 198.51.100.4\n");
        using (var y = ZipFile.OpenRead(JournalExport.Create(Path.Combine(pc.Data, "export", "k.zip"), game, Scrubber.For(pc.S))))
        {
            string Text(string name) { var e = y.GetEntry(name); if (e == null) return ""; using var s = new StreamReader(e.Open()); return s.ReadToEnd(); }
            var last = Text("logs/" + Path.GetFileNameWithoutExtension(kept[0].Name));
            Check("journaux rangés : joints à l'export, nettoyés", last == "partie " + (GameLogs.Kept + 2) + " peer <ip> <nom>\n" && Text("lanceur.log.old") == "avant <ip>\n");
        }
        File.Delete(AppPaths.LogFile + ".old");
        // une copie rangée abîmée (coupure de courant) : signalée, et le reste part quand même
        File.WriteAllBytes(Path.Combine(logs, kept[0].Name), new byte[64]);
        using (var y = ZipFile.OpenRead(JournalExport.Create(Path.Combine(pc.Data, "export", "m.zip"), game, Scrubber.For(pc.S))))
        {
            string Text(string name) { var e = y.GetEntry(name); if (e == null) return ""; using var s = new StreamReader(e.Open()); return s.ReadToEnd(); }
            Check("journaux rangés : un fichier abîmé n'empêche pas l'export", Text("LISEZMOI.txt").Contains("(illisible)") && Text("savagewind.log") != "");
        }
        var none = JournalExport.Create(Path.Combine(pc.Data, "vide.zip"), null, Scrubber.For(pc.S));
        Check("export : sans jeu installé", File.Exists(none));
    }

    static void Closing(string root)
    {
        using var server = new Stub { Delay = 8000 };
        var pc = new Pc(root, server.Url);
        pc.Journal();
        var r = pc.Center();
        r.Manual = false;
        var w = Stopwatch.StartNew();
        r.Request("quit");
        bool quick = w.ElapsedMilliseconds < 500;
        r.Close(2000);
        Check("fermer n'attend pas le serveur (" + w.ElapsedMilliseconds + " ms)", quick && w.ElapsedMilliseconds < 3000);
        r.SetConsent(false);   // (arrête l'envoi en cours)
        Check("désactiver pendant un envoi vide la file", r.Pending == 0);
    }
}
