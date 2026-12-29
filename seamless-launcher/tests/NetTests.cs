using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

/// <summary>
/// Liaison entre lanceurs : clés, chemin direct, relais, pertes, coupures. Le vrai serveur de rendez-vous est utilisé quand
/// SEAMLESS_RENDEZVOUS_EXE le désigne ; SEAMLESS_RENDEZVOUS (adresse) essaie en plus un serveur distant.
/// </summary>
static class NetTests
{
    static readonly CancellationToken None = CancellationToken.None;
    static Action<string, bool> _check;
    static void Check(string n, bool ok) => _check("réseau : " + n, ok);

    sealed class Pair : IDisposable
    {
        public Endpoint Host, Guest; public Link A, B; public SessionInfo Session;
        public void Dispose() { Guest?.Dispose(); Host?.Dispose(); }
    }

    static async Task<Pair> Open(string server, string password = "", Action<Endpoint> tune = null, string wrongSecret = null, string wrongPassword = null)
    {
        var p = new Pair { Host = new Endpoint(0, server), Guest = new Endpoint(0, server) };
        tune?.Invoke(p.Host); tune?.Invoke(p.Guest);
        var up = new TaskCompletionSource<Link>(TaskCreationOptions.RunContinuationsAsynchronously);
        p.Host.Connected += l => up.TrySetResult(l);
        p.Host.Listen("SECRETCODE", password, "", Crypto.Random(16));
        p.Session = new SessionInfo { Secret = wrongSecret ?? "SECRETCODE", Password = wrongPassword ?? password, Port = p.Host.Port };
        if (server == null) p.Session.Addresses.Add(IPAddress.Loopback);
        else
        {
            for (int i = 0; i < 100 && !p.Host.ServerAnswers; i++) await Task.Delay(50);
            p.Session.Lookup = p.Host.Lookup;
        }
        try
        {
            p.B = await p.Guest.ConnectAsync(p.Session, _ => { }, None);
            p.A = await up.Task;
            return p;
        }
        catch { p.Dispose(); throw; }
    }

    static async Task<bool> Carries(Link from, Link to, int size, int seconds)
    {
        var m = new byte[size];
        new Random(size).NextBytes(m);
        from.Send(m);
        from.Send(new byte[] { 42 });
        return await Task.Run(() => to.Inbox.TryTake(out var a, seconds * 1000) && a.SequenceEqual(m) && to.Inbox.TryTake(out var b, 5000) && b.Length == 1 && b[0] == 42);
    }

    static async Task<string> Refused(Func<Task<Pair>> open)
    {
        try { (await open()).Dispose(); return ""; }
        catch (UserError e) { return e.Message; }
    }

    /// <summary>Un faux jeu de chaque côté : chaque paquet doit arriver entier, par la prise locale.</summary>
    static async Task<(int Got, double Ms)> Game(Pair p, int count)
    {
        using var hostGame = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
        using var guestGame = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
        using GameSocket a = new(((IPEndPoint)hostGame.Client.LocalEndPoint).Port) { Fixed = true, Link = p.A }, b = new(0) { Link = p.B };
        p.A.Game = a; p.B.Game = b;
        var echo = Task.Run(async () => { try { for (;;) { var r = await hostGame.ReceiveAsync(); await hostGame.SendAsync(r.Buffer, r.Buffer.Length, r.RemoteEndPoint); } } catch (ObjectDisposedException) { } });
        int got = 0;
        double total = 0;
        for (int i = 0; i < count; i++)
        {
            var d = new byte[1184];
            new Random(i).NextBytes(d);
            var t = Stopwatch.StartNew();
            await guestGame.SendAsync(d, d.Length, new IPEndPoint(IPAddress.Loopback, b.Port));
            var r = guestGame.ReceiveAsync();
            if (await Task.WhenAny(r, Task.Delay(1000)) != r) break;
            if (r.Result.Buffer.SequenceEqual(d)) { got++; total += t.Elapsed.TotalMilliseconds; }
        }
        return (got, total / Math.Max(1, got));
    }

    public static async Task Run(Action<string, bool> check)
    {
        _check = check;
        Keys();
        await Task.WhenAll(Direct(), Refusals(), Lossy());
        var exe = Environment.GetEnvironmentVariable("SEAMLESS_RENDEZVOUS_EXE");
        if (string.IsNullOrEmpty(exe)) Console.WriteLine("réseau : serveur de rendez-vous non essayé (SEAMLESS_RENDEZVOUS_EXE absent)");
        else await Local(exe);
        var remote = Environment.GetEnvironmentVariable("SEAMLESS_RENDEZVOUS");
        if (!string.IsNullOrEmpty(remote)) await Remote(remote);
    }

    static void Keys()
    {
        // Vecteur connu d'AES-256-GCM (cas 14 du document d'origine).
        var buf = new byte[32];
        using (var g = new AesGcm256(new byte[32]))
        {
            g.Crypt(true, new byte[12], new byte[1], 0, buf, 0, 16);
            Check("AES-256-GCM conforme au vecteur officiel", Files.Hex(buf) == "cea7403d4d606b6e074ec5d3baf39d18d0d1c8a799996bf0265b98b5d48ab919");
            Check("sceau vérifié", g.Crypt(false, new byte[12], new byte[1], 0, buf, 0, 16) && buf.Take(16).All(b => b == 0));
        }
        var i = Identity.New();
        byte[] data = { 1, 2, 3 }, sig = i.Sign(data);
        Check("identité : signature", Identity.Verify(i.Public, data, sig) && !Identity.Verify(i.Public, new byte[] { 1, 2, 4 }, sig) && !Identity.Verify(Identity.New().Public, data, sig));
        var f = Path.Combine(AppPaths.Data, "identité exportée.txt");
        i.Export(f, "mot de passe é");
        var back = Identity.Import(f, "mot de passe é");
        Check("identité : export puis import", back.Id == i.Id && back.ModUid == i.ModUid);
        string why = "";
        try { Identity.Import(f, "mauvais mot"); } catch (UserError e) { why = e.Message; }
        Check("identité : mauvais mot de passe refusé", why.Contains("Mot de passe incorrect"));
        var a = Identity.Load(() => "0123456789abcdef0123456789abcdef");
        Check("identité : gardée au redémarrage, avec celle du mod", Identity.Load().Id == a.Id && a.ModUid == "0123456789abcdef0123456789abcdef");
    }

    static async Task Direct()
    {
        using var p = await Open(null, "motdepasse");
        Check("connexion directe chiffrée", !p.A.Relayed && !p.B.Relayed);
        Check("même sceau de session des deux côtés", p.A.Binding.SequenceEqual(p.B.Binding));
        Check("message de 3 Mo intact", await Carries(p.A, p.B, 3 << 20, 30));
        Check("message vide puis petit", await Carries(p.B, p.A, 0, 5));
        var (got, ms) = await Game(p, 200);
        Check($"200 paquets du jeu aller-retour ({ms:0.00} ms)", got == 200);
        await Task.Delay(1200);
        Check("latence mesurée", p.A.Rtt >= 0 && p.B.Rtt >= 0);
        p.B.Close("au revoir");
        await Task.Delay(200);
        Check("départ annoncé", p.A.Closed && p.A.CloseReason == "au revoir");
    }

    static async Task Refusals()
    {
        var r = await Task.WhenAll(Refused(() => Open(null, "", null, "AUTRECODE1")), Refused(() => Open(null, "secret", null, null, "autre")));
        Check("mauvais code refusé", r[0].Contains("Code incorrect"));
        Check("mauvais mot de passe refusé", r[1].Contains("Mot de passe incorrect"));
        using var alone = new Endpoint(0, null);
        Check("code court sans serveur expliqué", (await Refused(async () => { await alone.ConnectAsync(new SessionInfo { Lookup = "ABCDEF", Secret = "X" }, _ => { }, None); return new Pair(); })).Contains("SEAM"));
        // Paquets copiés et rejoués, puis modifiés : aucun effet.
        using var p = await Open(null);
        int games = 0;
        using var sink = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
        using var gs = new GameSocket(((IPEndPoint)sink.Client.LocalEndPoint).Port) { Fixed = true, Link = p.A };
        p.A.Game = gs;
        var count = Task.Run(async () => { try { for (;;) { await sink.ReceiveAsync(); Interlocked.Increment(ref games); } } catch (ObjectDisposedException) { } });
        using var spy = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0));
        var real = p.B.Route;
        p.B.Route = new Route { To = (IPEndPoint)spy.Client.LocalEndPoint };
        byte[] caught = null;
        while (caught == null) { p.B.SendGame(new byte[100], 100); var x = (await spy.ReceiveAsync()).Buffer; if (x.Length == 137) caught = x; }
        p.B.Route = real;
        for (int i = 0; i < 5; i++) await spy.SendAsync(caught, caught.Length, real.To);
        caught[30] ^= 1;
        for (int i = 0; i < 5; i++) await spy.SendAsync(caught, caught.Length, real.To);
        await Task.Delay(400);
        Check($"rejeu et modification ignorés ({games} paquet reçu)", games == 1);
    }

    static async Task Lossy()
    {
        using var p = await Open(null, "", e => { e.TestLoss = .1; e.TestDelay = 40; });
        var t = Stopwatch.StartNew();
        Check("10 % de pertes et 80 ms : 300 Ko intacts", await Carries(p.A, p.B, 300_000, 50));
        Check($"dans un temps raisonnable ({t.Elapsed.TotalSeconds:0.0} s)", t.Elapsed.TotalSeconds < 25);
    }

    static Process Start(string exe, int port)
    {
        var i = new ProcessStartInfo(exe) { UseShellExecute = false, CreateNoWindow = true };
        i.EnvironmentVariables["RENDEZVOUS_BIND"] = "127.0.0.1:" + port;
        i.EnvironmentVariables["RENDEZVOUS_HEALTH"] = "off";
        return Process.Start(i);
    }

    static async Task Local(string exe)
    {
        int port;
        using (var u = new UdpClient(0)) port = ((IPEndPoint)u.Client.LocalEndPoint).Port;
        var server = Start(exe, port);
        var at = "127.0.0.1:" + port;
        try
        {
            using (var r = await Open(at, "", e => e.TestNoDirect = true))
            {
                Check("relais quand aucun chemin direct ne s'ouvre", r.A.Relayed && r.B.Relayed);
                string gone = r.Guest.PathLine(), came = r.Host.PathLine();
                Check($"raison du relais donnée au jeu ({gone})", gone.StartsWith("relay ") && gone.Contains("router") && came.StartsWith("relay ") && !System.Text.RegularExpressions.Regex.IsMatch(gone + came, @"\d+\.\d+\.\d+"));
                Check("message de 300 Ko par le relais", await Carries(r.B, r.A, 300_000, 20));
                var (got, ms) = await Game(r, 50);
                Check($"paquets du jeu par le relais ({ms:0.00} ms)", got == 50);
                r.Host.TestNoDirect = r.Guest.TestNoDirect = false;
                for (int i = 0; i < 80 && (r.A.Relayed || r.B.Relayed); i++) await Task.Delay(100);
                Check("retour automatique au chemin direct", !r.A.Relayed && !r.B.Relayed);
                Check("chemin direct dit au jeu", r.Guest.PathLine() == "lan" && r.Host.PathLine() == "lan");
            }
            Check("code inconnu expliqué", (await Refused(async () => { using var g = new Endpoint(0, at); await g.ConnectAsync(new SessionInfo { Lookup = "ZZZZZZ", Secret = "X" }, _ => { }, None); return new Pair(); })).Contains("Aucune partie"));
            using var p = await Open(at);
            Check("code court : chemin direct", !p.A.Relayed && p.Session.Lookup.Length == 6);
            server.Kill(); server.WaitForExit();
            await Task.Delay(1500);
            Check("le serveur tombe : la liaison directe continue", !p.A.Closed && await Carries(p.A, p.B, 100_000, 10));
            var code = p.Host.Lookup;
            server = Start(exe, port);
            for (int i = 0; i < 500 && p.Host.ServerAnswers; i++) await Task.Delay(100);   // (l'hôte remarque l'absence)
            for (int i = 0; i < 200 && !p.Host.ServerAnswers; i++) await Task.Delay(100);
            Check("le serveur revient : même code de session", p.Host.ServerAnswers && p.Host.Lookup == code);
        }
        finally { try { server.Kill(); } catch (InvalidOperationException) { } }
    }

    static async Task Remote(string server)
    {
        using (var d = await Open(server)) { Check($"serveur distant : {(d.A.Relayed ? "relais" : "direct")}", await Carries(d.A, d.B, 100_000, 20)); }
        using var r = await Open(server, "", e => e.TestNoDirect = true);
        await Task.Delay(2500);
        Check($"serveur distant : relais seul (aller-retour {r.A.Rtt} ms)", r.A.Relayed && await Carries(r.A, r.B, 300_000, 30));
        var (got, ms) = await Game(r, 40);
        Check($"serveur distant : {got}/40 paquets du jeu relayés ({ms:0} ms)", got >= 38);
    }
}
