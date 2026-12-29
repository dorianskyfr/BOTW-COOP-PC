using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Linq;
using System.Net;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace SeamlessLauncher;

public sealed partial class MainForm
{
    // ---- Héberger, rejoindre, salon ----

    Panel _lobby;
    readonly InputBox _joinNick = new() { Placeholder = "Le nom que verront les autres" };
    readonly RowList _lobbyRules;
    readonly Label _lobbyRulesTitle = new() { AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(8.5f, semibold: true), UseMnemonic = false };
    string _shownRules = "";
    readonly Picker _pick = new() { AccessibleName = "Aventure à ouvrir" };
    readonly Label _pickInfo = Muted(9f);
    readonly Picker _max = new() { AccessibleName = "Nombre maximum de joueurs" };
    readonly InputBox _hostPass = new() { Placeholder = "Facultatif" };
    readonly Toggle _open = new() { Text = "Nouveaux joueurs admis", On = true };
    readonly InputBox _code = new() { Placeholder = "ABC234-DEFGH-JKLMN" };
    readonly InputBox _joinPass = new() { Placeholder = "Seulement si l'hôte en a mis un" };
    List<Adventure> _choices = new();

    readonly Label _lobbyTitle = new() { Tag = Localizer.Raw, AutoSize = false, Font = Theme.Font(15f, semibold: true), ForeColor = Theme.Text, UseMnemonic = false, AutoEllipsis = true };
    readonly StatusLine _lobbyState = new();
    readonly TextBox _lobbyCode = new() { ReadOnly = true, BorderStyle = BorderStyle.None, BackColor = Theme.Surface, ForeColor = Theme.Accent, Font = new Font("Consolas", 19f, FontStyle.Bold), TextAlign = HorizontalAlignment.Center, AccessibleName = "Code de session" };
    readonly FlatButton _copy = new() { Text = "Copier le code" };
    readonly Label _codeNote = Muted(8.5f);
    readonly FlatButton _launch = new() { Kind = FlatButton.Kinds.Primary, Text = "LANCER LE JEU", Radius = 10 };
    readonly FlatButton _leave = new() { Kind = FlatButton.Kinds.DangerGhost, Text = "Quitter la partie" };
    readonly FlatButton _kick = new() { Text = "Retirer" }, _block = new() { Text = "Bloquer" };
    readonly RowList _memberList;
    readonly Label _saveNote = Muted(9f);
    bool _launched;
    IPAddress _external;

    // Règles de l'aventure choisie
    readonly Picker _mode = new() { AccessibleName = "Mode de coopération" };
    readonly Label _pitch = Muted(9.5f);
    readonly RowList _ruleList;
    readonly Card _advanced = new() { Visible = false };
    readonly FlatButton _more = new() { Text = "Réglages avancés" };
    readonly Toggle _progress = new() { Text = "Progression commune" }, _loot = new() { Text = "Butin unique à partager" }, _scenes = new() { Text = "Cinématiques communes" }, _invites = new() { Text = "Invitations aux combats de boss" },
        _moon = new() { Text = "Lune de sang commune" }, _voices = new() { Text = "Voix de Zelda pour tous" }, _hurt = new() { Text = "Dégâts entre joueurs" };
    bool _ruling;

    static Label Heading() => new() { AutoSize = false, Font = Theme.Font(13f, semibold: true), ForeColor = Theme.Text };

    void BuildHost()
    {
        var page = NewPage(Play, "Votre PC garde le monde et le personnage de chacun. Vos amis rejoignent avec un code.");
        var left = NewCard(page, 24, 72, 400, 560);
        Caption(left, "AVENTURE", 22, 18);
        Put(left, _pick, 22, 40, 236, 28);
        Button(left, "Nouvelle…", 268, 36, 112, () => { if (CreateAdventure() is { } a) { LoadPlayPicker(a.Id); } }, 34);
        Put(left, _pickInfo, 22, 78, 358, 74);
        Caption(left, "JOUEURS AU PLUS", 22, 164, 160);
        for (int i = 2; i <= 8; i++) _max.Items.Add(Lang.T(i + " joueurs"));
        Put(left, _max, 22, 186, 150, 28);
        Put(left, _open, 184, 184, 208, 30);
        Caption(left, "MOT DE PASSE", 22, 230);
        Put(left, _hostPass, 20, 250, 360, 36);
        Note(left, "En plus du code. À donner à vos amis par un autre moyen.", 22, 292, 358, 20, 8.5f);
        Put(left, _hurt, 20, 326, 360, 30);
        Note(left, "Vos coups et vos flèches blessent aussi vos amis.", 22, 356, 358, 20, 8.5f);
        var host = Put(left, new FlatButton { Kind = FlatButton.Kinds.Primary, Text = "OUVRIR LA PARTIE", Radius = 10, Font = Theme.Font(12.5f, FontStyle.Bold) }, 20, 414, 360, 60);
        host.Click += async (_, _) => await Run(HostAsync);
        Note(left, "Seul ou à plusieurs, c'est le même bouton : vos amis peuvent arriver plus tard.", 22, 486, 358, 40);

        var right = NewCard(page, 440, 72, 452, 560);
        Caption(right, "MODE DE COOPÉRATION", 22, 18);
        foreach (CoopMode m in Enum.GetValues(typeof(CoopMode))) _mode.Items.Add(Lang.T(Rules.NameOf(m) + (m == CoopMode.Seamless ? " (conseillé)" : "")));
        Put(right, _mode, 22, 40, 236, 28);
        Put(right, _more, 268, 36, 164, 34).Click += (_, _) => ShowAdvanced(!_advanced.Visible);
        Put(right, _pitch, 22, 80, 410, 44);
        Put(right, _ruleList, 14, 130, 424, 418);
        // Mêmes dimensions que la liste : les réglages avancés la remplacent, rien ne se chevauche.
        Put(right, _advanced, 14, 130, 424, 418);
        int y = 10;
        void Row(Toggle t, string note) { Put(_advanced, t, 10, y, 400, 30); Note(_advanced, note, 12, y + 30, 396, 32, 8.5f); y += 67; }
        Row(_progress, "Quêtes, sanctuaires, tours et coffres comptent pour tous. Sinon, chacun avance dans sa propre histoire.");
        Row(_loot, "Coffres, objets posés et butin n'existent qu'une fois. Sinon, chacun reçoit le sien. Prévu pour deux joueurs.");
        Row(_scenes, "Une cinématique lancée par l'un se joue chez ceux qui sont proches, et les dialogues importants attendent tout le monde.");
        Row(_invites, "Un joueur éloigné est prévenu quand un combat important commence. Il choisit de venir ou non.");
        Row(_moon, "Les ennemis réapparaissent au même moment chez tous.");
        Row(_voices, "Ses messages sont entendus par tous, chacun dans sa langue.");

        _pick.SelectedIndexChanged += (_, _) => ShowPick();
        _mode.SelectedIndexChanged += (_, _) =>
        {
            if (_ruling || _mode.SelectedIndex < 0) return;
            var m = (CoopMode)_mode.SelectedIndex;
            if (m == CoopMode.Custom) { ShowAdvanced(true); ShowRules(ReadRules()); return; }
            var r = Rules.For(m);
            r.PlayerDamage = _hurt.On; r.Expert = _expert;
            ShowAdvanced(false);
            ShowRules(r);
        };
        foreach (var t in new[] { _progress, _loot, _scenes, _invites, _moon, _voices, _hurt }) t.Changed += (_, _) => { if (!_ruling) ShowRules(ReadRules()); };
    }

    void ShowAdvanced(bool on) { _advanced.Visible = on; _ruleList.Visible = !on; _more.Text = on ? "Voir le résumé" : "Réglages avancés"; }

    Rules ReadRules() => new() { Progress = _progress.On, SharedLoot = _loot.On && _progress.On, Scenes = _scenes.On, FightInvites = _invites.On, BloodMoon = _moon.On, StoryVoices = _voices.On, PlayerDamage = _hurt.On, Expert = _expert };
    bool? _expert;   // la difficulté de l'aventure choisie : fixée à sa création, seulement montrée ici

    /// <summary>Montre des règles. Le nom du mode vient des règles : changer un réglage de fond passe tout seul en « Personnalisé ».</summary>
    void ShowRules(Rules r)
    {
        _ruling = true;
        _expert = r.Expert;
        _progress.On = r.Progress; _loot.Enabled = r.Progress; _loot.On = r.SharedLoot; _scenes.On = r.Scenes; _invites.On = r.FightInvites; _moon.On = r.BloodMoon; _voices.On = r.StoryVoices; _hurt.On = r.PlayerDamage;
        _mode.SelectedIndex = (int)r.Mode;
        _pitch.Text = Rules.Pitch(r.Mode);
        _ruleList.Fill(r.Describe().Select(x => new Row { Key = x.Title, Title = x.Title, Detail = x.Text }));
        _ruling = false;
    }

    void BuildJoin()
    {
        var page = NewPage(Join, "Collez le code de votre ami, c'est tout.");
        var card = NewCard(page, 198, 72, 520, 470);
        Caption(card, "MON PSEUDO", 32, 26);
        Put(card, _joinNick, 30, 46, 460, 40);
        Caption(card, "CODE DE SESSION", 32, 104);
        Put(card, _code, 30, 124, 366, 40);
        _code.Box.Font = new Font("Consolas", 12f, FontStyle.Bold);
        Button(card, "Coller", 406, 124, 84, () => { var t = Clipboard.GetText().Trim(); if (t != "") _code.Text = t; }, 40);
        Caption(card, "MOT DE PASSE", 32, 182);
        Put(card, _joinPass, 30, 202, 460, 36);
        _joinPass.Box.UseSystemPasswordChar = _hostPass.Box.UseSystemPasswordChar = false;
        var join = Put(card, new FlatButton { Kind = FlatButton.Kinds.Primary, Text = "REJOINDRE", Radius = 10, Font = Theme.Font(12.5f, FontStyle.Bold) }, 30, 262, 460, 60);
        join.Click += async (_, _) => await Run(JoinAsync);
        _code.Box.KeyDown += (_, a) => { if (a.KeyCode == Keys.Enter) { a.SuppressKeyPress = true; join.Press(); } };
        _joinNick.Box.Leave += (_, _) => { if (_joinNick.Text.Trim() != "") { _nick.Text = _joinNick.Text; Commit(); } _joinNick.Text = _e.Settings.Nickname; };
        Note(card, "Les règles de l'aventure sont automatiquement récupérées auprès de votre ami.\n\nVotre personnage et son inventaire arrivent aussi tout seuls. À votre première visite, l'hôte vous crée un personnage au niveau de son aventure, sans ses objets.", 32, 342, 456, 110);
    }

    void BuildLobby()
    {
        _lobby = NewPage(Lobby, "Gardez ce lanceur ouvert pendant toute la partie : la liaison passe par lui.");
        var a1 = NewCard(_lobby, 24, 72, 540, 560);
        Put(a1, _lobbyTitle, 22, 14, 496, 32);
        Put(a1, _lobbyState, 22, 48, 496, 28);
        Caption(a1, "JOUEURS", 24, 86);
        Put(a1, _memberList, 18, 106, 504, 164);
        Put(a1, _kick, 22, 276, 120, 32).Click += async (_, _) => await Run(() => KickAsync(false));
        Put(a1, _block, 150, 276, 120, 32).Click += async (_, _) => await Run(() => KickAsync(true));
        Put(a1, _lobbyRulesTitle, 24, 322, 490, 18);
        Put(a1, _lobbyRules, 18, 344, 504, 204);
        var b1 = NewCard(_lobby, 580, 72, 312, 560);
        Caption(b1, "CODE DE SESSION", 20, 18);
        Put(b1, _lobbyCode, 14, 46, 284, 34);
        Put(b1, _copy, 20, 90, 272, 38).Click += (_, _) => { Clipboard.SetText(_lobbyCode.Tag as string ?? _lobbyCode.Text); _line.Text = "Code copié. À envoyer seulement à vos amis."; };
        Put(b1, _codeNote, 20, 138, 272, 74);
        _launch.Font = Theme.Font(13f, FontStyle.Bold);
        Put(b1, _launch, 20, 226, 272, 64).Click += async (_, _) => await Run(LaunchAsync);
        Put(b1, _saveNote, 20, 304, 272, 176);
        Put(b1, _leave, 20, 504, 272, 40).Click += (_, _) => LeaveParty();
    }

    void LoadPlayPicker(string select = null)
    {
        _choices = Adventure.All();
        var want = select ?? (_pick.SelectedIndex >= 0 && _pick.SelectedItem is string && _picked != null ? _picked : _e.Settings.LastAdventure);
        _pick.Items.Clear();
        foreach (var a in _choices) _pick.Items.Add(a.Name);
        if (_choices.Count == 0) { _pickInfo.Text = "Aucune aventure ici : « Nouvelle » en crée une, ou importez une partie existante (page Mes aventures)."; _picked = null; _max.SelectedIndex = 0; ShowRules(new Rules()); return; }
        _pick.SelectedIndex = Math.Max(0, _choices.FindIndex(a => a.Id == want));
    }
    string _picked;

    void ShowPick()
    {
        if (_pick.SelectedIndex < 0 || _pick.SelectedIndex >= _choices.Count) return;
        var a = _choices[_pick.SelectedIndex];
        _picked = a.Id;
        _pickInfo.Text = Describe(a);
        _max.SelectedIndex = a.MaxPlayers - 2;
        _hostPass.Text = a.Password;
        _open.On = !a.Closed;
        ShowAdvanced(false);
        a.Rules ??= Rules.Of(_e.Settings);
        a.LearnDifficulty();
        ShowRules(a.Rules);
    }

    /// <summary>Installe le mod s'il manque encore ; faux si le joueur renonce.</summary>
    async Task<bool> ModReadyAsync()
    {
        GameInstall.RequireClosed();  // (un jeu resté ouvert : ni installation, ni partie par-dessus)
        if (Problem() is { } p) { ShowPage(Setup); throw new UserError(p + ".\n\nL'assistant d'installation s'en occupe."); }
        if (_e.Settings.Nickname == "") { ShowPage(Profile); _nick.Box.Focus(); throw new UserError("Choisissez d'abord votre pseudo."); }
        if (_e.Installed != "") return true;
        if (!Consent()) return false;
        try { if (_e.Latest == null) await _e.CheckAsync(_work.Token); } catch (UserError e) { Log.Write(e.Message); }
        await _e.InstallAsync(Progress, _work.Token);
        return true;
    }

    async Task HostAsync()
    {
        if (!await ModReadyAsync()) return;
        if (_choices.Count == 0)
        {
            // Les règles déjà choisies à l'écran valent pour l'aventure que l'on crée là.
            var wanted = ReadRules();
            int max = _max.SelectedIndex;
            if (CreateAdventure() is { } made) { LoadPlayPicker(made.Id); wanted.Expert = made.Rules.Expert; ShowRules(wanted); _max.SelectedIndex = max; }
        }
        if (_pick.SelectedIndex < 0) return;
        var a = Adventure.Open(_choices[_pick.SelectedIndex].Dir);
        a.MaxPlayers = Math.Max(0, _max.SelectedIndex) + 2;
        a.Password = _hostPass.Text.Trim();
        a.Closed = !_open.On && a.Players.Count > 0;  // (fermée avant toute visite, personne ne pourrait jamais entrer)
        a.Rules = ReadRules();
        a.Save();
        Progress(20, "Ouverture de la partie");
        await Task.Run(() => _e.HostAdventure(a));
        Attach();
        // Sans serveur de rendez-vous, l'adresse publique donnée par la box complète le code long.
        for (int i = 0; i < 30 && !_e.Session.Host.ServerAnswers && _e.Rendezvous != ""; i++) await Task.Delay(100, _work.Token);
        if (!_e.Session.Host.ServerAnswers) { Progress(60, "Recherche de l'adresse publique"); _external = (await Net.UpnpAsync(_work.Token)).External; }
        _line.Text = "Partie ouverte. Donnez le code à vos amis, puis lancez le jeu quand vous voulez.";
    }

    async Task JoinAsync()
    {
        if (_joinNick.Text.Trim() == "") { _joinNick.Box.Focus(); throw new UserError("Choisissez d'abord votre pseudo."); }
        _nick.Text = _joinNick.Text;
        Commit();
        if (!await ModReadyAsync()) return;
        if (_code.Text.Trim() == "") { _code.Box.Focus(); throw new UserError("Collez le code que l'hôte vous a donné."); }
        try
        {
            await _e.JoinAsync(_code.Text, _joinPass.Text.Trim(),
                host => (bool)Invoke(new Func<bool>(() => Ask($"L'hôte de cette aventure n'a plus la même identité qu'avant.\n\nC'est normal si {(host == "" ? "votre ami" : host)} a changé de PC sans reprendre son identité. Sinon, quelqu'un d'autre utilise peut-être son code.\n\nContinuer ?"))),
                t => Progress(40, t.Length > 0 ? char.ToUpper(t[0]) + t.Substring(1) : ""), _work.Token);
        }
        catch (UserError e) when (e.Message.StartsWith("Vos versions sont différentes", StringComparison.Ordinal))
        {
            if (Ask(e.Message + "\n\nChercher une mise à jour maintenant ?")) { ShowPage(Updates); await UpdateAsync(); return; }
            throw;
        }
        Attach();
        _line.Text = _e.Session.Guest.GameOpen ? "Connecté. L'hôte joue déjà." : "Connecté. Votre jeu pourra s'ouvrir dès que l'hôte aura lancé le sien.";
    }

    void Attach()
    {
        _launched = false;
        var s = _e.Session;
        s.Changed += () => { if (IsHandleCreated && !IsDisposed) try { BeginInvoke(new Action(RefreshLobby)); } catch (InvalidOperationException) { } };
        s.Ended += (t, code, safe) => { if (IsHandleCreated && !IsDisposed) try { BeginInvoke(new Action(() => GameEnded(code, safe))); } catch (InvalidOperationException) { } };
        if (s.Host is { } h)
            h.TurnedAway += name => { if (IsHandleCreated && !IsDisposed) try { BeginInvoke(new Action(() => LetIn(h, name))); } catch (InvalidOperationException) { } };
        _shownRules = "";
        ShowPage(Lobby);
    }

    /// <summary>Un ami a le bon code mais l'aventure est fermée aux nouveaux : l'hôte décide, sans quitter sa partie.</summary>
    void LetIn(HostSession h, string name)
    {
        if (_e.Session?.Host != h || !h.Adventure.Closed) return;
        if (WindowState == FormWindowState.Minimized) WindowState = FormWindowState.Normal;
        if (!Ask($"{name} a votre code et veut entrer, mais cette aventure est fermée aux nouveaux joueurs.\n\nL'ouvrir ? {name} n'aura qu'à cliquer de nouveau sur « REJOINDRE ».")) return;
        h.Adventure.Closed = false;
        h.Adventure.Save();
        _open.On = true;
        _line.Text = $"Aventure ouverte. Dites à {name} de cliquer de nouveau sur « REJOINDRE ».";
    }

    void GameEnded(int code, bool safe)
    {
        _loading = true;
        LoadGameControls();
        _loading = false;
        if (WindowState == FormWindowState.Minimized) WindowState = FormWindowState.Normal;
        _line.Text = code != 0 ? $"Le jeu s'est arrêté avec le code {code}. « Créer un rapport de bug » (Maintenance) rassemble les journaux."
            : safe ? "Partie terminée, tout est enregistré." : "Partie terminée. L'hôte n'a pas encore confirmé votre dernière sauvegarde : elle est gardée ici et sera envoyée à la prochaine connexion.";
        RefreshAll();
    }

    async Task LaunchAsync()
    {
        _launched = true;
        // La question des rapports, une seule fois, avant que le jeu ne soit ouvert.
        if (_e.Reports.ShouldAsk) AskReports();
        if (_e.Session == null) return;
        await _e.Session.LaunchAsync(Progress, _work.Token);
        _line.Text = _e.Game.ModsActive ? "Le jeu est lancé avec des mods. Ils ne sont pas comparés : chaque joueur doit avoir les mêmes." : "Le jeu est lancé. Gardez ce lanceur ouvert.";
        if (_e.Settings.MinimizeOnPlay) WindowState = FormWindowState.Minimized;
    }

    void LeaveParty()
    {
        var s = _e.Session;
        if (s == null) return;
        if (s.Game != null) { MessageBox.Show(this, Lang.T("Le jeu est encore ouvert. Sauvegardez et fermez-le d'abord : rien ne sera perdu."), Text, MessageBoxButtons.OK, MessageBoxIcon.Information); return; }
        if (s.Hosting && s.Members.Count > 1 && !Ask("Fermer la partie pour tout le monde ?")) return;
        _e.LeaveSession();
        _line.Text = "Partie quittée.";
        ShowPage(s.Hosting ? Play : Join);
    }

    Task KickAsync(bool block)
    {
        var r = _memberList.Current;
        if (r == null || _e.Session?.Host == null || r.Key == _e.Me.Id) throw new UserError("Choisissez d'abord un autre joueur dans la liste.");
        if (Ask(block ? $"Bloquer {r.Title} ?\n\nIl quitte la partie et ne pourra plus revenir dans cette aventure. Son personnage est gardé ; vous pourrez le débloquer dans « Mes aventures »." : $"Retirer {r.Title} de la partie ?\n\nIl pourra revenir avec le code.")) _e.Session.Host.Kick(r.Key, block);
        return Task.CompletedTask;
    }

    void RefreshLobby()
    {
        var s = _e.Session;
        if (_pages[Lobby].Tab.Visible != (s != null)) PlaceTabs();
        if (s == null) return;
        bool host = s.Hosting;
        // Un invité n'a rien à surveiller : son jeu s'ouvre dès que celui de l'hôte est prêt (une seule fois, s'il le veut bien).
        if (!host && !_launched && !_busy && s.CanLaunch && _e.Settings.AutoLaunch) { _launched = true; var _ = Run(LaunchAsync); }
        if (!_lobby.Visible) return;
        var members = s.Members;
        _lobbyTitle.Text = s.Title;
        int max = host ? s.Host.Adventure.MaxPlayers : s.Guest.MaxPlayers;
        var who = host ? "vous hébergez" : "chez " + s.Guest.HostName;
        (_lobbyState.Dot, _lobbyState.Text) = !host && s.Guest.Lost ? (Theme.Danger, char.ToUpper(s.Guest.State[0]) + s.Guest.State.Substring(1))
            : s.Game != null ? (Theme.Sheikah, "En jeu, " + who) : (Theme.Ok, $"{members.Count} joueur{(members.Count > 1 ? "s" : "")} sur {max}, {who}");
        _lobbyState.Invalidate();
        _memberList.Fill(members.Select(m => new Row
        {
            Key = m.Id, Raw = true, Title = m.Name + (m.Host ? Lang.T(" (hôte)") : m.Id == _e.Me.Id ? Lang.T(" (vous)") : ""), Detail = m.State,
            Right = m.Host || !m.Online ? "" : (m.Rtt >= 0 ? m.Rtt + " ms, " : "") + (m.Relayed ? "par le relais" : "direct"),
            Dot = m.State == "déconnecté" ? Theme.Danger : m.State == "en jeu" ? Theme.Sheikah : m.State.StartsWith("prêt", StringComparison.Ordinal) || m.Host ? Theme.Ok : Theme.Warn,
        }));
        var rules = host ? s.Host.Rules : s.Guest.Rules;
        if (_shownRules != rules.Pack())
        {
            _shownRules = rules.Pack();
            _lobbyRulesTitle.Text = "MODE " + Rules.NameOf(rules.Mode).ToUpperInvariant() + (host ? ", MODIFIABLE HORS PARTIE" : ", CHOISI PAR L'HÔTE");
            _lobbyRules.Fill(rules.Describe().Select(x => new Row { Key = x.Title, Title = x.Title, Detail = x.Text }));
        }
        _kick.Visible = _block.Visible = host && members.Count > 1;
        string code = host ? s.Host.Code(_external) : _e.Settings.LastCode;
        bool court = !SessionCode.LooksLike(code);
        _lobbyCode.Tag = code;
        var shown = court ? code : code.Substring(0, 14) + "…";
        if (_lobbyCode.Text != shown) _lobbyCode.Text = shown;
        _codeNote.Text = !host ? "Le code de cette aventure reste le même d'une fois sur l'autre."
            : court ? (s.Host.RelayOffered ? "Serveur de rendez-vous joint. Liaison directe si vos box le permettent, relais chiffré sinon." : "Serveur de rendez-vous joint. Il ne propose pas de relais en ce moment.")
            : "Serveur de rendez-vous injoignable : ce code long contient vos adresses. Il marche en réseau local, par VPN, ou avec un port ouvert.";
        bool running = s.Game != null;
        _launch.Enabled = !_busy && s.CanLaunch;
        _launch.Text = running ? "JEU OUVERT" : host || s.Guest.GameOpen ? "LANCER LE JEU" : "ATTENTE DE L'HÔTE";
        _saveNote.Text = host
            ? "Votre PC garde la version officielle du monde et de chaque personnage, avec une copie au début, à la fin et toutes les vingt minutes.\n\nLes joueurs peuvent rejoindre et repartir à tout moment.\n\nMod " + _e.Installed + ", 2 à 8 joueurs."
            : (s.Guest.Synced ? "Personnage reçu et à jour.\n\n" : "Personnage en route…\n\n") + (running ? "Chaque sauvegarde du jeu part aussitôt chez l'hôte." : "À la fin, attendez le message « tout est enregistré » avant de fermer le lanceur.") + "\n\nMod " + _e.Installed + ".";
    }

    // ---- Mes aventures ----

    readonly RowList _advList, _playerList;
    readonly Label _advName = new() { Tag = Localizer.Raw, AutoSize = false, Font = Theme.Font(14f, semibold: true), ForeColor = Theme.Text, UseMnemonic = false, AutoEllipsis = true };
    readonly Label _advInfo = Muted(9.5f), _playerInfo = Muted(8.5f);
    readonly List<Control> _advActions = new(), _playerActions = new();
    FlatButton _playerBlock;
    readonly Dictionary<string, (string Sign, SaveSummary S)> _summaries = new();

    /// <summary>Relire une sauvegarde prend un instant : le résumé n'est refait que si elle a changé.</summary>
    SaveSummary Summary(string save)
    {
        var sign = Snapshot.Signature(save);
        if (_summaries.TryGetValue(save, out var c) && c.Sign == sign) return c.S;
        SaveSummary s = null;
        try { s = SaveSummary.Latest(save); } catch (Exception e) when (e is IOException || e is FormatException || e is UnauthorizedAccessException) { Log.Write("sauvegarde illisible : " + e.Message); }
        _summaries[save] = (sign, s);
        return s;
    }

    static string Ago(DateTime utc)
    {
        if (utc == DateTime.MinValue) return "jamais";
        var t = DateTime.UtcNow - utc;
        return t.TotalMinutes < 2 ? "à l'instant" : t.TotalHours < 1 ? $"il y a {(int)t.TotalMinutes} min" : t.TotalHours < 24 && utc.ToLocalTime().Date == DateTime.Today ? $"aujourd'hui à {utc.ToLocalTime():HH:mm}" : "le " + (Lang.English ? Lang.Day(utc.ToLocalTime()) + utc.ToLocalTime().ToString(" à HH:mm") : utc.ToLocalTime().ToString("dd/MM/yyyy à HH:mm"));
    }

    static string Hours(long s) => s < 60 ? "moins d'une minute" : s < 3600 ? s / 60 + " min" : $"{s / 3600} h {s % 3600 / 60:00}";

    string Describe(Adventure a)
    {
        var s = Summary(a.World);
        return (s == null ? (a.Rules?.Expert == true ? "Nouvelle partie en mode Expert, pas encore commencée." : "Nouvelle partie, pas encore commencée.") : (s.Hard ? "Mode Expert · " : "Mode Normal · ") + $"{s.Hearts} cœurs · {s.Shrines} sanctuaires\n" + (s.Beasts.Length == 0 ? "Aucune créature divine libérée" : "Créatures divines : " + string.Join(", ", s.Beasts)))
            + $"\nMode {Rules.NameOf((a.Rules ?? Rules.Of(_e.Settings)).Mode)} · jouée {Hours(a.Seconds)}, " + (a.Played == DateTime.MinValue ? "jamais ouverte" : "dernière fois " + Ago(a.Played)) + $"\n{a.Players.Count + 1} joueur{(a.Players.Count > 0 ? "s" : "")} connu{(a.Players.Count > 0 ? "s" : "")}";
    }

    void BuildAdventures()
    {
        var page = NewPage(Adventures, "Chaque aventure a son monde, ses joueurs et ses copies, dans son propre dossier.");
        var left = NewCard(page, 24, 72, 300, 560);
        Put(left, _advList, 12, 12, 276, 440);
        Button(left, "Nouvelle aventure", 14, 462, 272, () => { CreateAdventure(); }, 40).Kind = FlatButton.Kinds.Primary;
        Button(left, "Importer…", 14, 510, 272, ImportAsync, 36);
        var right = NewCard(page, 340, 72, 552, 270);
        Put(right, _advName, 22, 14, 508, 30);
        Put(right, _advInfo, 24, 48, 506, 116);
        FlatButton B(string t, int x, int y, int w, Func<Task> f) { var b = Button(right, t, x, y, w, f); _advActions.Add(b); return b; }
        B("Jouer", 22, 172, 118, () => { var id = Picked().Id; ShowPage(Play); LoadPlayPicker(id); return Task.CompletedTask; }).Kind = FlatButton.Kinds.Primary;
        B("Renommer…", 150, 172, 118, RenameAsync);
        B("Exporter…", 278, 172, 118, ExportAsync);
        B("Supprimer…", 406, 172, 124, DeleteAsync).Kind = FlatButton.Kinds.DangerGhost;
        B("Copier maintenant", 22, 216, 246, async () => { var a = Picked(); var z = await Task.Run(() => a.Backup("manuelle")); _line.Text = "Copie faite : " + Path.GetFileName(z); });
        B("Revenir à une copie…", 278, 216, 252, RestoreAsync);
        var low = NewCard(page, 340, 354, 552, 278);
        Caption(low, "JOUEURS DE CETTE AVENTURE", 22, 14);
        Put(low, _playerList, 14, 36, 524, 142);
        Put(low, _playerInfo, 24, 184, 506, 36);
        var r = Button(low, "Revenir à une version…", 22, 228, 200, RestorePlayerAsync);
        _playerBlock = Button(low, "Bloquer", 232, 228, 140, BlockAsync);
        _playerActions.AddRange(new Control[] { r, _playerBlock });
        _advList.SelectedIndexChanged += (_, _) => ShowAdventure();
        _playerList.SelectedIndexChanged += (_, _) => ShowPlayer();
    }

    Adventure Picked()
    {
        var k = _advList.Current?.Key ?? throw new UserError("Choisissez d'abord une aventure.");
        // Celle qui est ouverte est modifiée par la partie : on agit sur le même objet.
        return _e.Session?.Host?.Adventure is { } live && live.Id == k ? live : Adventure.Open(Path.Combine(Adventure.Root, k));
    }

    void NotLive(Adventure a) { if (_e.Session?.Host?.Adventure.Id == a.Id) throw new UserError("Cette aventure est ouverte en ce moment : quittez d'abord la partie."); }

    void LoadAdventures(string select)
    {
        _advList.Fill(Adventure.All().Select(a => new Row { Key = a.Id, Raw = true, Title = a.Name, Detail = a.Played == DateTime.MinValue ? "jamais ouverte" : Ago(a.Played), Dot = _e.Session?.Host?.Adventure.Id == a.Id ? Theme.Sheikah : Color.Empty }), select);
        ShowAdventure();
    }

    void ShowAdventure()
    {
        bool any = _advList.Current != null;
        foreach (var c in _advActions) c.Enabled = any;
        if (!any) { _advName.Text = Lang.T("Aucune aventure"); _advInfo.Text = ""; _playerList.Fill(new Row[0]); ShowPlayer(); return; }
        Adventure a;
        try { a = Picked(); } catch (Exception e) when (e is IOException || e is FormatException) { _advInfo.Text = "Aventure illisible : " + e.Message; return; }
        var s = Summary(a.World);
        _advName.Text = a.Name;
        _advInfo.Text = Describe(a) + (s == null ? "" : "\nDernière sauvegarde du jeu : " + Lang.When(s.When))
            + $" · mod {(a.ModVersion == "" ? "?" : a.ModVersion)} · {a.BackupList().Count} copie(s)" + (a.Password != "" ? " · mot de passe" : "") + (a.Closed ? " · fermée aux nouveaux" : "");
        _playerList.Fill(a.Players.Values.OrderByDescending(p => p.Last).Select(p => new Row { Key = p.Id, Raw = true, Title = p.Name, Detail = "identité " + Identity.Short(p.Id) + ", version " + p.Rev, Right = p.Blocked ? "bloqué" : Ago(p.Last), Dot = p.Blocked ? Theme.Danger : Theme.Ok }));
        ShowPlayer();
    }

    void ShowPlayer()
    {
        var k = _playerList.Current?.Key;
        foreach (var c in _playerActions) c.Enabled = k != null;
        if (k == null) { _playerInfo.Text = ""; return; }
        var a = Picked();
        var p = a.Known(k);
        if (p == null) return;
        var s = p.Rev == 0 ? null : Summary(a.PlayerSave(k));
        _playerInfo.Text = s == null ? "Pas encore de personnage enregistré." : s.Text;
        _playerBlock.Text = p.Blocked ? "Débloquer" : "Bloquer";
    }

    Adventure CreateAdventure()
    {
        var r = Prompt.Ask(this, _k, "Nouvelle aventure", "Vous partez d'une nouvelle partie. Pour continuer une partie existante, utilisez « Importer » dans Mes aventures.", ("NOM DE L'AVENTURE", string.Format(Lang.English ? "{0}'s adventure" : "Aventure de {0}", _e.Settings.Nickname == "" ? "Link" : _e.Settings.Nickname), false));
        if (r == null) return null;
        bool expert = false;
        if (_e.Game?.HasDlc == true)
        {
            var c = Prompt.Choose(this, _k, "Difficulté", "Elle vaut pour tous les joueurs et ne se change plus ensuite.", new[]
            {
                new Row { Key = "normal", Title = "Normale", Detail = "Le jeu d'origine. Conseillée pour une première aventure." },
                new Row { Key = "expert", Title = "Expert", Detail = "Ennemis plus forts, qui regagnent leur vie. Les deux DLC chez chacun." },
            });
            if (c == null) return null;
            expert = c.Key == "expert";
        }
        var a = Adventure.Create(r[0], expert);
        LoadAdventures(a.Id);
        _line.Text = "Aventure créée.";
        return a;
    }

    async Task ImportAsync()
    {
        var rows = (await Task.Run(() => _e.OldSaves())).Select((o, i) => new Row { Key = "s" + o.Dir, Title = i == 0 && o.Dir.Contains(AppPaths.ModFolder) ? "Ma partie co-op des versions précédentes" : o.Dir.EndsWith(@"Co-op\play\save", StringComparison.OrdinalIgnoreCase) ? "Partie Savage Wind Co-op" : "Partie solo Savage Wind", Detail = o.Save.Text, Right = Lang.Day(o.Save.When) }).ToList();
        rows.Add(new Row { Key = "zip", Title = "Une aventure exportée…", Detail = "archive .zip faite par « Exporter », ou copie d'une aventure" });
        rows.Add(new Row { Key = "dir", Title = "Un dossier de sauvegarde…", Detail = "celui qui contient « save_0 » (par exemple votre copie de la console)" });
        var c = Prompt.Choose(this, _k, "Importer une aventure", "L'original n'est que lu : il reste intact, quoi qu'il arrive.", rows);
        if (c == null) return;
        Adventure a;
        if (c.Key == "zip")
        {
            using var d = new OpenFileDialog { Title = Lang.T("Archive d'aventure"), Filter = Lang.T("Aventures (*.zip)|*.zip") };
            if (d.ShowDialog(this) != DialogResult.OK) return;
            a = await Task.Run(() => Adventure.Import(d.FileName));
        }
        else
        {
            string dir = c.Key.Substring(1);
            if (c.Key == "dir")
            {
                using var d = new FolderBrowserDialog { Description = Lang.T("Dossier qui contient « save_0 »"), ShowNewFolderButton = false };
                if (d.ShowDialog(this) != DialogResult.OK) return;
                dir = Path.GetFileName(d.SelectedPath).Equals("save_0", StringComparison.OrdinalIgnoreCase) ? Path.GetDirectoryName(d.SelectedPath) : d.SelectedPath;
            }
            var name = Prompt.Ask(this, _k, "Importer une aventure", "", ("NOM DE L'AVENTURE", Lang.T(c.Key == "dir" ? "Mon aventure" : c.Title.StartsWith("Ma partie", StringComparison.Ordinal) ? "Notre aventure" : "Mon aventure"), false));
            if (name == null) return;
            a = await Task.Run(() => Adventure.FromSave(name[0], dir));
        }
        LoadAdventures(a.Id);
        _line.Text = "Aventure importée. L'original n'a pas été modifié.";
    }

    Task RenameAsync()
    {
        var a = Picked();
        if (Prompt.Ask(this, _k, "Renommer", "", ("NOM DE L'AVENTURE", a.Name, false)) is { } r) { a.Rename(r[0]); LoadAdventures(a.Id); }
        return Task.CompletedTask;
    }

    async Task ExportAsync()
    {
        var a = Picked();
        using var d = new SaveFileDialog { Title = Lang.T("Exporter l'aventure"), Filter = Lang.T("Aventure (*.zip)|*.zip"), FileName = string.Concat(a.Name.Where(c => Path.GetInvalidFileNameChars().All(x => x != c))) + $" {DateTime.Now:yyyy-MM-dd}.zip" };
        if (d.ShowDialog(this) != DialogResult.OK) return;
        Progress(40, "Export de l'aventure");
        await Task.Run(() => a.Export(d.FileName));
        _line.Text = "Aventure exportée, sans son code ni son mot de passe.";
    }

    async Task DeleteAsync()
    {
        var a = Picked();
        NotLive(a);
        if (!Ask($"Supprimer « {a.Name} », son monde et le personnage de ses {a.Players.Count + 1} joueur(s) ?\n\nUne copie complète est d'abord gardée dans les données du lanceur.")) return;
        var z = await Task.Run(() => a.Delete());
        LoadAdventures(null);
        _line.Text = "Aventure supprimée. Copie gardée : " + Path.GetFileName(z);
    }

    async Task RestoreAsync()
    {
        var a = Picked();
        NotLive(a);
        string Why(string f) { var n = Path.GetFileNameWithoutExtension(f); return n.Contains("auto-debut") ? "au début d'une partie" : n.Contains("auto-fin") ? "à la fin d'une partie" : n.Contains("auto") ? "pendant une partie" : n.Contains("avant-restauration") ? "avant un retour en arrière" : n.Contains("import") ? "à l'import" : "à votre demande"; }
        var c = Prompt.Choose(this, _k, "Revenir à une copie", "Le monde et tous les personnages reviennent ensemble à ce moment. L'état actuel est d'abord copié.",
            a.BackupList().Select(f => new Row { Key = f, Title = File.GetLastWriteTime(f).ToString("dddd d MMMM yyyy, HH:mm", Lang.English ? Lang.Culture : System.Globalization.CultureInfo.CurrentCulture), Detail = "faite " + Why(f), Right = Files.Size(new FileInfo(f).Length) }));
        if (c == null) return;
        Progress(40, "Retour à la copie");
        await Task.Run(() => a.Restore(c.Key));
        LoadAdventures(a.Id);
        _line.Text = "Aventure revenue à cette copie. L'état précédent est gardé dans la liste.";
    }

    async Task RestorePlayerAsync()
    {
        var a = Picked();
        var p = a.Known(_playerList.Current?.Key ?? throw new UserError("Choisissez d'abord un joueur."));
        if (_e.Session?.Host is { } h && h.Members().Any(m => m.Id == p.Id && m.Online)) throw new UserError($"{p.Name} est connecté. Attendez qu'il ait quitté la partie.");
        var c = Prompt.Choose(this, _k, "Versions de " + p.Name, "Le joueur recevra cette version à sa prochaine connexion. L'actuelle reste dans la liste.",
            a.Revisions(p.Id).Select(f => new Row { Key = f, Title = "Version " + long.Parse(Path.GetFileNameWithoutExtension(f)), Detail = "remplacée le " + (Lang.English ? Lang.Day(File.GetLastWriteTime(f)) + File.GetLastWriteTime(f).ToString(" à HH:mm") : File.GetLastWriteTime(f).ToString("dd/MM/yyyy à HH:mm")) }));
        if (c == null) return;
        await Task.Run(() => a.RestorePlayer(p.Id, c.Key));
        ShowAdventure();
        _line.Text = "Version remise. " + p.Name + " la recevra à sa prochaine connexion.";
    }

    Task BlockAsync()
    {
        var a = Picked();
        var p = a.Known(_playerList.Current?.Key ?? throw new UserError("Choisissez d'abord un joueur."));
        if (p.Blocked) a.SetBlocked(p.Id, false);
        else if (!Ask($"Bloquer {p.Name} ?\n\nIl ne pourra plus rejoindre cette aventure. Son personnage est gardé.")) return Task.CompletedTask;
        else if (_e.Session?.Host is { } h && h.Adventure.Id == a.Id) h.Kick(p.Id, true);
        else a.SetBlocked(p.Id, true);
        ShowAdventure();
        return Task.CompletedTask;
    }

    // ---- Mon profil ----

    readonly InputBox _nick = new() { Placeholder = "Le nom que verront les autres" };
    readonly Label _idText = new() { Tag = Localizer.Raw, AutoSize = false, Font = new Font("Consolas", 16f, FontStyle.Bold), ForeColor = Theme.Accent };
    readonly Label _nickNote = Muted(8.5f);

    void BuildProfile()
    {
        var page = NewPage(Profile, "Qui vous êtes pour les autres joueurs, et la langue de votre jeu.");
        var left = NewCard(page, 24, 72, 430, 560);
        Caption(left, "PSEUDO", 24, 18);
        Put(left, _nick, 22, 40, 386, 40);
        Put(left, _nickNote, 24, 86, 382, 40);
        _nick.Box.Leave += (_, _) => { Commit(); _nick.Text = _e.Settings.Nickname; RefreshAll(); };
        Caption(left, "LANGUE DU JEU", 24, 150);
        int y = 176;
        foreach (var o in GameOption.Language) { Note(left, o.Label, 24, y, 380, 18, 8.5f); Put(left, GamePicker(o.Key), 24, y + 20, 382, 26); y += 60; }
        Note(left, "Chaque joueur garde sa langue : les textes et les voix sont lus dans ses propres fichiers.", 24, y + 4, 382, 40, 8.5f);
        Button(left, "Réglages d'affichage", 22, 492, 186, () => ShowPage(Options));
        Button(left, "Réglages réseau", 220, 492, 188, () => ShowPage(Multi));
        var right = NewCard(page, 470, 72, 422, 560);
        Caption(right, "MON IDENTITÉ", 24, 18);
        Put(right, _idText, 22, 40, 376, 32);
        Note(right, "C'est elle, et non le pseudo, qui retrouve votre personnage chez l'hôte. Personne ne peut la prendre sans son fichier : elle est protégée sur ce PC par votre compte Windows.\n\nVous changez de PC, ou vous réinstallez Windows ? Exportez-la d'abord, puis importez-la sur l'autre PC.", 24, 82, 376, 140);
        Button(right, "Exporter mon identité…", 22, 236, 380, ExportIdentity, 42);
        Button(right, "Importer une identité…", 22, 286, 380, ImportIdentity, 42);
        Note(right, "Gardez ce fichier et son mot de passe comme une clé : avec les deux, on joue à votre place. Si vous perdez tout, l'hôte garde votre ancien personnage, mais ne peut pas prouver qu'il est à vous.", 24, 344, 376, 80, 8.5f);
    }

    void RefreshProfile()
    {
        if (!_pages[Profile].Page.Visible) return;
        try { _idText.Text = Identity.Short(_e.Me.Id); } catch (Exception e) when (e is IOException || e is UnauthorizedAccessException) { _idText.Text = Lang.T("illisible"); }
        _nickNote.Text = _e.Settings.Nickname == "" ? "Obligatoire pour jouer. 23 lettres au plus." : "Affiché au-dessus de votre personnage, dans le salon, les notifications et les invitations.";
    }

    void ExportIdentity()
    {
        var r = Prompt.Ask(this, _k, "Exporter mon identité", "Choisissez un mot de passe d'au moins 8 caractères. Il sera demandé pour importer ce fichier.", ("MOT DE PASSE", "", true), ("LE MÊME, ENCORE UNE FOIS", "", true));
        if (r == null) return;
        if (r[0] != r[1]) throw new UserError("Les deux mots de passe sont différents.");
        if (r[0].Length < 8) throw new UserError("Choisissez au moins 8 caractères.");
        using var d = new SaveFileDialog { Title = Lang.T("Fichier d'identité"), Filter = Lang.T("Identité (*.seamless-id)|*.seamless-id"), FileName = Lang.T("Mon identité BOTW.seamless-id") };
        if (d.ShowDialog(this) != DialogResult.OK) return;
        _e.Me.Export(d.FileName, r[0]);
        _line.Text = "Identité exportée. Rangez ce fichier en lieu sûr.";
    }

    void ImportIdentity()
    {
        if (_e.Session != null) throw new UserError("Quittez la partie avant de changer d'identité.");
        using var d = new OpenFileDialog { Title = Lang.T("Fichier d'identité"), Filter = Lang.T("Identité (*.seamless-id)|*.seamless-id") };
        if (d.ShowDialog(this) != DialogResult.OK) return;
        var r = Prompt.Ask(this, _k, "Importer une identité", "", ("MOT DE PASSE DU FICHIER", "", true));
        if (r == null) return;
        var i = Identity.Import(d.FileName, r[0]);
        if (i.Id == _e.Me.Id) { _line.Text = "C'est déjà votre identité."; return; }
        if (!Ask($"Remplacer l'identité de ce PC ({Identity.Short(_e.Me.Id)}) par {Identity.Short(i.Id)} ?\n\nLes personnages déjà créés avec l'identité actuelle ne seront plus retrouvés par les hôtes. Exportez-la d'abord si vous avez joué avec.")) return;
        _e.UseIdentity(i);
        _line.Text = "Identité importée : vos personnages vous attendent chez leurs hôtes.";
    }

    // ---- Installation du jeu ----

    readonly DropZone _drop = new();
    readonly RowList _packList;
    readonly InputBox _keys = new() { Placeholder = "prod.keys de votre console" };
    readonly InputBox _to = new() { Placeholder = "Dossier d'installation" };
    readonly Label _toNote = Muted(8.5f), _checkNote = new() { AutoSize = false, Font = Theme.Font(9.5f), ForeColor = Theme.Muted, UseMnemonic = false };
    readonly FlatButton _install = new() { Kind = FlatButton.Kinds.Primary, Text = "INSTALLER", Radius = 10 };
    readonly Label _bigStep = new() { AutoSize = false, Font = Theme.Font(12f, semibold: true), ForeColor = Theme.Text, UseMnemonic = false };
    readonly ThinProgress _bigBar = new();
    readonly StatusLine _setupState = new();
    string[] _sources = new string[0];
    bool _filesOk, _installing;
    long _gameBytes;

    void BuildSetup()
    {
        var page = NewPage(Setup, "À partir de votre propre copie du jeu. Tout se fait sur ce PC ; vos fichiers d'origine ne sont ni modifiés, ni supprimés, ni envoyés.");
        var left = NewCard(page, 24, 72, 500, 560);
        Caption(left, "1.  MES FICHIERS DU JEU (NSP OU XCI)", 22, 16, 440);
        Put(left, _drop, 20, 38, 460, 74, "Glissez un NSP complet ou des fichiers séparés\nJeu + mise à jour 1.9.0 + DLC facultatifs");
        Button(left, "Choisir un dossier…", 20, 118, 170, PickFolderAsync, 32);
        Button(left, "Tout retirer", 198, 118, 120, () => { _sources = new string[0]; _filesOk = false; _packList.Fill(new Row[0]); _checkNote.Text = ""; RefreshSetup(); }, 32);
        Put(left, _packList, 14, 156, 472, 158);
        Caption(left, "2.  MES CLÉS (PROD.KEYS)", 22, 326, 440);
        Put(left, _keys, 20, 346, 350, 36);
        Button(left, "Parcourir…", 378, 346, 102, PickKeysAsync, 36);
        Note(left, "Le fichier que vous avez extrait de votre console. Il est lu sur ce PC pour ouvrir vos NSP : jamais copié, jamais envoyé, jamais mis dans un rapport. Le lanceur n'en fournit pas et n'en télécharge pas.", 24, 386, 454, 50, 8.5f);
        Caption(left, "3.  OÙ INSTALLER", 22, 446, 440);
        Put(left, _to, 20, 466, 350, 36);
        Button(left, "Parcourir…", 378, 466, 102, PickTarget, 36);
        Put(left, _toNote, 24, 508, 454, 40);
        var right = NewCard(page, 540, 72, 352, 560);
        Put(right, _setupState, 20, 18, 312, 28);
        Put(right, _checkNote, 22, 52, 310, 190);
        _install.Font = Theme.Font(13.5f, FontStyle.Bold);
        Put(right, _install, 20, 250, 312, 62).Click += async (_, _) => await Run(InstallGameAsync);
        Put(right, _bigStep, 22, 326, 310, 66);
        Put(right, _bigBar, 22, 396, 308, 8);
        Note(right, "Comptez 15 à 40 minutes la première fois selon le PC, puis plus jamais. Vous pouvez arrêter et reprendre.\n\nMoteur : Savage Wind " + SavageWind.Version + ", téléchargé chez son auteur.", 22, 414, 310, 84, 8.5f);
        Button(right, "J'ai déjà un Savage Wind prêt…", 20, 506, 312, UseExistingAsync);
        _drop.Click += async (_, _) => await Run(PickFilesAsync);
        _drop.Dropped += async f => await Run(() => AddAsync(f));
        _keys.Box.Leave += async (_, _) => { if (_keys.Text.Trim() != _seenKeys && _sources.Length > 0 && !_busy) await Run(InspectAsync); };
        _to.Box.Leave += (_, _) => RefreshSetup();
    }
    string _seenKeys = "";

    void LoadSetup()
    {
        var u = GameSetup.Unfinished();
        _to.Text = u?.Dir ?? (_e.Game != null ? _e.Game.Dir : GameSetup.DefaultDir());
        _sources = u?.Sources ?? new string[0];
        _keys.Text = u?.Keys ?? "";
        if (_keys.Text == "")
            // L'endroit habituel, si le joueur l'y a déjà mis. Seul le chemin est proposé.
            _keys.Text = new[] { Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), ".switch", "prod.keys") }.FirstOrDefault(File.Exists) ?? "";
        if (_sources.Length > 0) Shown += async (_, _) => { if (!_busy) await Run(InspectAsync); };
    }

    async Task PickFilesAsync()
    {
        using var d = new OpenFileDialog { Title = Lang.T("Votre jeu, sa mise à jour et ses DLC"), Filter = Lang.T("Fichiers de jeu (*.nsp;*.xci)|*.nsp;*.xci|Tous les fichiers|*.*"), Multiselect = true };
        if (d.ShowDialog(this) == DialogResult.OK) await AddAsync(d.FileNames);
    }

    async Task PickFolderAsync()
    {
        using var d = new FolderBrowserDialog { Description = Lang.T("Dossier qui contient vos fichiers NSP ou XCI"), ShowNewFolderButton = false };
        if (d.ShowDialog(this) == DialogResult.OK) await AddAsync(new[] { d.SelectedPath });
    }

    async Task PickKeysAsync()
    {
        using var d = new OpenFileDialog { Title = Lang.T("Votre fichier prod.keys"), Filter = Lang.T("Clés (*.keys)|*.keys|Tous les fichiers|*.*") };
        if (d.ShowDialog(this) != DialogResult.OK) return;
        _keys.Text = d.FileName;
        if (_sources.Length > 0) await InspectAsync(); else RefreshSetup();
    }

    void PickTarget()
    {
        using var d = new FolderBrowserDialog { Description = Lang.T("Dossier où installer le jeu (vide ou nouveau)"), ShowNewFolderButton = true };
        if (d.ShowDialog(this) != DialogResult.OK) return;
        _to.Text = Directory.EnumerateFileSystemEntries(d.SelectedPath).Any() && !GameInstall.LooksLike(d.SelectedPath) ? Path.Combine(d.SelectedPath, "BOTW Seamless Coop") : d.SelectedPath;
    }

    async Task AddAsync(string[] files)
    {
        // Des clés glissées avec les jeux vont dans leur propre champ.
        var k = files.FirstOrDefault(f => f.EndsWith(".keys", StringComparison.OrdinalIgnoreCase) && Path.GetFileName(f).IndexOf("title", StringComparison.OrdinalIgnoreCase) < 0);
        if (k != null) _keys.Text = k;
        _sources = _sources.Concat(files.Where(f => !f.EndsWith(".keys", StringComparison.OrdinalIgnoreCase))).Distinct(StringComparer.OrdinalIgnoreCase).ToArray();
        await InspectAsync();
    }

    /// <summary>Ouvre chaque fichier et dit ce que c'est, d'après son contenu et non son nom.</summary>
    async Task InspectAsync()
    {
        _filesOk = false;
        _seenKeys = _keys.Text.Trim();
        var files = GameFilesSet.Candidates(_sources);
        if (files.Count == 0) { _packList.Fill(new Row[0]); Note_(Theme.Warn, "Aucun fichier NSP ou XCI trouvé ici."); return; }
        if (_seenKeys == "")
        {
            _packList.Fill(files.Select(f => new Row { Key = f, Raw = true, Title = Path.GetFileName(f), Dot = Theme.Muted }));
            Note_(Theme.Warn, "Indiquez maintenant votre fichier prod.keys : sans lui, vos NSP ne peuvent pas être ouverts.");
            return;
        }
        Progress(30, "Lecture de vos fichiers");
        try
        {
            using var set = await Task.Run(() => GameFilesSet.Open(files, ConsoleKeys.Load(_seenKeys)));
            _packList.Fill(set.Packs.Select(p => new Row { Key = p.FilePath + "|" + p.Kind, Title = p.Label, Right = Files.Size(p.Size), Dot = Theme.Ok }).Concat(set.Ignored.Select(i => new Row { Key = i, Title = i, Dot = Theme.Muted })));
            var why = set.Problem();
            _gameBytes = set.Bytes;
            _filesOk = why == null;
            var dlc = set[PackKind.Dlc1] != null && set[PackKind.Dlc2] != null ? "\n\nLe DLC sera installé. Jouer ses quêtes à plusieurs est encore expérimental." : set[PackKind.Dlc1] == null && set[PackKind.Dlc2] == null ? "\n\nPas de DLC : le jeu marche sans." : "";
            Note_(why == null ? Theme.Ok : Theme.Danger, why ?? ("Tous les fichiers nécessaires sont là." + dlc + (set.Warning() is { } w ? "\n\n" + w : "")));
        }
        catch (UserError e) { _packList.Fill(files.Select(f => new Row { Key = f, Raw = true, Title = Path.GetFileName(f), Dot = Theme.Danger })); Note_(Theme.Danger, e.Message); }
        void Note_(Color c, string t) { _checkNote.Text = t; _checkNote.ForeColor = c; RefreshSetup(); }
    }

    void RefreshSetup()
    {
        if (!_pages[Setup].Page.Visible) return;
        bool ready = Problem() == null, unfinished = GameSetup.Unfinished() != null;
        (_setupState.Dot, _setupState.Text) = _installing ? (Theme.Sheikah, "Installation en cours") : ready && !unfinished ? (Theme.Ok, "Jeu installé et prêt") : unfinished ? (Theme.Warn, "Installation à reprendre") : (Theme.Warn, "Jeu pas encore installé");
        _setupState.Invalidate();
        if (ready && !unfinished && _sources.Length == 0) { _checkNote.ForeColor = Theme.Muted; _checkNote.Text = "Rien à refaire ici. Vos fichiers NSP ne servent plus au lancement ; gardez-les pour une éventuelle réinstallation.\n\n" + (new GameSetup(_e, _e.Game.Dir).Warning() ?? ""); }
        _install.Enabled = !_busy && _filesOk;
        _install.Text = unfinished ? "REPRENDRE" : ready ? "RÉINSTALLER" : "INSTALLER";
        if (!_installing) _bigStep.Text = "";
        try
        {
            var root = Path.GetPathRoot(Path.GetFullPath(_to.Text.Trim()));
            _toNote.Text = $"{Files.Size(new DriveInfo(root).AvailableFreeSpace)} libres sur {root} · environ {Files.Size(GameSetup.Needed(_gameBytes))} nécessaires, dont 5 Go seulement pendant l'installation.";
        }
        catch (Exception e) when (e is IOException || e is ArgumentException || e is NotSupportedException || e is UnauthorizedAccessException) { _toNote.Text = "Dossier non valide."; }
    }

    void SetupProgress(int value, string text)
    {
        if (!_installing) return;
        _bigBar.Value = value;
        _bigStep.Text = $"{value} %\n{text}";
    }

    async Task InstallGameAsync()
    {
        var setup = new GameSetup(_e, _to.Text.Trim()) { Sources = _sources, Keys = _keys.Text.Trim() };
        _installing = true;
        RefreshSetup();
        try
        {
            // Le mod vient de la version publiée si ce lanceur a été téléchargé seul.
            try { if (_e.Latest == null) await _e.CheckAsync(_work.Token); } catch (UserError e) { Log.Write(e.Message); }
            Awake(true);
            await Task.Run(() => setup.RunAsync(Progress, _work.Token));
        }
        finally { _installing = false; Awake(false); _bigBar.Value = 0; }
        _sources = new string[0];
        _filesOk = false;
        var note = setup.Warning();
        MessageBox.Show(this, Lang.T("Le jeu est prêt.\n\n" + (note == null ? "" : note + "\n\n") + (_e.Settings.Nickname == "" ? "Il ne reste qu'à choisir votre pseudo." : "Vous pouvez héberger ou rejoindre une partie.")), Text, MessageBoxButtons.OK, MessageBoxIcon.Information);
        ShowPage(_e.Settings.Nickname == "" ? Profile : Home);
    }

    async Task UseExistingAsync()
    {
        Progress(20, "Recherche de Savage Wind");
        var found = await Task.Run(() => GameInstall.Find(_work.Token));
        var rows = found.Select(d => new GameInstall(d)).Select(g => (g, Why: g.Problem() ?? (SavageWind.GameLibs.Contains(g.GameLibId) ? null : "version non compatible (il faut la " + SavageWind.Version + ")")))
            .Select(x => new Row { Key = x.g.Dir, Raw = true, Title = x.g.Dir, Detail = x.Why ?? "prêt à l'emploi", Dot = x.Why == null ? Theme.Ok : Theme.Danger }).ToList();
        rows.Add(new Row { Key = "", Title = "Un autre dossier…", Detail = "celui qui contient savagewind.exe" });
        var c = Prompt.Choose(this, _k, "Utiliser un Savage Wind existant", "Le mod s'installe à côté, dans son propre dossier. Vos sauvegardes solo ne changent pas.", rows);
        if (c == null) return;
        var dir = c.Key;
        if (dir == "")
        {
            using var d = new FolderBrowserDialog { Description = Lang.T("Dossier qui contient savagewind.exe"), ShowNewFolderButton = false };
            if (d.ShowDialog(this) != DialogResult.OK) return;
            dir = d.SelectedPath;
        }
        var game = new GameInstall(dir);
        var why = game.Problem() ?? (SavageWind.GameLibs.Contains(game.GameLibId) ? null : $"Ce Savage Wind n'est pas la version {SavageWind.Version}, la seule compatible avec ce mod. Laissez l'assistant en installer une à part : la vôtre restera intacte.");
        if (why != null) throw new UserError(why);
        _e.Settings.GameDir = game.Dir;
        _e.Settings.Save();
        _to.Text = game.Dir;
        _line.Text = "Savage Wind existant utilisé.";
    }

    [System.Runtime.InteropServices.DllImport("kernel32.dll")]
    static extern uint SetThreadExecutionState(uint flags);
    /// <summary>Le PC ne se met pas en veille au milieu d'une installation.</summary>
    static void Awake(bool on) => SetThreadExecutionState(on ? 0x80000001u : 0x80000000u);
}
