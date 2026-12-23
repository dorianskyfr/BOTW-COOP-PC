using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

// Lecture, sur ce PC, des fichiers du jeu que le joueur fournit (NSP ou XCI) avec les clés de SA console. Aucune clé n'est
// fournie, téléchargée, affichée, journalisée ni copiée ailleurs. Formats décrits publiquement (switchbrew.org).

/// <summary>Clés de la console du joueur (prod.keys). Gardées en mémoire seulement.</summary>
public sealed class ConsoleKeys
{
    readonly Dictionary<string, byte[]> _k = new(StringComparer.OrdinalIgnoreCase);
    public byte[] this[string name] => _k.TryGetValue(name, out var v) ? v : null;
    public int Count => _k.Count;

    public static ConsoleKeys Parse(IEnumerable<string> lines)
    {
        var o = new ConsoleKeys();
        foreach (var l in lines)
        {
            int e = l.IndexOf('=');
            if (e <= 0 || l.TrimStart().StartsWith("#", StringComparison.Ordinal)) continue;
            var hex = l.Substring(e + 1).Trim();
            if (hex.Length is 32 or 64 && hex.All(Uri.IsHexDigit)) o._k[l.Substring(0, e).Trim()] = FromHex(hex);
        }
        return o;
    }

    public static ConsoleKeys Load(string path)
    {
        if (!File.Exists(path)) throw new UserError("Le fichier de clés est introuvable. Choisissez le fichier « prod.keys » de votre console.");
        if (new FileInfo(path).Length > 1 << 20) throw new UserError("Ce fichier est trop grand pour être un « prod.keys ».");
        var k = Parse(File.ReadAllLines(path));
        if (k["header_key"]?.Length != 32) throw new UserError("Ce fichier ne contient pas les clés attendues (« header_key » manque). Choisissez le « prod.keys » complet de votre console.");
        var titles = Path.Combine(Path.GetDirectoryName(Path.GetFullPath(path)), "title.keys");  // (facultatif, à côté)
        if (File.Exists(titles) && new FileInfo(titles).Length < 64 << 20)
            foreach (var kv in Parse(File.ReadAllLines(titles))._k) if (kv.Key.Length == 32) k._k["title:" + kv.Key] = kv.Value;
        return k;
    }

    public static byte[] FromHex(string s) => Enumerable.Range(0, s.Length / 2).Select(i => byte.Parse(s.Substring(i * 2, 2), NumberStyles.HexNumber)).ToArray();
}

public abstract class Source
{
    public long Length;
    /// <summary>Position dans la source, pour lire dans l'ordre du disque.</summary>
    public virtual long Order => 0;
    /// <summary>Vrai si une partie déjà lue de cette zone ne correspondait pas à l'original.</summary>
    public virtual bool Damaged(long at, long length) => false;
    public abstract void Read(long at, byte[] buf, int index, int count);
    public byte[] Bytes(long at, int count)
    {
        if (at < 0 || count < 0 || at + count > Length) throw new UserError("Fichier du jeu incomplet ou abîmé.");
        var b = new byte[count];
        Read(at, b, 0, count);
        return b;
    }
}

sealed class FileSource : Source, IDisposable
{
    readonly FileStream _f;
    public FileSource(string path) { _f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read, 1 << 16, FileOptions.RandomAccess); Length = _f.Length; }
    public override void Read(long at, byte[] buf, int index, int count)
    {
        lock (_f)
        {
            _f.Position = at;
            while (count > 0)
            {
                int n = _f.Read(buf, index, count);
                if (n == 0) throw new UserError("Fichier du jeu incomplet : " + Path.GetFileName(_f.Name));
                index += n; count -= n;
            }
        }
    }
    public void Dispose() => _f.Dispose();
}

sealed class Slice : Source
{
    readonly Source _s; readonly long _at;
    public Slice(Source s, long at, long length)
    {
        if (at < 0 || length < 0 || at + length > s.Length) throw new UserError("Fichier du jeu incomplet ou abîmé.");
        _s = s; _at = at; Length = length;
    }
    public override long Order => _at;
    public override bool Damaged(long at, long length) => _s.Damaged(_at + at, length);
    public override void Read(long at, byte[] buf, int index, int count) => _s.Read(_at + at, buf, index, count);
}

/// <summary>AES-CTR des sections NCA : le compteur vient de l'en-tête et de la position dans le fichier NCA.</summary>
sealed class CtrSource : Source
{
    readonly Source _s; readonly long _base; readonly byte[] _iv, _key; readonly ConcurrentBag<ICryptoTransform> _aes = new();
    public CtrSource(Source section, long offsetInNca, byte[] key, byte[] ivHigh)
    {
        _s = section; _base = offsetInNca; _iv = ivHigh; Length = section.Length; _key = key;
    }
    ICryptoTransform NewAes()
    {
        using var a = new AesCryptoServiceProvider { Mode = CipherMode.ECB, Padding = PaddingMode.None, Key = _key };
        return a.CreateEncryptor();
    }
    public override void Read(long at, byte[] buf, int index, int count) => Read(at, buf, index, count, -1);

    /// <param name="generation">Mise à jour (BKTR) : chaque zone a son propre numéro ; -1 = celui de la section.</param>
    public unsafe void Read(long at, byte[] buf, int index, int count, long generation)
    {
        while (count > 0)
        {
            int skip = (int)((_base + at) & 15), n = Math.Min(count, (1 << 20) - skip), blocks = (skip + n + 15) >> 4;
            _s.Read(at, buf, index, n);
            byte[] c = new byte[blocks * 16], ks = new byte[blocks * 16];
            long ctr = (_base + at) >> 4;
            fixed (byte* p = c)
                for (int i = 0; i < blocks; i++)
                {
                    byte* q = p + i * 16;
                    for (int j = 0; j < 8; j++) q[j] = _iv[j];
                    if (generation >= 0) { q[4] = (byte)(generation >> 24); q[5] = (byte)(generation >> 16); q[6] = (byte)(generation >> 8); q[7] = (byte)generation; }
                    long v = ctr + i;
                    for (int j = 15; j >= 8; j--) { q[j] = (byte)v; v >>= 8; }
                }
            if (!_aes.TryTake(out var aes)) aes = NewAes();
            aes.TransformBlock(c, 0, c.Length, ks, 0);
            _aes.Add(aes);
            fixed (byte* k = &ks[skip], d = &buf[index])
            {
                int i = 0;
                for (; i + 8 <= n; i += 8) *(ulong*)(d + i) ^= *(ulong*)(k + i);
                for (; i < n; i++) d[i] ^= k[i];
            }
            at += n; index += n; count -= n;
        }
    }
}

/// <summary>Section d'une mise à jour : des morceaux du jeu de base et des morceaux nouveaux, selon deux tables (BKTR).</summary>
sealed class PatchSource : Source
{
    readonly Source _base; readonly CtrSource _patch;
    readonly long[] _virt, _phys, _sub; readonly bool[] _new; readonly uint[] _gen;

    public PatchSource(Source baseSection, CtrSource patch, byte[] info)
    {
        _base = baseSection; _patch = patch;
        long relAt = BitConverter.ToInt64(info, 0), relSize = BitConverter.ToInt64(info, 8), subAt = BitConverter.ToInt64(info, 0x20), subSize = BitConverter.ToInt64(info, 0x28);
        if (BitConverter.ToUInt32(info, 0x10) != 0x52544B42 || BitConverter.ToUInt32(info, 0x30) != 0x52544B42 || relSize > 64 << 20 || subSize > 64 << 20) throw new UserError("Mise à jour du jeu illisible.");
        var virt = new List<long>(); var phys = new List<long>(); var neu = new List<bool>();
        Length = Buckets(patch.Bytes(relAt, (int)relSize), 0x14, (b, i) => { virt.Add(BitConverter.ToInt64(b, i)); phys.Add(BitConverter.ToInt64(b, i + 8)); neu.Add(BitConverter.ToUInt32(b, i + 16) != 0); });
        var sub = new List<long>(); var gen = new List<uint>();
        Buckets(patch.Bytes(subAt, (int)subSize), 0x10, (b, i) => { sub.Add(BitConverter.ToInt64(b, i)); gen.Add(BitConverter.ToUInt32(b, i + 12)); });
        _virt = virt.ToArray(); _phys = phys.ToArray(); _new = neu.ToArray(); _sub = sub.ToArray(); _gen = gen.ToArray();
        if (_virt.Length == 0 || _virt[0] != 0 || _sub.Length == 0) throw new UserError("Mise à jour du jeu illisible.");
    }

    static long Buckets(byte[] t, int size, Action<byte[], int> entry)
    {
        int count = BitConverter.ToInt32(t, 4);
        if (count <= 0 || (count + 1L) * 0x4000 > t.Length) throw new UserError("Mise à jour du jeu illisible.");
        for (int b = 1; b <= count; b++)
        {
            int n = BitConverter.ToInt32(t, b * 0x4000 + 4);
            if (n < 0 || n > (0x4000 - 16) / size) throw new UserError("Mise à jour du jeu illisible.");
            for (int i = 0; i < n; i++) entry(t, b * 0x4000 + 16 + i * size);
        }
        return BitConverter.ToInt64(t, 8);
    }

    static int Find(long[] a, long v) { int i = Array.BinarySearch(a, v); return i >= 0 ? i : ~i - 1; }

    public override void Read(long at, byte[] buf, int index, int count)
    {
        while (count > 0)
        {
            int r = Find(_virt, at);
            long end = r + 1 < _virt.Length ? _virt[r + 1] : Length, src = _phys[r] + at - _virt[r];
            int n = (int)Math.Min(count, end - at);
            if (n <= 0) throw new UserError("Mise à jour du jeu illisible.");
            if (!_new[r]) _base.Read(src, buf, index, n);
            else
            {
                int s = Find(_sub, src);
                if (s + 1 < _sub.Length) n = (int)Math.Min(n, _sub[s + 1] - src);
                _patch.Read(src, buf, index, n, _gen[s]);
            }
            at += n; index += n; count -= n;
        }
    }
}

/// <summary>
/// Relit chaque bloc avec l'empreinte SHA-256 que le jeu porte lui-même : une copie abîmée est refusée au bloc près.
/// Garde le dernier morceau lu : une lecture dans l'ordre ne lit chaque octet qu'une fois.
/// </summary>
sealed class CheckedSource : Source
{
    const int Chunk = 8 << 20;
    readonly Source _s; readonly byte[] _hashes, _buf; readonly int _block; readonly bool _pad;
    long _have = -1;
    readonly bool _strict; readonly HashSet<long> _bad = new();
    /// <param name="strict">Refuse tout de suite un bloc faux ; sinon il est noté, et <see cref="Damaged"/> dit quel fichier il touche.</param>
    public CheckedSource(Source s, byte[] hashes, int block, bool pad, bool strict = true)
    {
        _strict = strict;
        _s = s; _hashes = hashes; _block = block; _pad = pad; Length = s.Length;
        if (block < 0x200 || block > Chunk || (Chunk % block) != 0 || (Length + block - 1) / block * 32 > hashes.Length) throw new UserError("Contenu du jeu illisible.");
        _buf = new byte[(int)Math.Min(Chunk, (Length + block - 1) / block * block)];
    }
    public override void Read(long at, byte[] buf, int index, int count)
    {
        lock (_buf)
            while (count > 0)
            {
                long chunk = at / Chunk;
                if (chunk != _have) Load(chunk);
                int skip = (int)(at - chunk * Chunk), n = Math.Min(count, Chunk - skip);
                Buffer.BlockCopy(_buf, skip, buf, index, n);
                at += n; index += n; count -= n;
            }
    }
    public override bool Damaged(long at, long length)
    {
        lock (_bad) return _bad.Count > 0 && _bad.Any(b => b * _block < at + length && (b + 1) * _block > at);
    }
    void Load(long chunk)
    {
        _have = -1;
        long start = chunk * Chunk;
        int size = (int)Math.Min(Chunk, Length - start), blocks = (size + _block - 1) / _block, per = Math.Max(1, (1 << 20) / _block);
        Parallel.For(0, (blocks + per - 1) / per, new ParallelOptions { MaxDegreeOfParallelism = Math.Min(8, Environment.ProcessorCount) }, part =>
        {
            int from = part * per * _block, end = Math.Min(size, from + per * _block);
            _s.Read(start + from, _buf, from, end - from);
            using var h = new SHA256Cng();
            for (int b = from; b < end; b += _block)
            {
                int n = Math.Min(_block, end - b);
                if (n < _block && _pad) { Array.Clear(_buf, b + n, _block - n); n = _block; }
                var got = h.ComputeHash(_buf, b, n);
                long want = (start + b) / _block * 32;
                for (int i = 0; i < 32; i++) if (got[i] != _hashes[want + i]) { lock (_bad) _bad.Add(want / 32); break; }
            }
        });
        if (_strict && _bad.Count > 0) throw new UserError("Votre copie du jeu est abîmée : une partie ne correspond pas à l'original. Refaites la copie depuis votre console.");
        _have = chunk;
    }
}

public sealed class Entry { public string Name; public Source Data; }

public static class Containers
{
    static string Text(byte[] b, long at)
    {
        int e = (int)at;
        while (e < b.Length && b[e] != 0) e++;
        return Encoding.UTF8.GetString(b, (int)at, e - (int)at);
    }

    /// <summary>PFS0 (NSP, exefs) ou HFS0 (cartouche).</summary>
    public static List<Entry> Partition(Source s)
    {
        var h = s.Bytes(0, 16);
        bool hfs = Encoding.ASCII.GetString(h, 0, 4) == "HFS0";
        if (!hfs && Encoding.ASCII.GetString(h, 0, 4) != "PFS0") throw new UserError("Ce fichier n'est pas un NSP lisible (en-tête inattendu).");
        int n = BitConverter.ToInt32(h, 4), names = BitConverter.ToInt32(h, 8), size = hfs ? 0x40 : 0x18;
        if (n < 0 || n > 100000 || names < 0 || names > 16 << 20) throw new UserError("Ce fichier du jeu est abîmé.");
        var t = s.Bytes(16, n * size + names);
        var o = new List<Entry>();
        for (int i = 0; i < n; i++)
        {
            long at = BitConverter.ToInt64(t, i * size), len = BitConverter.ToInt64(t, i * size + 8);
            o.Add(new Entry { Name = Text(t, n * size + BitConverter.ToUInt32(t, i * size + 16)), Data = new Slice(s, 16 + t.Length + at, len) });
        }
        return o;
    }

    public static List<Entry> Open(Source s)
    {
        if (s.Length < 0x200) throw new UserError("Ce fichier est trop petit pour être un fichier du jeu.");
        if (Encoding.ASCII.GetString(s.Bytes(0x100, 4)) != "HEAD") return Partition(s);
        long at = BitConverter.ToInt64(s.Bytes(0x130, 8), 0);
        var secure = Partition(new Slice(s, at, s.Length - at)).FirstOrDefault(e => e.Name == "secure") ?? throw new UserError("Cette image de cartouche est incomplète.");
        return Partition(secure.Data);
    }

    /// <summary>Tous les fichiers d'un RomFS, chemins relatifs avec « / ».</summary>
    public static byte[] RomFsHeader(Source s)
    {
        var h = s.Bytes(0, 0x50);
        if (BitConverter.ToInt64(h, 0) != 0x50) throw new UserError("Contenu du jeu illisible : la clé ou la mise à jour ne correspond pas.");
        return h;
    }

    public static List<Entry> RomFs(Source s)
    {
        var h = RomFsHeader(s);
        long L(int i) => BitConverter.ToInt64(h, i * 8);
        if (L(4) > 64 << 20 || L(8) > 256 << 20) throw new UserError("Contenu du jeu illisible.");
        byte[] dirs = s.Bytes(L(3), (int)L(4)), files = s.Bytes(L(7), (int)L(8));
        var o = new List<Entry>();
        var todo = new Stack<(uint At, string Path)>();
        todo.Push((0, ""));
        while (todo.Count > 0)
        {
            var (at, path) = todo.Pop();
            for (uint f = BitConverter.ToUInt32(dirs, (int)at + 12); f != uint.MaxValue; f = BitConverter.ToUInt32(files, (int)f + 4))
            {
                var name = Encoding.UTF8.GetString(files, (int)f + 32, BitConverter.ToInt32(files, (int)f + 28));
                o.Add(new Entry { Name = path + name, Data = new Slice(s, L(9) + BitConverter.ToInt64(files, (int)f + 8), BitConverter.ToInt64(files, (int)f + 16)) });
                if (o.Count > 200000) throw new UserError("Contenu du jeu illisible.");
            }
            for (uint d = BitConverter.ToUInt32(dirs, (int)at + 8); d != uint.MaxValue; d = BitConverter.ToUInt32(dirs, (int)d + 4))
                todo.Push((d, path + Encoding.UTF8.GetString(dirs, (int)d + 24, BitConverter.ToInt32(dirs, (int)d + 20)) + "/"));
        }
        return o;
    }
}

public sealed class Nca
{
    public readonly string Name; public readonly int ContentType; public readonly ulong TitleId;
    readonly Source _s; readonly byte[] _h, _key;

    public Nca(string name, Source s, ConsoleKeys keys, Func<string, byte[]> titleKey)
    {
        Name = name; _s = s;
        _h = Xts(s.Bytes(0, 0xC00), keys["header_key"]);
        if (Encoding.ASCII.GetString(_h, 0x200, 4) != "NCA3") throw new UserError("Vos clés n'ouvrent pas ce fichier du jeu. Vérifiez que « prod.keys » vient de votre console et qu'il est complet.");
        ContentType = _h[0x205];
        TitleId = BitConverter.ToUInt64(_h, 0x210);
        string gen = Math.Max(0, Math.Max(_h[0x206], _h[0x220]) - 1).ToString("x2");
        var rights = _h.Skip(0x230).Take(16).ToArray();
        if (rights.All(b => b == 0))
        {
            var kek = keys["key_area_key_" + (_h[0x207] switch { 1 => "ocean", 2 => "system", _ => "application" }) + "_" + gen] ?? throw Missing(gen);
            _key = Ecb(kek, _h.Skip(0x320).Take(16).ToArray());
        }
        else
        {
            var kek = keys["titlekek_" + gen] ?? throw Missing(gen);
            var id = Files.Hex(rights);
            var enc = titleKey(id) ?? keys["title:" + id] ?? throw new UserError("Ce fichier du jeu n'a pas son ticket. Refaites une copie complète de votre jeu (NSP avec ticket), ou placez votre « title.keys » à côté de « prod.keys ».");
            _key = Ecb(kek, enc);
        }
    }

    static UserError Missing(string gen) => new($"Votre « prod.keys » est trop ancien pour ce fichier (génération {gen}). Relisez les clés de votre console.");

    static byte[] Ecb(byte[] key, byte[] data)
    {
        using var a = new AesCryptoServiceProvider { Mode = CipherMode.ECB, Padding = PaddingMode.None, Key = key };
        using var d = a.CreateDecryptor();
        return d.TransformFinalBlock(data, 0, data.Length);
    }

    /// <summary>AES-XTS par secteurs de 0x200, numéro de secteur en gros-boutiste.</summary>
    internal static byte[] Xts(byte[] data, byte[] key, bool encrypt = false)
    {
        using var a = new AesCryptoServiceProvider { Mode = CipherMode.ECB, Padding = PaddingMode.None, Key = key.Take(16).ToArray() };
        using var b = new AesCryptoServiceProvider { Mode = CipherMode.ECB, Padding = PaddingMode.None, Key = key.Skip(16).ToArray() };
        using var d = encrypt ? a.CreateEncryptor() : a.CreateDecryptor();
        using var e = b.CreateEncryptor();
        var o = new byte[data.Length];
        for (int sector = 0; sector * 0x200 < data.Length; sector++)
        {
            var t = new byte[16];
            t[15] = (byte)sector; t[14] = (byte)(sector >> 8);
            t = e.TransformFinalBlock(t, 0, 16);
            for (int at = sector * 0x200; at < (sector + 1) * 0x200; at += 16)
            {
                var x = new byte[16];
                for (int i = 0; i < 16; i++) x[i] = (byte)(data[at + i] ^ t[i]);
                x = d.TransformFinalBlock(x, 0, 16);
                for (int i = 0; i < 16; i++) o[at + i] = (byte)(x[i] ^ t[i]);
                int carry = 0;
                for (int i = 0; i < 16; i++) { int v = t[i] << 1 | carry; t[i] = (byte)v; carry = v >> 8; }
                if (carry != 0) t[0] ^= 0x87;
            }
        }
        return o;
    }

    int Section(int fsType)
    {
        for (int i = 0; i < 4; i++)
            if (BitConverter.ToUInt32(_h, 0x240 + i * 16 + 4) != 0 && _h[0x400 + i * 0x200 + 2] == fsType) return i;
        return -1;
    }

    public bool IsPatch => Section(0) is >= 0 and var i && _h[0x400 + i * 0x200 + 4] == 4;

    (Source Data, CtrSource Ctr) Raw(int i)
    {
        long at = BitConverter.ToUInt32(_h, 0x240 + i * 16) * 0x200L, end = BitConverter.ToUInt32(_h, 0x240 + i * 16 + 4) * 0x200L;
        int fs = 0x400 + i * 0x200;
        var s = new Slice(_s, at, end - at);
        switch (_h[fs + 4])
        {
            case 1: return (s, null);
            case 3: case 4:
                var c = new CtrSource(s, at, _key, _h.Skip(fs + 0x140).Take(8).Reverse().ToArray());
                return (c, c);
            default: throw new UserError("Ce fichier du jeu utilise une protection non prise en charge.");
        }
    }

    /// <summary>Contenu d'une section PFS0 (exefs, cnmt).</summary>
    public List<Entry> Inside()
    {
        int i = Section(1);
        if (i < 0) throw new UserError("Fichier du jeu inattendu : " + Name);
        int fs = 0x400 + i * 0x200;
        var raw = Raw(i).Data;
        Source data;
        try
        {
            data = new Slice(raw, BitConverter.ToInt64(_h, fs + 0x40), BitConverter.ToInt64(_h, fs + 0x48));
            Containers.Partition(data);
            return Containers.Partition(new CheckedSource(data, raw.Bytes(BitConverter.ToInt64(_h, fs + 0x30), (int)Math.Min(16 << 20, BitConverter.ToInt64(_h, fs + 0x38))), BitConverter.ToInt32(_h, fs + 0x28), false));
        }
        catch (UserError e) when (e.Message.IndexOf("abîmée", StringComparison.Ordinal) < 0) { throw new UserError("Vos clés n'ouvrent pas ce fichier du jeu. Le ticket ou « prod.keys » ne correspond pas."); }
    }

    /// <summary>Le RomFS complet ; pour une mise à jour, appliquée par-dessus le jeu de base.</summary>
    public List<Entry> RomFs(Nca basis = null)
    {
        int i = Section(0);
        if (i < 0) throw new UserError("Fichier du jeu inattendu : " + Name);
        int fs = 0x400 + i * 0x200;
        var (data, ctr) = Raw(i);
        if (IsPatch)
        {
            if (basis == null) throw new UserError("Il manque le jeu de base : la mise à jour seule ne suffit pas.");
            data = new PatchSource(basis.Raw(basis.Section(0)).Data, ctr, _h.Skip(fs + 0x100).Take(0x40).ToArray());
        }
        // IVFC : six niveaux, chacun porte les empreintes du suivant ; le premier est vérifié par l'en-tête.
        Source Level(int n) => new Slice(data, BitConverter.ToInt64(_h, fs + 0x18 + n * 24), BitConverter.ToInt64(_h, fs + 0x20 + n * 24));
        int Block(int n) => 1 << Math.Min(24, BitConverter.ToInt32(_h, fs + 0x28 + n * 24));
        Containers.RomFsHeader(Level(5));
        var hashes = _h.Skip(fs + 0xC8).Take(32).ToArray();
        for (int n = 0; n < 5; n++)
        {
            var level = new CheckedSource(Level(n), hashes, Block(n), true);
            if (level.Length > 256 << 20) throw new UserError("Contenu du jeu illisible.");
            hashes = level.Bytes(0, (int)level.Length);
        }
        return Containers.RomFs(new CheckedSource(Level(5), hashes, Block(5), true, strict: false));
    }
}

public enum PackKind { Base, Update, Dlc1, Dlc2 }

/// <summary>Un NSP ou XCI du joueur, reconnu par son contenu, jamais par son nom de fichier.</summary>
public sealed class GamePack : IDisposable
{
    public const ulong Botw = 0x01007EF00011E000;
    public string FilePath; public ulong TitleId; public uint Version; public PackKind Kind; public long Size;
    public Nca Main;
    FileSource _file;
    public void Dispose() => _file?.Dispose();

    public string Label => Kind switch { PackKind.Base => "Jeu de base", PackKind.Update => "Mise à jour " + VersionName, PackKind.Dlc1 => "DLC 1, Les épreuves légendaires", _ => "DLC 2, L'ode aux Prodiges" };
    /// <summary>Les mises à jour du jeu portent un numéro × 65536 ; 17 correspond à la 1.9.0 (seule version essayée).</summary>
    public string VersionName => Version == Supported ? "1.9.0" : "n° " + (Version >> 16);
    public const uint Supported = 17 << 16;

    public static GamePack Open(string path, ConsoleKeys keys)
    {
        var ext = Path.GetExtension(path).ToLowerInvariant();
        if (ext is ".nsz" or ".xcz") throw new UserError($"« {Path.GetFileName(path)} » est compressé. Décompressez-le en NSP d'abord.");
        var p = new GamePack { FilePath = path };
        try
        {
            p._file = new FileSource(path);
            p.Size = p._file.Length;
            var all = Containers.Open(p._file);
            var tickets = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
            foreach (var t in all.Where(e => e.Name.EndsWith(".tik", StringComparison.OrdinalIgnoreCase) && e.Data.Length >= 0x2C0))
            {
                var b = t.Data.Bytes(0, 0x2C0);
                if (b[0x281] == 0) tickets[Files.Hex(b.Skip(0x2A0).Take(16).ToArray())] = b.Skip(0x180).Take(16).ToArray();  // (clé commune ; une clé personnalisée ne s'ouvre que sur la console)
            }
            byte[] Key(string id) => tickets.TryGetValue(id, out var v) ? v : null;
            var metaEntry = all.FirstOrDefault(e => e.Name.EndsWith(".cnmt.nca", StringComparison.OrdinalIgnoreCase)) ?? throw new UserError($"« {Path.GetFileName(path)} » n'est pas une copie complète d'un jeu Switch.");
            var cnmtFile = new Nca(metaEntry.Name, metaEntry.Data, keys, Key).Inside().FirstOrDefault(e => e.Name.EndsWith(".cnmt", StringComparison.Ordinal)) ?? throw new UserError("Description du jeu illisible.");
            var m = cnmtFile.Data.Bytes(0, (int)Math.Min(cnmtFile.Data.Length, 1 << 20));
            p.TitleId = BitConverter.ToUInt64(m, 0);
            p.Version = BitConverter.ToUInt32(m, 8);
            p.Kind = p.TitleId switch
            {
                Botw => PackKind.Base, Botw + 0x800 => PackKind.Update, Botw + 0x1001 => PackKind.Dlc1, Botw + 0x1002 => PackKind.Dlc2,
                _ => throw new UserError($"« {Path.GetFileName(path)} » est un autre jeu : il est ignoré."),
            };
            int at = 0x20 + BitConverter.ToUInt16(m, 0xE), n = BitConverter.ToUInt16(m, 0x10);
            int want = p.Kind is PackKind.Base or PackKind.Update ? 1 : 2;  // (1 programme, 2 données)
            for (int i = 0; i < n && at + 0x38 <= m.Length; i++, at += 0x38)
            {
                int type = m[at + 0x36];
                var id = Files.Hex(m.Skip(at + 0x20).Take(16).ToArray());
                if (type != want) continue;
                var e = all.FirstOrDefault(x => x.Name.StartsWith(id + ".", StringComparison.OrdinalIgnoreCase)) ?? throw new UserError($"« {Path.GetFileName(path)} » est incomplet : il manque une partie du jeu.");
                p.Main = new Nca(e.Name, e.Data, keys, Key);
            }
            if (p.Main == null) throw new UserError($"« {Path.GetFileName(path)} » est incomplet : le programme du jeu manque.");
            return p;
        }
        catch (Exception e) when (!(e is UserError)) { p.Dispose(); throw new UserError($"« {Path.GetFileName(path)} » est illisible : {e.Message}", e); }
        catch { p.Dispose(); throw; }
    }
}
