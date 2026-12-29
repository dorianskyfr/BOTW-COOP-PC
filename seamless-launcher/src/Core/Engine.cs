using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

/// <summary>Les actions du lanceur, sans interface : la fenêtre et les commandes d'essai passent toutes par ici.</summary>
public sealed partial class Engine
{
    public readonly LauncherSettings Settings;
    public string TestFeed;                      // (--feed, essais)
    public ReleaseInfo Latest;                   // dernière version publiée, signature vérifiée
    public GameInstall Game => string.IsNullOrEmpty(Settings.GameDir) ? null : new GameInstall(Settings.GameDir);
    readonly ISessionDirectory _directory = new DirectDirectory();

    public readonly ReportCenter Reports;

    public Engine(LauncherSettings s)
    {
        Settings = s;
        Reports = new ReportCenter(s, () => ReportsUrl, () => ReportsKey, () => Game?.PlayDir)
        {
            Names = KnownNames,
            Secrets = () => new[] { Session?.Guest?.GameCode, Session?.Host?.GameCode },
        };
    }

    /// <summary>L'adresse des rapports : variable d'environnement, sinon launcher.ini, sinon le manifeste signé. Vide : rien n'est envoyé.</summary>
    public string ReportsUrl
    {
        get
        {
            var forced = Environment.GetEnvironmentVariable("SEAMLESS_REPORTS_URL");
            if (forced != null) return ReportCenter.CleanUrl(forced);
            if (Settings.ReportUrl != "") return ReportCenter.CleanUrl(Settings.ReportUrl);
            if (Latest != null) return Latest.Reports;
            return ReportCenter.CleanUrl(Settings.ManifestReports);
        }
    }

    string ReportsKey => ReportCenter.CleanKey(Environment.GetEnvironmentVariable("SEAMLESS_REPORTS_KEY") is { } k ? k
        : Settings.ReportKey != "" ? Settings.ReportKey : Latest != null ? Latest.ReportsKey : Settings.ManifestReportsKey);

    /// <summary>Les pseudos à masquer dans les journaux : joueurs de la partie et des aventures de ce PC.</summary>
    public IEnumerable<string> KnownNames()
    {
        var names = new List<string>();
        try
        {
            if (Session is { } now) names.AddRange(now.Members.Select(m => m.Name));
            // (lecture seule : Adventure.Open répare des fichiers, ce qui n'a rien à faire dans un fil d'arrière-plan)
            if (Directory.Exists(Adventure.Root))
                foreach (var dir in Directory.GetDirectories(Adventure.Root))
                {
                    var meta = Path.Combine(dir, "Metadata.json");
                    if (!File.Exists(meta)) continue;
                    try { names.AddRange((Json.Parse(File.ReadAllText(meta, Files.Utf8)) as Dictionary<string, object>).Arr("players").OfType<Dictionary<string, object>>().Select(p => p.Str("name"))); }
                    catch (FormatException) { }
                }
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is InvalidOperationException) { }
        return names;
    }

    /// <summary>Les journaux, nettoyés, dans une archive que le joueur transmet lui-même.</summary>
    public string ExportJournals(string zip, int days = JournalExport.Days)
        => JournalExport.Create(zip, Game, Scrub(), days);

    Scrubber Scrub() => Scrubber.For(Settings, KnownNames(), new[] { Session?.Guest?.GameCode, Session?.Host?.GameCode });

    public string CreateBugReport() => BugReport.Create(Game, Settings, Scrub());

    public GameInstall NeedGame()
    {
        var g = Game ?? throw new UserError("Indiquez d'abord le dossier de Savage Wind dans les paramètres.");
        var p = g.Problem();
        if (p != null) throw new UserError(p);
        return g;
    }

    public string Installed => Game == null ? "" : Installer.InstalledVersion(Game);

    /// <summary>La version la plus récente à portée : publiée, ou livrée dans le dossier du lanceur. Vide si aucune.</summary>
    public string Newest
    {
        get
        {
            string best = Latest?.Version ?? "", here = "";
            try { here = VersionStore.Bundled()?.Info.Version ?? ""; } catch (Exception e) when (e is IOException || e is FormatException || e is UserError) { }
            return here != "" && (best == "" || SemVer.Parse(here).CompareTo(SemVer.Parse(best)) > 0) ? here : best;
        }
    }

    /// <summary>Le mod à installer est plus récent. Une version dont seul le lanceur a changé ne compte pas.</summary>
    public bool UpdateAvailable => IsNewer(Newest, Installed) && !(Newest == Latest?.Version && Settings.InstalledModSha != "" && Latest.Mod.Sha256 == Settings.InstalledModSha);

    /// <summary>Le lanceur publié est plus récent, différent de celui-ci, et n'a pas déjà échoué sur ce PC.</summary>
    public bool LauncherUpdate => Latest?.Launcher != null && Latest.BaseUrl != "" && IsNewer(Latest.Version, Program.Version) && Latest.Version != Settings.Refused && Latest.Launcher.Sha256 != Files.Sha256(AppPaths.Exe);
    public static bool IsNewer(string candidate, string installed)
        => candidate != "" && SemVer.Parse(installed) is { } have && SemVer.Parse(candidate).CompareTo(have) > 0;

    public async Task CheckAsync(CancellationToken stop)
    {
        using var u = new Updater(TestFeed);
        try { Latest = await u.LatestAsync(Settings.Channel, stop).ConfigureAwait(false); }
        finally { NewsItem.Keep(u.List); }
        if (!string.IsNullOrEmpty(Latest?.Rendezvous) && Latest.Rendezvous != Settings.Rendezvous) { Settings.Rendezvous = Latest.Rendezvous; Settings.Save(); }
        if (Latest != null && (Latest.Reports != Settings.ManifestReports || Latest.ReportsKey != Settings.ManifestReportsKey))
        {
            Settings.ManifestReports = Latest.Reports; Settings.ManifestReportsKey = Latest.ReportsKey;
            Settings.Save();
        }
        Log.Write(Latest == null ? "aucune version publiée sur ce canal" : "dernière version publiée : " + Latest.Version);
    }

    /// <summary>La source la plus récente entre le paquet livré avec le lanceur et la version publiée.</summary>
    async Task<(ReleaseInfo Info, string Zip)> BestSourceAsync(Action<int, string> progress, CancellationToken stop)
    {
        var bundled = VersionStore.Bundled();
        bool online = Latest != null && (bundled == null || SemVer.Parse(Latest.Version).CompareTo(SemVer.Parse(bundled.Value.Info.Version)) > 0);
        if (!online)
            return bundled ?? throw new UserError("Aucune version du mod n'est disponible : rien n'est encore publié et ce lanceur a été copié sans son dossier « mod ». Reprenez l'archive complète.");
        using var u = new Updater(TestFeed);
        var zip = await u.DownloadAsync(Latest, Latest.Mod, Path.Combine(AppPaths.Data, "downloads"), progress, stop).ConfigureAwait(false);
        return (Latest, zip);
    }

    /// <summary>La version à installer demande un autre moteur que celui en place, et ce lanceur sait l'y amener.</summary>
    bool WantsEngine(ReleaseInfo info) => Game is { } g && info != null && g.GameLibId != "" && g.Incompatibility(info.GameLib) != null && info.GameLib.Any(SavageWind.GameLibs.Contains);
    public bool EngineUpgrade
    {
        get
        {
            try { return WantsEngine(Newest == Latest?.Version ? Latest : VersionStore.Bundled()?.Info); }
            catch (Exception e) when (e is IOException || e is FormatException || e is UserError) { return false; }
        }
    }

    /// <summary>
    /// Installe ou met à jour. Le profil co-op est copié avant tout remplacement. « engine » : le joueur a accepté la mise à
    /// niveau d'un Savage Wind que ce lanceur n'a pas installé.
    /// </summary>
    public async Task InstallAsync(Action<int, string> progress, CancellationToken stop, bool engine = false)
    {
        var game = NeedGame();
        if (GameInstall.GameRunning()) throw new UserError("Le jeu est ouvert. Fermez-le avant d'installer ou de mettre à jour.");
        if (Session != null) throw new UserError("Quittez la partie avant d'installer ou de mettre à jour.");
        var (info, zip) = await BestSourceAsync((p, t) => progress(p / 2, t), stop).ConfigureAwait(false);
        // (le paquet livré avec le lanceur date de son téléchargement : il ne remplace jamais un mod plus récent)
        if (IsNewer(Installed, info.Version)) throw new UserError($"Le mod installé ({Installed}) est plus récent que celui à portée ({info.Version}). Vérifiez votre connexion internet, puis recommencez.");
        // Le mod est déjà téléchargé et vérifié quand la partie longue commence.
        if (WantsEngine(info)) await new GameSetup(this, game.Dir).UpgradeAsync(engine, (p, t) => progress(50 + p * 45 / 100, t), stop).ConfigureAwait(false);
        await Task.Run(() => InstallFrom(game, info, zip, (p, t) => progress(50 + p / 2, t), stop)).ConfigureAwait(false);
        try { Files.DeleteTree(Path.Combine(AppPaths.Data, "downloads")); } catch (IOException) { }
    }

    void InstallFrom(GameInstall game, ReleaseInfo info, string zip, Action<int, string> progress, CancellationToken stop)
    {
        var before = Installed;
        if (before != "") Backups.Create(game, "avant-" + info.Version);
        Installer.Install(game, zip, info, progress, stop);
        if (before != "" && before != info.Version) Settings.PreviousVersion = before;
        Settings.InstalledModSha = info.Mod.Sha256;
        Settings.InstalledVersion = info.Version;
        Settings.Save();
        VersionStore.Keep(info, zip, new[] { Settings.PreviousVersion });
    }

    /// <summary>Télécharge et vérifie le nouveau lanceur, puis confie l'échange à l'assistant : fermer ensuite cette fenêtre.</summary>
    public async Task UpdateLauncherAsync(Action<int, string> progress, CancellationToken stop)
    {
        if (GameInstall.GameRunning()) throw new UserError("Le jeu est ouvert. Fermez-le avant de mettre à jour.");
        if (Session != null) throw new UserError("Quittez la partie avant de mettre à jour.");
        using var u = new Updater(TestFeed);
        var fresh = await u.DownloadAsync(Latest, Latest.Launcher, Path.Combine(AppPaths.Data, "downloads"), progress, stop).ConfigureAwait(false);
        SelfUpdate.Begin(fresh, Latest.Launcher, Program.Version, Latest.Version, AppPaths.Exe);
    }

    public Task<List<string>> VerifyAsync(Action<int, string> progress, CancellationToken stop) => Task.Run(() => Installer.Verify(NeedGame(), progress, stop));

    /// <summary>Remet les fichiers d'origine de la version installée, sans réseau si elle a été gardée.</summary>
    public async Task RepairAsync(Action<int, string> progress, CancellationToken stop)
    {
        var game = NeedGame();
        GameInstall.RequireClosed();
        var version = Installed != "" ? Installed : Settings.InstalledVersion;
        var kept = VersionStore.Get(version);
        if (kept == null)
        {
            var b = VersionStore.Bundled();
            if (b != null && (version == "" || b.Value.Info.Version == version)) kept = b;
        }
        if (kept == null) { await InstallAsync(progress, stop).ConfigureAwait(false); return; }
        await Task.Run(() => InstallFrom(game, kept.Value.Info, kept.Value.Zip, progress, stop)).ConfigureAwait(false);
    }

    /// <summary>Une version précédente faite pour un autre moteur n'est pas proposée : elle ne démarrerait pas.</summary>
    public bool CanRollback => Settings.PreviousVersion != "" && Settings.PreviousVersion != Installed && VersionStore.Get(Settings.PreviousVersion) is { } old && Game?.Incompatibility(old.Info.GameLib) == null;

    public async Task RollbackAsync(Action<int, string> progress, CancellationToken stop)
    {
        GameInstall.RequireClosed();
        var old = VersionStore.Get(Settings.PreviousVersion) ?? throw new UserError("Aucune version précédente n'est gardée sur ce PC.");
        await Task.Run(() => InstallFrom(NeedGame(), old.Info, old.Zip, progress, stop)).ConfigureAwait(false);
    }

    /// <summary>Comprend l'adresse ou le code, puis garde l'adresse qui répond. Answered = faux : l'hôte n'a pas répondu.</summary>
    public async Task<(SessionInfo Session, ProbeResult Probe)> FindHostAsync(CancellationToken stop)
    {
        if (string.IsNullOrWhiteSpace(Settings.JoinAddress)) throw new UserError("Indiquez l'adresse de l'hôte ou son code de session.");
        var s = await _directory.ResolveAsync(Settings.JoinAddress, 47000, stop).ConfigureAwait(false);
        var p = await Net.ProbeAsync(s, stop).ConfigureAwait(false);
        if (p.Answered) s.Addresses = new List<System.Net.IPAddress> { p.Address };
        return (s, p);
    }

    /// <summary>Protocole du mod installé, lu dans son manifeste.</summary>
    public int Protocol
    {
        get
        {
            var f = Game == null ? null : Path.Combine(Game.ModDir, "manifest.json");
            return f != null && File.Exists(f) ? (int)(Json.Parse(File.ReadAllText(f)) as Dictionary<string, object>).Num("protocol") : 0;
        }
    }

    /// <summary>null si la partie est rejoignable, sinon la raison (versions différentes, partie pleine).</summary>
    public string WhyNotJoin(ProbeResult p)
    {
        int mine = Protocol;
        if (!p.Answered) return null;
        if (mine != 0 && p.Protocol != mine) return $"L'hôte a une autre version du mod (protocole {p.Protocol}, le vôtre est {mine}). Les deux joueurs doivent installer la même version.";
        return p.Players >= p.Max ? $"La partie est pleine ({p.Players} joueurs sur {p.Max})." : null;
    }

    /// <summary>Prépare puis lance. session : la partie à rejoindre (rôle Join).</summary>
    public async Task<Process> PlayAsync(SessionInfo session, Action<int, string> progress, CancellationToken stop, Func<bool> importLegacy = null)
    {
        var game = NeedGame();
        if (!game.ModInstalled) throw new UserError("Le mod n'est pas installé.");
        var bad = game.Incompatibility(game.InstalledAccepted());
        if (bad != null) throw new UserError(bad);
        if (Settings.Role == Role.Host && !Net.UdpPortFree(Settings.Port))
            throw new UserError($"Le port UDP {Settings.Port} est déjà utilisé par un autre programme. Choisissez-en un autre dans « Multijoueur ».");
        bool first = !Directory.Exists(game.SaveDir);
        await GameRunner.PrepareAsync(game, progress, stop).ConfigureAwait(false);
        if (first && Directory.Exists(game.LegacySave) && importLegacy != null && importLegacy()) Backups.Import(game, game.LegacySave);
        new GameSettings(Settings).Flush();
        var p = GameRunner.Start(game, GameRunner.BuildEnvironment(game, Settings, session));
        Log.Write("jeu lancé (" + Settings.Role switch { Role.Host => "hôte", Role.Join => "invité", _ => "hors session" } + ")");
        return p;
    }

    public void History(TimeSpan duration, int code, bool host)
    {
        if (!Settings.KeepHistory) return;
        var role = host ? "hôte" : "invité";
        File.AppendAllText(Path.Combine(AppPaths.Data, "sessions.txt"), $"{DateTime.Now:yyyy-MM-dd HH:mm}  {role,-7} {duration:hh\\:mm\\:ss}  {(code == 0 ? "fermé normalement" : "code " + code)}\r\n", Files.Utf8);
    }
}
