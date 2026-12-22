using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Net;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace SeamlessLauncher;

/// <summary>Fenêtre du lanceur : bandeau, quatre pages, barre d'état. Le travail est fait par Engine.</summary>
public sealed class MainForm : Form
{
    readonly Engine _e;
    readonly float _k;
    CancellationTokenSource _work;
    bool _loading, _busy;
    Process _gameProcess;
    IPAddress _external;

    readonly Hero _hero = new();
    readonly Dictionary<string, (FlatButton Tab, Panel Page)> _pages = new();

    // Accueil
    readonly StatusLine _status = new();
    readonly Label _versions = new() { AutoSize = false, ForeColor = Theme.Muted };
    readonly Label _summary = new() { AutoSize = false, ForeColor = Theme.Text };
    readonly FlatButton _play = new() { Kind = FlatButton.Kinds.Primary, Text = "JOUER", Radius = 10 };
    readonly FlatButton _update = new() { Text = "Rechercher une mise à jour", Radius = 10 };
    readonly FlatButton _repair = new() { Text = "Réparer", Radius = 10 };
    readonly TextBox _news = TextArea();
    readonly Label _newsTitle = new() { AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(9f, semibold: true) };

    // Multijoueur
    readonly FlatButton _host = new() { Kind = FlatButton.Kinds.Segment, Text = "J'héberge" };
    readonly FlatButton _join = new() { Kind = FlatButton.Kinds.Segment, Text = "Je rejoins un ami" };
    readonly FlatButton _solo = new() { Kind = FlatButton.Kinds.Segment, Text = "Hors session" };
    readonly InputBox _nick = new() { Placeholder = "Le nom que verront les autres" };
    readonly InputBox _address = new() { Placeholder = "192.168.1.20 ou code SEAM-…" };
    readonly InputBox _password = new() { Placeholder = "Le même pour tous" };
    readonly InputBox _port = new() { Placeholder = "47000" };
    readonly Picker _max = new() { AccessibleName = "Nombre maximum de joueurs" };
    readonly FlatButton _newPass = new() { Text = "Nouveau" };
    readonly FlatButton _test = new() { Text = "Tester" };
    readonly FlatButton _copy = new() { Text = "Copier le code de session" };
    readonly Label _netInfo = new() { AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(9f) };
    readonly List<Control> _hostOnly = new(), _joinOnly = new(), _onlineOnly = new();
    readonly Toggle _loot = new() { Text = "Coffres et ennemis communs (expérimental)" };
    readonly Toggle _invites = new() { Text = "Invitations aux combats de boss (expérimental)" };
    readonly Toggle _moon = new() { Text = "Lune de sang commune" };
    readonly Toggle _voices = new() { Text = "Voix de Zelda pour tous" };

    // Paramètres
    readonly InputBox _dir = new() { Placeholder = "Dossier de Savage Wind (celui de savagewind.exe)" };
    readonly Label _dirState = new() { AutoSize = false, Font = Theme.Font(9f) };
    readonly Dictionary<string, Control> _gameControls = new();
    readonly Picker _channel = new() { AccessibleName = "Canal des mises à jour" };
    readonly Toggle _auto = new() { Text = "Vérifier les mises à jour" };
    readonly Toggle _min = new() { Text = "Réduire le lanceur pendant la partie" };
    readonly Toggle _history = new() { Text = "Historique local des parties" };

    // Maintenance
    readonly TextBox _log = TextArea();
    readonly FlatButton _rollback = new() { Text = "Revenir à la version précédente" };
    readonly FlatButton _fw = new() { Text = "Autoriser le jeu (pare-feu)" };

    // Barre d'état
    readonly ThinProgress _bar = new();
    readonly Label _line = new() { AutoSize = false, ForeColor = Theme.Muted, AutoEllipsis = true, Font = Theme.Font(9f) };
    readonly FlatButton _cancel = new() { Text = "Annuler", Visible = false };

    static TextBox TextArea()
    {
        var t = new TextBox
        {
            Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical, BorderStyle = BorderStyle.None,
            BackColor = Theme.Surface, ForeColor = Color.FromArgb(200, 210, 220), Font = Theme.Font(9.5f),
        };
        Theme.DarkScroll(t);
        return t;
    }

    int S(int v) => (int)Math.Round(v * _k);

    public MainForm(Engine engine)
    {
        _e = engine;
        using (var g = Graphics.FromHwnd(IntPtr.Zero)) _k = g.DpiX / 96f;
        Text = AppPaths.AppName;
        BackColor = Theme.Bg;
        ForeColor = Theme.Text;
        Font = Theme.Font(10f);
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        ClientSize = new Size(S(980), S(690));
        Icon = Icon.ExtractAssociatedIcon(AppPaths.Exe);
        KeyPreview = true;

        _hero.SetBounds(0, 0, ClientSize.Width, S(136));
        _hero.Subtitle = "Breath of the Wild à plusieurs, sur PC — de 2 à 8 joueurs";
        _hero.Badge = $"lanceur {Program.Version}{(AppPaths.Portable ? " · portable" : "")}";
        _hero.Icon = Logo.Draw(256);
        Controls.Add(_hero);

        BuildHome();
        BuildMulti();
        BuildSettings();
        BuildMaintenance();
        BuildFooter();
        int x = S(24);
        foreach (var kv in _pages)
        {
            var tab = kv.Value.Tab;
            tab.SetBounds(x, S(144), S(150), S(36));
            x += S(158);
            tab.Click += (_, _) => ShowPage(kv.Key);
            Controls.Add(tab);
        }

        LoadForm();
        Log.Line += OnLog;
        HandleCreated += (_, _) => Theme.DarkTitleBar(Handle);
        FormClosing += (_, a) =>
        {
            if (_busy && MessageBox.Show(this, "Une opération est en cours. L'arrêter et quitter ?", Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) { a.Cancel = true; return; }
            _work?.Cancel();
            Commit();
        };
        FormClosed += (_, _) => Log.Line -= OnLog;
        ShowPage(_e.Game == null ? "Paramètres" : "Accueil");
    }

    // ---- Construction ----

    Card NewCard(Control page, int x, int y, int w, int h)
    {
        var c = new Card();
        c.SetBounds(S(x), S(y), S(w), S(h));
        page.Controls.Add(c);
        return c;
    }

    Label Caption(Control parent, string text, int x, int y, int w = 300)
    {
        var l = new Label { Text = text, AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(8.5f, semibold: true), BackColor = parent.BackColor };
        l.SetBounds(S(x), S(y), S(w), S(18));
        parent.Controls.Add(l);
        return l;
    }

    T Put<T>(Control parent, T c, int x, int y, int w, int h) where T : Control
    {
        c.SetBounds(S(x), S(y), S(w), S(h));
        if (c is Label) c.BackColor = parent.BackColor;
        parent.Controls.Add(c);
        return c;
    }

    FlatButton Button(Control parent, string text, int x, int y, int w, Func<Task> click, int h = 36)
    {
        var b = new FlatButton { Text = text };
        b.Click += async (_, _) => await Run(click);
        return Put(parent, b, x, y, w, h);
    }

    Panel NewPage(string name)
    {
        var p = new Panel { BackColor = Theme.Bg, Visible = false };
        p.SetBounds(0, S(186), ClientSize.Width, S(446));
        Controls.Add(p);
        _pages[name] = (new FlatButton { Kind = FlatButton.Kinds.Segment, Text = name }, p);
        return p;
    }

    void BuildHome()
    {
        var page = NewPage("Accueil");
        var left = NewCard(page, 24, 4, 540, 436);
        Put(left, _status, 22, 18, 496, 28);
        Put(left, _versions, 24, 56, 496, 62);
        Caption(left, "PROCHAINE PARTIE", 24, 130);
        Put(left, _summary, 24, 150, 496, 66);
        _play.Font = Theme.Font(15f, FontStyle.Bold);
        Put(left, _play, 22, 232, 496, 64);
        Put(left, _update, 22, 310, 330, 44);
        Put(left, _repair, 364, 310, 154, 44);
        var note = Put(left, new Label { Text = "Vous fournissez votre propre copie du jeu : ce mod n'en contient aucun fichier.", AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(8.5f) }, 24, 392, 496, 20);
        note.BringToFront();
        var right = NewCard(page, 580, 4, 376, 436);
        Put(right, _newsTitle, 20, 16, 336, 20);
        Put(right, _news, 20, 44, 340, 376);
        _play.Click += async (_, _) => await Run(PlayAsync);
        _update.Click += async (_, _) => await Run(UpdateAsync);
        _repair.Click += async (_, _) => await Run(RepairAsync);
    }

    void BuildMulti()
    {
        var page = NewPage("Multijoueur");
        var left = NewCard(page, 24, 4, 540, 436);
        Put(left, _host, 22, 18, 158, 38);
        Put(left, _join, 188, 18, 172, 38);
        Put(left, _solo, 368, 18, 150, 38);
        _onlineOnly.Add(Caption(left, "PSEUDONYME", 24, 70));
        _onlineOnly.Add(Put(left, _nick, 22, 90, 496, 36));
        _joinOnly.Add(Caption(left, "ADRESSE DE L'HÔTE OU CODE DE SESSION", 24, 138));
        _joinOnly.Add(Put(left, _address, 22, 158, 386, 36));
        _joinOnly.Add(Put(left, _test, 416, 158, 102, 36));
        _hostOnly.Add(Caption(left, "JOUEURS AU PLUS", 24, 138, 160));
        _hostOnly.Add(Put(left, _max, 22, 160, 160, 30));
        _hostOnly.Add(Caption(left, "PORT UDP", 200, 138, 120));
        _hostOnly.Add(Put(left, _port, 198, 158, 130, 36));
        _onlineOnly.Add(Caption(left, "MOT DE PASSE", 24, 206));
        _onlineOnly.Add(Put(left, _password, 22, 226, 386, 36));
        _hostOnly.Add(Put(left, _newPass, 416, 226, 102, 36));
        Put(left, _netInfo, 24, 274, 494, 96);
        _hostOnly.Add(Put(left, _copy, 22, 384, 240, 38));
        var diag = Button(left, "Diagnostic réseau", 278, 384, 240, DiagnoseAsync, 38);
        _onlineOnly.Add(diag);
        for (int i = 2; i <= 8; i++) _max.Items.Add(i + " joueurs");

        var right = NewCard(page, 580, 4, 376, 436);
        Caption(right, "PARTAGE", 20, 16);
        int y = 38;
        void Row(Control c) { Put(right, c, 20, y, 340, 28); y += 31; }
        Row(GameToggle("coop_shared_story"));
        Row(GameToggle("coop_host_saves"));
        Row(_loot);
        Row(_moon);
        Row(_voices);
        Row(_invites);
        Row(GameToggle("coop_player_damage"));
        Caption(right, "VOIX ET RÉSEAU", 20, y + 6); y += 28;
        var chat = GameToggle("coop_voice"); chat.Text += " (non testé)"; Row(chat);
        Put(right, new Label { Text = "Micro", AutoSize = false, ForeColor = Theme.Text, Font = Theme.Font(9.5f), TextAlign = ContentAlignment.MiddleLeft }, 20, y, 90, 26);
        Put(right, GamePicker("coop_voice_mode"), 120, y, 236, 26); y += 32;
        Row(GameToggle("coop_upnp"));
        Put(right, new Label { Text = "Tous les joueurs doivent choisir la même chose pour les coffres. Mode Normal ou Expert : se choisit dans le menu titre du jeu, le même pour tous.", AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(8.5f) }, 20, y + 2, 340, 52);

        _host.Click += (_, _) => SetRole(Role.Host);
        _join.Click += (_, _) => SetRole(Role.Join);
        _solo.Click += (_, _) => SetRole(Role.Solo);
        _newPass.Click += (_, _) => { _password.Text = LauncherSettings.NewPassword(); Commit(); };
        _copy.Click += async (_, _) => await Run(CopyCodeAsync);
        _test.Click += async (_, _) => await Run(TestAsync);
        _address.Box.Leave += (_, _) => { if (SessionCode.LooksLike(_address.Text.Trim())) TryFillFromCode(); };
    }

    void BuildSettings()
    {
        var page = NewPage("Paramètres");
        var top = NewCard(page, 24, 4, 932, 126);
        Caption(top, "SAVAGE WIND", 24, 12);
        Put(top, _dir, 22, 32, 566, 36);
        var browse = Put(top, new FlatButton { Text = "Parcourir…" }, 596, 32, 104, 36);
        Button(top, "Détecter", 708, 32, 96, DetectAsync);
        Button(top, "Ouvrir", 812, 32, 98, () => { OpenPath(_e.NeedGame().Dir); return Task.CompletedTask; });
        Put(top, _dirState, 24, 76, 560, 40);
        Button(top, "Dossier du mod", 596, 78, 150, () => { OpenPath(_e.NeedGame().ModDir); return Task.CompletedTask; }, 32);
        Button(top, "Sauvegardes", 754, 78, 156, () => { OpenPath(_e.NeedGame().SaveDir); return Task.CompletedTask; }, 32);
        browse.Click += (_, _) => Browse();

        var video = NewCard(page, 24, 138, 612, 302);
        Caption(video, "AFFICHAGE DU JEU (PRIS EN COMPTE AU PROCHAIN LANCEMENT)", 24, 12, 500);
        int i = 0;
        foreach (var o in GameOption.Video.Concat(GameOption.Language))
        {
            int x = 24 + i % 2 * 292, yy = 36 + i / 2 * 43;
            Put(video, new Label { Text = o.Label, AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(8.5f) }, x, yy, 270, 16);
            Put(video, GamePicker(o.Key), x, yy + 16, 272, 24);
            i++;
        }

        var app = NewCard(page, 652, 138, 304, 302);
        Caption(app, "LANCEUR", 20, 12);
        Put(app, new Label { Text = "Canal des mises à jour", AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(8.5f) }, 20, 36, 260, 16);
        _channel.Items.AddRange(new object[] { "Stable", "Expérimental" });
        Put(app, _channel, 20, 54, 264, 24);
        Put(app, _auto, 20, 92, 272, 28);
        Put(app, _min, 20, 124, 272, 28);
        Put(app, _history, 20, 156, 272, 28);
        Put(app, new Label { Text = "Les autres réglages graphiques, les commandes et le son se règlent dans le jeu (touche F1).", AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(8.5f) }, 20, 200, 264, 56);
    }

    void BuildMaintenance()
    {
        var page = NewPage("Maintenance");
        var left = NewCard(page, 24, 4, 300, 436);
        Caption(left, "FICHIERS", 20, 14);
        Button(left, "Vérifier les fichiers", 18, 34, 264, VerifyAsync);
        Button(left, "Réparer l'installation", 18, 74, 264, RepairAsync);
        Put(left, _rollback, 18, 114, 264, 36).Click += async (_, _) => await Run(RollbackAsync);
        Caption(left, "PROFIL ET SAUVEGARDES", 20, 164);
        Button(left, "Sauvegarder le profil", 18, 184, 264, () => { BackupNow(); return Task.CompletedTask; });
        Button(left, "Restaurer un profil…", 18, 224, 264, () => { RestoreDialog(); return Task.CompletedTask; });
        Caption(left, "AIDE", 20, 274);
        Put(left, _fw, 18, 294, 264, 36).Click += async (_, _) => await Run(FirewallAsync);
        Button(left, "Créer un rapport de bug", 18, 334, 264, ReportAsync);
        Button(left, "Journaux", 18, 374, 128, () => { OpenPath(AppPaths.Data); return Task.CompletedTask; });
        Button(left, "Retirer le mod", 154, 374, 128, UninstallAsync);
        var right = NewCard(page, 340, 4, 616, 436);
        Caption(right, "JOURNAL", 20, 14);
        Put(right, _log, 20, 38, 580, 384);
        _log.Font = new Font("Consolas", 9f);
    }

    void BuildFooter()
    {
        _bar.SetBounds(S(24), S(642), S(932), S(4));
        _line.SetBounds(S(24), S(652), S(800), S(24));
        _cancel.SetBounds(S(846), S(652), S(110), S(28));
        _cancel.Click += (_, _) => { _work?.Cancel(); _line.Text = "Arrêt en cours…"; };
        Controls.AddRange(new Control[] { _bar, _line, _cancel });
    }

    Toggle GameToggle(string key)
    {
        var o = GameOption.All.First(x => x.Key == key);
        var t = new Toggle { Text = o.Label };
        _gameControls[key] = t;
        return t;
    }

    Picker GamePicker(string key)
    {
        var o = GameOption.All.First(x => x.Key == key);
        var p = new Picker { AccessibleName = o.Label };
        foreach (var (_, text) in o.Choices) p.Items.Add(text);
        _gameControls[key] = p;
        return p;
    }

    // ---- État ----

    public IEnumerable<string> PageNames => _pages.Keys;

    public void ShowPage(string name)
    {
        Commit();
        foreach (var kv in _pages)
        {
            kv.Value.Page.Visible = kv.Key == name;
            kv.Value.Tab.Selected = kv.Key == name;
            kv.Value.Tab.Invalidate();
        }
        RefreshAll();
    }

    void LoadForm()
    {
        _loading = true;
        var s = _e.Settings;
        _nick.Text = s.Nickname; _address.Text = s.JoinAddress; _port.Text = s.Port.ToString();
        if (s.Password == "" && s.Role == Role.Host) s.Password = LauncherSettings.NewPassword();
        _password.Text = s.Password;
        _max.SelectedIndex = s.MaxPlayers - 2;
        _loot.On = s.SharedLoot; _invites.On = s.FightInvites; _moon.On = s.BloodMoon; _voices.On = s.StoryVoices;
        _dir.Text = s.GameDir;
        _channel.SelectedIndex = s.Channel == "experimental" ? 1 : 0;
        _auto.On = s.CheckUpdates; _min.On = s.MinimizeOnPlay; _history.On = s.KeepHistory;
        LoadGameControls();
        _loading = false;
        SetRole(s.Role);
    }

    void LoadGameControls()
    {
        var gs = new GameSettings(_e.Settings);
        foreach (var o in GameOption.All)
        {
            var v = gs.Get(o);
            if (_gameControls[o.Key] is Toggle t) { t.On = v == "1"; continue; }
            var p = (Picker)_gameControls[o.Key];
            int i = Array.FindIndex(o.Choices, c => c.Value == v);
            // Valeur réglée dans le jeu et inconnue d'ici : montrée telle quelle, jamais écrasée.
            while (p.Items.Count > o.Choices.Length) p.Items.RemoveAt(p.Items.Count - 1);
            if (i < 0) { p.Items.Add("Réglé dans le jeu : " + v); i = p.Items.Count - 1; }
            p.SelectedIndex = i;
        }
    }

    /// <summary>Lit les champs, les corrige si besoin et les enregistre.</summary>
    void Commit()
    {
        if (_loading || _port.Text == "" && _dir.Text == "" && _max.SelectedIndex < 0) return;
        var s = _e.Settings;
        s.Nickname = LauncherSettings.CleanName(_nick.Text);
        s.JoinAddress = _address.Text.Trim();
        s.Password = _password.Text.Trim();
        if (int.TryParse(_port.Text, out var port) && port >= 1024 && port <= 65535) s.Port = port;
        else _port.Text = s.Port.ToString();
        s.MaxPlayers = Math.Max(0, _max.SelectedIndex) + 2;
        s.SharedLoot = _loot.On; s.FightInvites = _invites.On; s.BloodMoon = _moon.On; s.StoryVoices = _voices.On;
        var dir = _dir.Text.Trim().Trim('"');
        bool moved = dir != s.GameDir;
        s.GameDir = dir;
        s.Channel = _channel.SelectedIndex == 1 ? "experimental" : "stable";
        s.CheckUpdates = _auto.On; s.MinimizeOnPlay = _min.On; s.KeepHistory = _history.On;
        try
        {
            if (!moved)
            {
                var gs = new GameSettings(s);
                foreach (var o in GameOption.All)
                {
                    if (_gameControls[o.Key] is Toggle t) gs.Set(o, t.On ? "1" : "0");
                    else if (((Picker)_gameControls[o.Key]).SelectedIndex is var i && i >= 0 && i < o.Choices.Length) gs.Set(o, o.Choices[i].Value);
                }
                if (!GameInstall.GameRunning()) gs.Flush();
            }
            s.Save();
            if (moved) { _loading = true; LoadGameControls(); _loading = false; }
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is ArgumentException) { Log.Write("réglages non enregistrés : " + e.Message); _loading = false; }
    }

    void SetRole(Role r)
    {
        _e.Settings.Role = r;
        _host.Selected = r == Role.Host; _join.Selected = r == Role.Join; _solo.Selected = r == Role.Solo;
        foreach (var b in new[] { _host, _join, _solo }) b.Invalidate();
        foreach (var c in _onlineOnly) c.Visible = r != Role.Solo;
        foreach (var c in _hostOnly) c.Visible = r == Role.Host;
        foreach (var c in _joinOnly) c.Visible = r == Role.Join;
        if (r == Role.Host && _password.Text == "") _password.Text = LauncherSettings.NewPassword();
        if (r == Role.Host)
        {
            var a = Net.LocalAddresses().Where(x => !x.Privacy).ToList();
            _netInfo.Text = a.Count == 0 ? "Aucun réseau détecté : personne ne pourra vous rejoindre."
                : "Vos adresses : " + string.Join("  ·  ", a.Select(x => $"{x.Ip} ({x.Kind})")) + "\n\nLe code de session contient l'adresse, le port et le mot de passe : envoyez-le seulement à vos amis. Par internet sans VPN, il faut que votre box laisse entrer le port UDP ; ce n'est pas possible chez tous les opérateurs.";
        }
        else _netInfo.Text = r == Role.Join ? "Collez le code de session de l'hôte, ou son adresse et son mot de passe. « Tester » vérifie que sa partie est ouverte et que vos versions sont identiques."
            : "Le jeu démarre sans ouvrir de session. Vous pouvez encore héberger ou rejoindre depuis le menu Co-op du jeu.";
        Commit();
        RefreshAll();
    }

    void TryFillFromCode()
    {
        try { var s = SessionCode.Decode(_address.Text.Trim()); if (s.Password != "") _password.Text = s.Password; }
        catch (UserError e) { _line.Text = e.Message; }
    }

    void RefreshAll()
    {
        var s = _e.Settings;
        string problem = null, installed = "";
        try { problem = _e.Game == null ? "Dossier de Savage Wind à indiquer dans les paramètres" : _e.Game.Problem(); if (problem == null) installed = _e.Installed; }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is ArgumentException || e is NotSupportedException) { problem = "Dossier illisible : " + e.Message; }
        bool running = _gameProcess != null;
        bool update = problem == null && _e.UpdateAvailable;
        (_status.Dot, _status.Text) = running ? (Theme.Sheikah, "Partie en cours")
            : problem != null ? (Theme.Danger, problem.Split('.', ':')[0])
            : installed == "" ? (Theme.Warn, "Mod non installé : « Jouer » l'installe")
            : update ? (Theme.Warn, $"Version {_e.Newest} disponible") : (Theme.Ok, "Prêt à jouer");
        _versions.Text = $"Version installée : {(installed == "" ? "aucune" : installed)}\n"
            + $"Dernière version publiée ({(s.Channel == "stable" ? "canal stable" : "canal expérimental")}) : {(_e.Latest == null ? "aucune connue" : _e.Latest.Version)}\n"
            + (problem != null && problem.IndexOfAny(new[] { '.', ':' }) is var cut && cut > 0 && cut < problem.Length - 1 ? problem : "");
        _summary.Text = s.Role switch
        {
            Role.Host => $"Vous hébergez : {s.MaxPlayers} joueurs au plus, port {s.Port}, mot de passe {(s.Password == "" ? "absent" : "défini")}.\nDonnez le code de session à vos amis (page Multijoueur).",
            Role.Join => s.JoinAddress == "" ? "Vous rejoignez un ami : indiquez son code de session (page Multijoueur)." : "Vous rejoignez la partie d'un ami.",
            _ => "Hors session : le jeu démarre sans réseau.",
        };
        _update.Text = update ? "Mettre à jour vers " + _e.Newest : installed == "" && problem == null ? "Installer le mod" : "Rechercher une mise à jour";
        _play.Enabled = !_busy && !running; _update.Enabled = !_busy && !running; _repair.Enabled = !_busy && !running && installed != "";
        _play.Text = running ? "PARTIE EN COURS" : "JOUER";
        _rollback.Enabled = !_busy && _e.CanRollback;
        _rollback.Text = _e.CanRollback ? "Revenir à la version " + s.PreviousVersion : "Aucune version précédente";
        _dirState.Text = problem ?? "Savage Wind et vos fichiers du jeu sont prêts. Le mod s'installe dans un dossier à part ; Savage Wind n'est pas modifié.";
        _dirState.ForeColor = problem == null ? Theme.Ok : Theme.Warn;
        ReleaseInfo news = _e.Latest;
        try { news ??= VersionStore.Bundled()?.Info; } catch (Exception e) when (e is IOException || e is FormatException) { }
        _newsTitle.Text = news == null ? "NOUVEAUTÉS" : "NOUVEAUTÉS DE LA VERSION " + news.Version.ToUpperInvariant();
        _news.Text = news == null ? "Aucune version publiée pour l'instant." : news.Notes.Replace("\r\n", "\n").Replace("\n", "\r\n");
    }

    void OnLog(string line)
    {
        if (!IsHandleCreated || IsDisposed) return;
        try { BeginInvoke(new Action(() => _log.AppendText($"{DateTime.Now:HH:mm:ss}  {line}\r\n"))); } catch (InvalidOperationException) { }
    }

    void Progress(int value, string text)
    {
        if (!IsHandleCreated || IsDisposed) return;
        try { BeginInvoke(new Action(() => { _bar.Value = value; _line.Text = text; })); } catch (InvalidOperationException) { }
    }

    // ---- Actions ----

    async Task Run(Func<Task> work)
    {
        if (_busy) return;
        _busy = true;
        Commit();
        _work = new CancellationTokenSource();
        _cancel.Visible = true;
        _line.Text = "";
        RefreshAll();
        try { await work(); }
        catch (OperationCanceledException) { _line.Text = "Opération annulée."; }
        catch (Exception e) when (!(e is OutOfMemoryException))
        {
            Log.Write("erreur : " + e.GetBaseException().GetType().Name + " — " + e.Message.Split('\n')[0]);
            _line.Text = e.Message.Split('\n')[0];
            MessageBox.Show(this, e is UserError ? e.Message : "Erreur inattendue : " + e.Message + "\n\nLe détail est dans le journal du lanceur.", Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }
        finally
        {
            _busy = false;
            _cancel.Visible = false;
            _bar.Value = 0;
            _work.Dispose();
            _work = null;
            RefreshAll();
        }
    }

    bool Ask(string text) => MessageBox.Show(this, text, Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes;

    /// <summary>Première installation : on dit exactement où, et on attend l'accord du joueur.</summary>
    bool ConsentInstall()
    {
        var g = _e.NeedGame();
        return g.ModInstalled || Ask($"Installer le mod dans ce nouveau dossier ?\n\n{g.ModDir}\n\nSavage Wind et ses sauvegardes ne sont pas modifiés. Vos parties co-op auront leurs propres sauvegardes.");
    }

    public async Task StartupAsync()
    {
        try
        {
            if (_e.Game != null && _e.Game.Problem() == null && Installer.Recover(_e.Game)) _line.Text = "Une installation interrompue a été annulée ; l'ancienne version est en place.";
            if (_e.Game == null) await Run(DetectAsync);
            if (!_e.Settings.CheckUpdates) return;
            using var stop = new CancellationTokenSource(TimeSpan.FromSeconds(30));
            await _e.CheckAsync(stop.Token);
        }
        catch (Exception e) when (e is UserError || e is IOException || e is UnauthorizedAccessException || e is OperationCanceledException || e is FormatException) { Log.Write("mise à jour non vérifiée : " + e.Message); }
        if (!IsDisposed) RefreshAll();
    }

    async Task PlayAsync()
    {
        var game = _e.NeedGame();
        if (!game.ModInstalled || _e.Installed == "")
        {
            if (!ConsentInstall()) return;
            await _e.InstallAsync(Progress, _work.Token);
        }
        else if (_e.UpdateAvailable && Ask($"La version {_e.Newest} est disponible ; vous avez la {_e.Installed}. L'installer avant de jouer ?\n\nVos sauvegardes sont copiées puis gardées. Tous les joueurs doivent avoir la même version."))
            await _e.InstallAsync(Progress, _work.Token);
        SessionInfo session = null;
        if (_e.Settings.Role == Role.Join)
        {
            Progress(5, "Recherche de la partie de l'hôte");
            var (found, probe) = await _e.FindHostAsync(_work.Token);
            session = found;
            var why = _e.WhyNotJoin(probe);
            if (why != null) throw new UserError(why);
            if (!probe.Answered && !Ask("L'hôte ne répond pas. Sa partie n'est peut-être pas encore ouverte, ou son réseau bloque le port.\n\nLancer le jeu quand même ? Il réessaiera tout seul.")) return;
        }
        var p = await _e.PlayAsync(session, Progress, _work.Token, () => (bool)Invoke(new Func<bool>(() => Ask("Un ancien dossier « Co-op » contient des sauvegardes co-op. Les copier dans ce mod ?\n\n« Non » : la partie co-op part d'une copie de votre sauvegarde solo. Dans les deux cas, l'original reste intact."))));
        _gameProcess = p;
        _line.Text = "Le jeu est lancé.";
        if (_e.Settings.MinimizeOnPlay) WindowState = FormWindowState.Minimized;
        var began = DateTime.Now;
        p.EnableRaisingEvents = true;
        void Ended()
        {
            int code = 0;
            try { code = p.ExitCode; } catch (InvalidOperationException) { }
            _gameProcess = null;
            _e.History(DateTime.Now - began, code);
            Log.Write($"jeu fermé (code {code})");
            if (IsDisposed) return;
            LoadGame();
            _line.Text = code == 0 ? "Partie terminée." : $"Le jeu s'est arrêté avec le code {code}. « Créer un rapport de bug » (Maintenance) rassemble les journaux.";
            if (WindowState == FormWindowState.Minimized) WindowState = FormWindowState.Normal;
            RefreshAll();
        }
        void OnExit(object o, EventArgs a) { if (IsHandleCreated && !IsDisposed) try { BeginInvoke(new Action(Ended)); } catch (InvalidOperationException) { } }
        p.Exited += OnExit;
        if (p.HasExited && _gameProcess != null) p.Refresh();
        void LoadGame() { _loading = true; LoadGameControls(); _loading = false; }
    }

    async Task UpdateAsync()
    {
        _e.NeedGame();
        string offline = null;
        Progress(5, "Recherche d'une mise à jour");
        try { await _e.CheckAsync(_work.Token); }
        catch (UserError e) { offline = e.Message; }
        if (_e.Installed != "" && !_e.UpdateAvailable)
        {
            if (offline != null) throw new UserError(offline);
            _line.Text = _e.Latest == null ? "Aucune version publiée sur ce canal pour l'instant." : "Vous avez déjà la dernière version.";
            return;
        }
        if (!ConsentInstall()) return;
        await _e.InstallAsync(Progress, _work.Token);
        _line.Text = "Version " + _e.Installed + " installée.";
        if (_e.LauncherReplaced && Ask("Le lanceur a aussi été mis à jour. Le redémarrer maintenant ?"))
        {
            Program.ReleaseSingleInstance();
            Process.Start(new ProcessStartInfo(AppPaths.Exe) { UseShellExecute = true });
            _busy = false;
            Close();
        }
    }

    async Task RepairAsync()
    {
        if (!ConsentInstall()) return;
        await _e.RepairAsync(Progress, _work.Token);
        _line.Text = "Installation réparée ; vos sauvegardes n'ont pas été touchées.";
    }

    async Task VerifyAsync()
    {
        var bad = await _e.VerifyAsync(Progress, _work.Token);
        Log.Write(bad.Count == 0 ? "vérification : tous les fichiers sont corrects" : "vérification : à réparer : " + string.Join(", ", bad.Take(10)));
        _line.Text = bad.Count == 0 ? "Tous les fichiers sont corrects." : $"{bad.Count} fichier(s) à réparer : « Réparer l'installation ».";
    }

    async Task RollbackAsync()
    {
        if (!Ask($"Revenir à la version {_e.Settings.PreviousVersion} ?\n\nVos sauvegardes sont gardées. Tous les joueurs doivent avoir la même version.")) return;
        await _e.RollbackAsync(Progress, _work.Token);
        _line.Text = "Version " + _e.Installed + " remise en place.";
    }

    async Task DetectAsync()
    {
        Progress(10, "Recherche de Savage Wind");
        var found = await Task.Run(() => GameInstall.Find(_work.Token));
        if (found.Count == 0) { _line.Text = "Savage Wind introuvable. Installez-le d'abord, ou indiquez son dossier avec « Parcourir »."; return; }
        // Une installation qui a déjà ses fichiers du jeu passe devant.
        var best = found.OrderByDescending(d => new GameInstall(d).HasGameFiles).First();
        _dir.Text = best;
        Commit();
        _line.Text = found.Count == 1 ? "Savage Wind trouvé." : $"{found.Count} installations trouvées ; la première qui est prête est choisie.";
    }

    void Browse()
    {
        using var d = new FolderBrowserDialog { Description = "Choisissez le dossier qui contient savagewind.exe", ShowNewFolderButton = false, SelectedPath = Directory.Exists(_dir.Text) ? _dir.Text : "" };
        if (d.ShowDialog(this) != DialogResult.OK) return;
        _dir.Text = d.SelectedPath;
        Commit();
        RefreshAll();
    }

    async Task TestAsync()
    {
        Progress(20, "L'hôte répond-il ?");
        var (_, p) = await _e.FindHostAsync(_work.Token);
        _line.Text = _e.WhyNotJoin(p) ?? (p.Answered
            ? $"L'hôte répond en {p.Ms} ms : {p.Players} joueur(s) sur {p.Max}{(p.NeedsPassword ? ", mot de passe demandé" : "")}. Même version que vous."
            : "Pas de réponse. L'hôte a-t-il ouvert sa partie ? Sinon, son pare-feu ou sa box bloque le port UDP.");
        Log.Write("test de connexion : " + (p.Answered ? "réponse en " + p.Ms + " ms" : "pas de réponse"));
    }

    async Task CopyCodeAsync()
    {
        if (_external == null)
        {
            Progress(20, "Lecture de l'adresse publique auprès de la box");
            _external = (await Net.UpnpAsync(_work.Token)).External;
        }
        var code = SessionCode.Encode(Net.ForHost(_e.Settings.Port, _e.Settings.Password, _external));
        Clipboard.SetText(code);
        _line.Text = "Code de session copié. Il contient votre adresse et le mot de passe : à envoyer seulement à vos amis.";
    }

    async Task DiagnoseAsync()
    {
        Progress(20, "Diagnostic réseau (quelques secondes)");
        var exe = _e.Game != null && _e.Game.ModInstalled ? _e.Game.GameExe : null;
        var r = await Net.DiagnoseAsync(exe, _e.Settings.Port, _work.Token);
        ShowPage("Maintenance");
        _log.AppendText("\r\nDiagnostic réseau\r\n" + string.Join("\r\n", r.Select(x => (x.Level == "good" ? "  OK   " : x.Level == "warn" ? "  Info " : "  NON  ") + x.Text)) + "\r\n");
        _line.Text = r.Any(x => x.Level == "bad") ? "Le diagnostic a trouvé un blocage : voir le journal." : "Diagnostic terminé : voir le journal.";
    }

    async Task FirewallAsync()
    {
        var g = _e.NeedGame();
        if (!g.ModInstalled) throw new UserError("Installez d'abord le mod.");
        if (!Ask("Ajouter au pare-feu Windows une règle qui laisse entrer ce jeu, et lui seul, en UDP ?\n\nWindows va demander l'accord d'un administrateur.")) return;
        bool ok = await Task.Run(() => Net.AllowInFirewall(g.GameExe));
        _line.Text = ok ? "Règle ajoutée." : "Règle non ajoutée (refusée ou annulée).";
    }

    void BackupNow()
    {
        var p = Backups.Create(_e.NeedGame(), "manuelle");
        _line.Text = p == null ? "Pas encore de sauvegarde co-op : lancez le jeu une première fois." : "Profil sauvegardé : " + Path.GetFileName(p);
    }

    void RestoreDialog()
    {
        var g = _e.NeedGame();
        using var d = new OpenFileDialog { Title = "Choisissez la copie à restaurer", InitialDirectory = Directory.Exists(AppPaths.Backups) ? AppPaths.Backups : AppPaths.Data, Filter = "Copies du profil (*.zip)|*.zip" };
        if (d.ShowDialog(this) != DialogResult.OK || !Ask("Remplacer le profil co-op actuel par cette copie ?\n\nLe profil actuel est d'abord copié, vous pourrez revenir en arrière.")) return;
        Backups.Restore(g, d.FileName);
        _line.Text = "Profil restauré.";
    }

    async Task ReportAsync()
    {
        Progress(30, "Rassemblement des journaux");
        var path = await Task.Run(() => BugReport.Create(_e.Game, _e.Settings));
        Process.Start("explorer.exe", $"/select,\"{path}\"");
        _line.Text = "Rapport créé sur ce PC. Rien n'est envoyé : relisez-le, puis joignez-le vous-même à votre message.";
    }

    Task UninstallAsync()
    {
        var g = _e.NeedGame();
        if (!g.ModInstalled) throw new UserError("Le mod n'est pas installé.");
        if (!Ask("Retirer le mod de Savage Wind ?\n\nVos sauvegardes co-op restent dans le dossier « play ».")) return Task.CompletedTask;
        Backups.Create(g, "avant-retrait");
        Installer.Uninstall(g);
        _line.Text = "Mod retiré ; vos sauvegardes co-op sont gardées.";
        return Task.CompletedTask;
    }

    static void OpenPath(string path)
    {
        if (!Directory.Exists(path)) throw new UserError("Ce dossier n'existe pas encore : " + path);
        Process.Start(new ProcessStartInfo("explorer.exe", $"\"{path}\"") { UseShellExecute = false });
    }
}
