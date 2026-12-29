using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Security.Cryptography;
using System.Text;

namespace SeamlessLauncher;

public enum Role { Host, Join, Solo }

/// <summary>Choix du joueur, dans launcher.ini. Le mot de passe est chiffré pour la session Windows (DPAPI).</summary>
public sealed class LauncherSettings
{
    public string GameDir = "";
    public Role Role = Role.Host;
    public string Nickname = "";
    public string JoinAddress = "";
    public string Password = "";
    public int Port = 47000;
    public int MaxPlayers = 8;
    public bool SharedLoot;
    public bool FightInvites = true;
    public bool BloodMoon = true;
    public bool StoryVoices = true;
    public string Channel = "beta";              // stable, beta ou dev
    public string Rendezvous = "";               // adresse vue dans le dernier manifeste signé
    public string LastAdventure = "", LastCode = "";
    public string Postponed = "", Refused = "", NewsSeen = "";  // versions remises à plus tard, ou qui n'ont pas démarré ici
    public bool CheckUpdates = true;
    public bool MinimizeOnPlay = true, AutoLaunch = true;
    public bool KeepHistory;
    public string Language = "auto";             // langue du lanceur : auto, fr ou en
    public string ReportConsent = "";            // « » pas encore demandé, yes ou no
    public string ReportConsentFor = "", ReportSince = "";   // adresse acceptée, et depuis quand (secondes Unix)
    public string ReportUrl = "", ReportKey = "";            // réglages à la main ; vides : ceux du manifeste
    public string ManifestReports = "", ManifestReportsKey = "";
    public int ReportInterval;                   // minutes entre deux envois pendant une partie ; 0 : à la fin seulement
    public string InstalledVersion = "";
    public string PreviousVersion = "", InstalledModSha = "";

    /// <summary>Réglages du jeu choisis avant que son fichier n'existe.</summary>
    public readonly Dictionary<string, string> PendingGame = new();

    public static LauncherSettings Load()
    {
        var s = new LauncherSettings();
        var ini = IniFile.Load(AppPaths.SettingsFile);
        string T(string k, string d) => ini[k] ?? d;
        bool B(string k, bool d) => ini[k] == null ? d : ini[k] == "1";
        int N(string k, int d, int min, int max) => int.TryParse(ini[k], out var v) && v >= min && v <= max ? v : d;
        s.GameDir = T("game_dir", "");
        s.Role = T("role", "host") switch { "join" => Role.Join, "solo" => Role.Solo, _ => Role.Host };
        s.Nickname = T("nickname", "");
        s.JoinAddress = T("join_address", "");
        s.Password = Unprotect(T("password", ""));
        s.Port = N("port", 47000, 1024, 65535);
        s.MaxPlayers = N("max_players", 8, 2, 8);
        s.SharedLoot = B("shared_loot", false);
        s.FightInvites = B("fight_invites", true);
        s.BloodMoon = B("blood_moon", true);
        s.StoryVoices = B("story_voices", true);
        // (« channel » était l'ancien réglage : « stable » y était écrit d'office, sans choix du joueur)
        s.Channel = T("update_channel", "beta") switch { "stable" => "stable", "dev" => "dev", _ => "beta" };
        s.Rendezvous = T("rendezvous", "");
        s.LastAdventure = T("last_adventure", ""); s.LastCode = Unprotect(T("last_code", ""));
        s.Postponed = T("postponed", ""); s.Refused = T("refused", ""); s.NewsSeen = T("news_seen", "");
        s.CheckUpdates = B("check_updates", true);
        s.MinimizeOnPlay = B("minimize_on_play", true);
        s.KeepHistory = B("keep_history", false);
        s.AutoLaunch = B("auto_launch", true);
        s.Language = T("language", "auto") switch { "fr" => "fr", "en" => "en", _ => "auto" };
        s.ReportConsent = T("report_consent", "") switch { "yes" => "yes", "no" => "no", _ => "" };
        s.ReportConsentFor = T("report_consent_for", ""); s.ReportSince = T("report_since", "");
        s.ReportUrl = T("report_url", ""); s.ReportKey = T("report_key", "");
        s.ManifestReports = T("reports", ""); s.ManifestReportsKey = T("reports_key", "");
        s.ReportInterval = N("report_interval", 0, 0, 1440) is var every && every > 0 ? Math.Max(15, every) : 0;
        s.InstalledVersion = T("installed_version", "");
        s.PreviousVersion = T("previous_version", "");
        s.InstalledModSha = T("installed_mod", "");
        foreach (var kv in ini.All().Where(k => k.Key.StartsWith("game.", StringComparison.Ordinal)))
            s.PendingGame[kv.Key.Substring(5)] = kv.Value;
        return s;
    }

    public void Save()
    {
        var ini = IniFile.Load(AppPaths.SettingsFile);
        void B(string k, bool v) => ini[k] = v ? "1" : "0";
        ini["game_dir"] = GameDir;
        ini["role"] = Role.ToString().ToLowerInvariant();
        ini["nickname"] = CleanName(Nickname);
        ini["join_address"] = OneLine(JoinAddress);
        ini["password"] = Protect(OneLine(Password));
        ini["port"] = Port.ToString();
        ini["max_players"] = MaxPlayers.ToString();
        B("shared_loot", SharedLoot);
        B("fight_invites", FightInvites);
        B("blood_moon", BloodMoon);
        B("story_voices", StoryVoices);
        ini["channel"] = null;
        ini["update_channel"] = Channel;
        ini["rendezvous"] = OneLine(Rendezvous);
        ini["last_adventure"] = LastAdventure; ini["last_code"] = Protect(OneLine(LastCode));
        ini["postponed"] = Postponed; ini["refused"] = Refused; ini["news_seen"] = NewsSeen;
        B("check_updates", CheckUpdates);
        B("minimize_on_play", MinimizeOnPlay);
        B("keep_history", KeepHistory);
        B("auto_launch", AutoLaunch);
        ini["language"] = Language;
        ini["report_consent"] = ReportConsent; ini["report_consent_for"] = ReportConsentFor; ini["report_since"] = ReportSince;
        ini["report_url"] = OneLine(ReportUrl); ini["report_key"] = OneLine(ReportKey);
        ini["reports"] = ManifestReports; ini["reports_key"] = ManifestReportsKey;
        ini["report_interval"] = ReportInterval.ToString();
        ini["installed_version"] = InstalledVersion;
        ini["previous_version"] = PreviousVersion;
        ini["installed_mod"] = InstalledModSha;
        foreach (var k in ini.All().Select(p => p.Key).Where(k => k.StartsWith("game.", StringComparison.Ordinal)).ToList()) ini[k] = null;
        foreach (var kv in PendingGame) ini["game." + kv.Key] = kv.Value;
        ini.Save(AppPaths.SettingsFile);
    }

    static string OneLine(string s) => new string((s ?? "").Where(c => !char.IsControl(c)).ToArray()).Trim();

    /// <summary>Le jeu garde 23 octets de pseudonyme : coupe proprement, sans casser une lettre accentuée.</summary>
    public static string CleanName(string s)
    {
        var t = OneLine(s);
        while (Encoding.UTF8.GetByteCount(t) > 23)
            t = t.Substring(0, t.Length - (t.Length > 1 && char.IsLowSurrogate(t[t.Length - 1]) ? 2 : 1));
        return t.Trim();
    }

    static string Protect(string s) => s == "" ? "" : Convert.ToBase64String(ProtectedData.Protect(Encoding.UTF8.GetBytes(s), null, DataProtectionScope.CurrentUser));

    static string Unprotect(string s)
    {
        if (s == "") return "";
        try { return Encoding.UTF8.GetString(ProtectedData.Unprotect(Convert.FromBase64String(s), null, DataProtectionScope.CurrentUser)); }
        catch (Exception e) when (e is FormatException || e is CryptographicException) { return ""; }  // (copié d'un autre PC)
    }

    /// <summary>Même alphabet que les codes créés par le jeu : pas de 0/O ni de 1/I à confondre.</summary>
    public static string NewPassword()
    {
        const string alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
        var b = new byte[8];
        using (var r = RandomNumberGenerator.Create()) r.GetBytes(b);
        return new string(b.Select(x => alphabet[x & 31]).ToArray());
    }
}

/// <summary>Un réglage du jeu que le lanceur sait écrire, avec les seules valeurs acceptées par runtime/settings.c.</summary>
public sealed class GameOption
{
    public string Key, Label;
    public (string Value, string Text)[] Choices;

    static readonly (string, string)[] OnOff = { ("0", "Non"), ("1", "Oui") };

    public static readonly GameOption[] Video =
    {
        new() { Key = "fullscreen", Label = "Affichage", Choices = new[] { ("0", "Fenêtré"), ("1", "Plein écran") } },
        new() { Key = "fullscreen_mode", Label = "Type de plein écran", Choices = new[] { ("borderless", "Sans bordure"), ("exclusive", "Exclusif"), ("auto", "Automatique") } },
        new() { Key = "window_size", Label = "Taille de la fenêtre", Choices = new[] { ("default", "Par défaut"), ("1280x720", "1280 × 720"), ("1600x900", "1600 × 900"), ("1920x1080", "1920 × 1080"), ("2560x1440", "2560 × 1440"), ("3840x2160", "3840 × 2160") } },
        new() { Key = "frame_rate", Label = "Limite d'images/s", Choices = new[] { ("30", "30"), ("60", "60"), ("120", "120"), ("144", "144"), ("display", "Celle de l'écran"), ("off", "Sans limite") } },
        new() { Key = "vsync", Label = "Synchro verticale", Choices = new[] { ("on", "Activée"), ("fast", "Rapide"), ("adaptive", "Adaptative"), ("off", "Désactivée") } },
        new() { Key = "render_scale", Label = "Résolution interne", Choices = new[] { ("50", "50 %"), ("75", "75 %"), ("100", "100 %"), ("125", "125 %"), ("150", "150 %"), ("200", "200 %") } },
        new() { Key = "upscaler", Label = "Mise à l'échelle", Choices = new[] { ("off", "Aucune"), ("dlss", "DLSS (NVIDIA RTX)"), ("fsr3", "FSR 3"), ("fsr1", "FSR 1"), ("xess", "XeSS") } },
        new() { Key = "upscaler_quality", Label = "Qualité de mise à l'échelle", Choices = new[] { ("ultra_quality", "Ultra qualité"), ("quality", "Qualité"), ("balanced", "Équilibré"), ("performance", "Performance") } },
        new() { Key = "shadow_resolution", Label = "Ombres", Choices = new[] { ("potato", "Très basses"), ("console", "Console"), ("high", "Hautes"), ("ultra", "Ultra"), ("extreme", "Extrêmes") } },
        new() { Key = "perf_overlay", Label = "Compteur d'images/s", Choices = new[] { ("off", "Masqué"), ("fps", "Images/s"), ("full", "Complet") } },
    };

    public static readonly GameOption[] Language =
    {
        new() { Key = "text_language", Label = "Langue des textes", Choices = new[] { ("auto", "Automatique"), ("EUfr", "Français"), ("USen", "English (US)"), ("EUen", "English (UK)"), ("EUde", "Deutsch"), ("EUes", "Español"), ("EUit", "Italiano"), ("EUnl", "Nederlands"), ("USfr", "Français (Canada)"), ("USes", "Español (América)"), ("JPja", "日本語") } },
        new() { Key = "voice_language", Label = "Langue des voix", Choices = new[] { ("text", "Celle des textes"), ("EUfr", "Français"), ("USen", "English (US)"), ("EUde", "Deutsch"), ("EUes", "Español"), ("EUit", "Italiano"), ("JPja", "日本語") } },
    };

    public static readonly GameOption[] Coop =
    {
        new() { Key = "coop_shared_story", Label = "Cinématiques communes", Choices = OnOff },
        new() { Key = "coop_host_saves", Label = "L'hôte sauvegarde pour tous", Choices = OnOff },
        new() { Key = "coop_player_damage", Label = "Dégâts entre joueurs", Choices = OnOff },
        new() { Key = "coop_upnp", Label = "Ouvrir le port par UPnP", Choices = OnOff },
        new() { Key = "coop_voice", Label = "Chat vocal de proximité", Choices = OnOff },
        new() { Key = "coop_voice_mode", Label = "Micro", Choices = new[] { ("0", "Appuyer pour parler"), ("1", "Toujours ouvert") } },
    };

    public static IEnumerable<GameOption> All => Video.Concat(Language).Concat(Coop);

    /// <summary>Valeur du jeu quand la clé est absente de son fichier (défauts de runtime/settings.c).</summary>
    public string Default => Key switch
    {
        "fullscreen" => "0", "fullscreen_mode" => "borderless", "window_size" => "default", "frame_rate" => "60", "vsync" => "fast",
        "render_scale" => "100", "upscaler" => "off", "upscaler_quality" => "quality", "shadow_resolution" => "console", "perf_overlay" => "off",
        "text_language" => "auto", "voice_language" => "text", "coop_shared_story" => "1", "coop_host_saves" => "0",
        "coop_player_damage" => "0", "coop_upnp" => "1", _ => "0",
    };
}

/// <summary>Lit et écrit les réglages du jeu dans play\savagewind.ini, qui fait foi (le jeu l'écrit aussi).</summary>
public sealed class GameSettings
{
    readonly LauncherSettings _s;
    readonly string _path, _soloPath;

    public GameSettings(LauncherSettings s)
    {
        _s = s;
        _path = string.IsNullOrEmpty(s.GameDir) ? null : Path.Combine(s.GameDir, AppPaths.ModFolder, "play", "savagewind.ini");
        _soloPath = string.IsNullOrEmpty(s.GameDir) ? null : Path.Combine(s.GameDir, "savagewind.ini");
    }

    public bool Exists => _path != null && File.Exists(_path);

    public string Get(GameOption o)
    {
        if (_s.PendingGame.TryGetValue(o.Key, out var p)) return p;
        var ini = Exists ? IniFile.Load(_path) : _soloPath != null && File.Exists(_soloPath) ? IniFile.Load(_soloPath) : null;
        return ini?[o.Key] ?? o.Default;
    }

    public void Set(GameOption o, string value)
    {
        if (Get(o) != value) _s.PendingGame[o.Key] = value;
    }

    /// <summary>Applique ce qui attend ; sans fichier de jeu, garde les choix jusqu'à la préparation.</summary>
    public void Flush()
    {
        if (!Exists || _s.PendingGame.Count == 0) return;
        var ini = IniFile.Load(_path);
        foreach (var kv in _s.PendingGame) ini[kv.Key] = kv.Value;
        ini.Save(_path);
        _s.PendingGame.Clear();
        _s.Save();
    }
}
