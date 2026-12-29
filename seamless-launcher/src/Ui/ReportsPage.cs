using System;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace SeamlessLauncher;

/// <summary>Rapports de diagnostic : la question posée une fois, la section des paramètres et l'export des journaux.</summary>
public sealed partial class MainForm
{
    readonly Toggle _reports = new() { Text = "Envoyer les rapports de diagnostic" };
    readonly Picker _reportEvery = new() { AccessibleName = "Envoi pendant les longues parties" };
    readonly Label _reportInfo = Muted(8.5f);
    FlatButton _reportDelete;
    static readonly int[] Intervals = { 0, 15, 30, 60 };

    void BuildReports(Control card)
    {
        Caption(card, "RAPPORTS DE DIAGNOSTIC", 22, 370);
        Put(card, _reports, 22, 392, 310, 30);
        Put(card, _reportEvery, 340, 394, 196, 26);
        _reportEvery.Items.AddRange(new object[] { Lang.T("Envoi à la fin seulement"), Lang.T("Toutes les 15 minutes"), Lang.T("Toutes les 30 minutes"), Lang.T("Toutes les 60 minutes") });
        Put(card, _reportInfo, 24, 428, 512, 66);
        Button(card, "Exporter les journaux", 20, 504, 250, ExportLogsAsync, 40);
        _reportDelete = Button(card, "Supprimer les rapports envoyés", 278, 504, 260, DeleteReportsAsync, 40);
        _reports.Changed += (_, _) => ToggleReports();
        _reportEvery.SelectedIndexChanged += (_, _) =>
        {
            if (_loading || _reportEvery.SelectedIndex < 0) return;
            _e.Settings.ReportInterval = Intervals[_reportEvery.SelectedIndex];
            _e.Settings.Save();
        };
    }

    void RefreshReports()
    {
        var r = _e.Reports;
        var url = r.Url;
        bool was = _loading;
        _loading = true;
        _reports.On = url != "" && r.Consent == ReportConsent.Yes;
        _reports.Enabled = url != "";
        _reportEvery.Visible = r.Sending;   // (un choix grisé se lit mal sur ce fond)
        int every = Array.IndexOf(Intervals, _e.Settings.ReportInterval);
        _reportEvery.SelectedIndex = every < 0 ? 0 : every;
        _loading = was;
        _reportInfo.Text = url == "" ? "Aucun serveur de rapports n'est configuré pour cette version : rien n'est envoyé. « Exporter les journaux » crée un fichier à transmettre vous-même."
            : $"Destination : {url}\nAprès vos parties, un rapport technique nettoyé, gardé 30 jours. Jamais de mot de passe, de sauvegarde ni de fichier du jeu. Refuser n'empêche pas de jouer.";
        _reportDelete.Enabled = !_busy && r.SentCount > 0;
    }

    void ToggleReports()
    {
        if (_loading) return;
        if (!_reports.On) _e.Reports.SetConsent(false);
        else AskReports();
        RefreshReports();
    }

    /// <summary>La question, claire et posée une seule fois. Fermer la fenêtre vaut « non ».</summary>
    void AskReports()
    {
        if (_e.Reports.Url == "") return;
        if (WindowState == FormWindowState.Minimized) WindowState = FormWindowState.Normal;
        using var f = ConsentForm(_e.Reports.Url);
        _e.Reports.SetConsent(f.ShowDialog(this) == DialogResult.Yes);
    }

    internal Form ConsentForm(string url)
    {
        var f = new Form
        {
            Text = Lang.T("Rapports de diagnostic"), BackColor = Theme.Bg, ForeColor = Theme.Text, Font = Theme.Font(10f), FormBorderStyle = FormBorderStyle.FixedDialog,
            MaximizeBox = false, MinimizeBox = false, ShowInTaskbar = false, StartPosition = FormStartPosition.CenterParent,
        };
        f.HandleCreated += (_, _) => Theme.DarkTitleBar(f.Handle);
        int y = S(18);
        void Say(string text, Color color, Font font = null)
        {
            var l = new Label { Text = text, AutoSize = false, ForeColor = color, Font = font ?? f.Font, UseMnemonic = false };
            int h = TextRenderer.MeasureText(text, l.Font, new Size(S(500), 0), TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix).Height + S(6);
            l.SetBounds(S(22), y, S(500), h);
            f.Controls.Add(l);
            y += h + S(10);
        }
        Say(Lang.T("Aider à corriger les bugs ?"), Theme.Text, Theme.Font(14f, semibold: true));
        Say(Lang.T("Le lanceur peut envoyer un rapport technique après vos parties. C'est vous qui décidez."), Theme.Text);
        Say(Lang.T("Envoyé : le déroulement technique de la partie (erreurs, désynchronisations, objets et récompenses, morts, connexion, performances) et le journal texte du jeu, avec un identifiant qui ne dit pas qui vous êtes."), Theme.Muted);
        Say(Lang.T("Jamais envoyé : mots de passe, sauvegardes, fichiers du jeu, fichiers personnels. Les adresses IP, codes de partie, e-mails, pseudos connus et noms de vos dossiers sont effacés avant l'envoi."), Theme.Muted);
        Say(Lang.T("Destination :") + " " + url + "\n" + Lang.T("Les rapports y sont gardés 30 jours. Comme pour tout site internet, le serveur voit votre adresse IP au moment de l'envoi."), Theme.Muted);
        Say(Lang.T("Refuser n'empêche ni de jouer, ni de jouer à plusieurs. Vous pouvez changer d'avis à tout moment dans « Paramètres », et supprimer ce qui a été envoyé."), Theme.Text);
        var yes = new FlatButton { Kind = FlatButton.Kinds.Primary, Text = "Oui, envoyer les rapports", Bounds = new Rectangle(S(122), y + S(6), S(250), S(40)) };
        var no = new FlatButton { Text = "Non merci", Bounds = new Rectangle(S(382), y + S(6), S(140), S(40)) };
        yes.Click += (_, _) => f.DialogResult = DialogResult.Yes;
        no.Click += (_, _) => f.DialogResult = DialogResult.No;
        f.KeyPreview = true;
        f.KeyDown += (_, a) => { if (a.KeyCode == Keys.Escape) f.DialogResult = DialogResult.No; };
        f.Controls.Add(yes);
        f.Controls.Add(no);
        f.ClientSize = new Size(S(544), y + S(66));
        f.Shown += (_, _) => no.Focus();   // (« Entrée » par réflexe n'accepte rien)
        return f;
    }

    async Task ExportLogsAsync()
    {
        Progress(30, "Rassemblement des journaux");
        var zip = Path.Combine(AppPaths.Reports, $"journaux_{DateTime.Now:yyyy-MM-dd_HH-mm-ss}.zip");
        var path = await Task.Run(() => _e.ExportJournals(zip));
        Process.Start("explorer.exe", $"/select,\"{path}\"");
        _line.Text = "Journaux exportés sur ce PC. Rien n'est envoyé : c'est vous qui transmettez ce fichier.";
    }

    async Task DeleteReportsAsync()
    {
        if (!Ask("Demander au serveur de supprimer tous les rapports que ce PC lui a envoyés ?")) return;
        var (removed, failed) = await Task.Run(_e.Reports.DeleteSent);
        _line.Text = failed > 0 ? $"{removed} rapport(s) supprimé(s), {failed} pas encore : le serveur n'a pas répondu. Réessayez plus tard."
            : $"{removed} rapport(s) supprimé(s) du serveur.";
    }
}
