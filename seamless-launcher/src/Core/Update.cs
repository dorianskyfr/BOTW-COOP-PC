using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Http;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

public sealed class ReleaseAsset
{
    public string Name = "", Sha256 = "";
    public long Size;

    public static ReleaseAsset From(Dictionary<string, object> o)
    {
        if (o == null) return null;
        var a = new ReleaseAsset { Name = o.Str("name"), Sha256 = o.Str("sha256").ToLowerInvariant(), Size = o.Num("size") };
        bool name = a.Name.Length is > 0 and < 100 && a.Name.All(c => char.IsLetterOrDigit(c) || c is '.' or '-' or '_') && a.Name[0] != '.';
        if (!name || a.Sha256.Length != 64 || a.Sha256.Any(c => "0123456789abcdef".IndexOf(c) < 0) || a.Size <= 0 || a.Size > 1L << 30)
            throw new FormatException("manifeste : fichier mal décrit");
        return a;
    }
}

/// <summary>release.json : ce qu'une version contient. Sa signature prouve qu'elle vient bien du projet.</summary>
public sealed class ReleaseInfo
{
    public string Version = "", Channel = "", Published = "", Notes = "", CoopVersion = "", Rendezvous = "", Reports = "", ReportsKey = "";
    public int Protocol;
    public List<string> GameLib = new();
    public ReleaseAsset Mod, Launcher;
    public string RawJson = "", Signature = "";
    public string BaseUrl = "";

    public static ReleaseInfo Parse(string json)
    {
        var o = Json.Parse(json) as Dictionary<string, object> ?? throw new FormatException("manifeste illisible");
        if (o.Num("schema") != 1) throw new FormatException("manifeste d'un format plus récent : mettez le lanceur à jour à la main");
        var r = new ReleaseInfo
        {
            Version = o.Str("version"), Channel = o.Str("channel"), Published = o.Str("published"), Notes = o.Str("notes"),
            CoopVersion = o.Str("coop_version"), Protocol = (int)o.Num("protocol"),
            GameLib = o.Arr("gamelib").OfType<string>().ToList(),
            Mod = ReleaseAsset.From(o.Obj("mod")) ?? throw new FormatException("manifeste sans mod"),
            Launcher = ReleaseAsset.From(o.Obj("launcher")), RawJson = json,
        };
        var at = o.Str("rendezvous");
        if (System.Text.RegularExpressions.Regex.IsMatch(at, @"^[A-Za-z0-9.-]{3,120}:[0-9]{2,5}$")) r.Rendezvous = at;
        // Serveur des rapports de diagnostic : https seulement ; le joueur doit encore donner son accord.
        var reports = ReportCenter.CleanUrl(o.Str("reports"));
        if (reports.StartsWith("https://", StringComparison.Ordinal)) { r.Reports = reports; r.ReportsKey = ReportCenter.CleanKey(o.Str("reports_key")); }
        if (SemVer.Parse(r.Version) == null) throw new FormatException("manifeste : version illisible");
        return r;
    }
}

public static class Signing
{
    /// <summary>Clé publique ECDSA P-256 du projet (X puis Y, base64). La clé privée reste chez Dorian, hors du dépôt.</summary>
    public static string PublicKey = ReleaseKey.Public;

    public static bool Verify(string json, string signature)
    {
        try
        {
            byte[] key = Convert.FromBase64String(PublicKey), sig = Convert.FromBase64String((signature ?? "").Trim());
            if (key.Length != 64 || sig.Length != 64) return false;
            var p = new ECParameters { Curve = ECCurve.NamedCurves.nistP256, Q = new ECPoint { X = key.Take(32).ToArray(), Y = key.Skip(32).ToArray() } };
            using var ec = ECDsa.Create(p);
            return ec.VerifyData(Encoding.UTF8.GetBytes(json), sig, HashAlgorithmName.SHA256);
        }
        catch (Exception e) when (e is FormatException || e is CryptographicException) { return false; }
    }
}

/// <summary>Versions publiées sur GitHub. Seuls les fichiers nommés par un manifeste signé sont téléchargés ; rien n'est exécuté ici.</summary>
public sealed class Updater : IDisposable
{
    public const string Repo = "dorianskyfr/BOTW-COOP-PC";
    readonly HttpClient _http;
    readonly string _api, _download;

    /// <param name="testFeed">Essais seulement : serveur local « http://127.0.0.1:port ». La signature reste exigée.</param>
    public Updater(string testFeed = null)
    {
        ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
        _http = new HttpClient(new HttpClientHandler { AllowAutoRedirect = true, UseCookies = false }) { Timeout = Timeout.InfiniteTimeSpan };
        _http.DefaultRequestHeaders.UserAgent.ParseAdd("BOTW-Seamless-Coop-Launcher");  // (générique : aucune donnée du joueur)
        if (testFeed != null)
        {
            var u = new Uri(testFeed);
            if (!u.IsLoopback) throw new UserError("Le flux d'essai doit être sur ce PC (127.0.0.1).");
            _api = testFeed.TrimEnd('/') + "/releases";
            _download = testFeed.TrimEnd('/') + "/download/";
        }
        else
        {
            _api = $"https://api.github.com/repos/{Repo}/releases";
            _download = $"https://github.com/{Repo}/releases/download/";
        }
    }

    public void Dispose() => _http.Dispose();

    /// <summary>La liste des versions telle que reçue par LatestAsync, pour la page « Actualités ».</summary>
    public string List = "";

    /// <summary>La version la plus récente du canal, signature vérifiée ; null si rien n'est publié.</summary>
    public async Task<ReleaseInfo> LatestAsync(string channel, CancellationToken stop)
    {
        List = await TextAsync(_api + "?per_page=20", 4 << 20, stop).ConfigureAwait(false);
        var list = Json.Parse(List) as List<object> ?? new List<object>();
        var candidates = new List<(SemVer V, Dictionary<string, object> R)>();
        foreach (var r in list.OfType<Dictionary<string, object>>())
        {
            var v = SemVer.Parse(r.Str("tag_name"));
            if (v == null || r.Flag("draft")) continue;
            if (!InChannel(channel, v, r.Flag("prerelease"))) continue;
            candidates.Add((v, r));
        }
        foreach (var (v, r) in candidates.OrderByDescending(c => c.V))
        {
            var names = r.Arr("assets").OfType<Dictionary<string, object>>().Select(a => a.Str("name")).ToList();
            if (!names.Contains("release.json") || !names.Contains("release.json.sig")) continue;
            var baseUrl = _download + Uri.EscapeDataString(r.Str("tag_name")) + "/";
            var json = await TextAsync(baseUrl + "release.json", 1 << 20, stop);
            var sig = await TextAsync(baseUrl + "release.json.sig", 4096, stop);
            if (!Signing.Verify(json, sig)) throw new UserError($"La version {v} n'est pas signée par le projet : elle est ignorée.");
            var info = ReleaseInfo.Parse(json);
            if (SemVer.Parse(info.Version).CompareTo(v) != 0) throw new UserError($"La version {v} annonce un autre numéro dans son manifeste : elle est ignorée.");
            info.Signature = sig.Trim();
            info.BaseUrl = baseUrl;
            return info;
        }
        return null;
    }

    /// <summary>Stable : versions finales. Bêta : aussi « -beta » et « -rc ». Développement : tout.</summary>
    public static bool InChannel(string channel, SemVer v, bool prerelease) => channel == "dev" || !prerelease && v.Pre == ""
        || channel == "beta" && (v.Pre == "" || v.Pre.StartsWith("beta", StringComparison.Ordinal) || v.Pre.StartsWith("rc", StringComparison.Ordinal));

    /// <summary>Un petit fichier. Une demande restée sans réponse (vu une fois au démarrage) est refaite une fois.</summary>
    async Task<string> TextAsync(string url, int max, CancellationToken stop)
    {
        return await TextOnceAsync(url, max, stop).ConfigureAwait(false) ?? await TextOnceAsync(url, max, stop).ConfigureAwait(false)
            ?? throw new UserError("Le serveur des mises à jour ne répond pas.");
    }

    /// <summary>null : pas de réponse à temps.</summary>
    async Task<string> TextOnceAsync(string url, int max, CancellationToken stop)
    {
        using var limit = CancellationTokenSource.CreateLinkedTokenSource(stop);
        limit.CancelAfter(TimeSpan.FromSeconds(20));
        try
        {
            using var r = await _http.GetAsync(url, HttpCompletionOption.ResponseHeadersRead, limit.Token).ConfigureAwait(false);
            if ((int)r.StatusCode == 403 || (int)r.StatusCode == 429) throw new UserError("GitHub limite les demandes pour le moment. Réessayez dans une heure.");
            if (!r.IsSuccessStatusCode) throw new UserError($"Le serveur des mises à jour répond {(int)r.StatusCode}.");
            using var s = await r.Content.ReadAsStreamAsync().ConfigureAwait(false);
            var m = new MemoryStream();
            var buf = new byte[16384];
            int n;
            while ((n = await s.ReadAsync(buf, 0, buf.Length, limit.Token).ConfigureAwait(false)) > 0)
            {
                m.Write(buf, 0, n);
                if (m.Length > max) throw new UserError("Réponse trop grande du serveur des mises à jour.");
            }
            return new UTF8Encoding(false, true).GetString(m.ToArray());
        }
        catch (HttpRequestException e) { throw new UserError("Serveur des mises à jour injoignable. Vérifiez votre connexion.", e); }
        catch (OperationCanceledException) when (!stop.IsCancellationRequested) { return null; }
    }

    public Task<string> DownloadAsync(ReleaseInfo rel, ReleaseAsset asset, string dir, Action<int, string> progress, CancellationToken stop) => DownloadAsync(rel.BaseUrl, asset, dir, progress, stop);

    /// <summary>
    /// Télécharge dans un fichier temporaire ; il ne prend son nom qu'une fois sa taille et son SHA-256 vérifiés.
    /// Après une coupure, reprend là où il s'était arrêté si le serveur le permet.
    /// </summary>
    public async Task<string> DownloadAsync(string baseUrl, ReleaseAsset asset, string dir, Action<int, string> progress, CancellationToken stop)
    {
        Directory.CreateDirectory(dir);
        string path = Path.Combine(dir, asset.Name), part = path + "." + asset.Sha256.Substring(0, 8) + ".part";
        if (File.Exists(path) && new FileInfo(path).Length == asset.Size && Files.Sha256(path) == asset.Sha256) return path;
        try
        {
            for (int attempt = 1; ; attempt++)
            {
                try { await PartAsync(baseUrl + Uri.EscapeDataString(asset.Name), asset, part, progress, stop).ConfigureAwait(false); break; }
                catch (Exception e) when ((e is HttpRequestException || e is IOException || e is TimeoutException) && attempt < 4)
                {
                    Log.Write("téléchargement coupé, reprise : " + e.GetBaseException().Message);
                    await Task.Delay(1000 * attempt, stop).ConfigureAwait(false);
                }
            }
            if (Files.Sha256(part) != asset.Sha256)
            {
                File.Delete(part);
                throw new UserError("Le fichier reçu est abîmé ou modifié (SHA-256 différent) : il est refusé.");
            }
            File.Delete(path);
            File.Move(part, path);
            return path;
        }
        catch (Exception e) when (e is HttpRequestException || e is IOException || e is TimeoutException)
        {
            throw new UserError("Téléchargement coupé : " + e.GetBaseException().Message + "\n\nCe qui est déjà reçu est gardé : réessayez pour continuer.", e);
        }
    }

    async Task PartAsync(string url, ReleaseAsset asset, string part, Action<int, string> progress, CancellationToken stop)
    {
        long done = File.Exists(part) ? new FileInfo(part).Length : 0;
        if (done == asset.Size) return;
        if (done > asset.Size) done = 0;
        using var ask = new HttpRequestMessage(HttpMethod.Get, url);
        if (done > 0) ask.Headers.Range = new System.Net.Http.Headers.RangeHeaderValue(done, null);
        using var r = await _http.SendAsync(ask, HttpCompletionOption.ResponseHeadersRead, stop).ConfigureAwait(false);
        if (!r.IsSuccessStatusCode) throw new UserError($"Téléchargement refusé ({(int)r.StatusCode}).");
        if (r.StatusCode != HttpStatusCode.PartialContent || r.Content.Headers.ContentRange?.From != done) done = 0;
        using var s = await r.Content.ReadAsStreamAsync().ConfigureAwait(false);
        using var f = new FileStream(part, done > 0 ? FileMode.Append : FileMode.Create, FileAccess.Write);
        var buf = new byte[1 << 17];
        var meter = new Meter(progress, "Téléchargement", asset.Size, 0, 100);
        if (done > 0) meter.Add(done, true);
        while (done < asset.Size)
        {
            var read = s.ReadAsync(buf, 0, buf.Length, stop);
            if (await Task.WhenAny(read, Task.Delay(30000, stop)).ConfigureAwait(false) != read)
            {
                stop.ThrowIfCancellationRequested();
                throw new TimeoutException("aucune donnée depuis 30 secondes");
            }
            int n = await read.ConfigureAwait(false);
            if (n == 0) throw new IOException("connexion fermée avant la fin");
            done += n;
            if (done > asset.Size) { f.SetLength(0); throw new UserError("Le fichier reçu est plus grand qu'annoncé : il est refusé."); }
            f.Write(buf, 0, n);
            meter.Add(n);
        }
        if (await s.ReadAsync(buf, 0, 1, stop).ConfigureAwait(false) > 0) { f.SetLength(0); throw new UserError("Le fichier reçu est plus grand qu'annoncé : il est refusé."); }
    }
}

/// <summary>Archives gardées sur ce PC (version actuelle et précédente) : elles servent à réparer et à revenir en arrière hors ligne.</summary>
public static class VersionStore
{
    static string DirOf(string version) => Path.Combine(AppPaths.Versions, SemVer.Parse(version)?.ToString() ?? throw new UserError("Version illisible : " + version));

    public static void Keep(ReleaseInfo rel, string zip, IEnumerable<string> keepVersions)
    {
        var dir = DirOf(rel.Version);
        Directory.CreateDirectory(dir);
        var to = Path.Combine(dir, rel.Mod.Name);
        if (!Files.Same(zip, to)) File.Copy(zip, to, true);
        Files.WriteAtomic(Path.Combine(dir, "release.json"), rel.RawJson);
        Files.WriteAtomic(Path.Combine(dir, "release.json.sig"), rel.Signature);
        var keep = keepVersions.Concat(new[] { rel.Version }).Where(v => !string.IsNullOrEmpty(v)).ToList();
        foreach (var d in Directory.GetDirectories(AppPaths.Versions))
            if (!keep.Contains(Path.GetFileName(d))) Files.DeleteTree(d);
    }

    public static (ReleaseInfo Info, string Zip)? Load(string dir)
    {
        var json = Path.Combine(dir, "release.json");
        if (!File.Exists(json)) return null;
        var rel = ReleaseInfo.Parse(File.ReadAllText(json, Files.Utf8));
        var sig = json + ".sig";
        rel.Signature = File.Exists(sig) ? File.ReadAllText(sig).Trim() : "";
        var zip = Path.Combine(dir, rel.Mod.Name);
        return File.Exists(zip) ? (rel, zip) : null;
    }

    public static (ReleaseInfo Info, string Zip)? Get(string version) => string.IsNullOrEmpty(version) || SemVer.Parse(version) == null ? null : Load(DirOf(version));

    /// <summary>Le paquet livré à côté du lanceur (dossier « mod » de l'archive portable ou de l'installateur).</summary>
    public static (ReleaseInfo Info, string Zip)? Bundled() => Load(Path.Combine(AppPaths.ExeDir, "mod"));
}
