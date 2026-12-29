using System;
using System.Collections.Concurrent;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

/// <summary>Un chemin vers l'autre joueur : son adresse, ou le relais du serveur de rendez-vous.</summary>
public struct Route : IEquatable<Route>
{
    public IPEndPoint To; public bool Relay;
    public bool Equals(Route o) => Relay == o.Relay && (Relay || Equals(To, o.To));
}

/// <summary>
/// La liaison chiffrée avec un joueur. Deux canaux : les paquets du jeu, transmis tels quels et sans attente, et des messages
/// fiables et ordonnés (salon, sauvegardes). Chaque paquet est scellé et numéroté : ni lecture, ni ajout, ni rejeu.
/// </summary>
public sealed class Link
{
    const int Head = 20, Tag = 16, Piece = 1000, Window = 64;
    public const int MaxMessage = 32 << 20;
    readonly Endpoint _e;
    internal readonly byte[] Conn;
    internal Route Route;
    internal List<IPEndPoint> Candidates = new();
    internal bool RelayAllowed;
    readonly AesGcm256 _out, _in;
    ulong _sent, _top; readonly ulong[] _seen = new ulong[16];
    internal long LastIn, LastPing, LastProbe, LastDirect = -100000;
    public readonly long Since = Endpoint.Now;
    /// <summary>Propre à cette liaison et connu des deux seuls joueurs : c'est ce que chacun signe avec son identité.</summary>
    public readonly byte[] Binding;
    public int Rtt = -1;
    public bool Relayed => Route.Relay;
    /// <summary>Pourquoi le relais sert, pour le journal de diagnostic (en anglais, sans adresse).</summary>
    public string Why = "";
    public bool Closed { get; private set; }
    public string CloseReason = "";
    public readonly BlockingCollection<byte[]> Inbox = new();
    public GameSocket Game;
    public object Tag_;                 // (à l'usage de la session)
    public long GameIn, GameOut;

    internal Link(Endpoint e, byte[] conn, Route route, byte[] keyOut, byte[] keyIn, byte[] binding)
    {
        _e = e; Conn = conn; Route = route; Binding = binding; LastIn = Endpoint.Now;
        _out = new AesGcm256(keyOut); _in = new AesGcm256(keyIn);
    }

    // ---- Paquets scellés ----

    void Seal(byte channel, byte[] data, int at, int n)
    {
        if (Closed) return;
        var b = new byte[Head + 1 + n + Tag];
        byte[] nonce = new byte[12];
        Endpoint.Header(b, Endpoint.Data, Conn);
        ulong c;
        lock (_out) c = ++_sent;
        BitConverter.GetBytes(c).CopyTo(b, 12);
        BitConverter.GetBytes(c).CopyTo(nonce, 4);
        b[Head] = channel;
        Buffer.BlockCopy(data, at, b, Head + 1, n);
        _out.Crypt(true, nonce, b, Head, b, Head, n + 1);
        _e.Send(Route, Conn, b, b.Length);
    }

    /// <summary>Vrai si le paquet est authentique et nouveau.</summary>
    internal bool Open(byte[] b, int n, Route from)
    {
        if (n < Head + 1 + Tag || Closed) return false;
        ulong c = BitConverter.ToUInt64(b, 12);
        byte[] nonce = new byte[12];
        BitConverter.GetBytes(c).CopyTo(nonce, 4);
        if (c == 0 || c + 1000 <= _top || c <= _top && (_seen[c / 64 % 16] >> (int)(c % 64) & 1) != 0) return false;
        int len = n - Head - Tag;
        if (!_in.Crypt(false, nonce, b, Head, b, Head, len)) return false;
        if (c > _top)
        {
            for (ulong w = _top / 64 + 1; w <= c / 64 && w <= _top / 64 + 16; w++) _seen[w % 16] = 0;
            _top = c;
            // L'autre a changé d'adresse, ou un chemin direct vient de s'ouvrir : on répond par là où il parle.
            // Les derniers paquets encore dans le relais ne font pas quitter un chemin direct qui vient de servir.
            if (!from.Relay) LastDirect = Endpoint.Now;
            if (!from.Equals(Route) && !(from.Relay && Endpoint.Now - LastDirect < 3000)) { Route = from; _e.RouteChanged(this); }
        }
        _seen[c / 64 % 16] |= 1UL << (int)(c % 64);
        LastIn = Endpoint.Now;
        switch (b[Head])
        {
            case 0: GameIn += len - 1; Game?.ToGame(b, Head + 1, len - 1); break;
            case 1: Piece_(b, Head + 1, len - 1); break;
            case 2: Ack(b, Head + 1, len - 1); break;
            case 3: Seal(4, b, Head + 1, len - 1); break;
            case 4 when len == 9: Rtt = (int)Math.Max(0, Math.Min(60000, Endpoint.Now - BitConverter.ToInt64(b, Head + 1))); break;
            case 5: Close(Encoding.UTF8.GetString(b, Head + 1, len - 1), false); break;
        }
        return true;
    }

    public void SendGame(byte[] b, int n) { GameOut += n; Seal(0, b, 0, n); }

    // ---- Messages fiables ----

    sealed class Frag { public byte[] Data; public long At; public int Tries; }
    readonly object _gate = new();
    readonly Queue<byte[]> _queue = new();
    readonly SortedDictionary<uint, Frag> _flight = new();
    uint _next = 1, _want = 1;
    readonly Dictionary<uint, byte[]> _early = new();
    readonly List<byte[]> _parts = new(); int _size;
    double _tokens = 20000; long _tokenAt = Endpoint.Now;
    public int Waiting { get { lock (_gate) return _queue.Count + _flight.Count; } }

    public void Send(byte[] message)
    {
        if (message.Length > MaxMessage) throw new ArgumentException("message trop grand");
        lock (_gate)
            for (int at = 0; at == 0 || at < message.Length; at += Piece)
            {
                int n = Math.Min(Piece, message.Length - at);
                var f = new byte[5 + n];
                f[4] = (byte)(at + n >= message.Length ? 1 : 0);
                Buffer.BlockCopy(message, at, f, 5, n);
                _queue.Enqueue(f);
            }
        Pump();
    }

    internal void Pump()
    {
        var go = new List<byte[]>();
        long now = Endpoint.Now;
        lock (_gate)
        {
            // Débit mesuré : une sauvegarde ne doit ni saturer le relais ni gêner les paquets du jeu.
            double rate = Relayed ? 120_000 : 700_000;
            _tokens = Math.Min(rate / 4, _tokens + (now - _tokenAt) * rate / 1000);
            _tokenAt = now;
            int wait = Math.Max(150, Rtt < 0 ? 500 : Rtt * 2 + 60);
            foreach (var f in _flight.Values)
                if (_tokens > 0 && now - f.At > wait * Math.Min(8, 1 + f.Tries)) { f.At = now; f.Tries++; _tokens -= f.Data.Length; go.Add(f.Data); }
            while (_queue.Count > 0 && _flight.Count < Window && _tokens > 0)
            {
                var d = _queue.Dequeue();
                BitConverter.GetBytes(_next).CopyTo(d, 0);
                _flight[_next++] = new Frag { Data = d, At = now };
                _tokens -= d.Length;
                go.Add(d);
            }
        }
        foreach (var d in go) Seal(1, d, 0, d.Length);
    }

    void Piece_(byte[] b, int at, int n)
    {
        if (n < 5) return;
        uint seq = BitConverter.ToUInt32(b, at);
        var done = new List<byte[]>();
        byte[] ack;
        lock (_gate)
        {
            if (seq >= _want && seq < _want + 256 && !_early.ContainsKey(seq)) _early[seq] = b.Skip(at + 4).Take(n - 4).ToArray();
            while (_early.TryGetValue(_want, out var f))
            {
                _early.Remove(_want++);
                _parts.Add(f); _size += f.Length - 1;
                if (_size > MaxMessage) { _parts.Clear(); _size = 0; Close("message trop grand"); return; }
                if (f[0] != 1) continue;
                var m = new byte[_size];
                int p = 0;
                foreach (var x in _parts) { Buffer.BlockCopy(x, 1, m, p, x.Length - 1); p += x.Length - 1; }
                _parts.Clear(); _size = 0;
                done.Add(m);
            }
            ulong mask = 0;
            foreach (var k in _early.Keys) if (k - _want < 64) mask |= 1UL << (int)(k - _want);
            ack = BitConverter.GetBytes(_want).Concat(BitConverter.GetBytes(mask)).ToArray();
        }
        Seal(2, ack, 0, ack.Length);
        foreach (var m in done) if (!Inbox.IsAddingCompleted) Inbox.Add(m);
    }

    void Ack(byte[] b, int at, int n)
    {
        if (n != 12) return;
        uint want = BitConverter.ToUInt32(b, at);
        ulong mask = BitConverter.ToUInt64(b, at + 4);
        lock (_gate)
            foreach (var k in _flight.Keys.Where(k => k < want || k - want < 64 && (mask >> (int)(k - want) & 1) != 0).ToList()) _flight.Remove(k);
        Pump();
    }

    // ---- Vie de la liaison ----

    internal void Tick(long now)
    {
        if (Closed) return;
        if (now - LastPing > 1000) { LastPing = now; Seal(3, BitConverter.GetBytes(now), 0, 8); }
        if (now - LastIn > Endpoint.DeadMs) { Close("plus de réponse"); return; }
        Pump();
    }

    public void Close(string reason, bool tell = true)
    {
        if (Closed) return;
        if (tell) { var r = Encoding.UTF8.GetBytes(reason.Length > 200 ? reason.Substring(0, 200) : reason); for (int i = 0; i < 3; i++) Seal(5, r, 0, r.Length); }
        CloseReason = reason; Closed = true;
        Inbox.CompleteAdding();
        _e.Gone(this);
    }
}

/// <summary>La prise locale qui se fait passer pour l'autre joueur auprès du jeu : le jeu ne parle qu'à 127.0.0.1.</summary>
public sealed class GameSocket : IDisposable
{
    readonly Socket _s = new(AddressFamily.InterNetwork, SocketType.Dgram, ProtocolType.Udp);
    volatile IPEndPoint _game;
    public volatile Link Link;
    public int Port => ((IPEndPoint)_s.LocalEndPoint).Port;

    /// <param name="gamePort">Port où le jeu écoute (hôte) ; 0 : on l'apprend de son premier paquet (invité).</param>
    public GameSocket(int gamePort)
    {
        Endpoint.Tune(_s);
        _s.Bind(new IPEndPoint(IPAddress.Loopback, 0));
        if (gamePort != 0) _game = new IPEndPoint(IPAddress.Loopback, gamePort);
        new Thread(Loop) { IsBackground = true, Name = "jeu vers réseau" }.Start();
    }

    void Loop()
    {
        var b = new byte[2048];
        EndPoint from = new IPEndPoint(IPAddress.Any, 0);
        for (;;)
        {
            int n;
            try { n = _s.ReceiveFrom(b, ref from); }
            catch (SocketException e) when (e.SocketErrorCode is SocketError.ConnectionReset or SocketError.MessageSize) { continue; }
            catch (Exception e) when (e is SocketException || e is ObjectDisposedException) { return; }
            var f = (IPEndPoint)from;
            if (!IPAddress.IsLoopback(f.Address)) continue;
            if (_game == null || _game.Port != f.Port) { if (_game != null && Fixed) continue; _game = new IPEndPoint(f.Address, f.Port); }
            Link?.SendGame(b, n);
        }
    }

    public bool Fixed;   // hôte : seul le port du jeu compte
    internal void ToGame(byte[] b, int at, int n)
    {
        var g = _game;
        if (g != null) try { _s.SendTo(b, at, n, SocketFlags.None, g); } catch (Exception e) when (e is SocketException || e is ObjectDisposedException) { }
    }
    public void Dispose() => _s.Dispose();
}

/// <summary>
/// La prise réseau du lanceur : parle au serveur de rendez-vous, ouvre le chemin entre les deux box (chacun envoie vers
/// l'autre en même temps), passe par le relais si aucun chemin direct ne s'ouvre, puis porte les liaisons chiffrées.
/// </summary>
public sealed class Endpoint : IDisposable
{
    internal const byte Ping = 0, Pong = 1, M1 = 2, M2 = 3, M3 = 4, Data = 5;
    public static int DeadMs = 15000;
    static readonly Stopwatch Clock = Stopwatch.StartNew();
    public static long Now => Clock.ElapsedMilliseconds;

    readonly Socket _s = new(AddressFamily.InterNetwork, SocketType.Dgram, ProtocolType.Udp);
    readonly object _gate = new();
    readonly ConcurrentDictionary<string, Link> _links = new();
    readonly Dictionary<string, Pending> _pending = new();
    readonly List<IPAddress> _home;
    volatile bool _stop;
    IPEndPoint _server; readonly string _serverName; long _resolved = -100000;

    public int Port => ((IPEndPoint)_s.LocalEndPoint).Port;
    public IPEndPoint PublicAddress { get; private set; }

    // Essais : perte, délai, chemins directs coupés, serveur coupé.
    public double TestLoss; public int TestDelay; public bool TestNoDirect, TestNoServer;
    readonly Random _luck = new(7);

    public Endpoint(int port, string rendezvous)
    {
        Tune(_s);
        try { _s.Bind(new IPEndPoint(IPAddress.Any, port)); }
        catch (SocketException) when (port != 0) { _s.Bind(new IPEndPoint(IPAddress.Any, 0)); }
        _serverName = string.IsNullOrWhiteSpace(rendezvous) ? null : rendezvous.Trim();
        _home = Net.LocalAddresses().Where(a => !a.Privacy).Select(a => a.Ip).Take(3).ToList();
        new Thread(Receive) { IsBackground = true, Name = "réseau" }.Start();
        new Thread(Ticks) { IsBackground = true, Name = "réseau (horloge)" }.Start();
    }

    internal static void Tune(Socket s)
    {
        s.IOControl((IOControlCode)(-1744830452), new byte[4], null);  // (SIO_UDP_CONNRESET : un port fermé en face ne coupe pas l'écoute)
        s.ReceiveBufferSize = s.SendBufferSize = 1 << 20;
    }

    public void Dispose()
    {
        if (_stop) return;
        foreach (var l in _links.Values.ToList()) l.Close("fermé");
        if (_token != null && _server != null && _cookie != null && Lookup != "") Server(9, Encoding.ASCII.GetBytes(Lookup), _token);
        _stop = true;
        _s.Dispose();
    }

    // ---- Envoi ----

    internal static void Header(byte[] b, byte kind, byte[] conn) { b[0] = (byte)'S'; b[1] = (byte)'W'; b[2] = (byte)'T'; b[3] = kind; conn.CopyTo(b, 4); }
    static byte[] Packet(byte kind, byte[] conn, params byte[][] parts)
    {
        var b = new byte[12].Concat(parts.SelectMany(p => p)).ToArray();
        Header(b, kind, conn);
        return b;
    }

    internal void Send(Route r, byte[] conn, byte[] b, int n)
    {
        if (r.Relay)
        {
            var server = _server;
            if (server == null || TestNoServer) return;
            var w = new byte[14 + n];
            new byte[] { (byte)'S', (byte)'W', (byte)'R', (byte)'V', 1, 8 }.CopyTo(w, 0);
            conn.CopyTo(w, 6);
            Buffer.BlockCopy(b, 0, w, 14, n);
            Raw(server, w, w.Length);
        }
        else if (!TestNoDirect) Raw(r.To, b, n);
    }

    void Raw(IPEndPoint to, byte[] b, int n)
    {
        if (_stop || to == null) return;
        if (TestLoss > 0) lock (_luck) if (_luck.NextDouble() < TestLoss) return;
        if (TestDelay > 0) { var copy = b.Take(n).ToArray(); Task.Delay(TestDelay).ContinueWith(_ => Out(to, copy, n)); return; }
        Out(to, b, n);
    }
    void Out(IPEndPoint to, byte[] b, int n) { try { _s.SendTo(b, n, SocketFlags.None, to); } catch (Exception e) when (e is SocketException || e is ObjectDisposedException) { } }

    // ---- Serveur de rendez-vous ----

    byte[] _cookie, _token; long _asked, _created = -100000;
    public string Lookup = "";
    public bool ServerAnswers => Now - _created < 40000;
    public bool RelayOffered { get; private set; }
    volatile string _serverError;

    void Server(byte kind, params byte[][] parts)
    {
        if (_server == null || TestNoServer) return;
        var b = new byte[] { (byte)'S', (byte)'W', (byte)'R', (byte)'V', 1, kind }.Concat(parts.SelectMany(p => p)).ToArray();
        int min = kind == 1 ? 64 : kind == 5 ? 96 : 0;
        if (b.Length < min) Array.Resize(ref b, min);
        Raw(_server, b, b.Length);
    }

    void Resolve()
    {
        if (_serverName == null || Now - _resolved < (_server == null ? 5000 : 300000)) return;
        _resolved = Now;
        int c = _serverName.LastIndexOf(':');
        string host = c > 0 ? _serverName.Substring(0, c) : _serverName;
        int port = c > 0 && int.TryParse(_serverName.Substring(c + 1), out var p) ? p : 47800;
        if (IPAddress.TryParse(host, out var ip)) { _server = new IPEndPoint(ip, port); return; }
        Dns.GetHostAddressesAsync(host).ContinueWith(t =>
        {
            var a = t.IsFaulted ? null : t.Result.FirstOrDefault(x => x.AddressFamily == AddressFamily.InterNetwork);
            if (a != null && (_server == null || !_server.Address.Equals(a))) { _server = new IPEndPoint(a, port); _cookie = null; }
        });
    }

    byte[] HomeAddresses()
    {
        var o = new List<byte> { (byte)_home.Count };
        foreach (var a in _home) { o.AddRange(a.GetAddressBytes()); o.Add((byte)(Port >> 8)); o.Add((byte)Port); }
        return o.ToArray();
    }

    void FromServer(byte[] b, int n)
    {
        if (n < 6 || b[4] != 1) return;
        switch (b[5])
        {
            case 2 when n >= 20:
                _cookie = b.Skip(6).Take(8).ToArray();
                PublicAddress = At(b, 14);
                _asked = 0;
                break;
            case 4 when n >= 19 && _token != null:
                Lookup = Encoding.ASCII.GetString(b, 6, 6);
                RelayOffered = b[12] != 0;
                PublicAddress = At(b, 13);
                _created = Now;
                break;
            case 6 when n >= 16:
                {
                    var conn = b.Skip(6).Take(8).ToArray();
                    int count = Math.Min((int)b[15], (n - 16) / 6);
                    var list = Enumerable.Range(0, count).Select(i => At(b, 16 + i * 6)).Where(a => a.Port > 0).ToList();
                    lock (_gate)
                    {
                        var key = Files.Hex(conn);
                        if (_links.TryGetValue(key, out var live)) { live.Candidates = list; live.RelayAllowed = b[14] != 0; break; }
                        if (!_pending.TryGetValue(key, out var p))
                        {
                            if (_psk == null || _pending.Count >= 64) break;
                            _pending[key] = p = new Pending { Conn = conn, Host = true, Began = Now };
                        }
                        p.Candidates = list; p.RelayAllowed = b[14] != 0; p.Introduced = true;
                    }
                    break;
                }
            case 7 when n >= 15: _serverError = b[14] switch { 1 => "inconnu", 2 => "plein", _ => "limite" }; break;
            case 8 when n > 14: Handle(b.Skip(14).Take(n - 14).ToArray(), n - 14, new Route { Relay = true }); break;
        }
    }

    static IPEndPoint At(byte[] b, int i) => new(new IPAddress(b.Skip(i).Take(4).ToArray()), b[i + 4] << 8 | b[i + 5]);

    // ---- Mise en relation ----

    sealed class Pending
    {
        public byte[] Conn; public bool Host, Introduced, RelayAllowed; public long Began, LastPunch, LastTry;
        public List<IPEndPoint> Candidates = new();
        public Route? Best; public ECDiffieHellman Mine; public byte[] MinePub, Psk;
        public TaskCompletionSource<Link> Done; public byte[] Hello; public Link Ready; public byte[] Reply, Expect;
    }

    byte[] _psk; bool _needsPassword;
    public event Action<Link> Connected;     // (hôte)
    readonly Dictionary<IPAddress, (int Count, long Since)> _tries = new();

    /// <summary>Le secret du code n'est jamais envoyé, à personne : il sert seulement à fabriquer les clés, des deux côtés.</summary>
    static byte[] Secret(string secret, string password) => Crypto.Stretch(secret + "\n" + password, Encoding.ASCII.GetBytes("BOTW Seamless Coop 1"), 60_000);

    /// <summary>Hôte : accepte les joueurs qui ont le code. wish et token : ceux de la dernière fois, pour garder le même code.</summary>
    public void Listen(string secret, string password, string wish, byte[] token)
    {
        _psk = Secret(secret, password);
        _needsPassword = password != "";
        Lookup = wish ?? "";
        _token = token;
    }

    /// <summary>Invité : trouve l'hôte et ouvre la liaison chiffrée.</summary>
    public async Task<Link> ConnectAsync(SessionInfo s, Action<string> say, CancellationToken stop)
    {
        var p = new Pending { Conn = Crypto.Random(8), Began = Now, Done = new TaskCompletionSource<Link>(TaskCreationOptions.RunContinuationsAsynchronously), Psk = await Task.Run(() => Secret(s.Secret, s.Password), stop).ConfigureAwait(false) };
        p.Mine = ECDiffieHellman.Create(ECCurve.NamedCurves.nistP256);
        p.MinePub = Crypto.Bytes(p.Mine.ExportParameters(false));
        p.Candidates = s.Addresses.Select(a => new IPEndPoint(a, s.Port)).ToList();
        if (s.HostName != "")
            try { p.Candidates.AddRange((await Dns.GetHostAddressesAsync(s.HostName).ConfigureAwait(false)).Where(a => a.AddressFamily == AddressFamily.InterNetwork).Take(3).Select(a => new IPEndPoint(a, s.Port))); }
            catch (SocketException) { throw new UserError("Le nom « " + s.HostName + " » est inconnu."); }
        bool byCode = s.Lookup != "";
        if (byCode && _serverName == null) throw new UserError("Ce code court a besoin du serveur de rendez-vous, qui n'est pas configuré dans ce lanceur. Demandez à l'hôte son code long « SEAM-… ».");
        var key = Files.Hex(p.Conn);
        lock (_gate) _pending[key] = p;
        _serverError = null;
        long asked = -10000;
        try
        {
            while (!p.Done.Task.IsCompleted)
            {
                stop.ThrowIfCancellationRequested();
                long t = Now - p.Began;
                if (byCode && _cookie != null && Now - asked > (p.Introduced ? 5000 : 700))
                {
                    asked = Now;
                    _join = new[] { Encoding.ASCII.GetBytes(s.Lookup), p.Conn };
                    Server(5, _cookie, _join[0], p.Conn, HomeAddresses());
                }
                if (_serverError == "inconnu" && t > 2500) throw new UserError("Aucune partie ouverte avec ce code. L'hôte a-t-il lancé son aventure ? Le code a peut-être changé.");
                if (_serverError == "plein") throw new UserError("Le serveur de rendez-vous est complet. Réessayez dans quelques minutes.");
                if (_serverError == "limite") throw new UserError("Trop de codes inconnus essayés : attendez une minute.");
                if (_serverError == "refus") throw new UserError(_refusal);
                say(byCode && !p.Introduced ? "Recherche de la partie" : p.Best == null ? "Ouverture d'un chemin direct" : p.Best.Value.Relay ? "Connexion par le relais" : "Connexion directe");
                if (t > (byCode ? 20000 : 12000))
                    throw new UserError(byCode && _cookie == null ? "Le serveur de rendez-vous ne répond pas. Demandez à l'hôte son code long « SEAM-… », ou réessayez plus tard."
                        : byCode && !p.Introduced ? "Le serveur de rendez-vous n'a pas trouvé la partie."
                        : "L'hôte ne répond pas. Sa partie est peut-être fermée, ou un pare-feu bloque la connexion" + (p.RelayAllowed ? "." : " (et aucun relais n'est disponible)."));
                await Task.WhenAny(p.Done.Task, Task.Delay(100, stop)).ConfigureAwait(false);
            }
            var link = await p.Done.Task.ConfigureAwait(false);
            return link;
        }
        finally { lock (_gate) _pending.Remove(key); p.Mine.Dispose(); }
    }
    byte[][] _join; string _refusal = "";

    static byte[] Keys(byte[] psk, byte[] shared, byte[] transcript, string label) => Crypto.Mac(psk, shared, transcript, Encoding.ASCII.GetBytes(label));

    void Punch(Pending p, long now)
    {
        if (now - p.LastPunch < 250) return;
        p.LastPunch = now;
        var ping = Packet(Ping, p.Conn, BitConverter.GetBytes(now));
        foreach (var c in p.Candidates.ToList()) Send(new Route { To = c }, p.Conn, ping, ping.Length);
        if (p.Host) return;
        // Deux secondes et demie pour un chemin direct ; ensuite le relais, qu'un chemin direct pourra encore remplacer.
        if (p.Best == null && p.RelayAllowed && now - p.Began > 2500) p.Best = new Route { Relay = true };
        if (p.Best != null && now - p.LastTry > 400) { p.LastTry = now; SendHello(p); }
    }

    void SendHello(Pending p)
    {
        var b = p.Reply ?? Packet(M1, p.Conn, p.MinePub, new byte[60]);
        Send(p.Best.Value, p.Conn, b, b.Length);
    }

    void Handle(byte[] b, int n, Route from)
    {
        if (n < 12) return;
        byte kind = b[3];
        var conn = new byte[8];
        Buffer.BlockCopy(b, 4, conn, 0, 8);
        var key = Files.Hex(conn);
        if (kind == Data)
        {
            if (!_links.TryGetValue(key, out var l))
            {
                Pending q;
                lock (_gate) if (!_pending.TryGetValue(key, out q)) return;
                // Le premier paquet scellé de l'hôte prouve qu'il a accepté notre réponse.
                if (q.Ready == null || q.Host || !q.Ready.Open(b, n, from)) return;
                _links[key] = q.Ready;
                if (q.Ready.Relayed) { q.Ready.Why = Blocked(q); Log.Write("chemin direct impossible : " + q.Ready.Why); }
                q.Done?.TrySetResult(q.Ready);
                return;
            }
            l.Open(b, n, from);
            return;
        }
        if (kind == Ping && n >= 20) { b[3] = Pong; Send(from, conn, b, 20); return; }
        if (kind == Pong && n >= 20)
        {
            if (from.Relay) return;
            if (_links.TryGetValue(key, out var live))
            {
                if (live.Relayed && !_isHost(live)) { live.LastDirect = Now; live.Route = from; RouteChanged(live); }  // un chemin direct s'est ouvert
                return;
            }
            lock (_gate) if (_pending.TryGetValue(key, out var p) && !p.Host && (p.Best == null || p.Best.Value.Relay && p.Reply == null)) { p.Best = from; p.LastTry = 0; }
            return;
        }
        if (kind == M1 && _psk != null && n >= 12 + 64 + 60) { Answer(conn, key, b, from); return; }
        if (kind == M2 && n >= 12 + 64 + 1 + 32) { Finish(key, b, from); return; }
        if (kind == M3 && n >= 12 + 32)
        {
            Link up = null;
            lock (_gate)
                if (_pending.TryGetValue(key, out var p) && p.Host && p.Ready != null)
                {
                    if (!Crypto.Same(p.Expect, b.Skip(12).Take(32).ToArray())) { Failed(from); return; }
                    up = p.Ready;
                    up.Candidates = p.Candidates; up.RelayAllowed = p.RelayAllowed; up.Route = from;
                    _links[key] = up;
                    _pending.Remove(key);
                }
            if (up != null) { up.Tick(Now); Connected?.Invoke(up); }
        }
    }

    bool _isHost(Link l) => _psk != null;

    void Failed(Route from)
    {
        if (from.To == null) return;
        lock (_tries)
        {
            if (_tries.Count > 1000) _tries.Clear();
            _tries.TryGetValue(from.To.Address, out var t);
            _tries[from.To.Address] = Now - t.Since > 60000 ? (1, Now) : (t.Count + 1, t.Since);
        }
    }

    int _answers; long _answersAt;
    void Answer(byte[] conn, string key, byte[] b, Route from)
    {
        if (from.To != null) lock (_tries) if (_tries.TryGetValue(from.To.Address, out var t) && t.Count >= 20 && Now - t.Since < 60000) return;
        byte[] reply;
        lock (_gate)
        {
            if (_links.ContainsKey(key)) return;
            _pending.TryGetValue(key, out var p);
            var hello = b.Skip(12).Take(64).ToArray();
            if (p?.Reply != null && p.Hello.SequenceEqual(hello)) reply = p.Reply;   // (M2 perdu : le même)
            else
            {
                if (Now - _answersAt > 1000) { _answersAt = Now; _answers = 0; }
                if (++_answers > 10 || p == null && _pending.Count >= 64) return;    // (inondation : chaque réponse coûte un calcul)
                p ??= _pending[key] = new Pending { Conn = conn, Host = true, Began = Now };
                p.Hello = hello;
                byte[] shared, mine;
                try
                {
                    using var ec = ECDiffieHellman.Create(ECCurve.NamedCurves.nistP256);
                    using var other = ECDiffieHellman.Create(Crypto.Point(hello));
                    mine = Crypto.Bytes(ec.ExportParameters(false));
                    shared = ec.DeriveKeyFromHash(other.PublicKey, HashAlgorithmName.SHA256);
                }
                catch (CryptographicException) { return; }
                byte[] flags = { (byte)(_needsPassword ? 1 : 0) }, tr = Crypto.Sha(conn, hello, mine, flags);
                p.Reply = Packet(M2, conn, mine, flags, Keys(_psk, shared, tr, "hote"));
                p.Expect = Keys(_psk, shared, tr, "invite");
                p.Ready = new Link(this, conn, from, Keys(_psk, shared, tr, "vers invite"), Keys(_psk, shared, tr, "vers hote"), Keys(_psk, shared, tr, "identite"));
                reply = p.Reply;
            }
            p.Began = Now;
        }
        Send(from, conn, reply, reply.Length);
    }

    void Finish(string key, byte[] b, Route from)
    {
        Pending p;
        lock (_gate) if (!_pending.TryGetValue(key, out p) || p.Host) return;
        lock (p)
        {
            if (p.Ready != null) return;
            byte[] theirs = b.Skip(12).Take(64).ToArray(), flags = { b[76] }, tr = Crypto.Sha(p.Conn, p.MinePub, theirs, flags), shared;
            try { using var other = ECDiffieHellman.Create(Crypto.Point(theirs)); shared = p.Mine.DeriveKeyFromHash(other.PublicKey, HashAlgorithmName.SHA256); }
            catch (Exception e) when (e is CryptographicException || e is ObjectDisposedException) { return; }
            if (!Crypto.Same(Keys(p.Psk, shared, tr, "hote"), b.Skip(77).Take(32).ToArray()))
            {
                _refusal = b[76] != 0 ? "Mot de passe incorrect (ou code mal recopié). Demandez-les à l'hôte." : "Code incorrect : vérifiez-le caractère par caractère.";
                _serverError = "refus";
                return;
            }
            p.Reply = Packet(M3, p.Conn, Keys(p.Psk, shared, tr, "invite"));
            p.Ready = new Link(this, p.Conn, from, Keys(p.Psk, shared, tr, "vers hote"), Keys(p.Psk, shared, tr, "vers invite"), Keys(p.Psk, shared, tr, "identite")) { Candidates = p.Candidates, RelayAllowed = p.RelayAllowed };
            p.Best = from;
            p.LastTry = Now;
        }
        SendHello(p);
    }

    // ---- Boucles ----

    void Receive()
    {
        var b = new byte[2048];
        EndPoint any = new IPEndPoint(IPAddress.Any, 0);
        while (!_stop)
        {
            int n;
            try { n = _s.ReceiveFrom(b, ref any); }
            catch (SocketException) { if (_stop) return; continue; }
            catch (ObjectDisposedException) { return; }
            var from = (IPEndPoint)any;
            try
            {
                if (n < 4 || b[0] != 'S' || b[1] != 'W') continue;
                if (b[2] == 'R' && b[3] == 'V') { if (from.Equals(_server) && !TestNoServer) FromServer(b, n); }
                else if (b[2] == 'T' && !TestNoDirect) Handle(b, n, new Route { To = new IPEndPoint(from.Address, from.Port) });
            }
            catch (Exception e) when (!(e is OutOfMemoryException)) { Log.Write("paquet réseau ignoré : " + e.GetType().Name + " " + e.Message); }
        }
    }

    void Ticks()
    {
        while (!_stop)
        {
            Thread.Sleep(20);
            long now = Now;
            try
            {
                Resolve();
                if (_server != null && (_psk == null || _token != null))
                {
                    // (un jeton périmé, ou un serveur redémarré : il répond de lui-même par un jeton neuf)
                    if (_cookie == null && (_asked == 0 || now - _asked > 1000)) { _asked = now; Server(1); }
                    if (_cookie != null && _token != null && now - _created > 15000 && now - _asked > 1000)
                    {
                        _asked = now;
                        Server(3, _cookie, Lookup.Length == 6 ? Encoding.ASCII.GetBytes(Lookup) : new byte[6], _token, HomeAddresses());
                    }
                }
                TellGame(now);
                lock (_gate)
                {
                    foreach (var kv in _pending.ToList())
                    {
                        if (kv.Value.Host && now - kv.Value.Began > 20000) { _pending.Remove(kv.Key); continue; }
                        Punch(kv.Value, now);
                    }
                }
                foreach (var l in _links.Values)
                {
                    l.Tick(now);
                    bool guest = _psk == null;
                    // L'invité garde sa place chez le serveur, pour pouvoir passer par le relais si le chemin direct tombe.
                    if (guest && _join != null && _cookie != null && now - l.LastProbe > (l.Relayed ? 5000 : 20000)) Server(5, _cookie, _join[0], l.Conn, HomeAddresses());
                    if (now - l.LastProbe > (l.Relayed ? 5000 : 20000))
                    {
                        l.LastProbe = now;
                        if (l.Relayed) { var ping = Packet(Ping, l.Conn, BitConverter.GetBytes(now)); foreach (var c in l.Candidates) Send(new Route { To = c }, l.Conn, ping, ping.Length); }
                    }
                    if (guest && !l.Relayed && l.RelayAllowed && now - l.LastIn > 4000) { l.Why = "the direct path went silent for 4 s"; l.Route = new Route { Relay = true }; RouteChanged(l); }
                }
            }
            catch (Exception e) when (!(e is OutOfMemoryException)) { Log.Write("réseau : " + e.GetType().Name + " " + e.Message); }
        }
    }

    /// <summary>Ce qu'on sait d'un chemin direct qui ne s'est pas ouvert : ce que nous avions à essayer, et ce que fait notre box.</summary>
    string Blocked(Pending p)
    {
        int outside = p.Candidates.Count(c => !Net.IsPrivate(c.Address) && !Net.IsCgnat(c.Address));
        var why = p.Candidates.Count == 0 ? "the server gave no direct address"
            : outside == 0 ? "only home network addresses to try"
            : p.Candidates.Count + " addresses tried and no answer: a firewall or a strict router on one side";
        return why + Router();
    }
    // (le serveur nous voit sur un autre port que le nôtre : la box en change, c'est le cas difficile)
    string Router() => PublicAddress == null ? "" : PublicAddress.Port == Port ? "; our router keeps the port" : "; our router changes the port";

    /// <summary>Le fichier où le jeu lit par où passent les paquets (diag/link.txt, voir runtime/coop_diag.c). Vide : aucun.</summary>
    public static string PathFile = "";
    string _told = ""; long _toldAt;
    /// <summary>« direct », « relay », « lan » ou « mixed », puis la raison.</summary>
    internal string PathLine()
    {
        var all = _links.Values.Where(l => !l.Closed).ToList();
        if (all.Count == 0) return "";
        var kinds = all.Select(l => l.Relayed ? "relay" : l.Route.To != null && (Net.IsPrivate(l.Route.To.Address) || IPAddress.IsLoopback(l.Route.To.Address)) ? "lan" : "direct").Distinct().ToList();
        var why = all.Where(l => l.Relayed).Select(l => l.Why).FirstOrDefault(w => w != "") ?? (all.Any(l => l.Relayed) ? "the guest came by the relay" + Router() : "");
        return ((kinds.Count == 1 ? kinds[0] : "mixed") + " " + why).TrimEnd();
    }
    void TellGame(long now)
    {
        if (PathFile == "" || now - _toldAt < 2000) return;
        _toldAt = now;
        var line = PathLine();
        // (le jeu efface le fichier à son démarrage : il est alors réécrit)
        if (line == _told && (line == "" || File.Exists(PathFile))) return;
        try
        {
            if (!Directory.Exists(Path.GetDirectoryName(PathFile))) return;
            File.WriteAllText(PathFile, line + "\n");
            _told = line;
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { }
    }

    internal void RouteChanged(Link l) => Log.Write(l.Relayed ? "liaison : par le relais" : "liaison : directe");
    internal void Gone(Link l) => _links.TryRemove(Files.Hex(l.Conn), out _);
}
