using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

/// <summary>Un message entre lanceurs : un petit texte JSON, puis des octets (sauvegardes).</summary>
sealed class Msg
{
    public Dictionary<string, object> Head; public byte[] Blob = new byte[0];
    public string Kind => Head.Str("t");

    public static byte[] Pack(string kind, byte[] blob, params (string Key, object Value)[] fields)
    {
        var j = new StringBuilder("{\"t\":" + Json.Quote(kind));
        foreach (var (k, v) in fields) j.Append(',').Append(Json.Quote(k)).Append(':').Append(v switch { string s => Json.Quote(s), bool b => b ? "true" : "false", RawJson r => r.Text, _ => Convert.ToString(v, System.Globalization.CultureInfo.InvariantCulture) });
        var h = Encoding.UTF8.GetBytes(j.Append('}').ToString());
        return BitConverter.GetBytes(h.Length).Concat(h).Concat(blob ?? new byte[0]).ToArray();
    }

    public static Msg Read(byte[] b)
    {
        int n = b.Length < 4 ? -1 : BitConverter.ToInt32(b, 0);
        if (n < 2 || n > 65536 || n > b.Length - 4) throw new FormatException("message illisible");
        return new Msg { Head = Json.Parse(new UTF8Encoding(false, true).GetString(b, 4, n)) as Dictionary<string, object> ?? throw new FormatException("message illisible"), Blob = b.Skip(4 + n).ToArray() };
    }
}
sealed class RawJson { public string Text; }

/// <summary>Un joueur dans le salon, tel que tout le monde le voit.</summary>
public sealed class Member
{
    public string Id = "", Name = "", State = "";
    public bool Host, Relayed, Online = true;
    public int Rtt = -1;
    internal Link Link; internal GameSocket Game;
}

/// <summary>Ce que les deux lanceurs doivent avoir en commun pour jouer ensemble.</summary>
public sealed class Build { public string Launcher = "", Mod = "", ModId = ""; public int Protocol; }

/// <summary>
/// La partie ouverte par l'hôte. Il reçoit les invités, vérifie leur identité, leur donne leur personnage et garde la copie
/// officielle de chaque sauvegarde. Le jeu ne voit que des adresses locales.
/// </summary>
public sealed class HostSession : IDisposable
{
    public readonly Adventure Adventure;
    readonly Identity _me; readonly string _name; readonly Build _build;
    readonly Endpoint _net;
    readonly Dictionary<string, Member> _members = new();
    readonly string _session = Files.Hex(Crypto.Random(8));
    public readonly int GamePort;
    /// <summary>
    /// Mot de passe de la partie dans le jeu, transmis par la liaison chiffrée. Toujours le même pour une aventure : si l'hôte
    /// plante et revient, le jeu resté ouvert d'un invité se raccroche tout seul.
    /// </summary>
    public string GameCode => SessionCodes.ForGame(Adventure.Secret);
    public bool GameOpen { get; private set; }
    public Rules Rules = new();
    public event Action Changed;
    /// <summary>Quelqu'un qui a le code n'a pas pu entrer : l'aventure est fermée aux nouveaux. Une fois par joueur.</summary>
    public event Action<string> TurnedAway;
    readonly HashSet<string> _turned = new();
    volatile bool _stop;
    string _backupSign = ""; long _backupAt = Endpoint.Now;

    public HostSession(Adventure a, Identity me, string name, Build build, int port, string rendezvous)
    {
        Adventure = a; _me = me; _name = name; _build = build;
        a.ModVersion = build.Mod;
        a.Save();
        Adventure.LiveId = a.Id;
        if (Snapshot.Signature(a.World) != "") a.Backup("auto-debut");
        _backupSign = Snapshot.Signature(a.World);
        using (var u = new UdpClient(new IPEndPoint(IPAddress.Loopback, 0))) GamePort = ((IPEndPoint)u.Client.LocalEndPoint).Port;
        _net = new Endpoint(port, rendezvous);
        _net.Connected += l => new Thread(() => Serve(l)) { IsBackground = true, Name = "invité" }.Start();
        _net.Listen(a.Secret, a.Password, a.Lookup, a.Token);
        new Thread(Watch) { IsBackground = true, Name = "salon" }.Start();
    }

    internal Endpoint Net_ => _net;
    public bool ServerAnswers => _net.ServerAnswers;
    public bool RelayOffered => _net.RelayOffered;
    public int Port => _net.Port;

    /// <summary>Le code à donner. Court si le serveur de rendez-vous répond, sinon long : il contient alors les adresses.</summary>
    public string Code(IPAddress external)
    {
        if (_net.ServerAnswers) return SessionCodes.Short(_net.Lookup, Adventure.Secret);
        return SessionCode.Encode(Net.ForHost(_net.Port, Adventure.Secret, external ?? _net.PublicAddress?.Address));
    }

    public List<Member> Members()
    {
        lock (_members)
        {
            var o = new List<Member> { new() { Id = _me.Id, Name = _name, Host = true, State = GameOpen ? "en jeu" : "prépare la partie", Rtt = 0 } };
            foreach (var m in _members.Values) { if (m.Link != null) { m.Rtt = m.Link.Rtt; m.Relayed = m.Link.Relayed; } o.Add(m); }
            return o;
        }
    }

    void Tell()
    {
        var list = string.Join(",", Members().Select(m => $"{{\"id\":{Json.Quote(m.Id)},\"name\":{Json.Quote(m.Name)},\"state\":{Json.Quote(m.State)},\"host\":{(m.Host ? "true" : "false")},\"relay\":{(m.Relayed ? "true" : "false")},\"rtt\":{m.Rtt}}}"));
        var b = Msg.Pack("salon", null, ("joueurs", new RawJson { Text = "[" + list + "]" }), ("ouvert", GameOpen), ("code", GameCode), ("aventure", Adventure.Name), ("max", Adventure.MaxPlayers), ("regles", Rules.Pack()));
        List<Link> to;
        lock (_members) to = _members.Values.Where(m => m.Link != null).Select(m => m.Link).ToList();
        foreach (var l in to) l.Send(b);
        Changed?.Invoke();
    }

    void Watch()
    {
        long told = 0;
        while (!_stop)
        {
            Thread.Sleep(1000);
            try
            {
                var answer = Net.ProbeAsync(new SessionInfo { Port = GamePort, Addresses = { IPAddress.Loopback } }, CancellationToken.None).GetAwaiter().GetResult();
                if (_stop) return;
                bool open = answer.Answered;
                if (_net.Lookup != "" && _net.ServerAnswers && _net.Lookup != Adventure.Lookup) { Adventure.Lookup = _net.Lookup; Adventure.Save(); Changed?.Invoke(); }
                if (open != GameOpen) { GameOpen = open; Tell(); told = Endpoint.Now; }
                else if (Endpoint.Now - told > 3000) { Tell(); told = Endpoint.Now; }
                // Une copie de tout, au plus toutes les vingt minutes et seulement si le monde a changé.
                if (Endpoint.Now - _backupAt > 1_200_000)
                {
                    _backupAt = Endpoint.Now;
                    var s = Snapshot.Signature(Adventure.World);
                    if (s != _backupSign) { Adventure.Backup("auto"); _backupSign = s; }
                }
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is SocketException) { Log.Write("salon : " + e.Message); }
        }
    }

    // ---- Un invité ----

    void Serve(Link link)
    {
        Member me = null;
        try
        {
            link.Send(Msg.Pack("bonjour", null, ("cle", Convert.ToBase64String(_me.Public)), ("sceau", Convert.ToBase64String(_me.Sign(Seal(link, "hote")))), ("nom", _name),
                ("aventure", Adventure.Id), ("titre", Adventure.Name), ("lanceur", _build.Launcher), ("mod", _build.Mod), ("contenu", _build.ModId), ("protocole", _build.Protocol)));
            if (!link.Inbox.TryTake(out var first, 15000)) { link.Close("identité non reçue"); return; }
            var hi = Msg.Read(first);
            byte[] pub = Convert.FromBase64String(hi.Head.Str("cle")), sig = Convert.FromBase64String(hi.Head.Str("sceau"));
            if (hi.Kind != "bonjour" || !Identity.Verify(pub, Seal(link, "invite"), sig)) { link.Close("identité refusée"); return; }
            var id = Identity.IdOf(pub);
            var name = LauncherSettings.CleanName(hi.Head.Str("nom"));
            if (name == "") name = "Joueur " + Identity.Short(id);
            var why = Refusal(id, hi.Head);
            if (why != null) { Log.Write("invité refusé : " + why); link.Send(Msg.Pack("refus", null, ("raison", why), ("mod", _build.Mod))); Drain(link); link.Close(why); if (why == ClosedToNew) { bool once; lock (_members) once = _turned.Add(id); if (once) TurnedAway?.Invoke(name); } return; }
            var uid = Identity.IsUid(hi.Head.Str("uid")) ? hi.Head.Str("uid") : id;
            var (profile, fresh) = Adventure.Join(id, name, uid);
            lock (_members)
            {
                if (_members.TryGetValue(id, out me)) me.Link?.Close("connecté depuis un autre lanceur");
                else _members[id] = me = new Member { Id = id, Game = new GameSocket(GamePort) { Fixed = true } };
                me.Name = name; me.Link = link; me.Online = true; me.State = "synchronise son personnage";
                link.Game = me.Game; me.Game.Link = link;
            }
            Log.Write(fresh ? "un nouveau joueur rejoint l'aventure" : "un joueur connu revient");
            Tell();
            foreach (var b in link.Inbox.GetConsumingEnumerable()) Handle(link, me, id, Msg.Read(b));
        }
        catch (Exception e) when (e is FormatException || e is IOException || e is UserError || e is InvalidOperationException || e is UnauthorizedAccessException) { Log.Write("invité : " + e.Message); link.Close("erreur : " + e.Message); }
        finally
        {
            bool gone = false;
            lock (_members)
                if (me != null && me.Link == link)
                {
                    // Sa place dans le jeu reste prête une minute : une courte coupure ne se voit presque pas.
                    me.Link = null; me.Online = false; me.State = "déconnecté"; me.Rtt = -1; gone = true;
                    var m = me;
                    Task.Delay(60000).ContinueWith(_ => { lock (_members) { if (m.Link != null || !_members.TryGetValue(m.Id, out var now) || now != m) return; _members.Remove(m.Id); m.Game.Dispose(); } if (!_stop) Tell(); });
                }
            if (gone && !_stop) { Log.Write("un joueur est parti : " + link.CloseReason); Tell(); }
        }
    }

    internal static byte[] Seal(Link l, string who) => l.Binding.Concat(Encoding.ASCII.GetBytes("BOTW Seamless identite " + who)).ToArray();
    static void Drain(Link l) { for (int i = 0; i < 40 && l.Waiting > 0; i++) Thread.Sleep(50); }

    const string ClosedToNew = "L'hôte n'accepte plus de nouveau joueur dans cette aventure.";
    string Refusal(string id, Dictionary<string, object> hi)
    {
        if (id == _me.Id) return "Vous utilisez la même identité que l'hôte. Créez ou importez la vôtre (page Mon profil).";
        var known = Adventure.Known(id);
        if (known?.Blocked == true) return "L'hôte a bloqué l'accès à cette aventure.";
        if (known == null && Adventure.Closed) return ClosedToNew;
        if (hi.Num("protocole") != _build.Protocol || (_build.ModId != "" && hi.Str("contenu") != "" ? hi.Str("contenu") != _build.ModId : hi.Str("mod") != _build.Mod)) return $"Vos versions sont différentes : l'hôte a la {_build.Mod}, vous avez la {(hi.Str("mod") == "" ? "?" : hi.Str("mod"))}. Mettez les deux lanceurs à jour.";
        lock (_members) if (!_members.ContainsKey(id) && _members.Count + 1 >= Adventure.MaxPlayers) return $"La partie est pleine ({Adventure.MaxPlayers} joueurs).";
        return null;
    }

    void Handle(Link link, Member me, string id, Msg m)
    {
        switch (m.Kind)
        {
            case "etat":
                {
                    var p = Adventure.Known(id);
                    bool same = m.Head.Str("epoque") == Adventure.Epoch, has = m.Head.Flag("sauvegarde");
                    bool last = has && same && m.Head.Str("session") != "" && m.Head.Str("session") == p.Session;
                    // Première venue : un personnage tiré du monde de l'hôte, sauf si le joueur a déjà commencé le sien.
                    if (p.Rev == 0 && !last && !m.Head.Flag("jeu") && NewGuest.From(Adventure.World) is { } start) Adventure.Commit(id, start, 0, "", null);
                    if (has && p.Rev > 0 && m.Head.Str("empreinte") == p.Hash) Reply(link, id, "garde", null, p.Rev);
                    // Sa copie part exactement de la nôtre et vient de sa dernière session : ce qu'il n'avait pas pu envoyer.
                    else if (last && (m.Head.Num("version") == p.Rev || p.Rev > 0 && m.Head.Str("envoyee") == p.Hash)) Reply(link, id, "envoie", null, p.Rev);
                    else if (p.Rev > 0) Reply(link, id, "prends", Adventure.Load(id).Delta(null), p.Rev);
                    else Reply(link, id, "vide", null, 0);
                    break;
                }
            case "pret":
                lock (_members) me.State = Snip(m.Head.Str("etat"));
                Tell();
                break;
            case "depose":
                try
                {
                    var s = Snapshot.Apply(m.Head.Flag("entier") ? null : Adventure.Load(id), m.Blob);
                    long rev = Adventure.Commit(id, s, m.Head.Num("version"), _session, m.Head.Str("empreinte"));
                    link.Send(Msg.Pack("recu", null, ("version", rev), ("empreinte", m.Head.Str("empreinte"))));
                }
                catch (Exception e) when (e is FormatException || e is UserError || e is IOException || e is UnauthorizedAccessException)
                {
                    Log.Write("sauvegarde d'un invité refusée : " + e.Message);
                    link.Send(Msg.Pack("refuse", null, ("raison", e.Message), ("empreinte", m.Head.Str("empreinte"))));
                }
                break;
        }
    }

    static string Snip(string s) => new(s.Where(c => !char.IsControl(c)).Take(40).ToArray());

    void Reply(Link link, string id, string what, byte[] blob, long rev)
    {
        var p = Adventure.Known(id);
        if (what != "envoie") { p.Session = _session; Adventure.Save(); }
        link.Send(Msg.Pack(what, blob, ("version", rev), ("epoque", Adventure.Epoch), ("session", _session), ("empreinte", p.Hash)));
    }

    // ---- Droits de l'hôte ----

    public void Kick(string id, bool block)
    {
        if (block) Adventure.SetBlocked(id, true);
        Link l;
        lock (_members) l = _members.TryGetValue(id, out var m) ? m.Link : null;
        l?.Close(block ? "L'hôte a bloqué l'accès à cette aventure." : "L'hôte vous a retiré de la partie.");
    }

    public void Dispose()
    {
        if (_stop) return;
        _stop = true;
        List<Member> all;
        lock (_members) all = _members.Values.ToList();
        foreach (var m in all) m.Link?.Close("L'hôte a fermé la partie.");
        Thread.Sleep(100);
        _net.Dispose();
        foreach (var m in all) m.Game.Dispose();
        try { if (Snapshot.Signature(Adventure.World) != _backupSign) Adventure.Backup("auto-fin"); }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { Log.Write("copie de fin non faite : " + e.Message); }
        if (Adventure.LiveId == Adventure.Id) Adventure.LiveId = "";
    }
}

/// <summary>
/// La partie rejointe. La sauvegarde de ce PC n'est qu'une copie de travail : la version officielle est chez l'hôte. Chaque
/// enregistrement du jeu lui est envoyé ; ce qu'il n'a pas confirmé est renvoyé à la connexion suivante, ou annulé proprement.
/// </summary>
public sealed class GuestSession : IDisposable
{
    readonly Identity _me; readonly string _name; readonly Build _build; readonly SessionInfo _to; readonly string _server;
    readonly CancellationTokenSource _end = new();
    Endpoint _net; Link _link;
    readonly GameSocket _game = new(0);
    public int GamePort => _game.Port;
    public string GameCode = "", AdventureId = "", Title = "", HostName = "";
    public List<Member> Members = new();
    public string State = "";
    public bool Synced, GameOpen, Lost;
    /// <summary>La partie est finie pour de bon (hôte parti, joueur retiré) : plus aucun nouvel essai.</summary>
    public bool Over { get; private set; }
    public Rules Rules = new();
    public int MaxPlayers;
    public event Action Changed;
    /// <summary>La même aventure répond avec une autre identité d'hôte : au joueur de décider.</summary>
    public Func<string, bool> ConfirmNewHost = _ => false;
    readonly object _gate = new();

    public string Root = Path.Combine(AppPaths.Data, "Invite");
    string Dir => Path.Combine(Root, AdventureId);
    public string SaveDir => Path.Combine(Dir, "save");
    string SyncFile => Path.Combine(Dir, "sync.ini");

    // État de la copie : la version de l'hôte dont elle part.
    string _epoch = "", _session = "", _hash = ""; long _rev; Snapshot _base;
    string _sent = "", _sign = ""; long _signAt, _sentAt; bool _full; int _refused;

    /// <summary>Essais : coupe tout d'un coup, comme une panne de courant ou un câble débranché.</summary>
    public void TestCut() { _end.Cancel(); _net.TestNoDirect = _net.TestNoServer = true; _game.Dispose(); }

    public GuestSession(Identity me, string name, Build build, SessionInfo to, string rendezvous) { _me = me; _name = name; _build = build; _to = to; _server = rendezvous; }

    void Say(string s) { State = s; Changed?.Invoke(); }

    /// <summary>Rend la main quand le personnage est prêt sur ce PC ; la liaison est ensuite gardée jusqu'à Dispose.</summary>
    public async Task OpenAsync(CancellationToken stop)
    {
        await ConnectAsync(stop).ConfigureAwait(false);
        var _ = Task.Run(KeepAsync);
    }

    async Task ConnectAsync(CancellationToken stop)
    {
        _net?.Dispose();
        _net = new Endpoint(0, _server);
        var link = await _net.ConnectAsync(_to, Say, stop).ConfigureAwait(false);
        try { await Task.Run(() => Welcome(link), stop).ConfigureAwait(false); }
        catch { link.Close("arrêt"); throw; }
        _link = link; _game.Link = link; link.Game = _game;
        Lost = false;
        Say("connecté");
    }

    static Msg Take(Link l, int ms)
    {
        try { if (l.Inbox.TryTake(out var b, ms)) return Msg.Read(b); }
        catch (InvalidOperationException) { }
        throw new UserError(l.Closed ? l.CloseReason : "L'hôte ne répond plus.");
    }

    void Welcome(Link link)
    {
        var hi = Take(link, 15000);
        byte[] pub = Convert.FromBase64String(hi.Head.Str("cle"));
        if (hi.Kind != "bonjour" || !Identity.Verify(pub, HostSession.Seal(link, "hote"), Convert.FromBase64String(hi.Head.Str("sceau")))) throw new UserError("L'identité de l'hôte n'est pas valide : connexion refusée.");
        var id = hi.Head.Str("aventure");
        if (!System.Text.RegularExpressions.Regex.IsMatch(id, "^[0-9a-f]{16}$") || AdventureId != "" && id != AdventureId) throw new UserError("Ce code ouvre maintenant une autre aventure.");
        AdventureId = id; Title = Adventure.CleanName(hi.Head.Str("titre")); HostName = LauncherSettings.CleanName(hi.Head.Str("nom"));
        LoadSync();
        var ini = IniFile.Load(SyncFile);
        var known = ini["hote"];
        if (!string.IsNullOrEmpty(known) && known != Identity.IdOf(pub) && !ConfirmNewHost(HostName)) throw new UserError("Connexion annulée : l'hôte de cette aventure n'est plus le même.");
        link.Send(Msg.Pack("bonjour", null, ("cle", Convert.ToBase64String(_me.Public)), ("sceau", Convert.ToBase64String(_me.Sign(HostSession.Seal(link, "invite")))), ("nom", _name), ("uid", _me.ModUid),
            ("lanceur", _build.Launcher), ("mod", _build.Mod), ("contenu", _build.ModId), ("protocole", _build.Protocol)));
        var mine = Snapshot.Read(SaveDir);
        bool dirty = mine.HasSave && mine.Hash != _hash;
        link.Send(Msg.Pack("etat", null, ("version", _rev), ("epoque", _epoch), ("session", _session), ("empreinte", mine.HasSave ? mine.Hash : ""), ("envoyee", _sent), ("sauvegarde", mine.HasSave), ("jeu", Synced && _doing == "en jeu")));
        for (;;)
        {
            var m = Take(link, 60000);
            if (m.Kind == "refus") throw new UserError(m.Head.Str("raison"));
            if (m.Kind == "salon") { Lobby(m); continue; }
            if (m.Kind is not ("garde" or "envoie" or "prends" or "vide")) continue;
            if (m.Kind == "prends")
            {
                if (GameInstall.GameRunning() && Synced) throw new UserError("L'hôte a restauré une version plus ancienne de votre personnage. Fermez le jeu, puis rejoignez de nouveau.");
                Say("réception de votre personnage");
                var s = Snapshot.Apply(null, m.Blob);
                if (s.Hash != m.Head.Str("empreinte")) throw new UserError("Le personnage reçu est incomplet. Réessayez.");
                Replace(s, dirty ? mine : null);
                _base = s;
            }
            else if (m.Kind == "vide" && mine.HasSave) { Replace(new Snapshot(), mine); _base = null; }
            else if (m.Kind == "garde") _base = mine;
            _rev = m.Head.Num("version"); _epoch = m.Head.Str("epoque"); _session = m.Head.Str("session");
            _hash = m.Kind is "garde" or "prends" ? m.Head.Str("empreinte") : _hash;
            _sent = ""; _sign = ""; _refused = 0; _retryAt = 0; _full = _unsaved = m.Kind == "envoie";
            ini = IniFile.Load(SyncFile);
            ini["hote"] = Identity.IdOf(pub);
            ini.Save(SyncFile);
            SaveSync();
            Synced = true;
            link.Send(Msg.Pack("pret", null, ("etat", _doing)));
            return;
        }
    }

    /// <summary>Échange le dossier entier ; une copie locale jamais confirmée par l'hôte est gardée à part, jamais jetée.</summary>
    void Replace(Snapshot s, Snapshot unsent)
    {
        if (unsent != null && unsent.HasSave)
        {
            var kept = Path.Combine(Dir, "non-confirmees", DateTime.Now.ToString("yyyy-MM-dd_HH-mm-ss-fff"));
            unsent.Write(kept);
            foreach (var d in Directory.GetDirectories(Path.GetDirectoryName(kept)).OrderByDescending(d => d, StringComparer.Ordinal).Skip(5)) Files.DeleteTree(d);
            Log.Write("copie locale plus ancienne ou annulée : gardée à part, la version de l'hôte la remplace");
        }
        string fresh = SaveDir + ".new", old = SaveDir + ".old";
        Files.DeleteTree(fresh); Files.DeleteTree(old);
        s.Write(fresh);
        if (Directory.Exists(SaveDir)) Directory.Move(SaveDir, old);
        Directory.Move(fresh, SaveDir);
        Files.DeleteTree(old);
    }

    void LoadSync()
    {
        if (!Directory.Exists(SaveDir) && Directory.Exists(SaveDir + ".old")) Directory.Move(SaveDir + ".old", SaveDir);
        var i = IniFile.Load(SyncFile);
        _epoch = i["epoque"] ?? ""; _session = i["session"] ?? ""; _hash = i["empreinte"] ?? "";
        _rev = long.TryParse(i["version"], out var r) ? r : 0;
        _sent = i["envoyee"] ?? "";
    }

    void SaveSync()
    {
        var i = IniFile.Load(SyncFile);
        i["aventure"] = Title; i["epoque"] = _epoch; i["session"] = _session; i["empreinte"] = _hash; i["version"] = _rev.ToString(); i["envoyee"] = _sent;
        i.Save(SyncFile);
    }

    void Lobby(Msg m)
    {
        GameOpen = m.Head.Flag("ouvert"); GameCode = m.Head.Str("code"); Rules = Rules.Unpack(m.Head.Str("regles")); MaxPlayers = (int)m.Head.Num("max");
        Members = m.Head.Arr("joueurs").OfType<Dictionary<string, object>>().Select(p => new Member { Id = p.Str("id"), Name = LauncherSettings.CleanName(p.Str("name")), State = p.Str("state"), Host = p.Flag("host"), Relayed = p.Flag("relay"), Rtt = (int)p.Num("rtt") }).ToList();
        Changed?.Invoke();
    }

    /// <summary>Reçoit le salon, surveille la sauvegarde du jeu, et rétablit la liaison si elle tombe.</summary>
    async Task KeepAsync()
    {
        while (!_end.IsCancellationRequested)
        {
            var l = _link;
            try
            {
                while (!l.Closed && !_end.IsCancellationRequested)
                {
                    if (l.Inbox.TryTake(out var b, 400)) Receive(Msg.Read(b));
                    Push(false);
                }
            }
            catch (Exception e) when (e is InvalidOperationException || e is IOException || e is FormatException || e is UnauthorizedAccessException) { if (!l.Closed) Log.Write("invité : " + e.Message); if (!(e is InvalidOperationException)) continue; }
            if (_end.IsCancellationRequested) return;
            _game.Link = null; Lost = true;
            if (l.CloseReason != "plus de réponse") { Over = true; Say(l.CloseReason); return; }   // (départ voulu : hôte fermé, retiré, remplacé)
            for (int wait = 1; !_end.IsCancellationRequested; wait = Math.Min(20, wait * 2))
            {
                Say("connexion perdue, nouvel essai…");
                try { await ConnectAsync(_end.Token).ConfigureAwait(false); break; }
                catch (UserError e) { Log.Write("reconnexion : " + e.Message); if (e.Message.StartsWith("L'hôte a", StringComparison.Ordinal)) { Over = true; Say(e.Message); return; } }
                catch (OperationCanceledException) { return; }
                catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is FormatException || e is InvalidOperationException || e is SocketException) { Log.Write("reconnexion : " + e.Message); }
                try { await Task.Delay(wait * 1000, _end.Token).ConfigureAwait(false); } catch (OperationCanceledException) { return; }
            }
        }
    }

    void Receive(Msg m)
    {
        if (m.Kind == "salon") Lobby(m);
        else if (m.Kind == "recu")
            lock (_gate)
            {
                if (m.Head.Str("empreinte") != _sent) return;
                _hash = _sent; _rev = m.Head.Num("version"); _base = _sending; _sent = ""; _full = false; _refused = 0; _unsaved = false;
                SaveSync();
                Log.Write($"personnage enregistré chez l'hôte (version {_rev})");
            }
        else if (m.Kind == "refuse")
            lock (_gate)
            {
                Log.Write("l'hôte a refusé la sauvegarde : " + m.Head.Str("raison"));
                // Refaite de plus en plus rarement, sans jamais abandonner : un fichier occupé chez l'hôte ne dure pas.
                _sent = ""; _full = true; _sign = "";
                _retryAt = Endpoint.Now + Math.Min(30000, 2000 * ++_refused);
                if (_refused >= 3) Say("Sauvegarde pas encore acceptée par l'hôte : " + m.Head.Str("raison"));
            }
    }

    Snapshot _sending; bool _unsaved; long _retryAt;
    public bool Pending { get { lock (_gate) return _unsaved || _sent != "" || _sign != Snapshot.Signature(SaveDir); } }

    /// <summary>Après chaque enregistrement du jeu, une fois les fichiers stables, envoie ce qui a changé.</summary>
    void Push(bool now)
    {
        lock (_gate)
        {
            if (_sent != "")   // (une seule à la fois ; sans réponse, une nouvelle liaison dira ce que l'hôte a vraiment reçu)
            {
                if (Endpoint.Now - _sentAt > 60000) { _sentAt = Endpoint.Now; _link.Close("plus de réponse"); }
                return;
            }
            if (Endpoint.Now < _retryAt) return;
            var sign = Snapshot.Signature(SaveDir);
            if (sign == _sign) return;
            if (sign != _last) { _last = sign; _signAt = Endpoint.Now; if (!now) return; }
            if (!now && Endpoint.Now - _signAt < 1500) return;
            var s = Snapshot.Read(SaveDir);
            _sign = sign;
            if (!s.HasSave || s.Hash == _hash) { _unsaved = false; return; }
            _unsaved = true; _sending = s; _sent = s.Hash; _sentAt = Endpoint.Now;
            SaveSync();
            _link.Send(Msg.Pack("depose", s.Delta(_full ? null : _base), ("version", _rev), ("empreinte", _sent), ("entier", _full || _base == null)));
        }
    }
    string _last = "";

    string _doing = "prêt";
    public void Tell(string state) { _doing = state; _link?.Send(Msg.Pack("pret", null, ("etat", state))); }

    /// <summary>À la fermeture du jeu : attend que l'hôte confirme la dernière sauvegarde. Faux : elle sera renvoyée la prochaine fois.</summary>
    public async Task<bool> FlushAsync(int ms)
    {
        var t = Stopwatch.StartNew();
        await Task.Delay(500).ConfigureAwait(false);
        while (t.ElapsedMilliseconds < ms) { if (!Lost && !Pending) return true; if (Over) return !Pending; await Task.Delay(200).ConfigureAwait(false); }
        return false;
    }

    public void Dispose()
    {
        if (_end.IsCancellationRequested) return;
        _end.Cancel();
        _link?.Close("a quitté la partie");
        Thread.Sleep(50);
        _net?.Dispose();
        _game.Dispose();
    }
}
