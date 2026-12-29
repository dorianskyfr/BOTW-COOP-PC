using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

/// <summary>
/// Une partie en cours, hébergée ou rejointe : le salon, la liaison et le jeu. Le réseau du jeu passe par le lanceur, qui doit
/// donc rester ouvert (réduit s'il le faut) tant que l'on joue.
/// </summary>
public sealed class PlaySession : IDisposable
{
    readonly Engine _e;
    public readonly HostSession Host;
    public readonly GuestSession Guest;
    public bool Hosting => Host != null;
    public Process Game { get; private set; }
    public DateTime Began { get; private set; }
    /// <summary>Le jeu vient de se fermer : durée, code, et (invité) vrai si l'hôte a bien tout reçu.</summary>
    public event Action<TimeSpan, int, bool> Ended;
    public event Action Changed;
    bool _over;

    internal PlaySession(Engine e, HostSession h, GuestSession g)
    {
        _e = e; Host = h; Guest = g;
        if (h != null) h.Changed += () => Changed?.Invoke();
        else
        {
            bool told = false;
            g.Changed += () =>
            {
                if (g.Over && !told) { told = true; e.Reports.Request("lost"); }   // (déconnexion définitive)
                Changed?.Invoke();
            };
        }
    }

    public string Title => Hosting ? Host.Adventure.Name : Guest.Title;
    public List<Member> Members => Hosting ? Host.Members() : Guest.Members;
    /// <summary>Un invité ne lance son jeu qu'une fois celui de l'hôte ouvert : sinon il n'aurait rien à rejoindre.</summary>
    public bool CanLaunch => Game == null && !_over && (Hosting || Guest.Synced && Guest.GameOpen && !Guest.Lost);

    public async Task LaunchAsync(Action<int, string> progress, CancellationToken stop)
    {
        if (Game != null) throw new UserError(GameInstall.AlreadyOpen);
        GameInstall.RequireClosed();  // (avant d'écrire quoi que ce soit : un jeu resté ouvert tient ses fichiers)
        if (!Hosting && !Guest.Synced) throw new UserError("Votre personnage n'est pas encore arrivé.");
        // Ces deux règles passent par le fichier du jeu de l'hôte, qui les annonce lui-même aux autres jeux.
        if (Hosting)
        {
            var ini = new GameSettings(_e.Settings);
            foreach (var (key, on) in new[] { ("coop_shared_story", Host.Rules.Scenes), ("coop_player_damage", Host.Rules.PlayerDamage) }) ini.Set(GameOption.All.First(o => o.Key == key), on ? "1" : "0");
        }
        var game = await _e.ReadyAsync(progress, stop).ConfigureAwait(false);
        if (_over) throw new OperationCanceledException();   // (partie quittée pendant la préparation)
        var env = Hosting
            ? GameRunner.SessionEnvironment(game, _e.Settings, Host.Rules, Host.Adventure.World, true, Host.GamePort, Host.GameCode, Host.Adventure.MaxPlayers)
            : GameRunner.SessionEnvironment(game, _e.Settings, Guest.Rules, Guest.SaveDir, false, Guest.GamePort, Guest.GameCode, 0);
        // (essais à deux jeux sur un PC : port de pilotage et traces, jamais avec la fenêtre normale)
        if (GameInstall.IgnoreRunning)
            foreach (var kv in (Environment.GetEnvironmentVariable("SEAMLESS_TEST_ENV") ?? "").Split(';').Select(x => x.Split('=')).Where(x => x.Length == 2)) env[kv[0]] = kv[1];
        if ((Hosting ? Host.Rules : Guest.Rules).Expert == true && !game.HasDlc)
            throw new UserError("Cette aventure est en mode Expert : il faut les deux DLC dans votre jeu préparé.");
        _e.WriteModIdentity(game);
        if (game.ModsActive) Log.Write("des mods sont actifs dans le jeu préparé");
        Began = DateTime.UtcNow;
        var p = GameRunner.Start(game, env);
        Game = p;
        Log.Write("jeu lancé (" + (Hosting ? "hôte" : "invité") + ")");
        if (!Hosting) Guest.Tell("en jeu");
        Changed?.Invoke();
        var _ = Task.Run(() => WatchAsync(p));
    }

    async Task WatchAsync(Process p)
    {
        await Task.Run(() => p.WaitForExit()).ConfigureAwait(false);
        int code = 0;
        try { code = p.ExitCode; } catch (InvalidOperationException) { }
        var t = DateTime.UtcNow - Began;
        bool safe = true;
        try
        {
            if (Hosting) Host.Adventure.PlayedNow(t);
            else { Guest.Tell("enregistre son personnage"); safe = await Guest.FlushAsync(20000).ConfigureAwait(false); Guest.Tell("prêt"); }
            _e.History(t, code, Hosting);
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { Log.Write("fin de partie : " + e.Message); }
        Log.Write($"jeu fermé (code {code}, {(int)t.TotalMinutes} min{(safe ? "" : ", dernière sauvegarde pas encore confirmée par l'hôte")})");
        Game = null;
        _e.Reports.Request("quit", code);   // (en arrière-plan ; un code non nul signale un plantage)
        Changed?.Invoke();
        Ended?.Invoke(t, code, safe);
    }

    public void Dispose()
    {
        if (_over) return;
        _over = true;
        Host?.Dispose();
        Guest?.Dispose();
    }
}

public sealed partial class Engine
{
    Identity _me;
    /// <summary>L'identité du joueur. Celle que le mod avait déjà créée sur ce PC est reprise.</summary>
    public Identity Me => _me ??= Identity.Load(() => Game == null ? null : ModIdentity(Game));

    static string ModIdentityFile(GameInstall g) => Path.Combine(g.PlayDir, "seamless", "identity.txt");
    static string ModIdentity(GameInstall g)
    {
        var f = ModIdentityFile(g);
        return File.Exists(f) ? File.ReadLines(f).Where(l => l.StartsWith("uid=", StringComparison.Ordinal)).Select(l => l.Substring(4).Trim()).FirstOrDefault() : null;
    }

    /// <summary>Le jeu porte la même identité que le lanceur, y compris après un changement de PC.</summary>
    internal void WriteModIdentity(GameInstall g)
    {
        if (ModIdentity(g) == Me.ModUid) return;
        Directory.CreateDirectory(Path.GetDirectoryName(ModIdentityFile(g)));
        Files.WriteAtomic(ModIdentityFile(g), "# BOTW Seamless Coop: this installation's player id. Written by the launcher.\nuid=" + Me.ModUid + "\n");
    }

    public void UseIdentity(Identity i)
    {
        if (Session != null) throw new UserError("Quittez la partie avant de changer d'identité.");
        i.Save();
        _me = i;
    }

    /// <summary>Le serveur de rendez-vous annoncé par le dernier manifeste signé vu ; vide : seules les adresses directes servent.</summary>
    public string Rendezvous
    {
        get
        {
            var forced = Environment.GetEnvironmentVariable("SEAMLESS_RENDEZVOUS");
            if (forced != null) return forced == "0" ? "" : forced;
            if (!string.IsNullOrEmpty(Latest?.Rendezvous)) return Latest.Rendezvous;
            string kept = Settings.Rendezvous;
            if (kept != "") return kept;
            try { return VersionStore.Bundled()?.Info.Rendezvous ?? ""; }
            catch (Exception e) when (e is IOException || e is FormatException || e is UserError) { return ""; }
        }
    }

    public Build MyBuild => new() { Launcher = Program.Version, Mod = Installed, ModId = ModId, Protocol = Protocol };

    /// <summary>Empreinte du contenu du mod : deux joueurs sont compatibles si elle est la même, quel que soit le numéro du lanceur.</summary>
    public string ModId
    {
        get
        {
            var f = Game == null ? null : Path.Combine(Game.ModDir, "manifest.json");
            return f != null && File.Exists(f) ? Files.Sha256(f).Substring(0, 16) : "";
        }
    }

    public PlaySession Session { get; private set; }

    GameInstall NeedMod()
    {
        var game = NeedGame();
        if (!game.ModInstalled || Installed == "") throw new UserError("Le mod n'est pas installé.");
        var bad = game.Incompatibility(game.InstalledAccepted());
        if (bad != null) throw new UserError(bad);
        return game;
    }

    public async Task<GameInstall> ReadyAsync(Action<int, string> progress, CancellationToken stop)
    {
        var game = NeedMod();
        await GameRunner.PrepareAsync(game, progress, stop).ConfigureAwait(false);
        new GameSettings(Settings).Flush();
        return game;
    }

    string Name() => LauncherSettings.CleanName(Settings.Nickname) is { Length: > 0 } n ? n : throw new UserError("Choisissez d'abord votre pseudo (page Mon profil).");

    /// <summary>Où le jeu lit si la liaison est directe ou relayée (journal de diagnostic).</summary>
    void TellGamePath() => Endpoint.PathFile = Game == null ? "" : System.IO.Path.Combine(Game.PlayDir, "diag", "link.txt");

    public PlaySession HostAdventure(Adventure a)
    {
        if (Session != null) throw new UserError("Une partie est déjà ouverte : quittez-la d'abord.");
        GameInstall.RequireClosed();
        NeedMod();
        var name = Name();
        // Le port habituel aide les box déjà réglées ; pris par un autre programme, n'importe quel port convient.
        int port = Net.UdpPortFree(Settings.Port) ? Settings.Port : 0;
        TellGamePath();
        var h = new HostSession(a, Me, name, MyBuild, port, Rendezvous) { Rules = a.Rules ??= Rules.Of(Settings) };
        a.LearnDifficulty();
        a.Save();
        Settings.LastAdventure = a.Id;
        Settings.Save();
        return Session = new PlaySession(this, h, null);
    }

    public async Task<PlaySession> JoinAsync(string code, string password, Func<string, bool> confirmNewHost, Action<string> say, CancellationToken stop)
    {
        if (Session != null) throw new UserError("Une partie est déjà ouverte : quittez-la d'abord.");
        GameInstall.RequireClosed();  // (rejoindre écrit la sauvegarde de l'invité, que le jeu ouvert utilise)
        NeedMod();
        var to = SessionCodes.Parse(code);
        if (to == null)
        {
            if (!SessionCode.LooksLike((code ?? "").Trim())) throw new UserError("Ce code n'est pas complet. Il ressemble à « ABC234-DEFGH-JKLMN » : copiez-le en entier.");
            to = SessionCode.Decode(code.Trim());
            to.Secret = to.Password;
        }
        to.Password = password ?? "";
        if (to.Lookup != "" && Rendezvous == "") throw new UserError("Ce code court demande le serveur de rendez-vous, que ce lanceur ne connaît pas encore. Connectez-vous à internet et cherchez les mises à jour, ou demandez le code long à l'hôte.");
        TellGamePath();
        var g = new GuestSession(Me, Name(), MyBuild, to, Rendezvous) { ConfirmNewHost = confirmNewHost };
        void Say() => say(g.State);
        g.Changed += Say;
        try { await g.OpenAsync(stop).ConfigureAwait(false); }
        catch { g.Dispose(); throw; }
        finally { g.Changed -= Say; }
        Settings.LastCode = code.Trim();
        Settings.Save();
        return Session = new PlaySession(this, null, g);
    }

    /// <summary>Le serveur de rendez-vous répond-il d'ici ? Une phrase pour le diagnostic.</summary>
    public async Task<(string Level, string Text)> TestRendezvousAsync(CancellationToken stop)
    {
        if (Rendezvous == "") return ("warn", "Aucun serveur de rendez-vous connu : cherchez les mises à jour une fois.");
        if (Session?.Host is { } h) return h.ServerAnswers ? ("good", "Le serveur de rendez-vous répond.") : ("bad", "Le serveur de rendez-vous ne répond pas.");
        using var e = new Endpoint(0, Rendezvous);
        e.Listen(SessionCodes.NewSecret(), "", "", Crypto.Random(16));
        for (int i = 0; i < 50 && !e.ServerAnswers; i++) await Task.Delay(100, stop).ConfigureAwait(false);
        return e.ServerAnswers ? ("good", "Le serveur de rendez-vous répond" + (e.RelayOffered ? " et propose son relais." : ", sans relais pour le moment."))
            : ("bad", "Le serveur de rendez-vous ne répond pas : une box ou un antivirus bloque peut-être l'UDP sortant. Un code long reste possible en réseau local.");
    }

    public void LeaveSession()
    {
        var s = Session;
        Session = null;
        s?.Dispose();
        if (s != null && Endpoint.PathFile != "") { try { System.IO.File.Delete(Endpoint.PathFile); } catch (Exception e) when (e is System.IO.IOException || e is UnauthorizedAccessException) { } Endpoint.PathFile = ""; }
        if (s != null) Reports.Request("leave");
    }

    /// <summary>Les parties co-op des versions précédentes du lanceur, à importer en aventures. Elles ne sont que lues.</summary>
    public List<(string Dir, SaveSummary Save)> OldSaves()
    {
        var o = new List<(string, SaveSummary)>();
        if (Game == null) return o;
        foreach (var d in new[] { Game.SaveDir, Game.LegacySave, Path.Combine(Game.Dir, "save") })
            try { if (Directory.Exists(d) && SaveSummary.Latest(d) is { } s) o.Add((d, s)); }
            catch (Exception e) when (e is IOException || e is FormatException || e is UnauthorizedAccessException) { Log.Write("sauvegarde illisible : " + e.Message); }
        return o;
    }
}
