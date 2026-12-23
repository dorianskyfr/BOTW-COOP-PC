using System;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;

namespace SeamlessLauncher;

/// <summary>AES-256-GCM de Windows (bcrypt.dll) : .NET Framework ne l'expose pas.</summary>
public sealed class AesGcm256 : IDisposable
{
    static readonly IntPtr Alg = OpenGcm();
    IntPtr _key;

    static IntPtr OpenGcm()
    {
        Ok(BCryptOpenAlgorithmProvider(out var h, "AES", null, 0));
        var mode = Encoding.Unicode.GetBytes("ChainingModeGCM\0");
        Ok(BCryptSetProperty(h, "ChainingMode", mode, mode.Length, 0));
        return h;
    }

    public AesGcm256(byte[] key) => Ok(BCryptGenerateSymmetricKey(Alg, out _key, IntPtr.Zero, 0, key, key.Length, 0));
    ~AesGcm256() => Dispose();
    public void Dispose() { if (_key != IntPtr.Zero) BCryptDestroyKey(_key); _key = IntPtr.Zero; GC.SuppressFinalize(this); }

    /// <summary>Chiffre (ou déchiffre) n octets sur place. Le sceau de 16 octets suit les données. Faux : sceau incorrect.</summary>
    public unsafe bool Crypt(bool encrypt, byte[] nonce, byte[] aad, int aadLen, byte[] buf, int at, int n)
    {
        lock (this)
            fixed (byte* pn = nonce, pa = aad, pb = buf)
            {
                var i = new AuthInfo { Size = sizeof(AuthInfo), Version = 1, Nonce = pn, NonceLen = nonce.Length, Aad = pa, AadLen = aadLen, Tag = pb + at + n, TagLen = 16 };
                int got;
                int r = encrypt ? BCryptEncrypt(_key, pb + at, n, &i, null, 0, pb + at, n, &got, 0) : BCryptDecrypt(_key, pb + at, n, &i, null, 0, pb + at, n, &got, 0);
                if (r != 0 && encrypt) throw new CryptographicException(r);
                return r == 0;
            }
    }

    static void Ok(int status) { if (status != 0) throw new CryptographicException(status); }
    [StructLayout(LayoutKind.Sequential)]
    unsafe struct AuthInfo
    {
        public int Size, Version; public byte* Nonce; public int NonceLen; public byte* Aad; public int AadLen; public byte* Tag; public int TagLen;
        public byte* Mac; public int MacLen, AadTotal; public long DataTotal; public int Flags;
    }
    [DllImport("bcrypt.dll", CharSet = CharSet.Unicode)] static extern int BCryptOpenAlgorithmProvider(out IntPtr h, string id, string impl, int flags);
    [DllImport("bcrypt.dll", CharSet = CharSet.Unicode)] static extern int BCryptSetProperty(IntPtr h, string name, byte[] value, int size, int flags);
    [DllImport("bcrypt.dll")] static extern int BCryptGenerateSymmetricKey(IntPtr alg, out IntPtr key, IntPtr obj, int objSize, byte[] secret, int size, int flags);
    [DllImport("bcrypt.dll")] static extern int BCryptDestroyKey(IntPtr key);
    [DllImport("bcrypt.dll")] static extern unsafe int BCryptEncrypt(IntPtr key, byte* i, int ni, AuthInfo* a, byte* iv, int niv, byte* o, int no, int* got, int flags);
    [DllImport("bcrypt.dll")] static extern unsafe int BCryptDecrypt(IntPtr key, byte* i, int ni, AuthInfo* a, byte* iv, int niv, byte* o, int no, int* got, int flags);
}

public static class Crypto
{
    public static byte[] Random(int n) { var b = new byte[n]; using var r = RandomNumberGenerator.Create(); r.GetBytes(b); return b; }
    public static byte[] Sha(params byte[][] parts) { using var h = new SHA256Cng(); return h.ComputeHash(parts.SelectMany(p => p).ToArray()); }
    public static byte[] Mac(byte[] key, params byte[][] parts) { using var h = new HMACSHA256(key); return h.ComputeHash(parts.SelectMany(p => p).ToArray()); }
    public static byte[] Stretch(string secret, byte[] salt, int rounds) { using var k = new Rfc2898DeriveBytes(Encoding.UTF8.GetBytes(secret), salt, rounds, HashAlgorithmName.SHA256); return k.GetBytes(32); }
    public static bool Same(byte[] a, byte[] b)
    {
        if (a.Length != b.Length) return false;
        int d = 0;
        for (int i = 0; i < a.Length; i++) d |= a[i] ^ b[i];
        return d == 0;
    }
    public static ECParameters Point(byte[] xy) => new() { Curve = ECCurve.NamedCurves.nistP256, Q = new ECPoint { X = xy.Take(32).ToArray(), Y = xy.Skip(32).ToArray() } };
    public static byte[] Bytes(ECParameters p) => p.Q.X.Concat(p.Q.Y).ToArray();
}

/// <summary>
/// L'identité du joueur : une paire de clés créée sur son PC. Son numéro vient de la clé publique ; l'hôte la vérifie par une
/// signature à chaque connexion. Le pseudonyme n'est qu'un nom affiché. L'identité d'un ami ne peut donc pas être imitée.
/// </summary>
public sealed class Identity
{
    public readonly byte[] Public;       // X puis Y, 64 octets
    readonly byte[] _d;
    public string ModUid;                // identité utilisée par le mod dans ses journaux (32 chiffres hexadécimaux)
    public string Id => IdOf(Public);
    public static string IdOf(byte[] pub) => Files.Hex(Crypto.Sha(pub)).Substring(0, 32);
    /// <summary>Forme courte à comparer de vive voix : « 3F9A-22C1 ».</summary>
    public static string Short(string id) => (id.Substring(0, 4) + "-" + id.Substring(4, 4)).ToUpperInvariant();

    Identity(byte[] pub, byte[] d, string uid) { Public = pub; _d = d; ModUid = uid; }

    static string PathOf => Path.Combine(AppPaths.Data, "identite.dat");
    const string ExportHead = "BOTW-SEAMLESS-IDENTITE-1";

    public static Identity New(string modUid = null)
    {
        using var ec = ECDsa.Create(ECCurve.NamedCurves.nistP256);
        var p = ec.ExportParameters(true);
        return new Identity(Crypto.Bytes(p), p.D, IsUid(modUid) ? modUid : Files.Hex(Crypto.Random(16)));
    }

    public static bool IsUid(string s) => s != null && s.Length == 32 && s.All(c => "0123456789abcdef".IndexOf(c) >= 0) && s.Any(c => c != '0');

    /// <summary>L'identité de ce PC, créée au premier appel. modUid : celle que le mod utilisait déjà ici.</summary>
    public static Identity Load(Func<string> modUid = null)
    {
        if (File.Exists(PathOf))
            try { return Unpack(ProtectedData.Unprotect(File.ReadAllBytes(PathOf), null, DataProtectionScope.CurrentUser)); }
            catch (Exception e) when (e is CryptographicException || e is FormatException)
            {
                var kept = PathOf + "." + DateTime.Now.ToString("yyyyMMdd-HHmmss") + ".illisible";
                File.Move(PathOf, kept);
                Log.Write("identité illisible (autre compte Windows ?) : gardée à part, une nouvelle est créée");
            }
        var i = New(modUid?.Invoke());
        i.Save();
        return i;
    }

    byte[] Pack() => Public.Concat(_d).Concat(ConsoleKeys.FromHex(ModUid)).ToArray();
    static Identity Unpack(byte[] b)
    {
        if (b.Length != 112) throw new FormatException("identité");
        var i = new Identity(b.Take(64).ToArray(), b.Skip(64).Take(32).ToArray(), Files.Hex(b.Skip(96).ToArray()));
        var probe = new byte[] { 1 };
        if (!Verify(i.Public, probe, i.Sign(probe))) throw new FormatException("identité");
        return i;
    }

    public void Save()
    {
        var tmp = PathOf + ".new";
        File.WriteAllBytes(tmp, ProtectedData.Protect(Pack(), null, DataProtectionScope.CurrentUser));
        if (File.Exists(PathOf)) File.Replace(tmp, PathOf, null); else File.Move(tmp, PathOf);
    }

    public byte[] Sign(byte[] data)
    {
        var p = Crypto.Point(Public);
        p.D = _d;
        using var ec = ECDsa.Create(p);
        return ec.SignData(data, HashAlgorithmName.SHA256);
    }

    public static bool Verify(byte[] pub, byte[] data, byte[] sig)
    {
        if (pub == null || sig == null || pub.Length != 64 || sig.Length != 64) return false;
        try { using var ec = ECDsa.Create(Crypto.Point(pub)); return ec.VerifyData(data, sig, HashAlgorithmName.SHA256); }
        catch (CryptographicException) { return false; }
    }

    /// <summary>Copie protégée par un mot de passe, pour changer de PC ou réinstaller.</summary>
    public void Export(string path, string password)
    {
        if ((password ?? "").Length < 8) throw new UserError("Choisissez un mot de passe d'au moins 8 caractères : qui a ce fichier et ce mot de passe peut jouer à votre place.");
        byte[] salt = Crypto.Random(16), data = Pack(), buf = new byte[data.Length + 16];
        data.CopyTo(buf, 0);
        using (var g = new AesGcm256(Crypto.Stretch(password, salt, 200_000))) g.Crypt(true, new byte[12], salt, salt.Length, buf, 0, data.Length);
        Files.WriteAtomic(path, ExportHead + "\r\n" + Convert.ToBase64String(salt.Concat(buf).ToArray(), Base64FormattingOptions.InsertLineBreaks) + "\r\n");
    }

    public static Identity Import(string path, string password)
    {
        if (new FileInfo(path).Length > 4096) throw new UserError("Ce fichier n'est pas une identité exportée par ce lanceur.");
        var t = File.ReadAllText(path);
        if (!t.StartsWith(ExportHead, StringComparison.Ordinal)) throw new UserError("Ce fichier n'est pas une identité exportée par ce lanceur.");
        try
        {
            var all = Convert.FromBase64String(t.Substring(ExportHead.Length));
            byte[] salt = all.Take(16).ToArray(), buf = all.Skip(16).ToArray();
            using var g = new AesGcm256(Crypto.Stretch(password ?? "", salt, 200_000));
            if (buf.Length != 128 || !g.Crypt(false, new byte[12], salt, salt.Length, buf, 0, 112)) throw new UserError("Mot de passe incorrect, ou fichier abîmé.");
            return Unpack(buf.Take(112).ToArray());
        }
        catch (FormatException e) { throw new UserError("Ce fichier d'identité est abîmé.", e); }
    }
}
