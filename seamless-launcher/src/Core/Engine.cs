using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Threading;
using System.Threading.Tasks;

namespace SeamlessLauncher;

/// <summary>Les actions du lanceur, sans interface : la fenêtre et les commandes d'essai passent toutes par ici.</summary>
public sealed class Engine
{
    public readonly LauncherSettings Settings;
    public string TestFeed;                      // (--feed, essais)
    public ReleaseInfo Latest;                   // dernière version publiée, signature vérifiée
    public GameInstall Game => string.IsNullOrEmpty(Settings.GameDir) ? null : new GameInstall(Settings.GameDir);
    readonly ISessionDirectory _directory = new DirectDirectory();

    public Engine(LauncherSettings s) => Settings = s;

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

    public bool UpdateAvailable => IsNewer(Newest, Installed);
    public static bool IsNewer(string candidate, string installed)
        => candidate != "" && SemVer.Parse(installed) is { } have && SemVer.Parse(candidate).CompareTo(have) > 0;

    public async Task CheckAsync(CancellationToken stop)
    {
        using var u = new Updater(TestFeed);
        Latest = await u.LatestAsync(Settings.Channel, stop).ConfigureAwait(false);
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

    /// <summary>Installe ou met à jour. Le profil co-op est copié avant tout remplacement.</summary>
    public async Task InstallAsync(Action<int, string> progress, CancellationToken stop)
    {
        var game = NeedGame();
        if (GameInstall.GameRunning()) throw new UserError("Le jeu est ouvert. Fermez-le avant d'installer ou de mettre à jour.");
        var (info, zip) = await BestSourceAsync((p, t) => progress(p / 2, t), stop).ConfigureAwait(false);
        await Task.Run(() => InstallFrom(game, info, zip, (p, t) => progress(50 + p / 2, t), stop)).ConfigureAwait(false);
        await UpdateLauncherAsync(info, progress, stop).ConfigureAwait(false);
        try { Files.DeleteTree(Path.Combine(AppPaths.Data, "downloads")); } catch (IOException) { }
    }

    void InstallFrom(GameInstall game, ReleaseInfo info, string zip, Action<int, string> progress, CancellationToken stop)
    {
        var before = Installed;
        if (before != "") Backups.Create(game, "avant-" + info.Version);
        Installer.Install(game, zip, info, progress, stop);
        if (before != "" && before != info.Version) Settings.PreviousVersion = before;
        Settings.InstalledVersion = info.Version;
        Settings.Save();
        VersionStore.Keep(info, zip, new[] { Settings.PreviousVersion });
    }

    /// <summary>Vrai si le lanceur vient d'être remplacé et devrait être relancé.</summary>
    public bool LauncherReplaced { get; private set; }

    async Task UpdateLauncherAsync(ReleaseInfo info, Action<int, string> progress, CancellationToken stop)
    {
        if (info.Launcher == null || info.BaseUrl == "" || SemVer.Parse(info.Version).CompareTo(SemVer.Parse(Program.Version)) <= 0) return;
        using var u = new Updater(TestFeed);
        var fresh = await u.DownloadAsync(info, info.Launcher, Path.Combine(AppPaths.Data, "downloads"), progress, stop).ConfigureAwait(false);
        try { SelfUpdate.Apply(fresh, AppPaths.Exe); LauncherReplaced = true; }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException)
        {
            Log.Write("lanceur non remplacé : " + e.Message);
            throw new UserError("Le mod est à jour, mais Windows refuse de remplacer le lanceur dans son dossier. Téléchargez-le à la main ou déplacez-le dans un dossier à vous.", e);
        }
    }

    public Task<List<string>> VerifyAsync(Action<int, string> progress, CancellationToken stop) => Task.Run(() => Installer.Verify(NeedGame(), progress, stop));

    /// <summary>Remet les fichiers d'origine de la version installée, sans réseau si elle a été gardée.</summary>
    public async Task RepairAsync(Action<int, string> progress, CancellationToken stop)
    {
        var game = NeedGame();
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

    public bool CanRollback => Settings.PreviousVersion != "" && Settings.PreviousVersion != Installed && VersionStore.Get(Settings.PreviousVersion) != null;

    public async Task RollbackAsync(Action<int, string> progress, CancellationToken stop)
    {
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

    public void History(TimeSpan duration, int code)
    {
        if (!Settings.KeepHistory) return;
        var role = Settings.Role switch { Role.Host => "hôte", Role.Join => "invité", _ => "seul" };
        File.AppendAllText(Path.Combine(AppPaths.Data, "sessions.txt"), $"{DateTime.Now:yyyy-MM-dd HH:mm}  {role,-7} {duration:hh\\:mm\\:ss}  {(code == 0 ? "fermé normalement" : "code " + code)}\r\n", Files.Utf8);
    }
}
