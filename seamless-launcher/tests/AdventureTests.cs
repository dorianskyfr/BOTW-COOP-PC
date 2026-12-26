using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

/// <summary>Aventures, personnages et reprises, avec des sauvegardes fabriquées ici (aucun fichier du jeu).</summary>
static class AdventureTests
{
    static Action<string, bool> _check;
    static void Check(string n, bool ok) => _check("aventure : " + n, ok);
    static string Refused(Action a) { try { a(); return ""; } catch (UserError e) { return e.Message; } }

    // ---- Fausse sauvegarde : bonne taille, bons noms de drapeaux, valeurs inventées ----

    static byte[] Fake(int rupees, params (string Name, int Value)[] pouch)
    {
        var counts = new Dictionary<string, int>
        {
            ["PorchItem"] = 6720, ["PorchItem_Value1"] = 420, ["PorchItem_EquipFlag"] = 420, ["CurrentRupee"] = 1, ["MaxHartValue"] = 1, ["CurrentHart"] = 1,
            ["StaminaMax"] = 1, ["StaminaCurrentMax"] = 1, ["CookEffect0"] = 120, ["CookEffect1"] = 120, ["PlayerSavePos"] = 3, ["PlayerSavePosMapType"] = 8, ["PlayerSavePosMapName"] = 8,
            ["Clear_RemainsWater"] = 1, ["Clear_RemainsFire"] = 1, ["Clear_Dungeon000"] = 1, ["Clear_Dungeon001"] = 1, ["PlayReport_PlayTime"] = 1, ["IsGet_PlayerStole2"] = 1,
        };
        for (int i = 0; i < 5; i++) counts["CookMaterialName" + i] = 960;
        foreach (var (t, n) in new[] { ("Sword", 20), ("Bow", 14), ("Shield", 20) })
        {
            foreach (var x in new[] { "_FlagSp", "_ValueSp" }) counts["Porch" + t + x] = n;
            foreach (var x in new[] { "_Slot", "_FlagSp", "_ValueSp", "_Life_Slot" }) counts["EquipStand" + t + x] = 3;
        }
        var all = counts.SelectMany(k => Enumerable.Repeat(GameData.Crc(k.Key), k.Value)).ToList();
        int records = (GameData.Size - 16) / 8;
        for (uint i = 0; all.Count < records; i++) all.Add(0x1000 + i * 16);   // (d'autres drapeaux, sans importance)
        all.Sort();
        var b = new byte[GameData.Size];
        new byte[] { 0x30, 0x47, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 1, 0, 0, 0 }.CopyTo(b, 0);
        for (int i = 0; i < records; i++) BitConverter.GetBytes(all[i]).CopyTo(b, 12 + i * 8);
        for (int i = 1; i <= 4; i++) b[b.Length - i] = 0xFF;
        var d = new GameData(b);
        for (int i = 0; i < pouch.Length; i++) { d.Set("PorchItem", i * 16, 16, pouch[i].Name); d.Set("PorchItem_Value1", i, (uint)pouch[i].Value); }
        d.Set("CurrentRupee", 0, (uint)rupees); d.Set("MaxHartValue", 0, 52u); d.Set("CurrentHart", 0, 8u); d.Set("StaminaMax", 0, 1000f);
        d.Set("PlayerSavePosMapType", 0, 8, "MainField"); d.Set("Clear_RemainsWater", 0, 1u); d.Set("Clear_Dungeon000", 0, 1u); d.Set("IsGet_PlayerStole2", 0, 1u);
        return d.Raw;
    }

    static byte[] Caption(long when, bool hard = false)
    {
        var r = new[] { ("LastSaveTime_Upper", (uint)(when >> 32)), ("LastSaveTime_Lower", (uint)when), ("AoC_HardMode_Enabled", hard ? 1u : 0u) }.Select(x => (GameData.Crc(x.Item1), x.Item2)).OrderBy(x => x.Item1).ToList();
        return new byte[12].Concat(r.SelectMany(x => BitConverter.GetBytes(x.Item1).Concat(BitConverter.GetBytes(x.Item2)))).Concat(Enumerable.Repeat((byte)0xFF, 4)).ToArray();
    }

    static readonly (string, int)[] HostPouch = { ("Weapon_Sword_044", 2700), ("Armor_001_Upper", 0), ("Item_Fruit_A", 12), ("Obj_KorokNuts", 9), ("Obj_DRStone_Get", 1), ("PlayerStole2", 1), ("Obj_HeroSoul_Zora", 1) };

    static void WriteSave(string root, int slot, byte[] data, long when, bool hard = false)
    {
        var d = Path.Combine(root, "save_0", slot.ToString());
        Directory.CreateDirectory(d);
        File.WriteAllBytes(Path.Combine(d, "game_data.sav"), data);
        File.WriteAllBytes(Path.Combine(d, "caption.sav"), Caption(when, hard));
        File.WriteAllBytes(Path.Combine(root, "save_0", "option.sav"), new byte[920]);
        File.SetLastWriteTimeUtc(Path.Combine(d, "game_data.sav"), DateTimeOffset.FromUnixTimeSeconds(when).UtcDateTime);
    }

    static long _clock = 1_790_000_000;
    /// <summary>Ce que fait le jeu quand il enregistre : même personnage, rubis changés.</summary>
    static void Play(string root, int rupees)
    {
        var g = Path.Combine(root, "save_0", "0", "game_data.sav");
        var d = new GameData(File.ReadAllBytes(g));
        d.Set("CurrentRupee", 0, (uint)rupees);
        WriteSave(root, 0, d.Raw, _clock += 60);
    }
    static int Rupees(string root) => SaveSummary.Latest(root)?.Rupees ?? -1;

    static async Task<bool> Until(Func<bool> what, int seconds = 15)
    {
        for (int i = 0; i < seconds * 20; i++) { try { if (what()) return true; } catch (IOException) { } await Task.Delay(50); }
        return false;
    }

    public static async Task Run(Action<string, bool> check)
    {
        _check = check;
        Endpoint.DeadMs = 4000;
        Saves();
        Store();
        await Sessions();
    }

    static void Saves()
    {
        var host = Fake(900, HostPouch);
        var guest = new GameData(NewGuest.Strip(host));
        Check("nouvel invité : objets de quête, paravoile et pouvoirs gardés", string.Join(",", guest.Pouch().Select(i => i.Name)) == "Obj_DRStone_Get,PlayerStole2,Obj_HeroSoul_Zora");
        Check("nouvel invité : ni rubis ni armes de l'hôte, progression commune", guest.I("CurrentRupee") == 0 && guest.U("Clear_RemainsWater") == 1 && guest.U("CurrentHart") == 52 && SaveSummary.Of(guest).Weapons == 0);
        Check("la sauvegarde de l'hôte n'est pas modifiée", new GameData(host).I("CurrentRupee") == 900 && new GameData(host).Pouch().Count == HostPouch.Length);
        var s = SaveSummary.Of(new GameData(host));
        Check("résumé", s.Hearts == 13 && s.Rupees == 900 && s.Weapons == 1 && s.Shrines == 1 && s.Beasts.Single() == "Vah'Ruta");
        Snapshot a = new(), b = new();
        a.Add("save_0/0/game_data.sav", host, 5); a.Add("save_0/option.sav", new byte[920], 5);
        var changed = new GameData((byte[])host.Clone()); changed.Set("CurrentRupee", 0, 1u);
        b.Add("save_0/0/game_data.sav", changed.Raw, 6); b.Add("save_0/1/caption.jpg", new byte[70000], 6);
        var delta = b.Delta(a);
        Check($"seules les différences voyagent ({delta.Length} octets pour {b.Bytes})", delta.Length < 6000 && Snapshot.Apply(a, delta).Hash == b.Hash);
        string Bad(Action x) { try { x(); return "accepté"; } catch (FormatException) { return ""; } }
        Check("mauvaise base refusée", Bad(() => Snapshot.Apply(null, delta)) == "");
        Check("envoi tronqué refusé", Bad(() => Snapshot.Apply(a, delta.Take(delta.Length / 2).ToArray())) == "");
        Check("chemins interdits", new[] { "../x.sav", "save_0/0/../../x.exe", "save_0/0/evil.dll", "C:/x", "save_0/9/game_data.sav", "seamless/normal/a.exe", "seamless/identity.txt" }.All(p => !Snapshot.Accepts(p)));
        var evil = new Snapshot(); evil.Add("save_0/0/evil.exe", new byte[3], 1);
        Check("fichier étranger refusé à la réception", Bad(() => Snapshot.Apply(null, evil.Delta(null))) == "");
        var cheat = new GameData((byte[])host.Clone()); cheat.Set("MaxHartValue", 0, 4000u);
        Check("valeurs impossibles refusées", cheat.Implausible() != null && new GameData(host).Implausible() == null);
        Check("code court", SessionCodes.Parse(" abcdef-ghjkm npqrs ")?.Secret == "GHJKMNPQRS" && SessionCodes.Parse("ABCDEF-GHJKM-NPQR") == null && SessionCodes.Parse("ABCDEF-GHJKM-NPQR0") == null);
    }

    static Snapshot One(int rupees) { var s = new Snapshot(); s.Add("save_0/0/game_data.sav", Fake(rupees), 100 + rupees); s.Add("save_0/0/caption.sav", Caption(rupees), 100 + rupees); return s; }

    static void Difficulty()
    {
        var n = Adventure.Create("Normale");
        var x = Adventure.Create("Expert", true);
        Check("difficulté : choisie à la création et relue", n.Rules.Expert == false && Adventure.Open(n.Dir).Rules.Expert == false && Adventure.Open(x.Dir).Rules.Expert == true);
        Check("difficulté : traverse le réseau, les anciens lanceurs gardent leurs sept règles", Rules.Unpack(x.Rules.Pack()).Expert == true && x.Rules.Pack().Length == 8 && Rules.Unpack("0111101").Expert == null && new Rules().Pack().Length == 7);
        Check("difficulté : dite dans les règles", x.Rules.Describe()[0].Title == "Difficulté" && new Rules().Describe()[0].Title != "Difficulté");
        x.LearnDifficulty();
        Check("difficulté : pas commencée, le choix reste", x.Rules.Expert == true);
        WriteSave(n.World, 6, Fake(5, HostPouch), _clock, true);
        n.LearnDifficulty();
        Check("difficulté : une aventure commencée suit sa sauvegarde", n.Rules.Expert == true);
        WriteSave(n.World, 1, Fake(5, HostPouch), _clock + 5);
        n.LearnDifficulty();
        Check("difficulté : deux modes dans la même aventure, rien n'est imposé", n.Rules.Expert == null);
        Directory.Delete(n.Dir, true);
        Directory.Delete(x.Dir, true);
    }

    static void Store()
    {
        var a = Adventure.Create("  Hyrule à deux  ");
        Check("règles : une nouvelle aventure est en Seamless, sans dégâts entre joueurs", a.Rules.Mode == CoopMode.Seamless && !a.Rules.SharedLoot && !a.Rules.PlayerDamage);
        a.Rules = new Rules { SharedLoot = true, PlayerDamage = true };
        a.Save();
        var ruled = Adventure.Open(a.Dir).Rules;
        Check("règles : gardées avec l'aventure", ruled.Mode == CoopMode.Survival && ruled.PlayerDamage && ruled.Pack() == a.Rules.Pack());
        Check("règles : une règle de fond changée donne Personnalisé", new Rules { BloodMoon = false }.Mode == CoopMode.Custom && new Rules { Scenes = false }.Mode == CoopMode.Custom);
        Check("règles : ancien format du réseau et texte abîmé", Rules.Unpack("1011") is { SharedLoot: true, FightInvites: false, Scenes: true, PlayerDamage: false } && Rules.Unpack("1x11zz").Pack() == new Rules().Pack() && Rules.Unpack(null).Mode == CoopMode.Seamless);
        Check("règles : chaque règle change la description", new[] { new Rules { SharedLoot = true }, new Rules { PlayerDamage = true }, new Rules { FightInvites = false }, new Rules { BloodMoon = false }, new Rules { StoryVoices = false }, new Rules { Scenes = false }, new Rules { Progress = false } }
            .All(r => !r.Describe().SequenceEqual(new Rules().Describe()) && Rules.Unpack(r.Pack()).Pack() == r.Pack()));
        foreach (CoopMode m in Enum.GetValues(typeof(CoopMode)))
            if (m != CoopMode.Custom) Check("règles : le mode " + Rules.NameOf(m) + " se reconnaît et traverse le réseau", Rules.Unpack(Rules.For(m).Pack()).Mode == m);
        Check("règles : bêta 4.1 relue, progression commune", Rules.Unpack("011110") is { Progress: true, Mode: CoopMode.Seamless });
        Check("règles : pas de butin unique sans progression commune", !Rules.Unpack("1111100").SharedLoot);
        Difficulty();
        a.Rules = new Rules();
        a.Save();
        Check("créée dans son dossier", a.Name == "Hyrule à deux" && Directory.Exists(a.World) && Adventure.All().Any(x => x.Id == a.Id));
        WriteSave(a.World, 1, Fake(500, HostPouch), _clock);
        string p = new('a', 32);
        var (me, fresh) = a.Join(p, "Ami", p);
        Check("première venue : profil sans personnage tant que son lanceur n'a rien dit", fresh && me.Rev == 0);
        a.Commit(p, NewGuest.From(a.World), 0, "", null);
        Check("premier personnage créé depuis le monde", fresh && me.Rev == 1 && Rupees(a.PlayerSave(p)) == 0);
        Check("nouvelle version acceptée", a.Commit(p, One(10), 1, "s", null) == 2 && a.Commit(p, One(20), 2, "s", null) == 3);
        Check("version périmée refusée", Refused(() => a.Commit(p, One(5), 1, "s", null)).Contains("périmée") && Rupees(a.PlayerSave(p)) == 20);
        Check("même version renvoyée : pas de doublon", a.Commit(p, One(20), 2, "s", null) == 3);
        Check("empreinte annoncée vérifiée", Refused(() => a.Commit(p, One(30), 3, "s", "faux")).Contains("incomplète"));

        // Coupures de courant à chaque étape de l'échange.
        string live = a.PlayerSave(p);
        Directory.Move(live, live + ".old");
        a = Adventure.Open(a.Dir);
        Check("coupure : ancienne version déplacée, rien à la place → remise", a.Known(p).Rev == 3 && Rupees(live) == 20);
        var next = One(40);
        next.Write(live + ".new");
        a = Adventure.Open(a.Dir);
        Check("coupure pendant l'écriture : version inachevée ignorée", a.Known(p).Rev == 3 && Rupees(live) == 20 && !Directory.Exists(live + ".new"));
        next.Write(live + ".new");
        File.WriteAllText(Path.Combine(live + ".new", ".rev"), $"4\n{next.Hash}\ns\n");
        Directory.Move(live, live + ".old");
        a = Adventure.Open(a.Dir);
        Check("coupure juste avant la fin : version entière gardée", a.Known(p).Rev == 4 && Rupees(live) == 40);
        File.WriteAllBytes(Path.Combine(live, "save_0", "0", "game_data.sav"), new byte[GameData.Size]);
        File.Delete(Path.Combine(live, ".rev"));
        a = Adventure.Open(a.Dir);
        Check("sauvegarde détruite : dernière bonne version reprise", a.Known(p).Rev == 4 && Rupees(live) >= 10 && a.Load(p).Problem() == null);
        a.RestorePlayer(p, a.Revisions(p).Last());
        Check("ancienne version remise par l'hôte, avec un numéro neuf", a.Known(p).Rev == 5);

        // Copies, export, import, restauration.
        var backup = a.Backup("manuelle");
        long before = a.Known(p).Rev; string epoch = a.Epoch; int was = Rupees(a.PlayerSave(p));
        Play0(a.World, 777);
        a.Commit(p, One(60), before, "s", null);
        a.Restore(backup);
        Check("restauration : monde et personnage reviennent ensemble", Rupees(a.World) == 500 && Rupees(a.PlayerSave(p)) == was);
        Check("restauration : les copies annulées ne peuvent pas revenir", a.Epoch != epoch && a.Known(p).Rev > before + 1);
        Check("heures des fichiers gardées à la seconde", new DateTimeOffset(File.GetLastWriteTimeUtc(Path.Combine(a.World, "save_0", "1", "game_data.sav"))).ToUnixTimeSeconds() == _clock);
        a.Password = "motdepasse secret"; a.Lookup = "ABCDEF"; a.Save();
        var export = Path.Combine(AppPaths.Data, "export é.zip");
        a.Export(export);
        var meta = "";
        using (var z = Installer.OpenZip(export)) using (var r = new StreamReader(z.GetEntry("Metadata.json").Open())) meta = r.ReadToEnd();
        Check("export sans code ni mot de passe", !meta.Contains("motdepasse") && !meta.Contains(a.Secret) && !meta.Contains("ABCDEF"));
        var b = Adventure.Import(export);
        Check("import à côté de l'originale", b.Id != a.Id && b.Players.Count == 1 && Rupees(b.World) == 500 && b.Known(p).Rev == a.Known(p).Rev && b.Secret.Length == 10);
        Check("archive étrangère refusée", Refused(() => { var f = Path.Combine(AppPaths.Data, "x.zip"); using (var z = System.IO.Compression.ZipFile.Open(f, System.IO.Compression.ZipArchiveMode.Create)) z.CreateEntry("rien.txt"); Adventure.Import(f); }).Contains("pas une aventure"));
        var safe = b.Delete();
        Check("suppression avec copie de secours", !Directory.Exists(b.Dir) && File.Exists(safe) && Directory.Exists(a.Dir));
        var c = Adventure.FromSave("Importée", a.World);
        Check("import d'une ancienne partie", Rupees(c.World) == 500 && c.BackupList().Count == 1);
        Check("dossier sans sauvegarde refusé", Refused(() => Adventure.FromSave("x", AppPaths.Backups)).Contains("game_data.sav"));
    }
    static void Play0(string root, int rupees) { var d = new GameData(File.ReadAllBytes(Path.Combine(root, "save_0", "1", "game_data.sav"))); d.Set("CurrentRupee", 0, (uint)rupees); WriteSave(root, 0, d.Raw, _clock + 5000); }

    // ---- Vraies sessions, sur ce PC, avec plusieurs lanceurs simulés ----

    static readonly Build Same = new() { Launcher = "1.0.0", Mod = "1.0.0", Protocol = 243 };

    static async Task<GuestSession> Join(HostSession h, Identity who, string name, string root, Build b = null, string password = "")
    {
        var g = new GuestSession(who, name, b ?? Same, new SessionInfo { Secret = h.Adventure.Secret, Password = password, Port = h.Port, Addresses = { IPAddress.Loopback } }, null) { Root = root };
        try { await g.OpenAsync(CancellationToken.None); return g; }
        catch { g.Dispose(); throw; }
    }
    static async Task<string> JoinRefused(Func<Task<GuestSession>> j) { try { (await j()).Dispose(); return ""; } catch (UserError e) { return e.Message; } }

    static async Task Sessions()
    {
        var a = Adventure.Create("Session");
        a.Password = "ensemble"; a.MaxPlayers = 3; a.Save();
        WriteSave(a.World, 0, Fake(300, HostPouch), _clock);
        Identity me = Identity.New(), x = Identity.New(), y = Identity.New();
        string r1 = Path.Combine(AppPaths.Data, "pc-1"), r2 = Path.Combine(AppPaths.Data, "pc-2"), r3 = Path.Combine(AppPaths.Data, "pc-3");
        Task<GuestSession> J(HostSession h, Identity w, string n, string r, Build b = null) => Join(h, w, n, r, b, "ensemble");
        var host = new HostSession(a, me, "Hôte", Same, 0, null);
        try
        {
            var both = await Task.WhenAll(J(host, x, "Ami", r1), J(host, y, "Amie", r2));
            GuestSession g1 = both[0], g2 = both[1];
            Check("deux invités reçoivent leur personnage", Rupees(g1.SaveDir) == 0 && Rupees(g2.SaveDir) == 0 && g1.SaveDir != g2.SaveDir);
            Check("salon : noms et place des joueurs", await Until(() => g1.Members.Count == 3 && g1.Members.Any(m => m.Name == "Amie") && g1.Members[0].Host));
            Check("partie pleine expliquée", (await JoinRefused(() => J(host, Identity.New(), "Trop", r3))).Contains("pleine"));
            Check("autre version refusée", (await JoinRefused(() => J(host, x, "Ami", r3, new Build { Mod = "0.9.0", Protocol = 243 }))).Contains("versions"));
            Check("identité de l'hôte refusée à un invité", (await JoinRefused(() => J(host, me, "Hôte", r3))).Contains("même identité"));

            Play(g1.SaveDir, 111);
            Play(g2.SaveDir, 222);
            Check("chaque sauvegarde arrive chez l'hôte, séparément", await Until(() => Rupees(a.PlayerSave(x.Id)) == 111 && Rupees(a.PlayerSave(y.Id)) == 222) && await Until(() => !g1.Pending && !g2.Pending));
            long rev = a.Known(x.Id).Rev;

            // Panne chez l'invité après une sauvegarde que l'hôte n'a jamais reçue.
            g1.TestCut();
            Play(g1.SaveDir, 150);
            await Task.Delay(300);
            Check("coupure : l'hôte garde la dernière version confirmée", Rupees(a.PlayerSave(x.Id)) == 111);
            var old = Path.Combine(AppPaths.Data, "vieille copie");
            Files.CopyTree(r1, old);
            g1 = await J(host, x, "Ami", r1);
            Check("retour : la sauvegarde non confirmée est reprise", await Until(() => Rupees(a.PlayerSave(x.Id)) == 150) && a.Known(x.Id).Rev == rev + 1);

            // Autre PC, sans rien : le même personnage.
            Play(g1.SaveDir, 175);
            await Until(() => Rupees(a.PlayerSave(x.Id)) == 175);
            await Until(() => !g1.Pending);
            g1.Dispose();
            g1 = await J(host, x, "Nouveau nom", r3);
            Check("nouveau PC : même personnage, malgré un autre pseudonyme", Rupees(g1.SaveDir) == 175 && a.Players.Count == 2 && a.Known(x.Id).Name == "Nouveau nom");
            g1.Dispose();

            // Un PC revient avec une vieille copie modifiée.
            Play(Path.Combine(old, a.Id, "save"), 999);
            g1 = await J(host, x, "Ami", old);
            Check("vieille copie : la version de l'hôte la remplace", Rupees(g1.SaveDir) == 175 && Rupees(a.PlayerSave(x.Id)) == 175);
            Check("vieille copie gardée à part", Directory.GetDirectories(Path.Combine(old, a.Id, "non-confirmees")).Any(d => Rupees(d) == 999));

            // Quelqu'un prend le même pseudonyme : autre identité, donc autre personnage.
            g2.Dispose();
            await Until(() => host.Members().Count(m => m.Online) == 2);
            var z = await JoinRefused(() => J(host, Identity.New(), "Ami", r2 + "b"));
            Check("même pseudonyme, autre identité : jamais le même personnage", z.Contains("pleine") || a.Players.Count == 3 && Rupees(a.PlayerSave(x.Id)) == 175);

            // Hôte qui s'arrête brutalement pendant que l'invité joue, puis revient.
            host.Dispose();
            Check("fermeture de l'hôte annoncée", await Until(() => g1.State.Contains("fermé")));
            g1.Dispose();
            Play(g1.SaveDir, 190);
            host = new HostSession(Adventure.Open(a.Dir), me, "Hôte", Same, 0, null);
            a = host.Adventure;
            g1 = await J(host, x, "Ami", old);
            Check("l'hôte revient : la dernière sauvegarde de l'invité est reprise", await Until(() => Rupees(a.PlayerSave(x.Id)) == 190));
            await Until(() => !g1.Pending);

            // Droits de l'hôte.
            host.Kick(x.Id, true);
            Check("joueur bloqué : déconnecté", await Until(() => g1.State.Contains("bloqué")));
            Check("joueur bloqué : ne revient pas", (await JoinRefused(() => J(host, x, "Ami", old))).Contains("bloqué"));
            a.SetBlocked(x.Id, false);
            a.Closed = true;
            int turned = 0;
            host.TurnedAway += _ => turned++;
            Check("aventure fermée aux nouveaux", (await JoinRefused(() => J(host, Identity.New(), "Neuf", r3 + "c"))).Contains("nouveau joueur"));
            Check("l'hôte est prévenu qu'un nouveau joueur attend", await Until(() => turned == 1));
            a.Closed = false;
            using (var late = await J(host, Identity.New(), "Neuf", r3 + "d")) Check("aventure rouverte : le nouveau joueur entre", late != null);
            g1.Dispose();

            // L'hôte revient à une copie plus ancienne : l'invité ne ramène pas son avance.
            host.Dispose();
            var auto = a.BackupList().First(f => f.Contains("auto-debut"));
            a.Restore(auto);
            Play(g1.SaveDir, 500);
            host = new HostSession(a, me, "Hôte", Same, 0, null);
            int official = Rupees(a.PlayerSave(x.Id));
            g1 = await J(host, x, "Ami", old);
            Check("après une restauration, la version de l'hôte s'impose", official != 500 && Rupees(g1.SaveDir) == official);
            g1.Dispose();
        }
        finally { host.Dispose(); }

        // Liaison coupée puis rétablie d'elle-même, pendant la partie.
        var c = Adventure.Create("Coupure");
        WriteSave(c.World, 0, Fake(300, HostPouch), _clock);
        using var h2 = new HostSession(c, me, "Hôte", Same, 0, null);
        using var g = await Join(h2, x, "Ami", Path.Combine(AppPaths.Data, "pc-4"));
        h2.Net_.TestNoDirect = true;
        Check("perte de liaison remarquée", await Until(() => g.Lost, 12));
        Play(g.SaveDir, 321);
        h2.Net_.TestNoDirect = false;
        Check("liaison rétablie seule, sauvegarde envoyée", await Until(() => !g.Lost && Rupees(c.PlayerSave(x.Id)) == 321, 40));

        // Nouvelle partie à deux : l'hôte n'a encore aucune sauvegarde.
        var n = Adventure.Create("Neuve");
        using var h3 = new HostSession(n, me, "Hôte", Same, 0, null);
        using var g3 = await Join(h3, y, "Amie", Path.Combine(AppPaths.Data, "pc-5"));
        Check("aventure neuve : l'invité commence aussi une nouvelle partie", Rupees(g3.SaveDir) == -1);
        WriteSave(g3.SaveDir, 0, Fake(7), _clock);
        Check("aventure neuve : première sauvegarde enregistrée", await Until(() => n.Known(y.Id).Rev == 1 && Rupees(n.PlayerSave(y.Id)) == 7));
    }
}
