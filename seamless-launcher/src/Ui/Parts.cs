using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Linq;
using System.Windows.Forms;

namespace SeamlessLauncher;

/// <summary>Une ligne de liste : titre, détail, et à droite un court état avec sa pastille.</summary>
sealed class Row
{
    public string Key = "", Title = "", Detail = "", Right = "";
    public Color Dot = Color.Empty;
    /// <summary>Le titre est ce qu'un joueur a écrit (nom, fichier, dossier) : jamais traduit.</summary>
    public bool Raw;
    public string Shown => Raw ? Title : Lang.T(Title);
    public override string ToString() => Shown + (Detail == "" ? "" : ", " + Lang.T(Detail)) + (Right == "" ? "" : ", " + Lang.T(Right));  // (lecteurs d'écran)
}

/// <summary>Liste sombre à deux lignes par élément.</summary>
sealed class RowList : ListBox
{
    public string Empty = "";
    public RowList(int height)
    {
        DrawMode = DrawMode.OwnerDrawFixed;
        BorderStyle = BorderStyle.None;
        BackColor = Theme.Surface;
        ForeColor = Theme.Text;
        IntegralHeight = false;
        ItemHeight = height;
        SetStyle(ControlStyles.OptimizedDoubleBuffer, true);
        Theme.DarkScroll(this);
    }

    public Row Current => SelectedItem as Row;

    /// <summary>Remplace le contenu sans perdre la sélection ni faire clignoter la liste.</summary>
    public void Fill(IEnumerable<Row> rows, string select = null)
    {
        var l = rows.ToList();
        var key = select ?? Current?.Key;
        bool same = l.Count == Items.Count && l.Select((r, i) => Items[i] is Row o && o.Key == r.Key && o.ToString() == r.ToString() && o.Dot == r.Dot).All(x => x);
        if (!same)
        {
            BeginUpdate();
            Items.Clear();
            foreach (var r in l) Items.Add(r);
            EndUpdate();
        }
        int at = l.FindIndex(r => r.Key == key);
        if (at < 0 && l.Count > 0) at = 0;
        if (SelectedIndex != at) SelectedIndex = at;
        if (l.Count == 0) Invalidate();
    }

    protected override void OnDrawItem(DrawItemEventArgs e)
    {
        if (e.Index < 0 || e.Index >= Items.Count) return;
        var r = (Row)Items[e.Index];
        var g = e.Graphics;
        using (var b = new SolidBrush(BackColor)) g.FillRectangle(b, e.Bounds);
        Theme.Smooth(g);
        var box = new RectangleF(e.Bounds.X + 1, e.Bounds.Y + 2, e.Bounds.Width - 3, e.Bounds.Height - 5);
        bool sel = (e.State & DrawItemState.Selected) != 0;
        using (var path = Theme.Round(box, 8))
        {
            using var b = new SolidBrush(sel ? Theme.Surface2 : Color.FromArgb(26, 32, 41));
            g.FillPath(b, path);
            if (sel) { using var pen = new Pen(Theme.Sheikah, 1.4f); g.DrawPath(pen, path); }
        }
        int pad = e.Bounds.Height / 5, x = e.Bounds.X + pad + 4, right = e.Bounds.Right - pad;
        using var small = Theme.Font(8.5f);
        using var title = Theme.Font(10.5f, semibold: true);
        if (r.Dot != Color.Empty)
        {
            float d = e.Bounds.Height * 0.18f;
            using var b = new SolidBrush(r.Dot);
            g.FillEllipse(b, x, e.Bounds.Y + (e.Bounds.Height - d) / 2, d, d);
            x += (int)(d + pad);
        }
        const TextFormatFlags F = TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix;
        if (r.Right != "")
        {
            var state = Lang.T(r.Right);
            int w = TextRenderer.MeasureText(state, small).Width;
            TextRenderer.DrawText(g, state, small, new Rectangle(right - w, e.Bounds.Y, w, e.Bounds.Height), Theme.Muted, F);
            right -= w + pad;
        }
        int half = e.Bounds.Height / 2;
        if (r.Detail == "") TextRenderer.DrawText(g, r.Shown, title, new Rectangle(x, e.Bounds.Y, right - x, e.Bounds.Height), Theme.Text, F);
        else
        {
            TextRenderer.DrawText(g, r.Shown, title, new Rectangle(x, e.Bounds.Y + pad / 2, right - x, half), Theme.Text, F);
            TextRenderer.DrawText(g, Lang.T(r.Detail), small, new Rectangle(x, e.Bounds.Y + half - pad / 4, right - x, half - pad / 4), Theme.Muted, F);
        }
    }

    protected override void WndProc(ref Message m)
    {
        base.WndProc(ref m);
        if (m.Msg != 0x0F || Items.Count > 0 || Empty == "") return;
        using var g = Graphics.FromHwnd(Handle);
        TextRenderer.DrawText(g, Lang.T(Empty), Font, new Rectangle(8, 8, Width - 16, Height - 16), Theme.Muted, TextFormatFlags.WordBreak);
    }
}

/// <summary>Zone où glisser ses fichiers ; un clic ouvre le choix de fichiers.</summary>
sealed class DropZone : Painted
{
    public event Action<string[]> Dropped;
    bool _over;

    public DropZone()
    {
        AllowDrop = true;
        Cursor = Cursors.Hand;
        Font = Theme.Font(10f);
        TabStop = true;
        SetStyle(ControlStyles.Selectable, true);
        AccessibleRole = AccessibleRole.PushButton;
    }

    protected override void OnTextChanged(EventArgs e) { Invalidate(); base.OnTextChanged(e); }
    protected override void OnKeyDown(KeyEventArgs e) { if (e.KeyCode is Keys.Enter or Keys.Space) { e.Handled = true; OnClick(EventArgs.Empty); } base.OnKeyDown(e); }
    protected override AccessibleObject CreateAccessibilityInstance() => new PressAccess(this, () => OnClick(EventArgs.Empty));
    protected override void OnDragEnter(DragEventArgs e)
    {
        e.Effect = e.Data.GetDataPresent(DataFormats.FileDrop) ? DragDropEffects.Copy : DragDropEffects.None;
        _over = e.Effect != DragDropEffects.None;
        Invalidate();
    }
    protected override void OnDragLeave(EventArgs e) { _over = false; Invalidate(); }
    protected override void OnDragDrop(DragEventArgs e)
    {
        _over = false;
        Invalidate();
        if (e.Data.GetData(DataFormats.FileDrop) is string[] f) BeginInvoke(new Action(() => Dropped?.Invoke(f)));
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        Theme.Smooth(g);
        g.Clear(Parent?.BackColor ?? Theme.Bg);
        using var path = Theme.Round(new RectangleF(1, 1, Width - 3, Height - 3), 10);
        using (var b = new SolidBrush(_over ? Color.FromArgb(28, 60, 74) : Color.FromArgb(18, 23, 30))) g.FillPath(b, path);
        using (var pen = new Pen(_over || Focused ? Theme.Sheikah : Theme.Border, 1.6f) { DashStyle = DashStyle.Dash }) g.DrawPath(pen, path);
        TextRenderer.DrawText(g, Lang.T(Text), Font, new Rectangle(12, 6, Width - 24, Height - 12), Enabled ? Theme.Text : Theme.Muted,
            TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.WordBreak | TextFormatFlags.NoPrefix);
    }
}

/// <summary>Bandeau vertical de gauche : logo et nom du projet au-dessus des sections.</summary>
sealed class SideBar : Painted
{
    public Image Logo;
    public string Badge = "";
    public int Head = 150;

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        Theme.Smooth(g);
        var all = new Rectangle(0, 0, Width, Height);
        using (var lg = new LinearGradientBrush(all, Color.FromArgb(22, 54, 68), Color.FromArgb(11, 14, 19), LinearGradientMode.Vertical)) g.FillRectangle(lg, all);
        // Des collines au pied du bandeau, comme sur le logo du projet.
        using (var hill = new SolidBrush(Color.FromArgb(70, 40, 100, 108)))
            g.FillClosedCurve(hill, new[] { new PointF(-20, Height + 30), new PointF(Width * 0.25f, Height * 0.9f), new PointF(Width * 0.6f, Height * 0.95f), new PointF(Width * 0.95f, Height * 0.86f), new PointF(Width + 30, Height + 30) }, FillMode.Winding, 0.5f);
        if (Logo != null)
        {
            float s = Head * 0.5f;
            var r = new RectangleF((Width - s) / 2, Head * 0.1f, s, s);
            using var clip = Theme.Round(r, 14);
            var st = g.Save();
            g.SetClip(clip);
            g.DrawImage(Logo, r);
            g.Restore(st);
            using var edge = new Pen(Color.FromArgb(80, 255, 255, 255), 1.2f);
            g.DrawPath(edge, clip);
        }
        const TextFormatFlags F = TextFormatFlags.HorizontalCenter | TextFormatFlags.EndEllipsis | TextFormatFlags.NoPrefix;
        using var title = Theme.Font(11.5f, semibold: true);
        using var small = Theme.Font(8.5f);
        TextRenderer.DrawText(g, AppPaths.AppName, title, new Rectangle(0, (int)(Head * 0.66f), Width, (int)(Head * 0.18f)), Theme.Text, F);
        TextRenderer.DrawText(g, Lang.T(Badge), small, new Rectangle(0, (int)(Head * 0.83f), Width, (int)(Head * 0.15f)), Color.FromArgb(150, 205, 225), F);
    }
}

/// <summary>Une section du bandeau.</summary>
sealed class NavButton : Painted
{
    public bool Selected, Mark;
    bool _hover;

    public NavButton()
    {
        Cursor = Cursors.Hand;
        Font = Theme.Font(10f, semibold: true);
        SetStyle(ControlStyles.Selectable, true);
        TabStop = true;
        AccessibleRole = AccessibleRole.PageTab;
        BackColor = Color.Transparent;
    }

    public void Press() => OnClick(EventArgs.Empty);
    protected override AccessibleObject CreateAccessibilityInstance() => new PressAccess(this, Press);
    protected override void OnMouseEnter(EventArgs e) { _hover = true; Invalidate(); base.OnMouseEnter(e); }
    protected override void OnMouseLeave(EventArgs e) { _hover = false; Invalidate(); base.OnMouseLeave(e); }
    protected override void OnGotFocus(EventArgs e) { Invalidate(); base.OnGotFocus(e); }
    protected override void OnLostFocus(EventArgs e) { Invalidate(); base.OnLostFocus(e); }
    protected override void OnKeyDown(KeyEventArgs e) { if (e.KeyCode is Keys.Enter or Keys.Space) { e.Handled = true; Press(); } base.OnKeyDown(e); }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        Theme.Smooth(g);
        if (Selected || _hover || Focused && ShowFocusCues)
        {
            using var path = Theme.Round(new RectangleF(1, 1, Width - 3, Height - 3), 8);
            using var b = new SolidBrush(Color.FromArgb(Selected ? 70 : 34, Theme.Sheikah));
            g.FillPath(b, path);
        }
        if (Selected) { using var b = new SolidBrush(Theme.Accent); g.FillRectangle(b, 1, Height * 0.24f, 3, Height * 0.52f); }
        int x = Height / 2;
        // Un nom trop long pour le bandeau est écrit plus petit : jamais coupé.
        string label = Lang.T(Text);
        int need = TextRenderer.MeasureText(g, label, Font).Width;
        using var small = need > Width - x ? new Font(Font.FontFamily, Font.Size * Math.Max(0.8f, (Width - x) / (float)need), Font.Style, Font.Unit) : null;
        TextRenderer.DrawText(g, label, small ?? Font, new Rectangle(x, 0, Width - x, Height), Selected || _hover ? Theme.Text : Color.FromArgb(176, 194, 206), TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
        if (Mark) { using var b = new SolidBrush(Theme.Accent); float d = Height * 0.2f; g.FillEllipse(b, Width - d * 2.4f, (Height - d) / 2, d, d); }
    }
}

/// <summary>Petite question avec un ou deux champs. null si le joueur renonce.</summary>
static class Prompt
{
    public static string[] Ask(IWin32Window owner, float k, string title, string text, params (string Label, string Value, bool Secret)[] fields)
    {
        int S(int v) => (int)Math.Round(v * k);
        using var f = new Form
        {
            Text = Lang.T(title), BackColor = Theme.Bg, ForeColor = Theme.Text, Font = Theme.Font(10f), FormBorderStyle = FormBorderStyle.FixedDialog,
            MaximizeBox = false, MinimizeBox = false, ShowInTaskbar = false, StartPosition = FormStartPosition.CenterParent,
        };
        f.HandleCreated += (_, _) => Theme.DarkTitleBar(f.Handle);
        int y = S(16);
        if (text != "")
        {
            text = Lang.T(text);
            var h = TextRenderer.MeasureText(text, f.Font, new Size(S(420), 0), TextFormatFlags.WordBreak).Height + S(6);
            f.Controls.Add(new Label { Text = text, AutoSize = false, Bounds = new Rectangle(S(20), y, S(420), h), UseMnemonic = false });
            y += h + S(8);
        }
        var boxes = new List<InputBox>();
        foreach (var (label, value, secret) in fields)
        {
            f.Controls.Add(new Label { Text = Lang.T(label), AutoSize = false, ForeColor = Theme.Muted, Font = Theme.Font(8.5f, semibold: true), Bounds = new Rectangle(S(20), y, S(420), S(18)) });
            var b = new InputBox { Text = value, Bounds = new Rectangle(S(18), y + S(20), S(424), S(36)) };
            b.Box.UseSystemPasswordChar = secret;
            b.Box.AccessibleName = Lang.T(label);
            f.Controls.Add(b);
            boxes.Add(b);
            y += S(66);
        }
        var ok = new FlatButton { Kind = FlatButton.Kinds.Primary, Text = "Valider", Bounds = new Rectangle(S(222), y + S(6), S(106), S(36)) };
        var no = new FlatButton { Text = "Annuler", Bounds = new Rectangle(S(336), y + S(6), S(106), S(36)) };
        ok.Click += (_, _) => f.DialogResult = DialogResult.OK;
        no.Click += (_, _) => f.DialogResult = DialogResult.Cancel;
        f.KeyPreview = true;
        f.KeyDown += (_, a) => { if (a.KeyCode == Keys.Escape) f.DialogResult = DialogResult.Cancel; else if (a.KeyCode == Keys.Enter && !no.Focused) { a.SuppressKeyPress = true; f.DialogResult = DialogResult.OK; } };
        f.Controls.Add(ok);
        f.Controls.Add(no);
        f.ClientSize = new Size(S(460), y + S(58));
        f.Shown += (_, _) => { if (boxes.Count > 0) { boxes[0].Box.Focus(); boxes[0].Box.SelectAll(); } };
        return f.ShowDialog(owner) == DialogResult.OK ? boxes.Select(b => b.Text.Trim()).ToArray() : null;
    }

    /// <summary>Choix d'une ligne dans une liste ; null si le joueur renonce.</summary>
    public static Row Choose(IWin32Window owner, float k, string title, string text, IEnumerable<Row> rows)
    {
        int S(int v) => (int)Math.Round(v * k);
        using var f = new Form
        {
            Text = Lang.T(title), BackColor = Theme.Bg, ForeColor = Theme.Text, Font = Theme.Font(10f), FormBorderStyle = FormBorderStyle.FixedDialog,
            MaximizeBox = false, MinimizeBox = false, ShowInTaskbar = false, StartPosition = FormStartPosition.CenterParent, ClientSize = new Size(S(560), S(430)),
        };
        f.HandleCreated += (_, _) => Theme.DarkTitleBar(f.Handle);
        f.Controls.Add(new Label { Text = Lang.T(text), AutoSize = false, Bounds = new Rectangle(S(20), S(14), S(520), S(42)), UseMnemonic = false });
        var card = new Card { Bounds = new Rectangle(S(18), S(62), S(524), S(300)) };
        var l = new RowList(S(52)) { Bounds = new Rectangle(S(10), S(10), S(504), S(280)), Empty = "Rien à afficher." };
        card.Controls.Add(l);
        f.Controls.Add(card);
        l.Fill(rows);
        var ok = new FlatButton { Kind = FlatButton.Kinds.Primary, Text = "Choisir", Bounds = new Rectangle(S(322), S(376), S(106), S(38)) };
        var no = new FlatButton { Text = "Annuler", Bounds = new Rectangle(S(436), S(376), S(106), S(38)) };
        ok.Click += (_, _) => { if (l.Current != null) f.DialogResult = DialogResult.OK; };
        l.DoubleClick += (_, _) => { if (l.Current != null) f.DialogResult = DialogResult.OK; };
        no.Click += (_, _) => f.DialogResult = DialogResult.Cancel;
        f.Controls.Add(ok);
        f.Controls.Add(no);
        return f.ShowDialog(owner) == DialogResult.OK ? l.Current : null;
    }
}
