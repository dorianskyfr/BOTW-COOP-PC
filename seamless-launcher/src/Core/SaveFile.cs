using System;
using System.Collections.Generic;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace SeamlessLauncher;

/// <summary>
/// game_data.sav de la 1.9.0 : 12 octets d'en-tête, puis des couples (CRC32 du nom du drapeau, valeur) triés, puis FFFFFFFF.
/// Un tableau ou un texte est une suite de couples de même numéro. Rien n'est écrit ailleurs que dans ces valeurs.
/// </summary>
public sealed class GameData
{
    public const int Size = 1027248;
    static readonly byte[] Head = { 0x30, 0x47, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 1, 0, 0, 0 };
    public readonly byte[] Raw;
    readonly Dictionary<uint, (int At, int Count)> _at = new();

    public GameData(byte[] raw, bool caption = false)
    {
        if (raw.Length < 16 || (raw.Length & 7) != 0 || !caption && (raw.Length != Size || !raw.Take(12).SequenceEqual(Head))) throw new FormatException("sauvegarde illisible (version ou taille inattendue)");
        if (raw.Skip(raw.Length - 4).Any(b => b != 0xFF)) throw new FormatException("sauvegarde incomplète");
        Raw = raw;
        uint last = 0;
        for (int o = 12; o < raw.Length - 4; o += 8)
        {
            uint h = BitConverter.ToUInt32(raw, o);
            if (o > 12 && h == last) { var (at, n) = _at[h]; _at[h] = (at, n + 1); continue; }
            if (h < last) throw new FormatException("sauvegarde abîmée");
            _at[h] = (o + 4, 1);
            last = h;
        }
    }

    static readonly uint[] Table = Enumerable.Range(0, 256).Select(i => { uint c = (uint)i; for (int k = 0; k < 8; k++) c = (c & 1) != 0 ? c >> 1 ^ 0xEDB88320 : c >> 1; return c; }).ToArray();
    public static uint Crc(string s) { uint c = 0xFFFFFFFF; foreach (var b in Encoding.ASCII.GetBytes(s)) c = c >> 8 ^ Table[(c ^ b) & 255]; return ~c; }

    public bool Has(string name) => _at.ContainsKey(Crc(name));
    public int Count(string name) => _at.TryGetValue(Crc(name), out var r) ? r.Count : 0;
    int At(string name, int i)
    {
        if (!_at.TryGetValue(Crc(name), out var r) || i < 0 || i >= r.Count) throw new FormatException("sauvegarde sans « " + name + " »");
        return r.At + i * 8;
    }
    public uint U(string name, int i = 0) => BitConverter.ToUInt32(Raw, At(name, i));
    public int I(string name, int i = 0) => BitConverter.ToInt32(Raw, At(name, i));
    public float F(string name, int i = 0) => BitConverter.ToSingle(Raw, At(name, i));
    public string Text(string name, int from, int words)
    {
        var b = Enumerable.Range(0, words).SelectMany(i => Raw.Skip(At(name, from + i)).Take(4)).TakeWhile(x => x != 0).ToArray();
        return Encoding.UTF8.GetString(b);
    }
    public void Set(string name, int i, uint v) => BitConverter.GetBytes(v).CopyTo(Raw, At(name, i));
    public void Set(string name, int i, float v) => BitConverter.GetBytes(v).CopyTo(Raw, At(name, i));
    public void Set(string name, int from, int words, string text)
    {
        var b = new byte[words * 4];
        Encoding.UTF8.GetBytes(text).CopyTo(b, 0);
        for (int i = 0; i < words; i++) Set(name, from + i, BitConverter.ToUInt32(b, i * 4));
    }
    public void Fill(string name, params uint[] pattern) { for (int i = 0, n = Count(name); i < n; i++) Set(name, i, pattern[i % pattern.Length]); }

    public const int Slots = 420;
    public sealed class Item { public string Name; public int Value; public bool Equipped; }
    public List<Item> Pouch()
    {
        var o = new List<Item>();
        for (int i = 0; i < Slots; i++)
        {
            var n = Text("PorchItem", i * 16, 16);
            if (n != "") o.Add(new Item { Name = n, Value = I("PorchItem_Value1", i), Equipped = U("PorchItem_EquipFlag", i) != 0 });
        }
        return o;
    }

    /// <summary>Sac illisible, cœurs ou rubis impossibles : une copie pareille n'est jamais enregistrée chez l'hôte.</summary>
    public string Implausible()
    {
        try
        {
            if (U("MaxHartValue") is < 4 or > 120 || U("CurrentHart") > 200) return "cœurs impossibles";
            if (I("CurrentRupee") is < 0 or > 999999) return "rubis impossibles";
            if (!(F("StaminaMax") is >= 1000 and <= 3000)) return "endurance impossible";
            var items = Pouch();
            if (items.Any(i => !Regex.IsMatch(i.Name, @"^[A-Za-z0-9_]{3,63}$"))) return "sac illisible";
            // (-1 : ce que le jeu écrit pour une tenue reçue sans valeur)
            if (items.Any(i => i.Value < -1 || i.Value > 1_000_000)) return "quantité impossible";
            return null;
        }
        catch (FormatException e) { return e.Message; }
    }
}

/// <summary>Résumé d'une sauvegarde, pour les fiches d'aventure et la vue de l'hôte.</summary>
public sealed class SaveSummary
{
    public int Slot, Hearts, Rupees, Shrines, Items, Weapons, PlaySeconds; public double Stamina; public DateTime When;
    public string[] Beasts = new string[0]; public bool Hard;

    static readonly (string Flag, string Name)[] Remains = { ("Clear_RemainsWater", "Vah'Ruta"), ("Clear_RemainsFire", "Vah'Rudania"), ("Clear_RemainsWind", "Vah'Medoh"), ("Clear_RemainsElectric", "Vah'Naboris") };

    /// <summary>L'emplacement enregistré en dernier (d'après sa fiche), ou null s'il n'y a pas encore de sauvegarde.</summary>
    public static SaveSummary Latest(string saveRoot)
    {
        var dir = Path.Combine(saveRoot, "save_0");
        if (!Directory.Exists(dir)) return null;
        SaveSummary best = null;
        for (int n = 0; n < 8; n++)
        {
            string g = Path.Combine(dir, n.ToString(), "game_data.sav"), c = Path.Combine(dir, n.ToString(), "caption.sav");
            if (!File.Exists(g) || !File.Exists(c)) continue;
            try
            {
                var cap = new GameData(File.ReadAllBytes(c), true);
                var when = DateTimeOffset.FromUnixTimeSeconds((long)cap.U("LastSaveTime_Upper") << 32 | cap.U("LastSaveTime_Lower")).LocalDateTime;
                if (best != null && best.When >= when) continue;
                best = Of(new GameData(File.ReadAllBytes(g)));
                best.When = when; best.Slot = n; best.Hard = cap.Has("AoC_HardMode_Enabled") && cap.U("AoC_HardMode_Enabled") != 0;
            }
            catch (Exception e) when (e is FormatException || e is IOException || e is ArgumentOutOfRangeException) { Log.Write($"emplacement {n} illisible : {e.Message}"); }
        }
        return best;
    }

    /// <summary>Les modes présents dans les sauvegardes : vrai pour Expert.</summary>
    public static List<bool> Modes(string saveRoot)
    {
        var o = new List<bool>();
        for (int n = 0; n < 8; n++)
        {
            string c = Path.Combine(saveRoot, "save_0", n.ToString(), "caption.sav");
            if (!File.Exists(c) || !File.Exists(Path.Combine(Path.GetDirectoryName(c), "game_data.sav"))) continue;
            try
            {
                var cap = new GameData(File.ReadAllBytes(c), true);
                o.Add(cap.Has("AoC_HardMode_Enabled") && cap.U("AoC_HardMode_Enabled") != 0);
            }
            catch (Exception e) when (e is FormatException || e is IOException) { Log.Write($"fiche {n} illisible : {e.Message}"); }
        }
        return o.Distinct().ToList();
    }

    public static SaveSummary Of(GameData d)
    {
        var p = d.Pouch();
        return new SaveSummary
        {
            Hearts = (int)d.U("MaxHartValue") / 4, Stamina = d.F("StaminaMax") / 1000, Rupees = d.I("CurrentRupee"), Items = p.Count,
            Weapons = p.Count(i => i.Name.StartsWith("Weapon_", StringComparison.Ordinal)),
            Shrines = Enumerable.Range(0, 137).Count(i => d.Has($"Clear_Dungeon{i:000}") && d.U($"Clear_Dungeon{i:000}") != 0),
            PlaySeconds = d.Has("PlayReport_PlayTime") ? (int)Math.Min(int.MaxValue, d.U("PlayReport_PlayTime")) : 0,
            Beasts = Remains.Where(r => d.Has(r.Flag) && d.U(r.Flag) != 0).Select(r => r.Name).ToArray(),
        };
    }

    public string Text => $"{Hearts} cœurs · endurance {Stamina:0.#} · {Rupees} rubis · {Items} objets · {Shrines} sanctuaires · " + (Beasts.Length == 0 ? "aucune créature divine libérée" : Beasts.Length + (Beasts.Length == 1 ? " créature divine libérée" : " créatures divines libérées"));
}

/// <summary>
/// Le personnage d'un nouvel invité, tiré du monde de l'hôte : progression commune, runes, paravoile, pouvoirs des Prodiges et
/// objets de quête ; aucune arme, tenue, matière ni rubis de l'hôte.
/// </summary>
public static class NewGuest
{
    static bool Keeps(string item) => item != "Obj_KorokNuts" && item != "Obj_DungeonClearSeal" && (item.StartsWith("Obj_", StringComparison.Ordinal) || item == "PlayerStole2");

    public static byte[] Strip(byte[] host)
    {
        var d = new GameData((byte[])host.Clone());
        var kept = d.Pouch().Where(i => Keeps(i.Name)).ToList();
        for (int i = 0; i < GameData.Slots; i++)
        {
            var k = i < kept.Count ? kept[i] : null;
            d.Set("PorchItem", i * 16, 16, k?.Name ?? "");
            d.Set("PorchItem_Value1", i, (uint)(k?.Value ?? 0));
            d.Set("PorchItem_EquipFlag", i, k?.Equipped == true ? 1u : 0);
        }
        foreach (var t in new[] { "Sword", "Bow", "Shield" })
        {
            foreach (var x in new[] { "_FlagSp", "_ValueSp" }) d.Fill("Porch" + t + x, 0);
            foreach (var x in new[] { "_Slot", "_FlagSp", "_ValueSp", "_Life_Slot" }) d.Fill("EquipStand" + t + x, 0);
        }
        foreach (var n in new[] { "CookEffect0", "CookEffect1" }) d.Fill(n, 0xBF800000, 0);  // (-1, 0) : pas de plat
        for (int i = 0; i < 5; i++) d.Fill("CookMaterialName" + i, 0);
        d.Set("CurrentRupee", 0, 0u);
        d.Set("CurrentHart", 0, d.U("MaxHartValue"));
        d.Set("StaminaCurrentMax", 0, d.F("StaminaMax"));
        if (d.Text("PlayerSavePosMapType", 0, d.Count("PlayerSavePosMapType")) != "MainField")
        {
            // L'hôte est dans un sanctuaire ou une créature divine : l'invité commence sur le Plateau du Prélude.
            d.Set("PlayerSavePos", 0, -1130f); d.Set("PlayerSavePos", 1, 237.4f); d.Set("PlayerSavePos", 2, 1914.5f);
            d.Set("PlayerSavePosMapType", 0, d.Count("PlayerSavePosMapType"), "MainField");
            d.Set("PlayerSavePosMapName", 0, d.Count("PlayerSavePosMapName"), "D-6");
        }
        return d.Raw;
    }

    /// <summary>null si le monde de l'hôte n'a pas encore de sauvegarde : tout le monde commence alors une nouvelle partie.</summary>
    public static Snapshot From(string worldSave)
    {
        var last = SaveSummary.Latest(worldSave);
        if (last == null) return null;
        var world = Snapshot.Read(worldSave);
        string slot = $"save_0/{last.Slot}/";
        var o = new Snapshot();
        foreach (var f in world.Files.Values.Where(f => f.Path.StartsWith(slot, StringComparison.Ordinal) || f.Path == "save_0/option.sav" || f.Path.StartsWith("save_0/tracker/", StringComparison.Ordinal)))
            o.Add(f.Path, f.Path.EndsWith("game_data.sav", StringComparison.Ordinal) ? Strip(f.Data) : f.Data, f.Time);
        // Même numéro de sauvegarde que l'hôte : s'il recharge cet emplacement, l'invité recharge le sien.
        if (world.Files.TryGetValue("coop_hostsave.txt", out var ids))
        {
            var line = Encoding.ASCII.GetString(ids.Data).Split('\n').Select(l => l.Trim().Split(' ')).FirstOrDefault(p => p.Length == 3 && p[0] == last.Slot.ToString() && p[1] != "0");
            var mine = o.Files[slot + "game_data.sav"].Time;
            if (line != null && line[2] == mine.ToString())
                o.Add("coop_hostsave.txt", Encoding.ASCII.GetBytes(string.Concat(Enumerable.Range(0, 8).Select(i => i == last.Slot ? $"{i} {line[1]} {mine}\n" : $"{i} 0 0\n"))), mine);
        }
        return o;
    }
}

/// <summary>
/// Un dossier de sauvegarde entier, en mémoire. Les échanges ne portent que les blocs de 4 Ko qui ont changé depuis une version
/// connue des deux côtés, avec l'empreinte de chaque fichier : le résultat est exact ou refusé.
/// </summary>
public sealed class Snapshot
{
    public sealed class Item { public string Path; public byte[] Data; public long Time; public byte[] Sha; }
    public readonly SortedDictionary<string, Item> Files = new(StringComparer.Ordinal);
    const int Block = 4096;
    public const long MaxBytes = 96L << 20;

    /// <summary>Les seuls fichiers acceptés d'un autre joueur : jamais un programme, jamais un autre dossier.</summary>
    static readonly Regex Allowed = new(@"^(save_0/[0-7]/(game_data\.sav|caption\.sav|caption\.jpg)|save_0/option\.sav|save_0/tracker/trackblock\d\d\.sav|save_0/(album|pict_book)/[A-Za-z0-9_\-]{1,40}\.(jpg|sav)|coop_hostsave\.txt|seamless/(normal|expert)/([a-z]{1,20}\.(tsv|txt)|g6-[0-9a-f]{32}-[0-9a-f]{32}\.log(\.\d\.mark)?))$", RegexOptions.CultureInvariant);
    public static bool Accepts(string path) => path.Length < 160 && Allowed.IsMatch(path);

    public void Add(string path, byte[] data, long time) => Files[path] = new Item { Path = path, Data = data, Time = time, Sha = Crypto.Sha(data) };
    public string Hash => SeamlessLauncher.Files.Hex(Crypto.Sha(Files.Values.SelectMany(f => Encoding.UTF8.GetBytes(f.Path + "\n").Concat(f.Sha)).ToArray()));
    public long Bytes => Files.Values.Sum(f => (long)f.Data.Length);
    public bool HasSave => Files.Keys.Any(k => k.EndsWith("/game_data.sav", StringComparison.Ordinal));

    /// <summary>Lit le dossier. S'il change pendant la lecture (le jeu enregistre), recommence.</summary>
    public static Snapshot Read(string root)
    {
        for (int attempt = 0; ; attempt++)
        {
            var o = new Snapshot();
            try
            {
                string before = Signature(root);
                if (Directory.Exists(root))
                    foreach (var f in Directory.GetFiles(root, "*", SearchOption.AllDirectories))
                    {
                        var rel = SeamlessLauncher.Files.Relative(root, f).Replace('\\', '/');
                        if (!Accepts(rel)) continue;
                        using var s = new FileStream(f, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
                        var b = new byte[s.Length];
                        for (int at = 0; at < b.Length;) { int n = s.Read(b, at, b.Length - at); if (n == 0) throw new IOException("fichier raccourci pendant la lecture"); at += n; }
                        o.Add(rel, b, new DateTimeOffset(File.GetLastWriteTimeUtc(f)).ToUnixTimeSeconds());
                    }
                if (before == Signature(root)) return o;
            }
            catch (IOException) when (attempt < 20) { }
            if (attempt >= 20) throw new IOException("la sauvegarde change sans arrêt");
            Thread.Sleep(250);
        }
    }

    /// <summary>Change dès qu'un fichier de sauvegarde change ; ne lit pas leur contenu.</summary>
    public static string Signature(string root)
    {
        if (!Directory.Exists(root)) return "";
        return string.Join("|", new DirectoryInfo(root).GetFiles("*", SearchOption.AllDirectories).OrderBy(f => f.FullName, StringComparer.Ordinal).Select(f => f.Name + f.Length + ":" + f.LastWriteTimeUtc.Ticks));
    }

    public void Write(string root)
    {
        Directory.CreateDirectory(root);
        foreach (var f in Files.Values)
        {
            var p = Installer.SafeJoin(root, f.Path.Replace('/', '\\'));
            Directory.CreateDirectory(System.IO.Path.GetDirectoryName(p));
            using (var s = new FileStream(p, FileMode.Create, FileAccess.Write)) { s.Write(f.Data, 0, f.Data.Length); s.Flush(true); }
            File.SetLastWriteTimeUtc(p, DateTimeOffset.FromUnixTimeSeconds(f.Time).UtcDateTime);
        }
    }

    public byte[] Delta(Snapshot from)
    {
        var m = new MemoryStream();
        using (var z = new DeflateStream(m, CompressionLevel.Optimal, true))
        using (var w = new BinaryWriter(z, Encoding.UTF8))
        {
            w.Write(Files.Count);
            foreach (var f in Files.Values)
            {
                Item old = null;
                from?.Files.TryGetValue(f.Path, out old);
                w.Write(f.Path); w.Write(f.Data.Length); w.Write(f.Time); w.Write(f.Sha);
                var changed = new List<int>();
                for (int b = 0; b * Block < f.Data.Length; b++)
                {
                    int at = b * Block, n = Math.Min(Block, f.Data.Length - at);
                    bool same = old != null && at + n <= old.Data.Length;
                    for (int i = 0; same && i < n; i++) same = f.Data[at + i] == old.Data[at + i];
                    if (!same) changed.Add(b);
                }
                w.Write(changed.Count);
                foreach (var b in changed) { w.Write(b); w.Write(f.Data, b * Block, Math.Min(Block, f.Data.Length - b * Block)); }
            }
        }
        return m.ToArray();
    }

    /// <summary>Reconstruit la version envoyée. Toute anomalie (chemin, taille, empreinte) refuse l'ensemble.</summary>
    public static Snapshot Apply(Snapshot from, byte[] delta)
    {
        try
        {
            using var z = new DeflateStream(new MemoryStream(delta), CompressionMode.Decompress);
            using var r = new BinaryReader(z, Encoding.UTF8);
            var o = new Snapshot();
            int files = r.ReadInt32();
            if (files < 0 || files > 2000) throw new FormatException("trop de fichiers");
            long total = 0;
            for (int i = 0; i < files; i++)
            {
                var path = r.ReadString();
                int size = r.ReadInt32();
                long time = r.ReadInt64();
                var sha = r.ReadBytes(32);
                total += size;
                if (!Accepts(path) || size < 0 || size > 8 << 20 || total > MaxBytes || time < 0 || time > 1L << 34) throw new FormatException("fichier refusé");
                if (path.EndsWith("game_data.sav", StringComparison.Ordinal) && size != GameData.Size) throw new FormatException("sauvegarde de taille inattendue");
                var data = new byte[size];
                Item old = null;
                from?.Files.TryGetValue(path, out old);
                if (old != null) Buffer.BlockCopy(old.Data, 0, data, 0, Math.Min(size, old.Data.Length));
                int blocks = r.ReadInt32();
                if (blocks < 0 || blocks > size / Block + 1) throw new FormatException("blocs");
                for (int b = 0; b < blocks; b++)
                {
                    int n = r.ReadInt32();
                    if (n < 0 || (long)n * Block >= size) throw new FormatException("bloc");
                    int len = Math.Min(Block, size - n * Block);
                    var part = r.ReadBytes(len);
                    if (part.Length != len) throw new FormatException("bloc incomplet");
                    part.CopyTo(data, n * Block);
                }
                o.Add(path, data, time);
                if (!o.Files[path].Sha.SequenceEqual(sha)) throw new FormatException("empreinte différente : " + path);
            }
            return o;
        }
        catch (Exception e) when (e is EndOfStreamException || e is InvalidDataException || e is ArgumentException || e is DecoderFallbackException) { throw new FormatException("envoi illisible", e); }
    }

    /// <summary>null si chaque sauvegarde est lisible et plausible.</summary>
    public string Problem()
    {
        foreach (var f in Files.Values.Where(f => f.Path.EndsWith("/game_data.sav", StringComparison.Ordinal)))
            try { var why = new GameData(f.Data).Implausible(); if (why != null) return why; }
            catch (FormatException e) { return e.Message; }
        return null;
    }
}
