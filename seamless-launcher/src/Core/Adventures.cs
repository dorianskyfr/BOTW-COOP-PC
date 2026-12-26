using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;

namespace SeamlessLauncher;

/// <summary>Un personnage enregistré dans une aventure. L'hôte garde la version officielle de sa sauvegarde.</summary>
public sealed class PlayerProfile
{
    public string Id = "", Name = "", ModUid = "", Session = "", Hash = "";
    public long Rev;
    public DateTime First, Last;
    public bool Blocked;
}

/// <summary>
/// Une aventure chez l'hôte, dans un seul dossier :
/// World\save (monde commun et personnage de l'hôte : le jeu les range dans le même fichier), Players\id\save (un personnage par
/// invité), Backups, Journal, Metadata.json. Copier ce dossier suffit pour tout emporter.
/// </summary>
public sealed class Adventure
{
    public readonly string Dir;
    public string Id = "", Name = "", Epoch = "", ModVersion = "", Lookup = "", Secret = "", Password = "";
    public byte[] Token = Crypto.Random(16);
    public DateTime Created = DateTime.UtcNow, Played;
    public long Seconds;
    public int MaxPlayers = 2;
    /// <summary>Les règles de cette aventure ; null si elle vient d'une version où elles étaient communes à toutes.</summary>
    public Rules Rules;
    public bool Closed;                    // aucun nouveau joueur ; les joueurs connus reviennent
    public readonly Dictionary<string, PlayerProfile> Players = new();
    readonly object _gate = new();
    const int KeepRevisions = 8;

    Adventure(string dir) => Dir = dir;
    public string World => Path.Combine(Dir, "World", "save");
    public string BackupDir => Path.Combine(Dir, "Backups");
    string Meta => Path.Combine(Dir, "Metadata.json");
    string JournalFile => Path.Combine(Dir, "Journal", "journal.tsv");
    string PlayerDir(string id) => Path.Combine(Dir, "Players", id);
    public string PlayerSave(string id) => Path.Combine(PlayerDir(id), "save");

    public static string Root => Path.Combine(AppPaths.Data, "Adventures");
    /// <summary>L'aventure ouverte en ce moment : la liste ne répare jamais ses fichiers, ils sont en cours d'écriture.</summary>
    public static volatile string LiveId = "";

    // ---- Liste, création ----

    public static List<Adventure> All()
    {
        var o = new List<Adventure>();
        if (!Directory.Exists(Root)) return o;
        foreach (var d in Directory.GetDirectories(Root))
            try { o.Add(Open(d)); }
            catch (Exception e) when (e is IOException || e is FormatException || e is UnauthorizedAccessException) { Log.Write("aventure illisible : " + Path.GetFileName(d) + " " + e.Message); }
        return o.OrderByDescending(a => a.Played > a.Created ? a.Played : a.Created).ToList();
    }

    public static string CleanName(string n)
    {
        var t = new string((n ?? "").Where(c => !char.IsControl(c)).ToArray()).Trim();
        return t.Length > 40 ? t.Substring(0, 40).Trim() : t;
    }

    public static Adventure Create(string name, bool? expert = false)
    {
        name = CleanName(name);
        if (name == "") throw new UserError("Donnez un nom à l'aventure.");
        var id = Files.Hex(Crypto.Random(8));
        var a = new Adventure(Path.Combine(Root, id)) { Id = id, Name = name, Epoch = Files.Hex(Crypto.Random(8)), Secret = SessionCodes.NewSecret(), Rules = new Rules { Expert = expert } };
        Directory.CreateDirectory(a.World);
        a.Save();
        a.Note("creation", "", 0, "");
        return a;
    }

    /// <summary>
    /// Une aventure déjà commencée : sa difficulté est celle de ses sauvegardes. Si elle en a dans les deux modes, rien n'est imposé.
    /// </summary>
    public void LearnDifficulty()
    {
        var modes = SaveSummary.Modes(World);
        if (modes.Count == 0) return;   // (pas commencée : le choix fait à la création reste)
        Rules ??= new Rules();
        Rules.Expert = modes.Count == 1 ? modes[0] : null;
    }

    public static Adventure Open(string dir)
    {
        var a = new Adventure(dir);
        var o = Json.Parse(File.ReadAllText(a.Meta, Files.Utf8)) as Dictionary<string, object> ?? throw new FormatException("Metadata.json");
        a.Id = o.Str("id");
        if (!Regex.IsMatch(a.Id, "^[0-9a-f]{16}$")) throw new FormatException("Metadata.json");
        a.Name = CleanName(o.Str("name")); a.Epoch = o.Str("epoch"); a.ModVersion = o.Str("mod_version"); a.Lookup = o.Str("lookup");
        a.Secret = o.Str("secret"); a.Password = o.Str("password"); a.Seconds = o.Num("seconds"); a.Closed = o.Flag("closed");
        if (o.Str("rules") != "") a.Rules = Rules.Unpack(o.Str("rules"));
        a.MaxPlayers = (int)Math.Max(2, Math.Min(8, o.Num("max_players")));
        a.Created = Time(o.Str("created")); a.Played = Time(o.Str("played"));
        if (o.Str("token").Length == 32) a.Token = ConsoleKeys.FromHex(o.Str("token"));
        if (a.Secret == "") a.Secret = SessionCodes.NewSecret();
        foreach (var p in o.Arr("players").OfType<Dictionary<string, object>>())
        {
            var x = new PlayerProfile { Id = p.Str("id"), Name = p.Str("name"), ModUid = p.Str("mod_uid"), Session = p.Str("session"), Hash = p.Str("hash"), Rev = p.Num("rev"), First = Time(p.Str("first")), Last = Time(p.Str("last")), Blocked = p.Flag("blocked") };
            if (Regex.IsMatch(x.Id, "^[0-9a-f]{32}$")) a.Players[x.Id] = x;
        }
        if (a.Id != LiveId) foreach (var p in a.Players.Values) a.Recover(p);
        return a;
    }

    static DateTime Time(string s) => DateTime.TryParse(s, System.Globalization.CultureInfo.InvariantCulture, System.Globalization.DateTimeStyles.AdjustToUniversal | System.Globalization.DateTimeStyles.AssumeUniversal, out var t) ? t : DateTime.MinValue;

    public void Save()
    {
        lock (_gate)
        {
            var b = new StringBuilder("{\n");
            void T(string k, string v) => b.Append("  ").Append(Json.Quote(k)).Append(": ").Append(Json.Quote(v)).Append(",\n");
            T("id", Id); T("name", Name); T("epoch", Epoch); T("created", Created.ToString("o")); T("played", Played.ToString("o")); T("mod_version", ModVersion);
            T("lookup", Lookup); T("secret", Secret); T("token", Files.Hex(Token)); T("password", Password);
            if (Rules != null) T("rules", Rules.Pack());
            b.Append($"  \"seconds\": {Seconds},\n  \"max_players\": {MaxPlayers},\n  \"closed\": {(Closed ? "true" : "false")},\n  \"players\": [");
            b.Append(string.Join(",", Players.Values.Select(p => $"\n    {{ \"id\": {Json.Quote(p.Id)}, \"name\": {Json.Quote(p.Name)}, \"mod_uid\": {Json.Quote(p.ModUid)}, \"rev\": {p.Rev}, \"hash\": {Json.Quote(p.Hash)}, \"session\": {Json.Quote(p.Session)}, \"first\": {Json.Quote(p.First.ToString("o"))}, \"last\": {Json.Quote(p.Last.ToString("o"))}, \"blocked\": {(p.Blocked ? "true" : "false")} }}")));
            b.Append("\n  ]\n}\n");
            Files.WriteAtomic(Meta, b.ToString());
        }
    }

    /// <summary>Journal des versions : une ligne par opération, jamais réécrite. « prepare » sans « ok » = opération coupée.</summary>
    void Note(string what, string player, long rev, string hash)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(JournalFile));
        using var f = new FileStream(JournalFile, FileMode.Append, FileAccess.Write, FileShare.Read);
        var line = Files.Utf8.GetBytes($"{DateTime.UtcNow:o}\t{what}\t{player}\t{rev}\t{hash}\n");
        f.Write(line, 0, line.Length);
        f.Flush(true);
    }

    // ---- Personnages ----

    public PlayerProfile Known(string id) { lock (_gate) return Players.TryGetValue(id, out var p) ? p : null; }

    /// <summary>Le profil d'un joueur, créé à sa première venue. Nouveau = vrai si le personnage vient d'être fait.</summary>
    public (PlayerProfile Profile, bool New) Join(string id, string name, string uid)
    {
        lock (_gate)
        {
            bool fresh = !Players.TryGetValue(id, out var p);
            if (fresh) Players[id] = p = new PlayerProfile { Id = id, First = DateTime.UtcNow };
            p.Name = name; p.ModUid = uid; p.Last = DateTime.UtcNow;
            Save();
            return (p, fresh);
        }
    }

    /// <summary>La sauvegarde officielle d'un joueur ; null s'il n'en a pas encore.</summary>
    public Snapshot Load(string id) { lock (_gate) return Players[id].Rev == 0 ? null : Snapshot.Read(PlayerSave(id)); }

    /// <summary>
    /// Enregistre une nouvelle version : écrite à côté et relue par son empreinte, notée au journal, puis échangée d'un coup.
    /// Une version qui ne part pas de la dernière (vieux PC, copie restaurée à la main) est refusée.
    /// </summary>
    public long Commit(string id, Snapshot s, long baseRev, string session, string expectHash)
    {
        lock (_gate)
        {
            var p = Players[id];
            var hash = s.Hash;
            if (expectHash != null && hash != expectHash) throw new UserError("sauvegarde reçue incomplète");
            if (hash == p.Hash && p.Rev > 0) return p.Rev;               // (déjà là : l'accusé de réception s'était perdu)
            if (baseRev != p.Rev) throw new UserError($"sauvegarde périmée (version {baseRev}, l'hôte a la {p.Rev})");
            var why = s.Problem();
            if (why != null) throw new UserError("sauvegarde refusée : " + why);
            long rev = p.Rev + 1;
            string live = PlayerSave(id), fresh = live + ".new", old = live + ".old";
            Files.DeleteTree(fresh);
            s.Write(fresh);
            if (Snapshot.Read(fresh).Hash != hash) throw new IOException("la sauvegarde relue est différente");
            File.WriteAllText(Path.Combine(fresh, ".rev"), $"{rev}\n{hash}\n{session}\n");
            Note("prepare", id, rev, hash);
            Files.DeleteTree(old);
            if (Directory.Exists(live)) Directory.Move(live, old);
            try { Directory.Move(fresh, live); }
            catch { if (!Directory.Exists(live) && Directory.Exists(old)) Directory.Move(old, live); throw; }
            p.Rev = rev; p.Hash = hash; p.Session = session; p.Last = DateTime.UtcNow;
            Save();
            Note("ok", id, rev, hash);
            Archive(id, old);
            return rev;
        }
    }

    /// <summary>Après une coupure de courant : garde la version entière la plus récente, d'après son empreinte.</summary>
    void Recover(PlayerProfile p)
    {
        string live = PlayerSave(p.Id), fresh = live + ".new", old = live + ".old";
        (long Rev, string Hash, string Session)? Good(string dir)
        {
            var f = Path.Combine(dir, ".rev");
            if (!File.Exists(f)) return null;
            var l = File.ReadAllLines(f);
            return l.Length >= 3 && long.TryParse(l[0], out var r) && Snapshot.Read(dir).Hash == l[1] ? (r, l[1], l[2]) : null;
        }
        bool leftovers = Directory.Exists(fresh) || Directory.Exists(old);
        var now = Directory.Exists(live) && File.Exists(Path.Combine(live, ".rev")) ? File.ReadAllLines(Path.Combine(live, ".rev")) : null;
        if (!leftovers && now != null && now.Length >= 2 && now[0] == p.Rev.ToString() && now[1] == p.Hash) return;
        if (!leftovers && now == null && p.Rev == 0) return;
        var best = new[] { fresh, live, old }.Where(Directory.Exists).Select(d => (Dir: d, Info: Good(d))).Where(x => x.Info != null).OrderByDescending(x => x.Info.Value.Rev).FirstOrDefault();
        if (best.Dir == null)
        {
            var z = Revisions(p.Id).FirstOrDefault();
            if (z == null) { if (p.Rev > 0) Log.Write("personnage sans copie lisible : " + p.Id.Substring(0, 8)); return; }
            Files.DeleteTree(fresh);
            Unzip(z, fresh);
            best = (fresh, Good(fresh));
            if (best.Info == null) return;
        }
        if (best.Dir != live)
        {
            if (Directory.Exists(live)) { var bad = live + ".abime"; Files.DeleteTree(bad); Directory.Move(live, bad); }
            Directory.Move(best.Dir, live);
        }
        Files.DeleteTree(fresh); Files.DeleteTree(old);
        p.Rev = Math.Max(p.Rev, best.Info.Value.Rev); p.Hash = best.Info.Value.Hash; p.Session = best.Info.Value.Session;
        File.WriteAllText(Path.Combine(live, ".rev"), $"{p.Rev}\n{p.Hash}\n{p.Session}\n");
        Save();
        Note("reprise", p.Id, p.Rev, p.Hash);
        Log.Write($"sauvegarde d'un joueur remise en ordre après une coupure (version {p.Rev})");
    }

    void Archive(string id, string dir)
    {
        if (!Directory.Exists(dir)) return;
        var f = Path.Combine(dir, ".rev");
        if (File.Exists(f))
        {
            var h = Path.Combine(PlayerDir(id), "Versions");
            Directory.CreateDirectory(h);
            var z = Path.Combine(h, $"{long.Parse(File.ReadLines(f).First()):D8}.zip");
            if (!File.Exists(z))
            {
                File.Delete(z + ".part");
                using (var a = ZipFile.Open(z + ".part", ZipArchiveMode.Create, Encoding.UTF8)) { PutSave(a, dir, "", new StringBuilder()); a.CreateEntryFromFile(f, ".rev"); }
                File.Move(z + ".part", z);
            }
            foreach (var o in Revisions(id).Skip(KeepRevisions)) File.Delete(o);
        }
        Files.DeleteTree(dir);
    }

    /// <summary>Anciennes versions d'un personnage, de la plus récente à la plus ancienne.</summary>
    public List<string> Revisions(string id)
    {
        var h = Path.Combine(PlayerDir(id), "Versions");
        return Directory.Exists(h) ? Directory.GetFiles(h, "*.zip").OrderByDescending(x => x, StringComparer.Ordinal).ToList() : new List<string>();
    }

    /// <summary>Remet une ancienne version ; elle devient une version nouvelle, que l'invité recevra à sa prochaine venue.</summary>
    public void RestorePlayer(string id, string zip)
    {
        var tmp = PlayerSave(id) + ".restaure";
        Files.DeleteTree(tmp);
        Unzip(zip, tmp);
        try { Commit(id, Snapshot.Read(tmp), Players[id].Rev, "", null); }
        finally { Files.DeleteTree(tmp); }
    }

    const string TimesFile = "times.tsv";

    /// <summary>Une copie cohérente du dossier de sauvegarde, même si le jeu enregistre à ce moment-là.</summary>
    static void PutSave(ZipArchive z, string dir, string name, StringBuilder times, bool last = true)
    {
        foreach (var f in Snapshot.Read(dir).Files.Values)
        {
            using (var s = z.CreateEntry(name + f.Path, CompressionLevel.Fastest).Open()) s.Write(f.Data, 0, f.Data.Length);
            times.Append(f.Time).Append('\t').Append(name + f.Path).Append('\n');
        }
        if (!last) return;
        var b = Files.Utf8.GetBytes(times.ToString());
        using var t = z.CreateEntry(TimesFile).Open();
        t.Write(b, 0, b.Length);
    }

    static void Unzip(string zip, string to)
    {
        using var a = Installer.OpenZip(zip);
        if (a.Entries.Sum(e => e.Length) > 1L << 30) throw new UserError("Archive anormalement grande : refusée.");
        foreach (var e in a.Entries)
        {
            var p = Installer.SafeJoin(to, e.FullName.Replace('/', '\\'));
            if (e.FullName.EndsWith("/", StringComparison.Ordinal) || e.FullName.EndsWith("\\", StringComparison.Ordinal)) { Directory.CreateDirectory(p); continue; }
            Directory.CreateDirectory(Path.GetDirectoryName(p));
            e.ExtractToFile(p);
        }
        // Un ZIP arrondit les heures à deux secondes ; le jeu les compare à la seconde (emplacements de l'hôte).
        var times = Path.Combine(to, TimesFile);
        if (!File.Exists(times)) return;
        foreach (var l in File.ReadAllLines(times, Files.Utf8).Select(l => l.Split('\t')).Where(l => l.Length == 2))
        {
            var p = Installer.SafeJoin(to, l[1].Replace('/', '\\'));
            if (File.Exists(p) && long.TryParse(l[0], out var t) && t >= 0 && t < 1L << 34) File.SetLastWriteTimeUtc(p, DateTimeOffset.FromUnixTimeSeconds(t).UtcDateTime);
        }
        File.Delete(times);
    }

    public void SetBlocked(string id, bool on) { lock (_gate) { Players[id].Blocked = on; Save(); Note(on ? "bloque" : "debloque", id, Players[id].Rev, ""); } }

    // ---- Copies, export, import ----

    /// <summary>Monde, personnages et journal dans une archive. Les heures des fichiers comptent (emplacements de l'hôte).</summary>
    void Pack(string zip, bool secrets = true)
    {
        lock (_gate)
        {
            Directory.CreateDirectory(Path.GetDirectoryName(zip));
            var part = zip + ".part";
            File.Delete(part);
            using (var z = ZipFile.Open(part, ZipArchiveMode.Create, Encoding.UTF8))
            {
                var times = new StringBuilder();
                var meta = File.ReadAllText(Meta, Files.Utf8);
                // Un export peut être donné : il ne porte ni le secret du code, ni le mot de passe.
                if (!secrets) meta = Regex.Replace(meta, @"(?m)^  ""(lookup|secret|token|password)"": ""[^""]*"",\r?\n", "");
                using (var w = new StreamWriter(z.CreateEntry("Metadata.json").Open(), Files.Utf8)) w.Write(meta);
                foreach (var p in Players.Keys)
                {
                    var rev = Path.Combine(PlayerSave(p), ".rev");
                    if (!File.Exists(rev)) continue;
                    PutSave(z, PlayerSave(p), "Players/" + p + "/save/", times, false);
                    z.CreateEntryFromFile(rev, "Players/" + p + "/save/.rev");
                }
                PutSave(z, World, "World/save/", times);
                if (File.Exists(JournalFile)) z.CreateEntryFromFile(JournalFile, "Journal/journal.tsv");
            }
            File.Delete(zip);
            File.Move(part, zip);
        }
    }

    public string Backup(string reason, int keep = 12)
    {
        var z = Path.Combine(BackupDir, $"{DateTime.Now:yyyy-MM-dd_HH-mm-ss}_{reason}.zip");
        for (int i = 2; File.Exists(z); i++) z = Path.Combine(BackupDir, $"{DateTime.Now:yyyy-MM-dd_HH-mm-ss}_{reason}-{i}.zip");
        Pack(z);
        // Seules les copies automatiques sont renouvelées ; celles demandées par le joueur restent.
        foreach (var old in BackupList().Where(f => f.Contains("_auto")).Skip(keep)) File.Delete(old);
        return z;
    }

    public List<string> BackupList() => Directory.Exists(BackupDir) ? Directory.GetFiles(BackupDir, "*.zip").OrderByDescending(f => f, StringComparer.Ordinal).ToList() : new List<string>();

    public void Export(string zip) => Pack(zip, false);

    /// <summary>
    /// Revient à une copie : monde et personnages ensemble. Chaque personnage prend un numéro de version neuf, si bien que les
    /// copies de travail des invités, plus récentes mais annulées, ne peuvent pas revenir.
    /// </summary>
    public void Restore(string zip)
    {
        if (GameInstall.GameRunning()) throw new UserError("Fermez le jeu avant de restaurer une aventure.");
        lock (_gate)
        {
            var tmp = Path.Combine(Dir, ".restaure");
            Files.DeleteTree(tmp);
            Unzip(zip, tmp);
            Adventure was;
            try { was = Open(tmp); } catch (Exception e) when (e is IOException || e is FormatException) { Files.DeleteTree(tmp); throw new UserError("Cette archive n'est pas une aventure.", e); }
            if (was.Id != Id) { Files.DeleteTree(tmp); throw new UserError("Cette copie vient d'une autre aventure. Utilisez « Importer »."); }
            Backup("avant-restauration");
            string world = Path.Combine(Dir, "World"), old = Path.Combine(Dir, ".World-avant");
            Files.DeleteTree(old);
            Directory.Move(world, old);
            Directory.CreateDirectory(Path.Combine(tmp, "World"));
            Directory.Move(Path.Combine(tmp, "World"), world);
            Epoch = Files.Hex(Crypto.Random(8));
            foreach (var p in was.Players.Values)
            {
                if (!Players.TryGetValue(p.Id, out var mine)) Players[p.Id] = mine = new PlayerProfile { Id = p.Id, Name = p.Name, First = p.First, Last = p.Last };
                mine.Hash = "";
                if (p.Rev > 0) Commit(p.Id, Snapshot.Read(was.PlayerSave(p.Id)), mine.Rev, "", null);
            }
            // Un joueur arrivé après la copie garde son personnage actuel.
            Save();
            Note("restauration", "", 0, Path.GetFileName(zip));
            Files.DeleteTree(old); Files.DeleteTree(tmp);
        }
        Log.Write("aventure restaurée");
    }

    /// <summary>Archive exportée d'un autre PC. Une aventure déjà présente n'est jamais remplacée : la copie prend un numéro neuf.</summary>
    public static Adventure Import(string zip)
    {
        Directory.CreateDirectory(Root);
        var tmp = Path.Combine(Root, ".import-" + Files.Hex(Crypto.Random(4)));
        try
        {
            Unzip(zip, tmp);
            var a = Open(tmp);
            var to = Path.Combine(Root, a.Id);
            if (Directory.Exists(to))
            {
                a.Id = Files.Hex(Crypto.Random(8)); a.Name = CleanName(a.Name + " (copie)"); a.Lookup = ""; a.Token = Crypto.Random(16); a.Secret = SessionCodes.NewSecret();
                a.Save();
                to = Path.Combine(Root, a.Id);
            }
            Directory.CreateDirectory(a.World);
            Directory.Move(tmp, to);
            Log.Write("aventure importée");
            return Open(to);
        }
        catch (Exception e) when (e is FormatException || e is FileNotFoundException || e is DirectoryNotFoundException) { throw new UserError("Cette archive n'est pas une aventure exportée par ce lanceur.", e); }
        finally { Files.DeleteTree(tmp); }
    }

    /// <summary>Nouvelle aventure à partir d'un dossier de sauvegarde (ancienne partie co-op, ou Savage Wind). L'original n'est que lu.</summary>
    public static Adventure FromSave(string name, string saveDir)
    {
        var s = Snapshot.Read(saveDir);
        if (!s.HasSave) throw new UserError("Ce dossier ne contient pas de sauvegarde du jeu (game_data.sav).");
        var why = s.Problem();
        if (why != null) throw new UserError("Cette sauvegarde ne peut pas être utilisée : " + why + ".");
        var a = Create(name, null);
        s.Write(a.World);
        a.Note("import", "", 0, s.Hash);
        a.Backup("import");
        return a;
    }

    public void Rename(string name) { name = CleanName(name); if (name == "") throw new UserError("Donnez un nom à l'aventure."); Name = name; Save(); }

    /// <summary>Supprime l'aventure, après l'avoir copiée entière dans le dossier des sauvegardes du lanceur.</summary>
    public string Delete()
    {
        if (GameInstall.GameRunning()) throw new UserError("Fermez le jeu avant de supprimer une aventure.");
        var safe = Path.Combine(AppPaths.Backups, "aventures-supprimees", $"{DateTime.Now:yyyy-MM-dd_HH-mm-ss}_{Id}.zip");
        Pack(safe);
        Files.DeleteTree(Dir);
        Log.Write("aventure supprimée ; une copie complète est gardée");
        return safe;
    }

    public void PlayedNow(TimeSpan t) { lock (_gate) { Seconds += (long)t.TotalSeconds; Played = DateTime.UtcNow; Save(); } }
}

/// <summary>Le code court d'une session : 6 caractères publics (serveur de rendez-vous) et 10 caractères secrets (jamais envoyés).</summary>
public static class SessionCodes
{
    const string Alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    public static string NewSecret() => new(Crypto.Random(10).Select(x => Alphabet[x & 31]).ToArray());
    public static string ForGame(string secret) => new(Crypto.Sha(Encoding.UTF8.GetBytes("BOTW Seamless jeu\n" + secret)).Take(8).Select(x => Alphabet[x & 31]).ToArray());
    public static string Short(string lookup, string secret) => $"{lookup}-{secret.Substring(0, 5)}-{secret.Substring(5)}";

    /// <summary>null si ce n'est pas un code court. Accepte minuscules, espaces et tirets.</summary>
    public static SessionInfo Parse(string text)
    {
        var t = new string((text ?? "").ToUpperInvariant().Where(c => c != '-' && !char.IsWhiteSpace(c)).ToArray());
        if (t.Length != 16 || t.Any(c => Alphabet.IndexOf(c) < 0)) return null;
        return new SessionInfo { Lookup = t.Substring(0, 6), Secret = t.Substring(6) };
    }
}
