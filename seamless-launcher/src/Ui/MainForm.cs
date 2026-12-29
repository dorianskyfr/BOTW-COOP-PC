using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace SeamlessLauncher;

/// <summary>
/// Fenêtre du lanceur : bandeau des sections à gauche, page au centre, barre d'état en bas. Le travail est fait par Engine ;
/// les pages Jouer, Mes aventures, Mon profil et Installation sont dans Pages.cs.
/// </summary>
public sealed partial class MainForm : Form
{
    readonly Engine _e;
    readonly float _k;
    CancellationTokenSource _work;
    bool _loading, _busy, _closing;

    readonly SideBar _side = new();
    readonly Dictionary<string, (NavButton Tab, Panel Page)> _pages = new();
    const int Side = 204, PageW = 916;
    public const string Home = "Accueil", Play = "Héberger une aventure", Join = "Rejoindre un ami", Lobby = "Salon", Adventures = "Mes aventures", Multi = "Réseau et voix", Profile = "Mon profil", Setup = "Installation du jeu", Options = "Paramètres", Updates = "Mises à jour", News = "Actualités", Care = "Maintenance";

    // Accueil
    readonly Hero _hero = new();
    readonly StatusLine _status = new();
    readonly Label _statusMore = Muted(9.5f);
    readonly FlatButton _go = new() { Kind = FlatButton.Kinds.Primary, Text = "JOUER", Radius = 10 };
    readonly FlatButton _homeHost = new() { Text = "Héberger une partie", Radius = 10 }, _homeJoin = new() { Text = "Rejoindre un ami", Radius = 10 };
    readonly Label _lastTitle = new() { Tag = Localizer.Raw, AutoSize = false, Font = Theme.Font(12f, semibold: true), ForeColor = Theme.Text, UseMnemonic = false }, _last = Muted(9.5f);
    readonly Card _banner = new() { Visible = false };
    readonly Label _bannerText = new() { AutoSize = false, ForeColor = Theme.Text, Font = Theme.Font(9.5f, semibold: true) };
    Action _goAction;

    // Multijoueur
    readonly InputBox _port = new() { Placeholder = "47000" };
    readonly Label _netInfo = Muted(9f);
    readonly FlatButton _fw = new() { Text = "Autoriser le lanceur (pare-feu)" };

    // Paramètres
    readonly Dictionary<string, Control> _gameControls = new();
    readonly Toggle _min = new() { Text = "Réduire pendant la partie" };
    readonly Toggle _autoLaunch = new() { Text = "Jeu ouvert dès que l'hôte joue" };
    readonly Toggle _history = new() { Text = "Historique local des parties" };
    readonly Picker _language = new() { AccessibleName = "Langue du lanceur" };
    static readonly string[] Languages = { "auto", "fr", "en" };

    // Mises à jour
    readonly Picker _channel = new() { AccessibleName = "Canal des mises à jour" };
    readonly Toggle _auto = new() { Text = "Vérifier au lancement" };
    readonly RowList _parts;
    readonly FlatButton _update = new() { Kind = FlatButton.Kinds.Primary, Text = "Rechercher une mise à jour", Radius = 10 };
    readonly FlatButton _later = new() { Text = "Plus tard" };
    readonly FlatButton _rollback = new() { Text = "Revenir à la version précédente du mod" };
    readonly TextBox _news = TextArea();
    readonly Label _newsTitle = new() { AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(8.5f, semibold: true) };

    // Actualités
    readonly RowList _newsList;
    readonly TextBox _newsBody = TextArea();
    readonly Label _newsHead = new() { Tag = Localizer.Raw, AutoSize = false, Font = Theme.Font(13f, semibold: true), ForeColor = Theme.Text, UseMnemonic = false }, _newsWhen = Muted(8.5f);
    List<NewsItem> _newsItems = new();

    // Maintenance
    readonly TextBox _log = TextArea();

    // Barre d'état
    readonly ThinProgress _bar = new();
    readonly Label _line = new() { AutoSize = false, ForeColor = Theme.Muted, AutoEllipsis = true, Font = Theme.Font(9f), UseMnemonic = false };
    readonly FlatButton _cancel = new() { Text = "Annuler", Visible = false };
    readonly System.Windows.Forms.Timer _tick = new() { Interval = 1000 };

    static Label Muted(float size) => new() { AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(size), UseMnemonic = false };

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
        // Un petit écran (portable en 125 % ou 150 %) doit montrer toute la fenêtre.
        var area = Screen.PrimaryScreen.WorkingArea;
        _k = Math.Max(0.8f, Math.Min(_k, Math.Min(area.Width / 1130f, area.Height / 750f)));
        Text = AppPaths.AppName;
        BackColor = Theme.Bg;
        ForeColor = Theme.Text;
        Font = Theme.Font(10f);
        FormBorderStyle = FormBorderStyle.FixedSingle;
        MaximizeBox = false;
        StartPosition = FormStartPosition.CenterScreen;
        ClientSize = new Size(S(Side + PageW), S(710));
        Icon = Icon.ExtractAssociatedIcon(AppPaths.Exe);
        KeyPreview = true;

        _side.SetBounds(0, 0, S(Side), ClientSize.Height);
        _side.Head = S(150);
        _side.Logo = Logo.Draw(256);
        _side.Badge = Program.Version + (AppPaths.Portable ? " · portable" : "");
        Controls.Add(_side);
        _parts = new RowList(S(50));
        _advList = new RowList(S(56)) { Empty = "Aucune aventure pour l'instant.\n\nCréez-en une, ou importez une partie existante." };
        _playerList = new RowList(S(46)) { Empty = "Personne n'a encore rejoint cette aventure." };
        _memberList = new RowList(S(50));
        _ruleList = new RowList(S(40));
        _lobbyRules = new RowList(S(40));
        _newsList = new RowList(S(50)) { Empty = "Rien reçu pour l'instant.\n\nAppuyez sur « Actualiser » quand vous êtes connecté." };
        _packList = new RowList(S(38)) { Empty = "Aucun fichier pour l'instant." };

        BuildHome();
        BuildHost();
        BuildJoin();
        BuildLobby();
        BuildAdventures();
        BuildMulti();
        BuildProfile();
        BuildSetup();
        BuildOptions();
        BuildUpdates();
        BuildNews();
        BuildCare();
        BuildFooter();
        foreach (var kv in _pages)
        {
            var tab = kv.Value.Tab;
            tab.Click += (_, _) => ShowPage(kv.Key);
            _side.Controls.Add(tab);
        }
        PlaceTabs();
        Localizer.Apply(this);

        LoadForm();
        Log.Line += OnLog;
        HandleCreated += (_, _) => Theme.DarkTitleBar(Handle);
        FormClosing += OnClosing;
        FormClosed += (_, _) => { Log.Line -= OnLog; _tick.Dispose(); _e.LeaveSession(); };
        _tick.Tick += (_, _) => { RefreshLobby(); WatchOpenGame(); };
        _tick.Start();
        ShowPage(Home);
    }

    void OnClosing(object o, FormClosingEventArgs a)
    {
        if (!_closing && a.CloseReason == CloseReason.UserClosing)
        {
            var s = _e.Session;
            string why = s?.Game != null ? (s.Hosting ? "Le jeu est ouvert et la liaison avec vos amis passe par ce lanceur : le fermer les déconnecte.\n\nFermer quand même ?" : "Le jeu est ouvert et sa liaison avec l'hôte passe par ce lanceur : le fermer vous déconnecte, et la fin de votre partie ne serait envoyée qu'à la prochaine connexion.\n\nFermer quand même ?")
                : s != null && s.Hosting && s.Members.Count > 1 ? "Des joueurs sont dans votre salon. Fermer la partie ?"
                : _busy ? "Une opération est en cours. L'arrêter et quitter ?\n\nUne installation arrêtée reprendra là où elle en était." : null;
            if (why != null && !Ask(why)) { a.Cancel = true; return; }
        }
        _work?.Cancel();
        Commit();
    }

    /// <summary>Le salon n'a d'onglet que pendant une partie ; les autres se rangent à la suite, sans trou.</summary>
    void PlaceTabs()
    {
        int y = 156;
        foreach (var kv in _pages)
        {
            var tab = kv.Value.Tab;
            bool shown = kv.Key != Lobby || _e.Session != null;   // (Visible se lit « faux » tant que la fenêtre n'est pas ouverte)
            tab.Visible = shown;
            if (!shown) continue;
            tab.SetBounds(S(12), S(y), S(Side - 24), S(38));
            y += 42;
        }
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
        var l = new Label { Text = text, AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(8.5f, semibold: true), BackColor = parent.BackColor, UseMnemonic = false };
        l.SetBounds(S(x), S(y), S(w), S(18));
        parent.Controls.Add(l);
        return l;
    }

    Label Note(Control parent, string text, int x, int y, int w, int h, float size = 9f) => Put(parent, Muted(size), x, y, w, h, text);

    T Put<T>(Control parent, T c, int x, int y, int w, int h, string text = null) where T : Control
    {
        c.SetBounds(S(x), S(y), S(w), S(h));
        if (c is Label) c.BackColor = parent.BackColor;
        if (text != null) c.Text = text;
        parent.Controls.Add(c);
        return c;
    }

    FlatButton Button(Control parent, string text, int x, int y, int w, Func<Task> click, int h = 36)
    {
        var b = new FlatButton { Text = text };
        b.Click += async (_, _) => await Run(click);
        return Put(parent, b, x, y, w, h);
    }

    FlatButton Button(Control parent, string text, int x, int y, int w, Action click, int h = 36) => Button(parent, text, x, y, w, () => { click(); return Task.CompletedTask; }, h);

    /// <summary>Page de 916 × 640, titre compris ; ses cartes commencent à y = 66.</summary>
    Panel NewPage(string name, string subtitle)
    {
        var p = new Panel { BackColor = Theme.Bg, Visible = false };
        p.SetBounds(S(Side), 0, S(PageW), S(650));
        if (subtitle != null)
        {
            Put(p, new Label { AutoSize = false, Font = Theme.Font(17f, semibold: true), ForeColor = Theme.Text }, 22, 10, 860, 34, name);
            Note(p, subtitle, 24, 42, 860, 20, 9.5f);
        }
        Controls.Add(p);
        _pages[name] = (new NavButton { Text = name }, p);
        return p;
    }

    void BuildHome()
    {
        var page = NewPage(Home, null);
        _hero.Subtitle = "Breath of the Wild à plusieurs, sur PC — de 2 à 8 joueurs";
        _hero.Icon = Logo.Draw(256);
        Put(page, _hero, 0, 0, PageW, 170);
        Put(page, _banner, 24, 176, 868, 52);
        Put(_banner, _bannerText, 20, 8, 560, 36).TextAlign = ContentAlignment.MiddleLeft;
        Button(_banner, "Mettre à jour", 596, 8, 134, UpdateAsync);
        Button(_banner, "Plus tard", 740, 8, 110, Postpone);
        var left = NewCard(page, 24, 238, 560, 392);
        Put(left, _status, 22, 18, 516, 28);
        Put(left, _statusMore, 24, 50, 512, 58);
        _go.Font = Theme.Font(16f, FontStyle.Bold);
        Put(left, _go, 22, 116, 516, 72);
        Put(left, _homeHost, 22, 202, 252, 46);
        Put(left, _homeJoin, 286, 202, 252, 46);
        Note(left, "Vous fournissez votre propre copie du jeu : ni le lanceur ni le mod n'en contiennent un seul fichier. Projet amateur, sans lien avec Nintendo.", 24, 344, 512, 36, 8.5f);
        var right = NewCard(page, 600, 238, 292, 392);
        Caption(right, "DERNIÈRE AVENTURE", 20, 18);
        Put(right, _lastTitle, 20, 42, 252, 28);
        Put(right, _last, 20, 74, 252, 220);
        Button(right, "Voir mes aventures", 18, 336, 256, () => ShowPage(Adventures), 38);
        _go.Click += (_, _) => _goAction?.Invoke();
        _homeHost.Click += (_, _) => ShowPage(Play);
        _homeJoin.Click += (_, _) => { ShowPage(Join); _code.Box.Focus(); };
    }

    void BuildMulti()
    {
        var page = NewPage(Multi, "Tout se règle normalement tout seul. Les règles d'une partie se choisissent dans « Héberger une aventure ».");
        var left = NewCard(page, 24, 72, 430, 560);
        Caption(left, "CHAT VOCAL DU JEU (EXPÉRIMENTAL)", 22, 18);
        Put(left, GameToggle("coop_voice"), 22, 44, 386, 30);
        Note(left, "Vos amis proches de vous dans le jeu vous entendent. Rien n'est capté tant que ce réglage est coupé. Il n'a pas encore été essayé à deux.", 24, 78, 382, 60, 8.5f);
        Caption(left, "MICRO", 22, 150);
        Put(left, GamePicker("coop_voice_mode"), 24, 172, 240, 26);
        var right = NewCard(page, 470, 72, 422, 560);
        Caption(right, "MON RÉSEAU", 22, 18);
        Put(right, _netInfo, 24, 42, 376, 150);
        Caption(right, "PORT UDP PRÉFÉRÉ", 22, 204);
        Put(right, _port, 20, 224, 130, 36);
        Note(right, "Facultatif : utile seulement si vous l'avez déjà ouvert dans votre box.", 162, 224, 238, 50);
        Button(right, "Diagnostic réseau", 20, 282, 382, DiagnoseAsync, 40);
        Put(right, _fw, 20, 330, 382, 40).Click += async (_, _) => await Run(FirewallAsync);
        Note(right, "Aucun port à ouvrir dans la plupart des cas : les deux lanceurs se trouvent par le serveur de rendez-vous, puis se parlent directement. Si vos box l'empêchent, le serveur relaie la partie, chiffrée de bout en bout.\n\nLa liaison directe ne marche pas derrière toutes les box ni tous les opérateurs. Le relais ajoute un peu de latence.", 24, 384, 376, 160);
    }

    void BuildOptions()
    {
        var page = NewPage(Options, "Pris en compte au prochain lancement du jeu. Les autres réglages (commandes, son, image) sont dans le jeu, touche F1.");
        var video = NewCard(page, 24, 72, 560, 560);
        Caption(video, "AFFICHAGE DU JEU", 22, 18);
        int i = 0;
        foreach (var o in GameOption.Video)
        {
            int x = 24 + i % 2 * 262, yy = 48 + i / 2 * 62;
            Note(video, o.Label, x, yy, 250, 18, 8.5f);
            Put(video, GamePicker(o.Key), x, yy + 20, 246, 26);
            i++;
        }
        var app = NewCard(page, 600, 72, 292, 560);
        Caption(app, "LANCEUR", 20, 18);
        Put(app, _min, 20, 46, 260, 30);
        Put(app, _autoLaunch, 20, 82, 268, 30);
        Put(app, _history, 20, 118, 260, 30);
        Note(app, "Pendant une partie, la liaison passe par le lanceur : gardez-le ouvert, réduit si vous voulez.", 20, 160, 252, 60, 8.5f);
        Caption(app, "DOSSIERS", 20, 240);
        Button(app, "Dossier du jeu", 18, 262, 256, () => OpenPath(_e.NeedGame().Dir));
        Button(app, "Données du lanceur", 18, 306, 256, () => OpenPath(AppPaths.Data));
        Button(app, "Mes aventures (fichiers)", 18, 350, 256, () => OpenPath(Adventure.Root));
        Caption(app, "LANGUE DU LANCEUR", 20, 408);
        _language.Items.AddRange(new object[] { Lang.T("Automatique (Windows)"), "Français", "English" });
        Put(app, _language, 20, 430, 252, 26);
        _language.SelectedIndexChanged += (_, _) => ChangeLanguage();
        BuildReports(video);
    }

    void BuildUpdates()
    {
        var page = NewPage(Updates, "Le lanceur se met à jour lui-même, au même endroit. Vos aventures, votre profil et vos réglages ne sont jamais touchés.");
        var left = NewCard(page, 24, 72, 470, 560);
        Caption(left, "COMPOSANTS", 22, 18);
        Put(left, _parts, 18, 40, 434, 268);
        Put(left, _update, 20, 322, 320, 46).Click += async (_, _) => await Run(UpdateAsync);
        Put(left, _later, 350, 322, 100, 46).Click += (_, _) => Postpone();
        Caption(left, "CANAL", 22, 386);
        _channel.Items.AddRange(new object[] { Lang.T("Stable"), Lang.T("Bêta (conseillé)"), Lang.T("Développement") });
        Put(left, _channel, 22, 408, 228, 26);
        Put(left, _auto, 262, 406, 202, 30);
        Put(left, _rollback, 20, 454, 430, 38).Click += async (_, _) => await Run(RollbackAsync);
        Note(left, "Chaque version est signée par le projet et vérifiée fichier par fichier. Rien ne s'installe pendant une partie. Si le nouveau lanceur ne s'ouvre pas, l'ancien revient tout seul.", 24, 502, 426, 50, 8.5f);
        var right = NewCard(page, 510, 72, 382, 560);
        Put(right, _newsTitle, 20, 18, 342, 20);
        Put(right, _news, 20, 44, 350, 500);
    }

    void BuildNews()
    {
        var page = NewPage(News, "Les versions publiées et ce qu'elles changent.");
        var left = NewCard(page, 24, 72, 320, 560);
        Caption(left, "VERSIONS", 22, 18);
        Put(left, _newsList, 14, 42, 292, 420);
        Button(left, "Actualiser", 20, 474, 280, async () => { await _e.CheckAsync(_work.Token); LoadNews(seen: true); });
        Put(left, _newsWhen, 22, 520, 280, 30);
        var right = NewCard(page, 360, 72, 532, 560);
        Put(right, _newsHead, 22, 16, 490, 28);
        Put(right, _newsBody, 22, 54, 496, 490);
        _newsList.SelectedIndexChanged += (_, _) => ShowNews();
        LoadNews(seen: false);
    }

    /// <summary>Remplit la page depuis la dernière liste reçue. Un point signale une version que le joueur n'a pas encore lue.</summary>
    void LoadNews(bool seen)
    {
        _newsItems = NewsItem.Kept(_e.Settings.Channel);
        _newsList.Fill(_newsItems.Select(n => new Row { Key = n.Version, Title = n.Version, Raw = true, Detail = n.Date == default ? "" : n.Date.ToLocalTime().ToString("d MMMM yyyy", Lang.Culture), Right = n.Version == Program.Version ? "installée" : n.Beta ? "bêta" : "stable", Dot = n.Version == Program.Version ? Theme.Ok : Color.Empty }));
        _newsWhen.Text = NewsItem.KeptAt == DateTime.MinValue ? "" : "Liste reçue " + Ago(NewsItem.KeptAt) + ".";
        var top = _newsItems.FirstOrDefault()?.Version ?? "";
        if (seen && top != "" && _e.Settings.NewsSeen != top) { _e.Settings.NewsSeen = top; _e.Settings.Save(); }
        _pages[News].Tab.Mark = top != "" && _e.Settings.NewsSeen != top; _pages[News].Tab.Invalidate();
        ShowNews();
    }

    void ShowNews()
    {
        var n = _newsItems.FirstOrDefault(x => x.Version == _newsList.Current?.Key);
        _newsHead.Text = n == null ? "" : n.Title != "" ? n.Title : n.Version;
        _newsBody.Text = n == null ? "" : n.Text == "" ? Lang.T("Cette version n'a pas de notes.") : n.Text.Replace("\n", "\r\n");
    }

    void BuildCare()
    {
        var page = NewPage(Care, "Vérifier, réparer, et rassembler ce qu'il faut pour signaler un problème.");
        var left = NewCard(page, 24, 72, 300, 560);
        Caption(left, "FICHIERS DU MOD", 20, 18);
        Button(left, "Vérifier les fichiers", 18, 40, 264, VerifyAsync);
        Button(left, "Réparer l'installation", 18, 82, 264, RepairAsync);
        Button(left, "Retirer le mod", 18, 124, 264, UninstallAsync);
        Caption(left, "ANCIENNE PARTIE CO-OP (BÊTA 1 ET 2)", 20, 182, 270);
        Button(left, "Sauvegarder ce profil", 18, 204, 264, BackupNow);
        Button(left, "Restaurer ce profil…", 18, 246, 264, RestoreDialog);
        Note(left, "Les aventures ont leurs propres copies (page Mes aventures).", 20, 288, 262, 34, 8.5f);
        Caption(left, "AIDE", 20, 340);
        Button(left, "Créer un rapport de bug", 18, 362, 264, ReportAsync);
        Button(left, "Journaux", 18, 404, 264, () => OpenPath(AppPaths.Data));
        Note(left, "Un rapport reste sur ce PC : pseudo, adresses, mots de passe et codes y sont masqués, et il ne contient ni clés, ni sauvegardes, ni fichiers du jeu.", 20, 450, 262, 80, 8.5f);
        var right = NewCard(page, 340, 72, 552, 560);
        Caption(right, "JOURNAL", 20, 18);
        Put(right, _log, 20, 42, 520, 504);
        _log.Font = new Font("Consolas", 9f);
    }

    void BuildFooter()
    {
        Put(this, _bar, Side + 24, 656, 868, 4);
        Put(this, _line, Side + 24, 668, 740, 24);
        Put(this, _cancel, Side + 782, 666, 110, 30);
        _cancel.Click += (_, _) => { _work?.Cancel(); _line.Text = "Arrêt en cours…"; };
    }

    Toggle GameToggle(string key)
    {
        var t = new Toggle { Text = GameOption.All.First(x => x.Key == key).Label };
        _gameControls[key] = t;
        return t;
    }

    Picker GamePicker(string key)
    {
        var o = GameOption.All.First(x => x.Key == key);
        var p = new Picker { AccessibleName = o.Label };
        // (les noms de langues restent ceux que leurs locuteurs lisent)
        foreach (var (_, text) in o.Choices) p.Items.Add(Lang.T(text));
        _gameControls[key] = p;
        return p;
    }

    // ---- État ----

    public IEnumerable<string> PageNames => _pages.Keys;
    internal string ReportsUrl => _e.Reports.Url;

    public void ShowPage(string name)
    {
        Commit();
        // Pendant une partie, héberger et rejoindre mènent au salon : on ne peut en ouvrir qu'une.
        if (name == Play || name == Join) { if (_e.Session != null) name = Lobby; }
        foreach (var kv in _pages)
        {
            kv.Value.Page.Visible = kv.Key == name;
            kv.Value.Tab.Selected = kv.Key == name;
            kv.Value.Tab.Invalidate();
        }
        if (name == News) LoadNews(seen: true);
        if (name == Adventures) LoadAdventures(null);
        if (name == Play) LoadPlayPicker();
        if (name == Join) _joinNick.Text = _e.Settings.Nickname;
        PlaceTabs();
        RefreshAll();
    }

    void LoadForm()
    {
        _loading = true;
        var s = _e.Settings;
        _port.Text = s.Port.ToString();
        _language.SelectedIndex = Math.Max(0, Array.IndexOf(Languages, s.Language));
        _channel.SelectedIndex = s.Channel switch { "stable" => 0, "dev" => 2, _ => 1 };
        _auto.On = s.CheckUpdates; _min.On = s.MinimizeOnPlay; _autoLaunch.On = s.AutoLaunch; _history.On = s.KeepHistory;
        _nick.Text = _joinNick.Text = s.Nickname; _code.Text = s.LastCode;
        LoadGameControls();
        LoadSetup();
        _loading = false;
    }

    void LoadGameControls()
    {
        var gs = new GameSettings(_e.Settings);
        foreach (var o in GameOption.All)
        {
            if (!_gameControls.TryGetValue(o.Key, out var c)) continue;
            var v = gs.Get(o);
            if (c is Toggle t) { t.On = v == "1"; continue; }
            var p = (Picker)c;
            int i = Array.FindIndex(o.Choices, x => x.Value == v);
            // Valeur réglée dans le jeu et inconnue d'ici : montrée telle quelle, jamais écrasée.
            while (p.Items.Count > o.Choices.Length) p.Items.RemoveAt(p.Items.Count - 1);
            if (i < 0) { p.Items.Add("Réglé dans le jeu : " + v); i = p.Items.Count - 1; }
            p.SelectedIndex = i;
        }
    }

    /// <summary>Lit les champs, les corrige si besoin et les enregistre.</summary>
    void Commit()
    {
        if (_loading || _channel.SelectedIndex < 0) return;
        var s = _e.Settings;
        s.Nickname = LauncherSettings.CleanName(_nick.Text);
        if (_language.SelectedIndex >= 0) s.Language = Languages[_language.SelectedIndex];
        if (int.TryParse(_port.Text, out var port) && port >= 1024 && port <= 65535) s.Port = port;
        else _port.Text = s.Port.ToString();
        s.Channel = _channel.SelectedIndex switch { 0 => "stable", 2 => "dev", _ => "beta" };
        s.CheckUpdates = _auto.On; s.MinimizeOnPlay = _min.On; s.AutoLaunch = _autoLaunch.On; s.KeepHistory = _history.On;
        try
        {
            var gs = new GameSettings(s);
            foreach (var o in GameOption.All)
            {
                if (!_gameControls.TryGetValue(o.Key, out var c)) continue;
                if (c is Toggle t) gs.Set(o, t.On ? "1" : "0");
                else if (((Picker)c).SelectedIndex is var i && i >= 0 && i < o.Choices.Length) gs.Set(o, o.Choices[i].Value);
            }
            if (!GameInstall.GameRunning()) gs.Flush();
            s.Save();
        }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is ArgumentException) { Log.Write("réglages non enregistrés : " + e.Message); }
    }

    string Problem()
    {
        try { return _e.Game == null ? "Le jeu n'est pas encore installé" : _e.Game.Problem(); }
        catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is ArgumentException || e is NotSupportedException) { return "Dossier illisible : " + e.Message; }
    }

    bool HasUpdate => _e.LauncherUpdate || Problem() == null && _e.UpdateAvailable;

    void RefreshAll()
    {
        var s = _e.Settings;
        string problem = Problem(), installed = problem == null ? _e.Installed : "";
        var session = _e.Session;
        bool update = HasUpdate;
        void State(Color c, string t, string more, string button, Action go) { (_status.Dot, _status.Text, _statusMore.Text, _go.Text, _goAction) = (c, t, more, button, go); }
        if (session?.Game != null) State(Theme.Sheikah, "Partie en cours", "« " + session.Title + " ». Gardez le lanceur ouvert : la liaison avec les autres joueurs passe par lui.", "VOIR LE SALON", () => ShowPage(Play));
        else if (session != null) State(Theme.Sheikah, "Salon ouvert", "« " + session.Title + " », " + session.Members.Count + " joueur(s).", "REVENIR AU SALON", () => ShowPage(Lobby));
        else if (_orphan) State(Theme.Sheikah, "Le jeu est encore ouvert", "Ce lanceur n'est plus relié à cette partie. Sauvegardez dans le jeu et fermez-le, puis rouvrez l'aventure ou rejoignez de nouveau.", "VÉRIFIER DE NOUVEAU", () => WatchOpenGame(true));
        else if (problem != null) State(Theme.Warn, Lang.T(problem).Split('.', ':')[0], GameSetup.Unfinished() != null ? "Une installation est commencée : elle reprendra là où elle s'était arrêtée." : "L'assistant prépare tout à partir de votre propre copie du jeu : base, mise à jour 1.9.0 et DLC.", GameSetup.Unfinished() != null ? "REPRENDRE L'INSTALLATION" : "INSTALLER LE JEU", () => ShowPage(Setup));
        else if (s.Nickname == "") State(Theme.Warn, "Il reste à choisir votre pseudo", "C'est le nom que verront les autres joueurs, au-dessus de votre personnage.", "CHOISIR MON PSEUDO", () => { ShowPage(Profile); _nick.Box.Focus(); });
        else State(Theme.Ok, "Prêt à jouer", installed == "" ? "Le mod sera installé au premier lancement." : "Bonjour " + s.Nickname + ". Mod " + installed + ".", "JOUER", () => ShowPage(Play));
        _go.Enabled = !_busy || session != null;
        _banner.Visible = update && s.Postponed != _e.Newest;
        _bannerText.Text = $"La version {_e.Newest} est disponible. Tous les joueurs doivent avoir la même.";
        _pages[Updates].Tab.Mark = update; _pages[Updates].Tab.Invalidate();
        _pages[Setup].Tab.Mark = problem != null; _pages[Setup].Tab.Invalidate();
        _pages[Lobby].Tab.Mark = session != null; _pages[Lobby].Tab.Invalidate();

        _update.Text = _e.LauncherUpdate || update ? "Installer la version " + _e.Newest : "Rechercher une mise à jour";
        _update.Enabled = !_busy && session == null;
        _later.Visible = update && s.Postponed != _e.Newest;
        _rollback.Enabled = !_busy && _e.CanRollback && session == null;
        _rollback.Text = _e.CanRollback ? "Revenir au mod " + s.PreviousVersion : "Aucune version précédente du mod";
        var latest = _e.Latest;
        string Net_ = _e.Rendezvous == "" ? "aucun serveur connu" : "serveur de rendez-vous du projet";
        _parts.Fill(new[]
        {
            new Row { Key = "l", Title = "Lanceur", Detail = "installé " + Program.Version, Right = latest?.Launcher == null ? "" : "publié " + latest.Version, Dot = _e.LauncherUpdate ? Theme.Warn : Theme.Ok },
            new Row { Key = "m", Title = "Mod BOTW Seamless Coop", Detail = installed == "" ? "pas encore installé" : "installé " + installed, Right = latest == null ? "" : "publié " + latest.Version, Dot = installed == "" ? Theme.Muted : _e.UpdateAvailable ? Theme.Warn : Theme.Ok },
            new Row { Key = "c", Title = "Savage Wind Co-op", Detail = "compris dans le mod" + (latest?.CoopVersion is { Length: > 0 } c ? ", version " + c : ""), Right = _e.Protocol == 0 ? "" : "protocole " + _e.Protocol, Dot = installed == "" ? Theme.Muted : Theme.Ok },
            new Row { Key = "s", Title = "Moteur Savage Wind", Detail = SavageWind.Version + ", seule version compatible avec ce mod", Dot = problem == null ? Theme.Ok : Theme.Muted },
            new Row { Key = "n", Title = "Réseau", Detail = Net_, Dot = _e.Rendezvous == "" ? Theme.Warn : Theme.Ok },
        });
        ReleaseInfo news = latest;
        // (le paquet livré avec le lanceur peut dater : ses nouveautés ne sont plus celles du mod en place)
        try { news ??= VersionStore.Bundled()?.Info is { } b && (installed == "" || SemVer.Parse(b.Version).CompareTo(SemVer.Parse(installed)) >= 0) ? b : null; } catch (Exception e) when (e is IOException || e is FormatException || e is UserError) { }
        _newsTitle.Text = news == null ? "NOUVEAUTÉS" : "NOUVEAUTÉS DE LA VERSION " + news.Version.ToUpperInvariant();
        _news.Text = news == null ? Lang.T("Aucune version publiée connue sur ce canal pour l'instant.") : news.Notes.Replace("\r\n", "\n").Replace("\n", "\r\n");

        if (_pages[Home].Page.Visible)
        {
            var a = Adventure.All().FirstOrDefault();
            _lastTitle.Text = a?.Name ?? Lang.T("Aucune");
            _last.Text = a == null ? "Créez votre première aventure, ou rejoignez celle d'un ami avec son code." : Describe(a);
        }
        if (_pages[Multi].Page.Visible)
        {
            var l = Net.LocalAddresses();
            _netInfo.Text = l.Count == 0 ? "Aucun réseau détecté sur ce PC." : string.Join("\n", l.Select(x => $"{x.Kind} : {x.Ip} ({x.Adapter})").Take(4))
                + "\n\nServeur de rendez-vous : " + (_e.Rendezvous == "" ? "pas encore connu. Il est annoncé avec les mises à jour ; en attendant, un code long marche en réseau local." : "connu. Il ne voit ni vos sauvegardes, ni le contenu de la partie.");
        }
        if (_pages[Options].Page.Visible) RefreshReports();
        RefreshProfile();
        RefreshSetup();
        RefreshLobby();
    }

    void OnLog(string line)
    {
        if (!IsHandleCreated || IsDisposed) return;
        try { BeginInvoke(new Action(() => _log.AppendText($"{DateTime.Now:HH:mm:ss}  {line}\r\n"))); } catch (InvalidOperationException) { }
    }

    void Progress(int value, string text)
    {
        if (!IsHandleCreated || IsDisposed) return;
        try { BeginInvoke(new Action(() => { _bar.Value = value; _line.Text = text; SetupProgress(value, text); })); } catch (InvalidOperationException) { }
    }

    // ---- Actions ----

    async Task<bool> Run(Func<Task> work)
    {
        if (_busy) { _line.Text = "Une opération est déjà en cours."; return false; }
        _busy = true;
        _work = new CancellationTokenSource();
        _cancel.Visible = true;
        _line.Text = "";
        bool ok = false;
        try { Commit(); RefreshAll(); await work(); ok = true; }
        catch (OperationCanceledException) { _line.Text = "Opération annulée."; }
        catch (Exception e) when (!(e is OutOfMemoryException))
        {
            Log.Write("erreur : " + e.GetBaseException().GetType().Name + " — " + e.Message.Split('\n')[0]);
            var plain = e is UserError ? e.Message : GameInstall.Explain(e);
            _line.Text = (plain ?? e.Message).Split('\n')[0];
            if (!IsDisposed) MessageBox.Show(this, Lang.T(plain ?? "Erreur inattendue : " + e.Message + "\n\nLe détail est dans le journal du lanceur."), Text, MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }
        finally
        {
            _busy = false;
            _work.Dispose();
            _work = null;
            if (!IsDisposed)
            {
                _cancel.Visible = false;
                _bar.Value = 0;
                RefreshAll();
            }
        }
        return ok;
    }

    bool _orphan;   // un jeu tourne sans que ce lanceur tienne sa partie (lanceur fermé puis rouvert, par exemple)
    int _ticks;

    /// <summary>Retrouve un jeu resté ouvert et le montre « en partie » ; on attend qu'il se ferme, on ne le ferme jamais.</summary>
    void WatchOpenGame(bool now = false)
    {
        if (!now && _ticks++ % 3 != 0) return;
        bool open = _e.Session == null && !_busy && GameInstall.GameRunning();
        if (open == _orphan || _busy) return;
        _orphan = open;
        Log.Write(open ? "un jeu est déjà ouvert, sans partie dans ce lanceur" : "le jeu resté ouvert s'est fermé");
        if (!open)
            try { if (_e.Game != null && _e.Game.Problem() == null) { GameSetup.RecoverLib(_e.Game.Dir); Installer.Recover(_e.Game); } }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { Log.Write("reprise après le jeu : " + e.Message); }
        RefreshAll();
    }

    bool Ask(string text) => MessageBox.Show(this, Lang.T(text), Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) == DialogResult.Yes;

    public async Task StartupAsync(bool updated)
    {
        try
        {
            if (_e.Game != null) GameSetup.RecoverLib(_e.Game.Dir);
            if (_e.Game != null && _e.Game.Problem() == null && Installer.Recover(_e.Game)) _line.Text = "Une installation interrompue a été annulée ; l'ancienne version est en place.";
            var r = SelfUpdate.Finish(AppPaths.Exe);
            for (int i = 0; updated && r == null && i < 40; i++) { await Task.Delay(250); r = SelfUpdate.Finish(AppPaths.Exe); }
            if (r is { Error: not "" } bad)
            {
                if (bad.Error == SelfUpdate.DoesNotOpen) { _e.Settings.Refused = bad.To; _e.Settings.Save(); }
                _line.Text = $"La version {bad.To} du lanceur n'a pas pu être installée : {bad.Error}. L'ancienne est toujours là.";
            }
            else if (r is { } good) { _line.Text = "Lanceur mis à jour : version " + Program.Version + "."; SelfUpdate.RefreshRegistry(); }
            if (_e.Game == null && GameSetup.Unfinished() == null)
            {
                // Un Savage Wind déjà prêt sur ce PC est repris : rien à réinstaller.
                var found = await Task.Run(() => GameInstall.Find(CancellationToken.None).FirstOrDefault(d => new GameInstall(d) is var g && g.Problem() == null && SavageWind.GameLibs.Contains(g.GameLibId)));
                if (found != null && _e.Game == null && !IsDisposed && Ask($"Un Savage Wind prêt à l'emploi est déjà sur ce PC :\n\n{found}\n\nL'utiliser ? Le mod s'installera dans un dossier à part ; vos sauvegardes solo ne seront pas touchées."))
                {
                    _e.Settings.GameDir = found;
                    _e.Settings.Save();
                }
            }
            if (IsDisposed) return;
            _e.Reports.Request("quit");   // (rapports restés depuis la dernière fois, plantage compris)
            WatchOpenGame(true);
            RefreshAll();
            if (!_e.Settings.CheckUpdates && !updated) return;
            using var stop = new CancellationTokenSource(TimeSpan.FromSeconds(30));
            await _e.CheckAsync(stop.Token);
            _e.Reports.Request("quit");   // (l'adresse vient peut-être d'arriver)
            if (!IsDisposed) LoadNews(_pages[News].Page.Visible);
            // Le joueur a déjà accepté cette version : le mod suit son lanceur sans nouvelle question.
            if (updated && r is { Error: "" } && Problem() == null && _e.Installed != "" && _e.UpdateAvailable && !_busy) await Run(UpdateAsync);
        }
        catch (Exception e) when (e is UserError || e is IOException || e is UnauthorizedAccessException || e is OperationCanceledException || e is FormatException) { Log.Write("mise à jour non vérifiée : " + e.Message); }
        if (!IsDisposed) RefreshAll();
    }

    /// <summary>La langue vaut pour tous les textes : le lanceur redémarre pour en changer, ou au prochain lancement.</summary>
    void ChangeLanguage()
    {
        if (_loading || _language.SelectedIndex < 0) return;
        Commit();
        bool english = Lang.WouldBeEnglish(_e.Settings.Language);
        if (english == Lang.English) return;
        // La question est posée dans la langue que le joueur vient de choisir.
        string In(string t) => english ? Lang.InEnglish(t) : t;
        if (_busy || _e.Session != null) { MessageBox.Show(this, In("La langue changera au prochain démarrage du lanceur."), Text, MessageBoxButtons.OK, MessageBoxIcon.Information); return; }
        if (MessageBox.Show(this, In("Redémarrer le lanceur maintenant pour changer de langue ?"), Text, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
        Program.ReleaseSingleInstance();
        Process.Start(new ProcessStartInfo(AppPaths.Exe) { UseShellExecute = false });
        _closing = true;
        Close();
    }

    void Postpone()
    {
        _e.Settings.Postponed = _e.Newest;
        _e.Settings.Save();
        RefreshAll();
        _line.Text = "D'accord. La mise à jour reste proposée dans « Mises à jour ».";
    }

    async Task UpdateAsync()
    {
        string offline = null;
        Progress(3, "Recherche d'une mise à jour");
        try { await _e.CheckAsync(_work.Token); }
        catch (UserError e) { offline = e.Message; }
        if (_e.LauncherUpdate)
        {
            // Le lanceur d'abord : c'est le nouveau qui sait installer le nouveau mod.
            await _e.UpdateLauncherAsync(Progress, _work.Token);
            _closing = true;
            Close();
            return;
        }
        if (Problem() != null || _e.Installed != "" && !_e.UpdateAvailable)
        {
            if (offline != null) throw new UserError(offline);
            _line.Text = _e.Latest == null ? "Aucune version publiée sur ce canal pour l'instant." : "Vous avez déjà la dernière version.";
            return;
        }
        RefreshAll();   // (les nouveautés se lisent derrière la question)
        if (!Consent()) return;
        bool engine = _e.EngineUpgrade;
        if (engine && !Ask($"Cette version utilise un moteur plus récent, Savage Wind {SavageWind.Version}.\n\nLe lanceur va le télécharger chez son auteur, puis adapter le jeu à ce PC : 10 à 40 minutes, une seule fois. Vos aventures et vos sauvegardes ne changent pas."
            + (GameSetup.Ours(_e.NeedGame().Dir) ? "" : "\n\nCe Savage Wind n'a pas été installé par ce lanceur : il sera mis à niveau dans son dossier, y compris pour jouer en solo.") + "\n\nContinuer maintenant ?"))
        {
            _line.Text = "Mise à jour remise à plus tard. Tous les joueurs doivent avoir la même version.";
            return;
        }
        await _e.InstallAsync(Progress, _work.Token, engine);
        _line.Text = "Mod " + _e.Installed + " installé.";
    }

    /// <summary>Première pose du mod dans un Savage Wind que le joueur avait déjà : on dit où, et on attend son accord.</summary>
    bool Consent()
    {
        var g = _e.NeedGame();
        return g.ModInstalled || Ask($"Installer le mod dans ce nouveau dossier ?\n\n{g.ModDir}\n\nSavage Wind et ses sauvegardes ne sont pas modifiés.");
    }

    async Task RepairAsync()
    {
        if (!Consent()) return;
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
        if (!Ask($"Revenir au mod {_e.Settings.PreviousVersion} ?\n\nVos aventures sont gardées. Tous les joueurs doivent avoir la même version.")) return;
        await _e.RollbackAsync(Progress, _work.Token);
        _line.Text = "Mod " + _e.Installed + " remis en place.";
    }

    async Task DiagnoseAsync()
    {
        Progress(20, "Diagnostic réseau (quelques secondes)");
        var exe = _e.Game != null && _e.Game.ModInstalled ? _e.Game.GameExe : null;
        var r = await Net.DiagnoseAsync(exe, _e.Settings.Port, _work.Token);
        r.Add(await _e.TestRendezvousAsync(_work.Token));
        ShowPage(Care);
        _log.AppendText("\r\n" + Lang.T("Diagnostic réseau") + "\r\n" + string.Join("\r\n", r.Select(x => (x.Level == "good" ? "  OK   " : x.Level == "warn" ? "  Info " : Lang.T("  NON  ")) + Lang.T(x.Text))) + "\r\n");
        _line.Text = r.Any(x => x.Level == "bad") ? "Le diagnostic a trouvé un blocage : voir le journal." : "Diagnostic terminé : voir le journal.";
    }

    async Task FirewallAsync()
    {
        if (!Ask("Ajouter au pare-feu Windows une règle qui laisse entrer ce lanceur, et lui seul, en UDP ?\n\nWindows va demander l'accord d'un administrateur. C'est rarement nécessaire.")) return;
        bool ok = await Task.Run(() => Net.AllowInFirewall(AppPaths.Exe));
        _line.Text = ok ? "Règle ajoutée." : "Règle non ajoutée (refusée ou annulée).";
    }

    void BackupNow()
    {
        var p = Backups.Create(_e.NeedGame(), "manuelle");
        _line.Text = p == null ? "Aucune partie d'une ancienne version ici." : "Profil sauvegardé : " + Path.GetFileName(p);
    }

    void RestoreDialog()
    {
        var g = _e.NeedGame();
        using var d = new OpenFileDialog { Title = Lang.T("Choisissez la copie à restaurer"), InitialDirectory = Directory.Exists(AppPaths.Backups) ? AppPaths.Backups : AppPaths.Data, Filter = Lang.T("Copies du profil (*.zip)|*.zip") };
        if (d.ShowDialog(this) != DialogResult.OK || !Ask("Remplacer l'ancien profil co-op par cette copie ?\n\nLe profil actuel est d'abord copié, vous pourrez revenir en arrière.")) return;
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

    void UninstallAsync()
    {
        var g = _e.NeedGame();
        if (!g.ModInstalled) throw new UserError("Le mod n'est pas installé.");
        if (_e.Session != null) throw new UserError("Quittez d'abord la partie.");
        if (!Ask("Retirer le mod de Savage Wind ?\n\nVos aventures et vos sauvegardes co-op sont gardées.")) return;
        Backups.Create(g, "avant-retrait");
        Installer.Uninstall(g);
        _line.Text = "Mod retiré ; vos sauvegardes sont gardées.";
    }

    static void OpenPath(string path)
    {
        if (!Directory.Exists(path)) throw new UserError("Ce dossier n'existe pas encore : " + path);
        Process.Start(new ProcessStartInfo("explorer.exe", $"\"{path}\"") { UseShellExecute = false });
    }
}
