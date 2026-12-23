using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.NetworkInformation;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

/// <summary>Où joindre une partie : une ou plusieurs adresses essayées dans l'ordre, un port, un mot de passe.</summary>
public sealed class SessionInfo
{
    public List<IPAddress> Addresses = new();
    public string HostName = "";
    public int Port = 47000;
    public string Password = "";
    /// <summary>Code court : la partie publique, connue du serveur de rendez-vous, et le secret, qu'il ne reçoit jamais.</summary>
    public string Lookup = "", Secret = "";
}

/// <summary>
/// Trouve une partie à partir de ce que le joueur a saisi. Aujourd'hui : adresse directe ou code hors ligne.
/// Un futur serveur de rendez-vous (avec relais facultatif) sera une autre implémentation : docs/LANCEUR.md.
/// </summary>
public interface ISessionDirectory
{
    Task<SessionInfo> ResolveAsync(string input, int defaultPort, CancellationToken stop);
}

public sealed class DirectDirectory : ISessionDirectory
{
    public Task<SessionInfo> ResolveAsync(string input, int defaultPort, CancellationToken stop)
    {
        var t = (input ?? "").Trim();
        if (SessionCode.LooksLike(t)) return Task.FromResult(SessionCode.Decode(t));
        var m = Regex.Match(t, @"^([A-Za-z0-9]([A-Za-z0-9.\-]{0,250}[A-Za-z0-9])?)(?::(\d{1,5}))?$");
        if (!m.Success) throw new UserError("Adresse illisible. Exemple : 192.168.1.20 ou 192.168.1.20:47000, ou un code de session.");
        var s = new SessionInfo { Port = defaultPort };
        if (m.Groups[3].Success && (!int.TryParse(m.Groups[3].Value, out s.Port) || s.Port < 1 || s.Port > 65535)) throw new UserError("Le port doit être entre 1 et 65535.");
        var host = m.Groups[1].Value;
        if (Regex.IsMatch(host, @"^[0-9.]+$"))
        {
            if (host.Count(c => c == '.') != 3 || !IPAddress.TryParse(host, out var ip)) throw new UserError("Adresse IP illisible : " + host);
            s.Addresses.Add(ip);
        }
        else s.HostName = host;
        return Task.FromResult(s);
    }
}

/// <summary>
/// Code de session « SEAM-XXXX-… » : adresses, port et mot de passe, avec une somme de contrôle contre les fautes de frappe.
/// Il ne passe par aucun serveur ; qui a le code peut rejoindre : à n'envoyer qu'aux amis.
/// </summary>
public static class SessionCode
{
    const string Alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    const string Prefix = "SEAM-";

    public static bool LooksLike(string t) => t.StartsWith(Prefix, StringComparison.OrdinalIgnoreCase);

    public static string Encode(SessionInfo s)
    {
        var pass = Encoding.UTF8.GetBytes(s.Password ?? "");
        var ips = s.Addresses.Where(a => a.AddressFamily == AddressFamily.InterNetwork).Take(3).ToList();
        if (ips.Count == 0) throw new UserError("Aucune adresse réseau sur ce PC.");
        if (pass.Length > 32) throw new UserError("Mot de passe trop long pour un code de session (32 caractères au plus).");
        var b = new List<byte> { (byte)(1 << 4 | ips.Count), (byte)(s.Port >> 8), (byte)s.Port };
        foreach (var a in ips) b.AddRange(a.GetAddressBytes());
        b.Add((byte)pass.Length);
        b.AddRange(pass);
        b.AddRange(Check(b));
        var o = new StringBuilder();
        int acc = 0, bits = 0;
        foreach (var x in b)
        {
            acc = acc << 8 | x; bits += 8;
            while (bits >= 5) { bits -= 5; o.Append(Alphabet[acc >> bits & 31]); }
            acc &= (1 << bits) - 1;
        }
        if (bits > 0) o.Append(Alphabet[acc << 5 - bits & 31]);
        return Prefix + string.Join("-", Enumerable.Range(0, (o.Length + 3) / 4).Select(i => o.ToString(i * 4, Math.Min(4, o.Length - i * 4))));
    }

    public static SessionInfo Decode(string text)
    {
        var bad = new UserError("Code de session illisible : vérifiez qu'il est complet.");
        var b = new List<byte>();
        int acc = 0, bits = 0;
        foreach (var c in text.Substring(Prefix.Length).ToUpperInvariant())
        {
            if (c == '-' || char.IsWhiteSpace(c)) continue;
            int v = Alphabet.IndexOf(c);
            if (v < 0) throw bad;
            acc = acc << 5 | v; bits += 5;
            if (bits >= 8) { bits -= 8; b.Add((byte)(acc >> bits)); acc &= (1 << bits) - 1; }
        }
        if (b.Count < 4) throw bad;
        if (b[0] >> 4 != 1) throw new UserError("Ce code vient d'une version plus récente du lanceur.");
        int n = b[0] & 15, at = 3 + n * 4;
        if (n < 1 || n > 3 || b.Count <= at || b.Count != at + 1 + b[at] + 3) throw bad;
        if (!Check(b.Take(b.Count - 3)).SequenceEqual(b.Skip(b.Count - 3))) throw bad;
        var s = new SessionInfo { Port = b[1] << 8 | b[2], Password = Encoding.UTF8.GetString(b.Skip(at + 1).Take(b[at]).ToArray()) };
        for (int i = 0; i < n; i++) s.Addresses.Add(new IPAddress(b.Skip(3 + i * 4).Take(4).ToArray()));
        return s;
    }

    static IEnumerable<byte> Check(IEnumerable<byte> data) { using var h = SHA256.Create(); return h.ComputeHash(data.ToArray()).Take(3).ToArray(); }
}

public sealed class LocalAddress
{
    public IPAddress Ip;
    public string Kind;   // « réseau local », « VPN entre amis » ou « VPN de confidentialité »
    public string Adapter;
    public bool Vpn => Kind == Net.FriendVpn;
    public bool Privacy => Kind == Net.PrivacyVpn;
}

public sealed class ProbeResult
{
    public bool Answered, NeedsPassword;
    public int Protocol, Players, Max, Ms;
    public IPAddress Address;
}

public static class Net
{
    public const string FriendVpn = "VPN entre amis", PrivacyVpn = "VPN de confidentialité";

    /// <summary>
    /// Tailscale, ZeroTier, Radmin et Hamachi relient des amis : leur adresse sert à se rejoindre. Les autres VPN (CyberGhost,
    /// NordVPN…) cachent l'adresse et laissent rarement entrer : on les signale sans jamais donner leur adresse.
    /// </summary>
    static string KindOf(NetworkInterface n)
    {
        var label = (n.Name + " " + n.Description).ToLowerInvariant();
        if (new[] { "tailscale", "zerotier", "radmin", "hamachi" }.Any(label.Contains)) return FriendVpn;
        return n.NetworkInterfaceType == NetworkInterfaceType.Ppp || n.NetworkInterfaceType == NetworkInterfaceType.Tunnel
            || new[] { "vpn", "wireguard", "tap-windows", "wintun" }.Any(label.Contains) ? PrivacyVpn : "réseau local";
    }

    public static List<LocalAddress> LocalAddresses()
    {
        var list = new List<LocalAddress>();
        foreach (var n in NetworkInterface.GetAllNetworkInterfaces())
        {
            if (n.OperationalStatus != OperationalStatus.Up || n.NetworkInterfaceType == NetworkInterfaceType.Loopback) continue;
            var p = n.GetIPProperties();
            var kind = KindOf(n);
            bool gateway = p.GatewayAddresses.Any(g => g.Address.AddressFamily == AddressFamily.InterNetwork && !g.Address.Equals(IPAddress.Any));
            if (kind == "réseau local" && !gateway) continue;  // (commutateurs virtuels Hyper-V, WSL, Docker : inutiles aux autres joueurs)
            foreach (var a in p.UnicastAddresses.Where(a => a.Address.AddressFamily == AddressFamily.InterNetwork && !a.Address.ToString().StartsWith("169.254.", StringComparison.Ordinal)))
                list.Add(new LocalAddress { Ip = a.Address, Kind = kind, Adapter = n.Name });
        }
        return list.OrderBy(a => a.Privacy ? 2 : a.Vpn ? 1 : 0).ToList();
    }

    public static bool UdpPortFree(int port)
    {
        try { using var u = new UdpClient(AddressFamily.InterNetwork); u.ExclusiveAddressUse = true; u.Client.Bind(new IPEndPoint(IPAddress.Any, port)); return true; }
        catch (SocketException) { return false; }
    }

    /// <summary>Demande au jeu de l'hôte s'il répond (32 octets, sans mot de passe ni pseudonyme) : voir probe_answer, runtime/coop_net.c.</summary>
    public static async Task<ProbeResult> ProbeAsync(SessionInfo s, CancellationToken stop)
    {
        var targets = s.Addresses.ToList();
        if (targets.Count == 0)
            try { targets.AddRange((await Dns.GetHostAddressesAsync(s.HostName).ConfigureAwait(false)).Where(a => a.AddressFamily == AddressFamily.InterNetwork).Take(3)); }
            catch (SocketException) { throw new UserError("Le nom « " + s.HostName + " » est inconnu."); }
        using var u = new UdpClient(0, AddressFamily.InterNetwork);
        const int SIO_UDP_CONNRESET = -1744830452;
        u.Client.IOControl((IOControlCode)SIO_UDP_CONNRESET, new byte[4], null);  // (un « port fermé » ne coupe pas l'écoute)
        var ask = new byte[32];
        Encoding.ASCII.GetBytes("SWPQ").CopyTo(ask, 0);
        var nonce = new byte[8];
        using (var r = RandomNumberGenerator.Create()) r.GetBytes(nonce);
        nonce.CopyTo(ask, 4);
        var clock = Stopwatch.StartNew();
        var receive = u.ReceiveAsync();
        try
        {
            for (int attempt = 0; attempt < 4; attempt++)
            {
                long sent = clock.ElapsedMilliseconds;
                foreach (var t in targets)
                    try { await u.SendAsync(ask, ask.Length, new IPEndPoint(t, s.Port)).ConfigureAwait(false); } catch (SocketException) { }
                for (;;)
                {
                    stop.ThrowIfCancellationRequested();
                    int left = (int)(700 - (clock.ElapsedMilliseconds - sent));
                    if (left <= 0 || await Task.WhenAny(receive, Task.Delay(left, stop)).ConfigureAwait(false) != receive) break;
                    var got = await receive.ConfigureAwait(false);
                    receive = u.ReceiveAsync();
                    var b = got.Buffer;
                    if (b.Length != 32 || Encoding.ASCII.GetString(b, 0, 4) != "SWPR" || !b.Skip(4).Take(8).SequenceEqual(nonce) || !targets.Contains(got.RemoteEndPoint.Address)) continue;
                    return new ProbeResult
                    {
                        Answered = true, Protocol = b[12], Players = b[13], Max = b[14], NeedsPassword = b[15] != 0,
                        Address = got.RemoteEndPoint.Address, Ms = (int)(clock.ElapsedMilliseconds - sent),
                    };
                }
            }
        }
        finally { var _ = receive.ContinueWith(t => t.Exception, TaskContinuationOptions.OnlyOnFaulted); }
        return new ProbeResult();
    }

    public static bool IsPrivate(IPAddress a)
    {
        var b = a.GetAddressBytes();
        return b[0] == 10 || b[0] == 172 && b[1] >= 16 && b[1] < 32 || b[0] == 192 && b[1] == 168 || b[0] == 127 || b[0] == 169 && b[1] == 254;
    }

    /// <summary>100.64.0.0/10 : adresses partagées par un opérateur (CGNAT).</summary>
    public static bool IsCgnat(IPAddress a) { var b = a.GetAddressBytes(); return b[0] == 100 && b[1] >= 64 && b[1] < 128; }

    /// <summary>Cherche une box UPnP et lui demande son adresse publique. Rien n'est ouvert ni modifié.</summary>
    public static async Task<(bool Found, IPAddress External)> UpnpAsync(CancellationToken stop)
    {
        var locations = new HashSet<string>();
        var search = Encoding.ASCII.GetBytes("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: urn:schemas-upnp-org:device:InternetGatewayDevice:1\r\n\r\n");
        foreach (var local in LocalAddresses().Where(a => !a.Vpn && !a.Privacy))
        {
            using var u = new UdpClient(new IPEndPoint(local.Ip, 0));
            for (int i = 0; i < 2; i++) await u.SendAsync(search, search.Length, new IPEndPoint(IPAddress.Parse("239.255.255.250"), 1900)).ConfigureAwait(false);
            var until = DateTime.UtcNow.AddSeconds(2.5);
            var receive = u.ReceiveAsync();
            while (DateTime.UtcNow < until)
            {
                var left = until - DateTime.UtcNow;
                if (left <= TimeSpan.Zero || await Task.WhenAny(receive, Task.Delay(left, stop)).ConfigureAwait(false) != receive) break;
                var got = await receive.ConfigureAwait(false);
                receive = u.ReceiveAsync();
                var m = Regex.Match(Encoding.ASCII.GetString(got.Buffer), @"^LOCATION:\s*(http://\S+)", RegexOptions.IgnoreCase | RegexOptions.Multiline);
                // La fiche doit être servie par l'appareil qui a répondu, dans le réseau local.
                if (m.Success && Uri.TryCreate(m.Groups[1].Value, UriKind.Absolute, out var uri) && uri.Host == got.RemoteEndPoint.Address.ToString() && IsPrivate(got.RemoteEndPoint.Address)) { locations.Add(m.Groups[1].Value); break; }
            }
            var _ = receive.ContinueWith(t => t.Exception, TaskContinuationOptions.OnlyOnFaulted);
        }
        foreach (var l in locations)
        {
            try
            {
                using var http = new System.Net.Http.HttpClient { Timeout = TimeSpan.FromSeconds(4), MaxResponseContentBufferSize = 1 << 20 };
                var xml = await http.GetStringAsync(l).ConfigureAwait(false);
                var svc = Regex.Match(xml, @"<serviceType>\s*(urn:schemas-upnp-org:service:WAN(?:IP|PPP)Connection:\d)\s*</serviceType>.*?<controlURL>\s*([^<]+?)\s*</controlURL>", RegexOptions.Singleline);
                if (!svc.Success) continue;
                var control = new Uri(new Uri(l), svc.Groups[2].Value);
                if (control.Host != new Uri(l).Host) continue;
                var type = svc.Groups[1].Value;
                using var body = new System.Net.Http.StringContent($"<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:GetExternalIPAddress xmlns:u=\"{type}\"/></s:Body></s:Envelope>", Encoding.UTF8, "text/xml");
                body.Headers.Add("SOAPAction", $"\"{type}#GetExternalIPAddress\"");
                using var r = await http.PostAsync(control, body, stop).ConfigureAwait(false);
                var ip = Regex.Match(await r.Content.ReadAsStringAsync().ConfigureAwait(false), @"<NewExternalIPAddress>\s*([0-9.]+)\s*<");
                return (true, ip.Success && IPAddress.TryParse(ip.Groups[1].Value, out var ext) ? ext : null);
            }
            catch (Exception e) when (e is System.Net.Http.HttpRequestException || e is TaskCanceledException || e is UriFormatException) { }
        }
        return (locations.Count > 0, null);
    }

    public enum Firewall { Allowed, Blocked, NoRule, Unknown }

    /// <summary>Lit (sans rien changer) les règles entrantes de Windows pour le programme du jeu.</summary>
    public static Firewall FirewallState(string exe)
    {
        try
        {
            var t = Type.GetTypeFromProgID("HNetCfg.FwPolicy2");
            if (t == null) return Firewall.Unknown;
            dynamic policy = Activator.CreateInstance(t);
            int profiles = policy.CurrentProfileTypes;
            bool on = false;
            foreach (var p in new[] { 1, 2, 4 }) if ((profiles & p) != 0 && (bool)policy.FirewallEnabled[p]) on = true;
            if (!on) return Firewall.Allowed;
            var state = Firewall.NoRule;
            foreach (dynamic r in policy.Rules)
            {
                string app = r.ApplicationName;
                if (app == null || (int)r.Direction != 1 || !(bool)r.Enabled || ((int)r.Profiles & profiles) == 0) continue;
                if (!string.Equals(Environment.ExpandEnvironmentVariables(app), exe, StringComparison.OrdinalIgnoreCase)) continue;
                int proto = r.Protocol;
                if (proto != 17 && proto != 256) continue;
                if ((int)r.Action == 0) return Firewall.Blocked;  // (une interdiction l'emporte)
                state = Firewall.Allowed;
            }
            return state;
        }
        catch (Exception e) when (e is System.Runtime.InteropServices.COMException || e is UnauthorizedAccessException || e is Microsoft.CSharp.RuntimeBinder.RuntimeBinderException || e is InvalidCastException)
        {
            return Firewall.Unknown;
        }
    }

    /// <summary>Ajoute une règle pour le seul programme du jeu, en UDP. Windows demande l'accord de l'administrateur.</summary>
    public static bool AllowInFirewall(string exe)
    {
        if (exe.IndexOf('"') >= 0) return false;
        try
        {
            using var p = Process.Start(new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "netsh.exe"),
                $"advfirewall firewall add rule name=\"BOTW Seamless Coop\" dir=in action=allow protocol=UDP program=\"{exe}\" enable=yes profile=private,public")
            { UseShellExecute = true, Verb = "runas", WindowStyle = ProcessWindowStyle.Hidden });
            return p.WaitForExit(30000) && p.ExitCode == 0;
        }
        catch (System.ComponentModel.Win32Exception) { return false; }  // (refusé par le joueur)
    }

    /// <summary>Diagnostic complet pour l'hôte, une phrase par constat. « good » : vert, « warn » : à savoir, « bad » : bloquant.</summary>
    public static async Task<List<(string Level, string Text)>> DiagnoseAsync(string gameExe, int port, CancellationToken stop)
    {
        var o = new List<(string, string)>();
        var local = LocalAddresses();
        if (local.Count == 0) o.Add(("bad", "Aucun réseau détecté sur ce PC."));
        foreach (var a in local.Where(a => !a.Privacy)) o.Add(("good", $"Adresse {a.Ip} ({a.Kind}, {a.Adapter})"));
        foreach (var a in local.Where(a => a.Privacy)) o.Add(("warn", $"Un VPN de confidentialité est actif ({a.Adapter}). Il empêche souvent les autres de vous rejoindre : coupez-le pour héberger."));
        bool running = GameInstall.GameRunning();
        if (running)
        {
            var p = await ProbeAsync(new SessionInfo { Addresses = { IPAddress.Loopback }, Port = port }, stop).ConfigureAwait(false);
            o.Add(p.Answered ? ("good", $"Le jeu héberge sur le port UDP {port} : {p.Players} joueur(s) sur {p.Max}.") : ("warn", $"Le jeu est ouvert mais n'héberge pas sur le port UDP {port}."));
        }
        else o.Add(UdpPortFree(port) ? ("good", $"Port UDP {port} libre.") : ("bad", $"Port UDP {port} déjà utilisé par un autre programme : choisissez-en un autre."));
        if (gameExe != null)
            o.Add(FirewallState(gameExe) switch
            {
                Firewall.Allowed => ("good", "Le pare-feu Windows laisse entrer le jeu."),
                Firewall.Blocked => ("bad", "Le pare-feu Windows bloque le jeu : une règle d'interdiction existe. Supprimez-la dans « Pare-feu Windows Defender », règles de trafic entrant."),
                Firewall.NoRule => ("warn", "Aucune règle de pare-feu pour le jeu : Windows demandera à la première partie hébergée. Le bouton « Autoriser le jeu » la crée maintenant."),
                _ => ("warn", "État du pare-feu Windows illisible."),
            });
        bool vpn = local.Any(a => a.Vpn);
        var (found, ext) = await UpnpAsync(stop).ConfigureAwait(false);
        if (!found) o.Add(("warn", $"Votre box n'ouvre pas de port toute seule (UPnP). Ce n'est pas un problème avec un code court : la liaison passe par le serveur de rendez-vous, directe ou relayée. Un code long demanderait d'ouvrir le port UDP {port}."));
        else if (ext == null) o.Add(("warn", "La box répond en UPnP mais ne donne pas son adresse publique."));
        else if (IsCgnat(ext) || IsPrivate(ext)) o.Add(("bad", "Votre opérateur partage votre adresse publique (CGNAT) ou une deuxième box est en place : on ne peut pas vous rejoindre directement par internet. Utilisez un VPN, ou laissez un autre joueur héberger."));
        else o.Add(("good", "La box répond en UPnP et a une adresse publique : le jeu lui demandera d'ouvrir le port. Seul l'essai d'un ami depuis chez lui le confirme."));
        o.Add(vpn ? ("good", "VPN entre amis détecté : le code de session contient aussi son adresse.") : ("warn", "Pas de VPN entre amis (Tailscale, ZeroTier) : facultatif."));
        return o;
    }

    /// <summary>Le meilleur code à donner : adresses locales et VPN, plus l'adresse publique si elle est joignable.</summary>
    public static SessionInfo ForHost(int port, string password, IPAddress external)
    {
        var s = new SessionInfo { Port = port, Password = password };
        var local = LocalAddresses();
        s.Addresses.AddRange(local.Where(a => !a.Vpn && !a.Privacy).Select(a => a.Ip).Take(1));
        s.Addresses.AddRange(local.Where(a => a.Vpn).Select(a => a.Ip).Take(1));
        if (external != null && !IsPrivate(external) && !IsCgnat(external)) s.Addresses.Add(external);
        return s;
    }
}
