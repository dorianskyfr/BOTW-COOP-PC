using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

/// <summary>Essais automatiques du cœur du lanceur : dossiers temporaires, faux Savage Wind, serveur local. Aucun fichier du jeu.</summary>
static class Tests
{
    static int _pass, _fail;
    static string _root;
    static readonly CancellationToken None = CancellationToken.None;

    internal static void Check(string name, bool ok) { if (ok) _pass++; else _fail++; Console.WriteLine((ok ? "PASS " : "FAIL ") + name); }

    static void Refuses(string name, Action a, string contains = "")
    {
        try { a(); Check(name + " (aucun refus)", false); }
        catch (UserError e) { Check(name, e.Message.IndexOf(contains, StringComparison.OrdinalIgnoreCase) >= 0); if (e.Message.IndexOf(contains, StringComparison.OrdinalIgnoreCase) < 0) Console.WriteLine("     reçu : " + e.Message); }
        catch (Exception e) { Check(name + " (" + e.GetType().Name + " " + e.Message + ")", false); }
    }

    static void NewsPage()
    {
        string R(string tag, string body, bool pre = true, bool draft = false) => $"{{\"tag_name\":\"{tag}\",\"name\":\"Nom {tag}\",\"body\":{Json.Quote(body)},\"prerelease\":{(pre ? "true" : "false")},\"draft\":{(draft ? "true" : "false")},\"published_at\":\"2026-12-23T19:45:47Z\"}}";
        var json = "[" + string.Join(",", R("v0.9.0-beta.4", "a"), R("v0.9.0-beta.10", "## Titre\n\n- **un** `deux`\n* [lien](https://exemple.invalid)\n<img src=x>![i](y)"), R("v0.8.0", "stable", pre: false), R("v0.9.0-beta.11", "brouillon", draft: true), R("pas-une-version", "x"), R("v0.9.0-alpha.1", "dev")) + "]";
        var beta = NewsItem.Parse(json, "beta");
        Check("actualités : ordre des versions", string.Join(" ", beta.Select(n => n.Version)) == "0.9.0-beta.10 0.9.0-beta.4 0.8.0");
        Check("actualités : canal stable", NewsItem.Parse(json, "stable").Select(n => n.Version).SequenceEqual(new[] { "0.8.0" }));
        Check("actualités : canal développement", NewsItem.Parse(json, "dev").Count == 4);
        Check("actualités : texte simple", beta[0].Text == "TITRE\n\n• un deux\n• lien");
        Check("actualités : date", beta[0].Date == new DateTime(2026, 12, 23, 19, 45, 47, DateTimeKind.Utc));
        Check("actualités : notes trop longues coupées", NewsItem.Plain(new string('a', 50000)).Length < 20100);
        Check("actualités : liste vide", NewsItem.Parse("[]", "beta").Count == 0 && NewsItem.Parse("{}", "beta").Count == 0);
    }

    // Archives miniatures entièrement synthétiques, sans données de jeu.
    static void Bundles()
    {
        Directory.CreateDirectory(_root);
        var keys = ConsoleKeys.Parse(new[] { "header_key=" + new string('0', 64), "key_area_key_application_00=" + new string('0', 32) });
        byte[] Archive(params (string Name, byte[] Data)[] entries)
        {
            using var stream = new MemoryStream();
            using var w = new BinaryWriter(stream);
            w.Write(Encoding.ASCII.GetBytes("PFS0"));
            w.Write(entries.Length); w.Write(entries.Sum(e => e.Name.Length + 1)); w.Write(0);
            long offset = 0; int name = 0;
            foreach (var e in entries)
            {
                w.Write(offset); w.Write((long)e.Data.Length); w.Write(name); w.Write(0);
                offset += e.Data.Length; name += e.Name.Length + 1;
            }
            foreach (var e in entries) { w.Write(Encoding.ASCII.GetBytes(e.Name)); w.Write((byte)0); }
            foreach (var e in entries) w.Write(e.Data);
            return stream.ToArray();
        }
        string Bundle(string file, params int[] ids)
        {
            var entries = new List<(string, byte[])>();
            foreach (int id in ids)
            {
                var m = new byte[0x58];
                BitConverter.GetBytes(GamePack.Botw + (ulong)id).CopyTo(m, 0);
                if (id == 0x800) BitConverter.GetBytes(GamePack.Supported).CopyTo(m, 8);
                m[0x10] = 1; m[0x56] = (byte)(id >= 0x1000 ? 2 : 1);
                BitConverter.GetBytes(id).CopyTo(m, 0x40);
                string name = Files.Hex(m.Skip(0x40).Take(16).ToArray());
                var data = Archive(("test.cnmt", m));
                var h = new byte[0xC00];
                Encoding.ASCII.GetBytes("NCA3").CopyTo(h, 0x200);
                h[0x240] = 6; h[0x244] = 7; h[0x402] = 1; h[0x404] = 1;
                h[0x429] = 2; h[0x438] = 32; h[0x440] = 32;
                BitConverter.GetBytes((long)data.Length).CopyTo(h, 0x448);
                using var sha = SHA256.Create();
                var body = new byte[512];
                sha.ComputeHash(data).CopyTo(body, 0); data.CopyTo(body, 32);
                entries.Add((name + ".cnmt.nca", Nca.Xts(h, keys["header_key"], true).Concat(body).ToArray()));
                h[0x402] = 0; h[0x404] = (byte)(id == 0x800 ? 4 : 1);
                entries.Add((name + ".nca", Nca.Xts(h, keys["header_key"], true).Concat(body).ToArray()));
            }
            string path = Path.Combine(_root, file + ".nsp");
            File.WriteAllBytes(path, Archive(entries.ToArray()));
            return path;
        }
        string full = Bundle("tout", 0x1002, 0x800, 0, 0x1001);
        using (var set = GameFilesSet.Open(new[] { full }, keys))
        {
            Check("NSP groupé, quatre contenus", set.Packs.Count == 4 && set.Problem() == null && set.Ignored.Count == 0);
            Check("NSP compté une seule fois", set.Bytes == new FileInfo(full).Length);
        }
        string game = Bundle("jeu", 0), patch = Bundle("maj", 0x800);
        using (var set = GameFilesSet.Open(new[] { game, patch }, keys))
            Check("NSP séparés", set.Packs.Count == 2 && set.Problem() == null);
        using (var set = GameFilesSet.Open(new[] { game, full, patch }, keys))
            Check("NSP mixtes sans doublon", set.Packs.Count == 4 && set.Problem() == null && set[PackKind.Dlc2].Main != null);
        using (var set = GameFilesSet.Open(new[] { Bundle("partiel", 0x1001, 0) }, keys))
            Check("NSP sans mise à jour refusé", set.Packs.Count == 2 && set.Problem() != null);
        File.Delete(full);
    }

    static int Main(string[] args)
    {
        _root = Path.Combine(Path.GetTempPath(), "seamless essais é à " + Guid.NewGuid().ToString("N").Substring(0, 8));  // (espaces et accents exprès)
        AppPaths.Data = Path.Combine(_root, "données");
        try
        {
            GameInstall.IgnoreRunning = true;
            string only = args.Length > 0 ? args[0] : "";   // (groupes indépendants, lancés en même temps par build.ps1)
            if (only is "" or "coeur")
            {
                Basics();
                Bundles();
                NewsPage();
        LangTests.Run();
                Settings();
                Codes();
                Install();
                Saves();
                Update().GetAwaiter().GetResult();
                Probe().GetAwaiter().GetResult();
                Env();
                ReportsTests.Run(Check, _root);
                OpenGameTests.Run(Check, _root);
            }
            if (only is "" or "aventures") AdventureTests.Run(Check).GetAwaiter().GetResult();
            if (only is "" or "reseau") NetTests.Run(Check).GetAwaiter().GetResult();
        }
        finally { try { Files.DeleteTree(_root); } catch (IOException) { } }
        Console.WriteLine($"lanceur : {_pass} réussis, {_fail} échoués");
        return _fail;
    }

    static void Basics()
    {
        var order = new[] { "0.9.0-beta.1", "0.9.0-beta.2", "0.9.0-beta.10", "0.9.0", "0.9.1", "0.10.0", "1.0.0-rc.1", "1.0.0" };
        Check("versions dans l'ordre", Enumerable.Range(0, order.Length - 1).All(i => SemVer.Parse(order[i]).CompareTo(SemVer.Parse(order[i + 1])) < 0));
        Check("version plus récente annoncée", Engine.IsNewer("0.9.0-beta.2", "0.9.0-beta.1") && !Engine.IsNewer("0.9.0-beta.1", "0.9.0-beta.1") && !Engine.IsNewer("0.9.0-beta.1", "0.9.0") && !Engine.IsNewer("0.9.0", "") && !Engine.IsNewer("", "0.9.0"));
        Check("versions illisibles refusées", new[] { "", "1.0", "1.0.0.0", "a.b.c", "1.0.0-", "1.0.0-a b", "-1.0.0" }.All(v => SemVer.Parse(v) == null));
        var o = Json.Parse("{\"a\":[1,2.5,true,null],\"b\":{\"c\":\"\\u00e9\\n\\\"\"}}") as Dictionary<string, object>;
        Check("json", o.Arr("a").Count == 4 && o.Obj("b").Str("c") == "é\n\"");
        int bad = 0;
        foreach (var t in new[] { "{", "[1,]", "{\"a\":1}x", "\"abc", new string('[', 100) }) try { Json.Parse(t); } catch (FormatException) { bad++; }
        Check("json abîmé refusé", bad == 5);
        var p = Path.Combine(_root, "x.ini");
        Directory.CreateDirectory(_root);
        File.WriteAllText(p, "# titre\r\nvsync = fast\r\ninconnu = garde-moi\r\nvsync = on\r\n");
        var ini = IniFile.Load(p);
        Check("ini : la dernière valeur compte", ini["vsync"] == "on");
        ini["vsync"] = "off"; ini["neuf"] = "1"; ini.Save(p);
        Check("ini : le reste est conservé", File.ReadAllText(p) == "# titre\r\ninconnu = garde-moi\r\nvsync = off\r\nneuf = 1\r\n");
        var s = new LauncherSettings { Password = "SECRET88", Nickname = "Zélie" };
        var g = new GameInstall(Path.Combine(_root, "rapport"));
        Directory.CreateDirectory(g.PlayDir);
        // (valeurs inventées : adresses de documentation, code court et pseudo d'un autre joueur)
        File.WriteAllText(Path.Combine(g.PlayDir, "savagewind.log"), "SECRET88 zélie 203.0.113.20 2001:db8::7 ABC234-DEFGH-JKLMN SEAM-ABCD-EFGH a@exemple.invalid\n"
            + "[coop] player 1 is called \"Autre Joueuse\"\n[coop] " + Environment.GetFolderPath(Environment.SpecialFolder.UserProfile) + "\\x 127.0.0.1\n");
        string r;
        using (var z = ZipFile.OpenRead(BugReport.Create(g, s)))
        using (var read = new StreamReader(z.GetEntry("jeu.log").Open())) r = read.ReadToEnd();
        Check("rapport : secrets, noms, codes et adresses masqués", new[] { "SECRET88", "zélie", "203.0", "2001:db8", "ABC234", "SEAM-", "@exemple", "Joueuse", Environment.UserName + "\\" }.All(x => r.IndexOf(x, StringComparison.OrdinalIgnoreCase) < 0));
        Check("rapport : le reste se lit", r.Contains("%PROFIL%\\x 127.0.0.1"));
    }

    static void Settings()
    {
        var s = new LauncherSettings { Nickname = "Éléonore\nla très longue aventurière", Password = "mot é", Port = 47123, MaxPlayers = 4, Role = Role.Join, JoinAddress = "10.0.0.2", SharedLoot = true };
        s.PendingGame["vsync"] = "off";
        s.Save();
        var t = LauncherSettings.Load();
        Check("réglages relus", t.Port == 47123 && t.MaxPlayers == 4 && t.Role == Role.Join && t.JoinAddress == "10.0.0.2" && t.SharedLoot && t.PendingGame["vsync"] == "off");
        Check("mot de passe relu, jamais en clair sur le disque", t.Password == "mot é" && !File.ReadAllText(AppPaths.SettingsFile).Contains("mot é"));
        Check("pseudonyme limité à 23 octets", Encoding.UTF8.GetByteCount(t.Nickname) <= 23 && t.Nickname.StartsWith("Éléonore", StringComparison.Ordinal) && !t.Nickname.Contains("\n"));
        Check("mot de passe créé : 8 signes", LauncherSettings.NewPassword().Length == 8 && LauncherSettings.NewPassword() != LauncherSettings.NewPassword());
        File.WriteAllText(AppPaths.SettingsFile, "port = 99999\r\nmax_players = 50\r\nrole = nimporte\r\npassword = pas-du-base64!\r\n");
        t = LauncherSettings.Load();
        Check("réglages abîmés : valeurs sûres", t.Port == 47000 && t.MaxPlayers == 8 && t.Role == Role.Host && t.Password == "");
        File.Delete(AppPaths.SettingsFile);
    }

    static void Codes()
    {
        var s = new SessionInfo { Port = 47000, Password = "RF7K2DH3" };
        s.Addresses.AddRange(new[] { "192.168.1.21", "100.99.1.2", "203.0.113.7" }.Select(IPAddress.Parse));
        var c = SessionCode.Encode(s);
        var d = SessionCode.Decode(c.ToLowerInvariant());
        Check("code de session : aller-retour (" + c.Length + " signes)", d.Port == 47000 && d.Password == s.Password && d.Addresses.SequenceEqual(s.Addresses));
        int caught = 0, n = 0;
        for (int i = 5; i < c.Length; i++)
        {
            if (c[i] == '-') continue;
            n++;
            try { SessionCode.Decode(c.Substring(0, i) + (c[i] == 'A' ? 'B' : 'A') + c.Substring(i + 1)); } catch (UserError) { caught++; }
        }
        Check($"code de session : {caught} fautes d'un signe vues sur {n}", caught >= n - 1);  // (le dernier signe a des bits de bourrage)
        Refuses("code coupé", () => SessionCode.Decode(c.Substring(0, c.Length - 6)));
        var dir = new DirectDirectory();
        SessionInfo R(string t) => dir.ResolveAsync(t, 47000, None).GetAwaiter().GetResult();
        Check("adresses comprises", R("192.168.1.20").Port == 47000 && R(" 192.168.1.20:5000 ").Port == 5000 && R("hote.exemple.fr:47001").HostName == "hote.exemple.fr");
        foreach (var bad in new[] { "", "192.168.1", "1.2.3.4:0", "1.2.3.4:70000", "a b", "http://x", "1.2.3.4;calc" }) Refuses("adresse refusée : « " + bad + " »", () => R(bad));
        Check("CGNAT et adresses privées reconnus", Net.IsCgnat(IPAddress.Parse("100.64.0.1")) && !Net.IsCgnat(IPAddress.Parse("100.128.0.1")) && Net.IsPrivate(IPAddress.Parse("172.31.0.1")) && !Net.IsPrivate(IPAddress.Parse("172.32.0.1")));
    }

    // ---- faux Savage Wind et fausses archives

    static GameInstall FakeGame(string name)
    {
        var d = Path.Combine(_root, name);
        void W(string f, string t = "x") { var p = Path.Combine(d, f); Directory.CreateDirectory(Path.GetDirectoryName(p)); File.WriteAllText(p, t); }
        foreach (var f in new[] { "savagewind.exe", "SDL3.dll", "avcodec-63.dll", "avformat-63.dll", "avutil-61.dll", "swscale-10.dll", "libgcc_s_seh-1.dll", "libstdc++-6.dll", "libwinpthread-1.dll", "libshaderc_shared.dll", "libiconv-2.dll", @"extracted\swgame.dll", @"extracted\romfs\Pack\TitleBG.pack", @"save\solo.sav", @"Co-op\savagewind.exe" }) W(f);
        W(@"extracted\swgame.dll.id", "aaaa\r\n");
        return new GameInstall(d);
    }

    static (ReleaseInfo, string) FakeMod(string version, Action<ZipArchive> extra = null, string gamelib = "aaaa", bool breakManifest = false)
    {
        var dir = Path.Combine(_root, "paquets", version + Guid.NewGuid().ToString("N").Substring(0, 6));
        Directory.CreateDirectory(dir);
        var zip = Path.Combine(dir, "mod-" + version + ".zip");
        using (var z = ZipFile.Open(zip, ZipArchiveMode.Create))
        {
            void E(string n, string t) { using var w = new StreamWriter(z.CreateEntry("Co-op/" + n).Open()); w.Write(t); }
            E("savagewind.exe", "jeu " + version); E("Savage Wind Co-op.exe", "prépa"); E("build_overlay.py", "py"); E("gamelib.id", gamelib); E("py/python.exe", "python"); E("py/Lib/a.txt", version);
            using var h = SHA256.Create();
            E("manifest.json", "{\"protocol\":243,\"files\":{\"savagewind.exe\":\"" + Files.Hex(h.ComputeHash(Encoding.UTF8.GetBytes(breakManifest ? "autre" : "jeu " + version))).ToUpperInvariant() + "\"}}");
            extra?.Invoke(z);
        }
        var json = $"{{\"schema\":1,\"version\":\"{version}\",\"protocol\":243,\"gamelib\":[\"{gamelib}\",\"bbbb\"],\"notes\":\"n\",\"mod\":{{\"name\":\"{Path.GetFileName(zip)}\",\"size\":{new FileInfo(zip).Length},\"sha256\":\"{Files.Sha256(zip)}\"}}}}";
        return (ReleaseInfo.Parse(json), zip);
    }

    static void P(int a, string b) { }
    static string Tree(string d) => string.Join("|", Directory.GetFiles(d, "*", SearchOption.AllDirectories).OrderBy(f => f, StringComparer.Ordinal).Select(f => Files.Relative(d, f) + "=" + Files.Sha256(f)));

    static void Install()
    {
        var g = FakeGame("Savage Wind à moi");
        var before = Tree(g.Dir);
        Check("faux jeu reconnu", GameInstall.LooksLike(g.Dir) && g.Problem() == null && !g.ModInstalled);
        var (r1, z1) = FakeMod("1.0.0");
        Installer.Install(g, z1, r1, P, None);
        Check("installation neuve", g.ModInstalled && Installer.InstalledVersion(g) == "1.0.0" && Installer.Verify(g, P, None).Count == 0);
        Files.DeleteTree(Path.Combine(_root, "copie"));
        Check("Savage Wind et l'ancien Co-op intacts", string.Join("|", Tree(g.Dir).Split('|').Where(l => !l.StartsWith(AppPaths.ModFolder, StringComparison.Ordinal))) == before);
        Directory.CreateDirectory(g.SaveDir);
        File.WriteAllText(Path.Combine(g.SaveDir, "game_data.sav"), "ma partie");
        Directory.CreateDirectory(Path.Combine(g.ModDir, "local", "overlay"));
        File.WriteAllText(Path.Combine(g.ModDir, "local", "overlay", "f"), "long à refaire");
        var (r2, z2) = FakeMod("1.1.0", z => { using var w = new StreamWriter(z.CreateEntry("Co-op/play/save/game_data.sav").Open()); w.Write("piège"); });
        Installer.Install(g, z2, r2, P, None);
        Check("mise à jour : sauvegardes et préparation gardées", Installer.InstalledVersion(g) == "1.1.0" && File.ReadAllText(Path.Combine(g.SaveDir, "game_data.sav")) == "ma partie" && File.Exists(Path.Combine(g.ModDir, "local", "overlay", "f")));
        Check("mise à jour : rien de l'ancienne ne traîne", File.ReadAllText(Path.Combine(g.ModDir, "py", "Lib", "a.txt")) == "1.1.0" && !Directory.EnumerateFileSystemEntries(g.ModDir, ".install*").Any());

        File.WriteAllText(g.GameExe, "abîmé");
        File.Delete(Path.Combine(g.ModDir, "py", "python.exe"));
        var bad = Installer.Verify(g, P, None);
        Check("vérification : voit un fichier modifié et un fichier absent", bad.Count == 2);
        Installer.Install(g, z2, r2, P, None);
        Check("réparation", Installer.Verify(g, P, None).Count == 0);

        var state = Tree(g.ModDir);
        var (r3, z3) = FakeMod("1.2.0");
        using (var f = File.Open(z3, FileMode.Open)) { f.Seek(-1, SeekOrigin.End); f.WriteByte(7); }
        Refuses("archive modifiée", () => Installer.Install(g, z3, r3, P, None), "SHA-256");
        var (r4, z4) = FakeMod("1.2.0", null, "aaaa", true);
        Refuses("fichier abîmé dans l'archive", () => Installer.Install(g, z4, r4, P, None), "abîmé");
        var (r5, z5) = FakeMod("1.2.0", z => { using var w = new StreamWriter(z.CreateEntry("Co-op/../../evasion.txt").Open()); w.Write("x"); });
        Refuses("chemin qui sort du dossier", () => Installer.Install(g, z5, r5, P, None), "interdit");
        var (r6, z6) = FakeMod("1.2.0", null, "cccc");
        r6.GameLib = new List<string> { "cccc" };
        Refuses("Savage Wind incompatible", () => Installer.Install(g, z6, r6, P, None), "compatible");
        var (r7, z7) = FakeMod("1.2.0");
        using (File.Open(Path.Combine(g.ModDir, "savagewind.exe"), FileMode.Open, FileAccess.Read, FileShare.Read))
            Refuses("fichier utilisé : retour à l'ancienne version", () => Installer.Install(g, z7, r7, P, None), "remise en place");
        using (var stop = new CancellationTokenSource()) { stop.Cancel(); bool cancelled = false; try { Installer.Install(g, z7, r7, P, stop.Token); } catch (OperationCanceledException) { cancelled = true; } Check("annulation", cancelled); }
        Check("après sept échecs, l'installation est identique", Tree(g.ModDir) == state && !File.Exists(Path.Combine(_root, "evasion.txt")));

        // Coupure de courant au milieu de l'échange : un ancien déjà déplacé, un nouveau en place, un pas encore touché.
        var back = Path.Combine(g.ModDir, ".install-old");
        Directory.CreateDirectory(back);
        File.WriteAllText(Path.Combine(g.ModDir, ".install-journal"), "o savagewind.exe\no py\nn nouveau.txt\no gamelib.id\nfin\n");
        File.Move(g.GameExe, Path.Combine(back, "savagewind.exe"));
        File.WriteAllText(g.GameExe, "nouveau à moitié");
        Directory.Move(Path.Combine(g.ModDir, "py"), Path.Combine(back, "py"));
        File.WriteAllText(Path.Combine(g.ModDir, "nouveau.txt"), "x");
        Check("installation coupée : annulée au démarrage", Installer.Recover(g) && Tree(g.ModDir) == state && !Installer.Recover(g));

        // Un antivirus tient un fichier un court instant : l'installation attend au lieu de refuser.
        var held = File.Open(Path.Combine(g.ModDir, "savagewind.exe"), FileMode.Open, FileAccess.Read, FileShare.Read);
        var release = new Thread(() => { Thread.Sleep(900); held.Dispose(); });
        release.Start();
        Installer.Install(g, z7, r7, P, None);
        release.Join();
        Check("fichier tenu un instant : installation faite", Installer.InstalledVersion(g) == "1.2.0" && Installer.Verify(g, P, None).Count == 0);

        Installer.Uninstall(g);
        Check("retrait : sauvegardes gardées", !g.ModInstalled && File.Exists(Path.Combine(g.SaveDir, "game_data.sav")));
        var empty = new GameInstall(Path.Combine(_root, "vide"));
        Directory.CreateDirectory(empty.Dir);
        Refuses("mauvais dossier", () => Installer.Install(empty, z7, r7, P, None), "Savage Wind");
        var half = FakeGame("sans jeu");
        Files.DeleteTree(half.Extracted);
        Refuses("fichiers du jeu absents", () => Installer.Install(half, z7, r7, P, None), "propre copie");
        File.Delete(Path.Combine(half.Dir, "SDL3.dll"));
        Check("dépendance absente", half.Problem() != null);
    }

    static void Saves()
    {
        var g = FakeGame("sauvegardes");
        Directory.CreateDirectory(Path.Combine(g.SaveDir, "0"));
        var sav = Path.Combine(g.SaveDir, "0", "game_data.sav");
        File.WriteAllText(sav, "un");
        File.WriteAllText(Path.Combine(g.PlayDir, "savagewind.ini"), "vsync = on\r\n");
        var a = Backups.Create(g, "manuelle");
        File.WriteAllText(sav, "deux");
        File.WriteAllText(Path.Combine(g.SaveDir, "0", "en-trop"), "x");
        Backups.Restore(g, a);
        Check("restauration exacte", File.ReadAllText(sav) == "un" && !File.Exists(Path.Combine(g.SaveDir, "0", "en-trop")));
        Check("le profil remplacé est gardé", Backups.List().Any(f => f.EndsWith("_avant-restauration.zip", StringComparison.Ordinal)));
        var other = Path.Combine(_root, "autre.zip");
        using (var z = ZipFile.Open(other, ZipArchiveMode.Create)) z.CreateEntry("n'importe");
        Refuses("archive étrangère", () => Backups.Restore(g, other), "sauvegarde");
        File.WriteAllText(other, "pas un zip");
        Refuses("archive illisible", () => Backups.Restore(g, other), "illisible");
        Check("après refus, profil intact", File.ReadAllText(sav) == "un");
        var old = Path.Combine(g.LegacySave, "0");
        Directory.CreateDirectory(old);
        File.WriteAllText(Path.Combine(old, "game_data.sav"), "ancienne");
        Backups.Import(g, g.LegacySave);
        Check("import de l'ancien Co-op, source intacte", File.ReadAllText(sav) == "ancienne" && File.Exists(Path.Combine(old, "game_data.sav")));
        var s = new LauncherSettings { GameDir = g.Dir };
        var ini = Path.Combine(g.PlayDir, "savagewind.ini");
        File.WriteAllText(ini, "settings_version = 6\r\nvsync = on\r\nwindow_size = 1234x567\r\n");
        var gs = new GameSettings(s);
        var vsync = GameOption.All.First(o => o.Key == "vsync");
        gs.Set(vsync, "on");
        Check("réglage inchangé : rien à écrire", s.PendingGame.Count == 0);
        gs.Set(vsync, "off"); gs.Flush();
        Check("réglage écrit, les autres gardés", File.ReadAllText(ini) == "settings_version = 6\r\nvsync = off\r\nwindow_size = 1234x567\r\n" && s.PendingGame.Count == 0);
    }

    // ---- faux GitHub

    sealed class Feed : IDisposable
    {
        public readonly Dictionary<string, byte[]> Files = new();
        public readonly string Url;
        public int Cut = -1;
        readonly HttpListener _l = new();
        public Feed()
        {
            var t = new TcpListener(IPAddress.Loopback, 0); t.Start(); int port = ((IPEndPoint)t.LocalEndpoint).Port; t.Stop();
            Url = "http://127.0.0.1:" + port;
            _l.Prefixes.Add(Url + "/"); _l.Start();
            Task.Run(async () =>
            {
                while (_l.IsListening)
                {
                    HttpListenerContext c;
                    try { c = await _l.GetContextAsync(); } catch (Exception) { return; }
                    try
                    {
                        if (!Files.TryGetValue(c.Request.Url.AbsolutePath, out var b)) c.Response.StatusCode = 404;
                        else if (Cut >= 0 && b.Length > Cut) { c.Response.SendChunked = true; c.Response.OutputStream.Write(b, 0, Cut); }
                        else c.Response.OutputStream.Write(b, 0, b.Length);
                        c.Response.Close();
                    }
                    catch (Exception) { }
                }
            });
        }
        public void Dispose() => _l.Close();
    }

    static async Task Update()
    {
        using var ec = ECDsa.Create(ECCurve.NamedCurves.nistP256);
        var pub = ec.ExportParameters(false).Q;
        Check("clé du projet présente", Convert.FromBase64String(ReleaseKey.Public).Length == 64);
        Signing.PublicKey = Convert.ToBase64String(pub.X.Concat(pub.Y).ToArray());
        string Sign(string j) => Convert.ToBase64String(ec.SignData(Encoding.UTF8.GetBytes(j), HashAlgorithmName.SHA256));
        using var feed = new Feed();
        var listed = new List<string>();
        void Publish(string tag, bool pre, string version = null, Func<string, string> tamper = null, string signature = null)
        {
            var (r, zip) = FakeMod(version ?? tag.TrimStart('v'));
            var json = r.RawJson;
            feed.Files[$"/download/{tag}/release.json"] = Encoding.UTF8.GetBytes(tamper == null ? json : tamper(json));
            feed.Files[$"/download/{tag}/release.json.sig"] = Encoding.UTF8.GetBytes(signature ?? Sign(json));
            feed.Files[$"/download/{tag}/{r.Mod.Name}"] = File.ReadAllBytes(zip);
            listed.Insert(0, $"{{\"tag_name\":\"{tag}\",\"draft\":false,\"prerelease\":{(pre ? "true" : "false")},\"assets\":[{{\"name\":\"release.json\"}},{{\"name\":\"release.json.sig\"}}]}}");
            feed.Files["/releases"] = Encoding.UTF8.GetBytes("[" + string.Join(",", listed) + "]");
        }
        void Unpublish() { listed.RemoveAt(0); feed.Files["/releases"] = Encoding.UTF8.GetBytes("[" + string.Join(",", listed) + "]"); }
        async Task<string> Latest(string channel) { using var u = new Updater(feed.Url); return (await u.LatestAsync(channel, None))?.Version ?? "rien"; }
        async Task Refused(string name, Func<Task> a, string contains) { try { await a(); Check(name + " (aucun refus)", false); } catch (UserError e) { Check(name, e.Message.Contains(contains)); if (!e.Message.Contains(contains)) Console.WriteLine("     reçu : " + e.Message); } }

        feed.Files["/releases"] = Encoding.UTF8.GetBytes("[]");
        Check("rien de publié", await Latest("stable") == "rien");
        Publish("v1.0.0", false); Publish("v1.1.0-beta.1", true);
        Check("canal stable : pas de bêta", await Latest("stable") == "1.0.0");
        Check("canal expérimental : la bêta", await Latest("beta") == "1.1.0-beta.1");
        Publish("v1.2.0", false, null, j => j.Replace("\"notes\":\"n\"", "\"notes\":\"N\""));
        await Refused("manifeste modifié après signature", () => Latest("stable"), "signée"); Unpublish();
        Publish("v1.2.0", false, null, null, "AAAA");
        await Refused("signature absente ou fausse", () => Latest("stable"), "signée"); Unpublish();
        Publish("v9.9.9", false, "1.0.0");
        await Refused("ancien manifeste signé sous un nouveau numéro", () => Latest("stable"), "autre numéro"); Unpublish();
        await Refused("serveur coupé", async () => { using var u = new Updater("http://127.0.0.1:9"); await u.LatestAsync("stable", None); }, "injoignable");
        await Refused("flux d'essai hors de ce PC", () => { using var u = new Updater("http://exemple.fr"); return Task.CompletedTask; }, "ce PC");

        var g = FakeGame("mise à jour");
        var e = new Engine(new LauncherSettings { GameDir = g.Dir, Channel = "stable" }) { TestFeed = feed.Url };
        await e.CheckAsync(None);
        await e.InstallAsync(P, None);
        Check("installation depuis le réseau", e.Installed == "1.0.0" && !e.UpdateAvailable && !e.CanRollback);
        Directory.CreateDirectory(g.SaveDir);
        File.WriteAllText(Path.Combine(g.SaveDir, "game_data.sav"), "ma partie");
        Publish("v1.3.0", false);
        await e.CheckAsync(None);
        Check("mise à jour vue", e.UpdateAvailable);
        feed.Cut = 200;
        // (seul le gros fichier est coupé : les manifestes font plus de 200 octets eux aussi, on garde celui déjà lu)
        await Refused("téléchargement coupé", () => e.InstallAsync(P, None), "coupé");
        feed.Cut = -1;
        var key = feed.Files.Keys.First(k => k.StartsWith("/download/v1.3.0/mod-", StringComparison.Ordinal));
        var good = feed.Files[key];
        var wrong = (byte[])good.Clone(); wrong[wrong.Length / 2] ^= 1;
        feed.Files[key] = wrong;
        await Refused("téléchargement modifié", () => e.InstallAsync(P, None), "SHA-256");
        Check("après ces échecs, toujours la 1.0.0", e.Installed == "1.0.0" && Installer.Verify(g, P, None).Count == 0);
        feed.Files[key] = good;
        await e.InstallAsync(P, None);
        Check("mise à jour faite, copie du profil créée", e.Installed == "1.3.0" && Backups.List().Any(f => f.EndsWith("_avant-1.3.0.zip", StringComparison.Ordinal)));
        var last = e.Latest;
        Unpublish(); await e.CheckAsync(None);
        await Refused("un paquet plus ancien ne remplace pas le mod installé", () => e.InstallAsync(P, None), "plus récent");
        Check("toujours la 1.3.0", e.Installed == "1.3.0" && e.Latest.Version == "1.0.0" && last.Version == "1.3.0");
        feed.Files.Clear();
        File.WriteAllText(g.GameExe, "abîmé");
        await e.RepairAsync(P, None);
        Check("réparation sans réseau", Installer.Verify(g, P, None).Count == 0 && e.Installed == "1.3.0");
        Check("retour en arrière proposé", e.CanRollback);
        await e.RollbackAsync(P, None);
        Check("retour à la 1.0.0 sans réseau, sauvegarde gardée", e.Installed == "1.0.0" && File.ReadAllText(Path.Combine(g.SaveDir, "game_data.sav")) == "ma partie");
        // Un mod fait pour un autre moteur : jamais sans l'accord du joueur, et pas de retour vers ce qui ne démarrerait pas.
        var (next, nextZip) = FakeMod("2.0.0", null, SavageWind.GameLibs[0]);
        next.GameLib.Remove("bbbb");
        VersionStore.Keep(next, nextZip, new[] { "1.0.0" });
        Check("retour en arrière vers un autre moteur : pas proposé", !new Engine(new LauncherSettings { GameDir = g.Dir, PreviousVersion = "2.0.0" }).CanRollback);
        Check("dossier du joueur reconnu", !GameSetup.Ours(g.Dir));
        await Refused("moteur du joueur : pas touché sans son accord", () => new GameSetup(e, g.Dir).UpgradeAsync(false, P, None), "Mises à jour");
        var lib = Path.Combine(g.Dir, "extracted", "swgame.dll");
        Directory.CreateDirectory(Path.Combine(g.Dir, ".jeu-ancien"));
        File.Copy(lib, Path.Combine(g.Dir, ".jeu-ancien", "swgame.dll")); File.Copy(lib + ".id", Path.Combine(g.Dir, ".jeu-ancien", "swgame.dll.id"));
        File.Delete(lib + ".id");
        GameSetup.RecoverLib(g.Dir);
        Check("mise à niveau coupée : ancienne bibliothèque remise", g.GameLibId == "aaaa" && g.Problem() == null);
        SemVer V(string t) => SemVer.Parse(t);
        Check("canaux", Updater.InChannel("beta", V("0.9.0-beta.3"), true) && Updater.InChannel("beta", V("1.0.0"), false) && !Updater.InChannel("stable", V("0.9.0-beta.3"), true)
            && !Updater.InChannel("stable", V("1.0.0"), true) && !Updater.InChannel("beta", V("0.9.0-dev.1"), true) && Updater.InChannel("dev", V("0.9.0-dev.1"), true));
    }

    static async Task Probe()
    {
        using var host = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
        int port = ((IPEndPoint)host.Client.LocalEndPoint).Port;
        var t = Task.Run(async () =>
        {
            for (int i = 0; i < 2; i++)
            {
                var q = await host.ReceiveAsync();
                var a = new byte[32];
                Encoding.ASCII.GetBytes("SWPR").CopyTo(a, 0);
                Array.Copy(q.Buffer, 4, a, 4, 8);
                a[12] = 243; a[13] = 2; a[14] = 4; a[15] = 1;
                if (i == 0) a[5] ^= 1;  // (une réponse qui n'est pas pour nous)
                await host.SendAsync(a, 32, q.RemoteEndPoint);
            }
        });
        var s = new SessionInfo { Port = port, Addresses = { IPAddress.Loopback } };
        var r = await Net.ProbeAsync(s, None);
        Check("sonde : réponse étrangère ignorée, la bonne est lue", r.Answered && r.Protocol == 243 && r.Players == 2 && r.Max == 4 && r.NeedsPassword);
        await t;
        host.Close();
        Check("sonde : personne", !(await Net.ProbeAsync(s, None)).Answered);
        using var busy = new UdpClient(new IPEndPoint(IPAddress.Any, 0));
        Check("port occupé vu", !Net.UdpPortFree(((IPEndPoint)busy.Client.LocalEndPoint).Port));
    }

    static void Env()
    {
        Environment.SetEnvironmentVariable("SAVAGEWIND_COOP_PEER", "reste d'une autre session");
        var g = FakeGame("env");
        var s = new LauncherSettings { GameDir = g.Dir, Role = Role.Host, Port = 47010, Password = "ABCD", MaxPlayers = 3, SharedLoot = true, BloodMoon = false };
        var e = GameRunner.BuildEnvironment(g, s, null);
        Check("hôte : variables", e["SAVAGEWIND_COOP_PORT"] == "47010" && e["SAVAGEWIND_COOP_CODE"] == "ABCD" && e["SAVAGEWIND_COOP_MAX_PLAYERS"] == "3" && e["SAVAGEWIND_COOP_ONEWORLD"] == "1" && e["SAVAGEWIND_COOP_BLOODMOON"] == "0" && !e.ContainsKey("SAVAGEWIND_COOP_PEER"));
        Check("les échanges (G6) ne sont jamais activés", !e.Keys.Any(k => k.IndexOf("TRADE", StringComparison.OrdinalIgnoreCase) >= 0));
        s.Role = Role.Join;
        e = GameRunner.BuildEnvironment(g, s, new SessionInfo { Port = 5000, Password = "XYZ", Addresses = { IPAddress.Parse("10.0.0.9") } });
        Check("invité : variables", e["SAVAGEWIND_COOP_PEER"] == "10.0.0.9:5000" && e["SAVAGEWIND_COOP_CODE"] == "XYZ" && !e.ContainsKey("SAVAGEWIND_COOP_PORT"));
        s.Role = Role.Solo;
        e = GameRunner.BuildEnvironment(g, s, null);
        Check("hors session : aucun réseau", !e.ContainsKey("SAVAGEWIND_COOP_PORT") && !e.ContainsKey("SAVAGEWIND_COOP_PEER"));
        s.Role = Role.Join;
        var en = new Engine(s);
        Directory.CreateDirectory(g.ModDir);
        File.WriteAllText(Path.Combine(g.ModDir, "manifest.json"), "{\"protocol\":243}");
        Check("versions différentes et partie pleine expliquées", en.WhyNotJoin(new ProbeResult { Answered = true, Protocol = 242, Players = 1, Max = 8 }).Contains("autre version")
            && en.WhyNotJoin(new ProbeResult { Answered = true, Protocol = 243, Players = 4, Max = 4 }).Contains("pleine") && en.WhyNotJoin(new ProbeResult { Answered = true, Protocol = 243, Players = 1, Max = 4 }) == null);
    }
}
