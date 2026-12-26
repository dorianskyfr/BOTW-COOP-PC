// Composants repris du lanceur de BOTW-COOP-mod (tools/launcher/Ui.cs, MIT, Copyright (c) 2026 dorianskyfr),
// adaptes a .NET Framework 4.8 : clavier, accessibilite, texte indicatif, listes et interrupteurs.
using System;
using System.Collections.Generic;
using System.ComponentModel;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace SeamlessLauncher;

/// <summary>Couleurs et polices du launcher (theme sombre).</summary>
static class Theme
{
    public static readonly Color Bg = Color.FromArgb(13, 16, 21);
    public static readonly Color Surface = Color.FromArgb(22, 27, 34);
    public static readonly Color Surface2 = Color.FromArgb(32, 39, 49);
    public static readonly Color Border = Color.FromArgb(46, 56, 70);
    public static readonly Color Text = Color.FromArgb(232, 237, 242);
    public static readonly Color Muted = Color.FromArgb(140, 152, 166);
    public static readonly Color Accent = Color.FromArgb(232, 176, 75);
    public static readonly Color AccentHover = Color.FromArgb(244, 198, 110);
    public static readonly Color AccentText = Color.FromArgb(30, 22, 8);
    public static readonly Color Sheikah = Color.FromArgb(64, 190, 232);
    public static readonly Color Ok = Color.FromArgb(92, 204, 128);
    public static readonly Color Warn = Color.FromArgb(240, 180, 70);
    public static readonly Color Danger = Color.FromArgb(232, 92, 84);

    public static Font Font(float size, FontStyle style = FontStyle.Regular, bool semibold = false) =>
        new(semibold ? "Segoe UI Semibold" : "Segoe UI", size, style, GraphicsUnit.Point);

    public static GraphicsPath Round(RectangleF r, float radius)
    {
        var p = new GraphicsPath();
        var d = Math.Min(radius * 2, Math.Min(r.Width, r.Height));
        if (d <= 0.5f)
        {
            p.AddRectangle(r);
            return p;
        }
        p.AddArc(r.X, r.Y, d, d, 180, 90);
        p.AddArc(r.Right - d, r.Y, d, d, 270, 90);
        p.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
        p.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
        p.CloseFigure();
        return p;
    }

    public static void Smooth(Graphics g)
    {
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.InterpolationMode = InterpolationMode.HighQualityBicubic;
        g.PixelOffsetMode = PixelOffsetMode.HighQuality;
    }

    /// <summary>Barre de titre sombre (Windows 10 2004+ / 11 ; ignore ailleurs).</summary>
    public static void DarkTitleBar(IntPtr hwnd)
    {
        try
        {
            int on = 1;
            DwmSetWindowAttribute(hwnd, 20, ref on, sizeof(int));
        }
        catch (Exception)
        {
            // Pas de DWM : barre de titre normale.
        }
    }

    /// <summary>Barres de défilement sombres (Windows 10 1809 et suivants ; ignoré ailleurs).</summary>
    public static void DarkScroll(Control c) => c.HandleCreated += (_, _) => SetWindowTheme(c.Handle, "DarkMode_Explorer", null);
    [DllImport("uxtheme.dll", CharSet = CharSet.Unicode)]
    static extern int SetWindowTheme(IntPtr hwnd, string app, string id);

    [DllImport("dwmapi.dll")]
    static extern int DwmSetWindowAttribute(IntPtr hwnd, int attr, ref int value, int size);
}

/// <summary>
/// Traduit les contrôles ordinaires de Windows d'une fenêtre (libellés, noms lus à voix haute), y compris quand leur texte
/// change ; les contrôles dessinés ici traduisent en se dessinant. Les champs de texte ne sont jamais touchés.
/// </summary>
static class Localizer
{
    /// <summary>Tag d'un libellé qui montre ce qu'un joueur a écrit : jamais traduit.</summary>
    public static readonly object Raw = new();

    public static void Apply(Control c)
    {
        if (!Lang.English) return;
        if (!string.IsNullOrEmpty(c.AccessibleName)) c.AccessibleName = Lang.T(c.AccessibleName);
        if (c is Label l && l.Tag != Raw)
        {
            void Put() { var t = Lang.T(l.Text); if (t != l.Text) l.Text = t; }
            l.TextChanged += (_, _) => Put();
            Put();
        }
        foreach (Control child in c.Controls) Apply(child);
    }
}

/// <summary>Controle dessine par nos soins, double tampon.</summary>
abstract class Painted : Control
{
    protected Painted()
    {
        SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer
                 | ControlStyles.ResizeRedraw | ControlStyles.SupportsTransparentBackColor, true);
    }
}

/// <summary>Un lecteur d'écran peut actionner nos boutons dessinés.</summary>
sealed class PressAccess : Control.ControlAccessibleObject
{
    readonly Control _c; readonly Action _press;
    public PressAccess(Control c, Action press) : base(c) { _c = c; _press = press; }
    public override string DefaultAction => Lang.T("Appuyer");
    public override string Name { get => Lang.T(base.Name); set => base.Name = value; }
    public override void DoDefaultAction() { if (_c.IsHandleCreated) _c.BeginInvoke(_press); }
}

/// <summary>Bouton plat arrondi : principal (or), secondaire, discret ou danger.</summary>
sealed class FlatButton : Painted
{
    public enum Kinds { Primary, Secondary, Ghost, DangerGhost }
    public Kinds Kind = Kinds.Secondary;
    public float Radius = 8;
    bool _hover, _down;

    public FlatButton()
    {
        Cursor = Cursors.Hand;
        Font = Theme.Font(10f, semibold: true);
        SetStyle(ControlStyles.Selectable, true);
        TabStop = true;
        AccessibleRole = AccessibleRole.PushButton;
    }

    protected override void OnGotFocus(EventArgs e) { Invalidate(); base.OnGotFocus(e); }
    protected override void OnLostFocus(EventArgs e) { Invalidate(); base.OnLostFocus(e); }
    protected override void OnKeyDown(KeyEventArgs e)
    {
        if (e.KeyCode == Keys.Enter || e.KeyCode == Keys.Space) { e.Handled = true; OnClick(EventArgs.Empty); }
        base.OnKeyDown(e);
    }
    public void Press() { if (Enabled) OnClick(EventArgs.Empty); }
    protected override AccessibleObject CreateAccessibilityInstance() => new PressAccess(this, Press);

    protected override void OnMouseEnter(EventArgs e) { _hover = true; Invalidate(); base.OnMouseEnter(e); }
    protected override void OnMouseLeave(EventArgs e) { _hover = _down = false; Invalidate(); base.OnMouseLeave(e); }
    protected override void OnMouseDown(MouseEventArgs e) { _down = true; Invalidate(); base.OnMouseDown(e); }
    protected override void OnMouseUp(MouseEventArgs e) { _down = false; Invalidate(); base.OnMouseUp(e); }
    protected override void OnEnabledChanged(EventArgs e) { Invalidate(); base.OnEnabledChanged(e); }
    protected override void OnTextChanged(EventArgs e) { Invalidate(); base.OnTextChanged(e); }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        Theme.Smooth(g);
        g.Clear(Parent?.BackColor ?? Theme.Bg);
        Color fill, text, border = Color.Empty;
        switch (Kind)
        {
            case Kinds.Primary:
                fill = _hover ? Theme.AccentHover : Theme.Accent;
                text = Theme.AccentText;
                break;
            case Kinds.Ghost:
                fill = _hover ? Theme.Surface2 : Color.Empty;
                text = _hover ? Theme.Text : Theme.Muted;
                break;
            case Kinds.DangerGhost:
                fill = _hover ? Color.FromArgb(48, 24, 26) : Color.Empty;
                text = _hover ? Theme.Danger : Color.FromArgb(180, 110, 105);
                break;
            default:
                fill = _hover ? Color.FromArgb(42, 51, 64) : Theme.Surface2;
                text = Theme.Text;
                border = Theme.Border;
                break;
        }
        if (_down && fill != Color.Empty)
            fill = ControlPaint.Dark(fill, 0.05f);
        if (!Enabled)
        {
            fill = fill == Color.Empty ? fill : Color.FromArgb(120, fill);
            text = Color.FromArgb(110, text);
        }
        var r = new RectangleF(0.5f, 0.5f, Width - 1.5f, Height - 1.5f);
        using var path = Theme.Round(r, Radius);
        if (fill != Color.Empty)
        {
            using var b = new SolidBrush(fill);
            g.FillPath(b, path);
        }
        if (border != Color.Empty)
        {
            using var pen = new Pen(Enabled ? border : Color.FromArgb(90, border), 1f);
            g.DrawPath(pen, path);
        }
        if (Focused && ShowFocusCues)
        {
            using var focus = new Pen(Theme.Sheikah, 1.6f);
            g.DrawPath(focus, path);
        }
        TextRenderer.DrawText(g, Lang.T(Text), Font, ClientRectangle, text,
            TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
    }
}

/// <summary>Champ de saisie sombre a bord arrondi (TextBox sans bord a l'interieur).</summary>
sealed class InputBox : Painted
{
    public readonly TextBox Box = new()
    {
        BorderStyle = BorderStyle.None, BackColor = Theme.Surface2, ForeColor = Theme.Text, Font = Theme.Font(10.5f),
    };

    public InputBox()
    {
        Controls.Add(Box);
        Box.HandleCreated += (_, _) => Placeholder = _hint;
        Box.GotFocus += (_, _) => Invalidate();
        Box.LostFocus += (_, _) => Invalidate();
        Cursor = Cursors.IBeam;
        Click += (_, _) => Box.Focus();
    }

    public override string Text { get => Box.Text; set => Box.Text = value; }
    string _hint = "";
    [DesignerSerializationVisibility(DesignerSerializationVisibility.Hidden)]
    public string Placeholder
    {
        get => _hint;
        set { _hint = value; Box.AccessibleName = Lang.T(value); if (Box.IsHandleCreated) SendMessage(Box.Handle, 0x1501, (IntPtr)1, Lang.T(value)); }
    }
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr SendMessage(IntPtr h, int msg, IntPtr w, string l);  // EM_SETCUEBANNER

    protected override void OnLayout(LayoutEventArgs e)
    {
        base.OnLayout(e);
        var h = Box.PreferredHeight;
        Box.SetBounds(12, Math.Max(0, (Height - h) / 2), Math.Max(10, Width - 24), h);
    }

    protected override void OnEnabledChanged(EventArgs e)
    {
        base.OnEnabledChanged(e);
        Box.ForeColor = Enabled ? Theme.Text : Theme.Muted;
        Invalidate();
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        Theme.Smooth(g);
        g.Clear(Parent?.BackColor ?? Theme.Bg);
        using var path = Theme.Round(new RectangleF(0.5f, 0.5f, Width - 1.5f, Height - 1.5f), 8);
        using var b = new SolidBrush(Theme.Surface2);
        g.FillPath(b, path);
        using var pen = new Pen(Box.Focused ? Theme.Sheikah : Theme.Border, Box.Focused ? 1.6f : 1f);
        g.DrawPath(pen, path);
    }
}

/// <summary>Panneau arrondi (carte) ; ses enfants prennent sa couleur de fond.</summary>
sealed class Card : Panel
{
    public Card()
    {
        SetStyle(ControlStyles.UserPaint | ControlStyles.AllPaintingInWmPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
        BackColor = Theme.Surface;
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        Theme.Smooth(g);
        g.Clear(Parent?.BackColor ?? Theme.Bg);
        using var path = Theme.Round(new RectangleF(0.5f, 0.5f, Width - 1.5f, Height - 1.5f), 14);
        using var b = new SolidBrush(Theme.Surface);
        g.FillPath(b, path);
        using var pen = new Pen(Color.FromArgb(34, 42, 54));
        g.DrawPath(pen, path);
    }
}

/// <summary>Barre de progression fine.</summary>
sealed class ThinProgress : Painted
{
    int _value;
    [DesignerSerializationVisibility(DesignerSerializationVisibility.Hidden)]
    public int Value { get => _value; set { _value = Math.Max(0, Math.Min(100, value)); Invalidate(); } }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        Theme.Smooth(g);
        g.Clear(Parent?.BackColor ?? Theme.Bg);
        using (var track = Theme.Round(new RectangleF(0, 0, Width, Height), Height / 2f))
        using (var b = new SolidBrush(Theme.Surface2))
            g.FillPath(b, track);
        if (_value <= 0)
            return;
        var w = Math.Max(Height, Width * _value / 100f);
        using var fill = Theme.Round(new RectangleF(0, 0, w, Height), Height / 2f);
        using var lg = new LinearGradientBrush(new RectangleF(0, 0, Math.Max(1, w), Height), Theme.Sheikah, Theme.Accent, LinearGradientMode.Horizontal);
        g.FillPath(lg, fill);
    }
}

/// <summary>Pastille de couleur + texte (etat du mod).</summary>
sealed class StatusLine : Painted
{
    public Color Dot = Theme.Muted;

    public StatusLine() => Font = Theme.Font(10.5f, semibold: true);

    protected override void OnTextChanged(EventArgs e) { Invalidate(); base.OnTextChanged(e); }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        Theme.Smooth(g);
        g.Clear(Parent?.BackColor ?? Theme.Bg);
        var d = Height * 0.36f;
        var y = (Height - d) / 2;
        using (var glow = new SolidBrush(Color.FromArgb(50, Dot)))
            g.FillEllipse(glow, 0, y - d * 0.35f, d * 1.7f, d * 1.7f);
        using (var b = new SolidBrush(Dot))
            g.FillEllipse(b, d * 0.35f, y, d, d);
        var r = new Rectangle((int)(d * 2.4f), 0, Width - (int)(d * 2.4f), Height);
        TextRenderer.DrawText(g, Lang.T(Text), Font, r, Theme.Text, TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
    }
}

/// <summary>
/// Bandeau du haut : le logo du projet en vignette, titre, sous-titre et pastille de version.
/// </summary>
sealed class Hero : Painted
{
    Image _icon;
    public string Title = "BOTW Seamless Coop";
    public string Subtitle = "";
    public string Badge = "";

    [DesignerSerializationVisibility(DesignerSerializationVisibility.Hidden)]
    public Image Icon
    {
        get => _icon;
        set
        {
            _icon = value;
            Invalidate();
        }
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        Theme.Smooth(g);
        var full = new Rectangle(0, 0, Width, Height);
        using (var lg = new LinearGradientBrush(full, Color.FromArgb(26, 66, 82), Theme.Bg, LinearGradientMode.ForwardDiagonal))
            g.FillRectangle(lg, full);
        // Deux collines, comme sur le logo.
        using (var hill = new SolidBrush(Color.FromArgb(120, 30, 78, 88)))
            g.FillClosedCurve(hill, new[] { new PointF(Width * 0.35f, Height + 20f), new PointF(Width * 0.55f, Height * 0.62f), new PointF(Width * 0.72f, Height * 0.8f), new PointF(Width * 0.9f, Height * 0.42f), new PointF(Width * 1.1f, Height + 20f) }, FillMode.Winding, 0.5f);
        using (var fade = new LinearGradientBrush(new Rectangle(0, Height / 3, Width, Height - Height / 3 + 1),
                   Color.FromArgb(0, Theme.Bg), Theme.Bg, LinearGradientMode.Vertical))
            g.FillRectangle(fade, 0, Height / 3, Width, Height - Height / 3 + 1);

        var pad = Height * 0.16f;
        var cardSize = Height * 0.68f;
        var card = new RectangleF(pad, Height - pad - cardSize, cardSize, cardSize);
        float textX;
        if (_icon != null)
        {
            using (var shadow = Theme.Round(new RectangleF(card.X + 2, card.Y + 6, card.Width, card.Height), 16))
            using (var sb = new SolidBrush(Color.FromArgb(90, 0, 0, 0)))
                g.FillPath(sb, shadow);
            using var clip = Theme.Round(card, 16);
            var state = g.Save();
            g.SetClip(clip);
            g.InterpolationMode = InterpolationMode.HighQualityBicubic;
            g.DrawImage(_icon, card);
            g.Restore(state);
            using var pen = new Pen(Color.FromArgb(70, 255, 255, 255), 1.2f);
            g.DrawPath(pen, clip);
            textX = card.Right + pad * 0.8f;
        }
        else
        {
            textX = pad;
        }

        using var titleFont = Theme.Font(24f, FontStyle.Bold);
        using var subFont = Theme.Font(10.5f);
        using var badgeFont = Theme.Font(9f, semibold: true);
        string title = Lang.T(Title), subtitle = Lang.T(Subtitle), badge = Lang.T(Badge);
        var titleSize = TextRenderer.MeasureText(g, title, titleFont);
        var titleY = card.Y - card.Height * 0.02f;
        TextRenderer.DrawText(g, title, titleFont, new Point((int)textX - 4, (int)titleY), Theme.Text);
        var subY = titleY + titleSize.Height + 2;
        TextRenderer.DrawText(g, subtitle, subFont, new Point((int)textX, (int)subY), Color.FromArgb(200, 214, 226));
        if (!string.IsNullOrEmpty(badge))
        {
            var bs = TextRenderer.MeasureText(g, badge, badgeFont);
            var br = new RectangleF(textX, subY + TextRenderer.MeasureText(g, "Ag", subFont).Height + 8, bs.Width + 18, bs.Height + 8);
            using var bp = Theme.Round(br, br.Height / 2);
            using var bb = new SolidBrush(Color.FromArgb(60, Theme.Sheikah));
            g.FillPath(bb, bp);
            using var bpen = new Pen(Color.FromArgb(140, Theme.Sheikah));
            g.DrawPath(bpen, bp);
            TextRenderer.DrawText(g, badge, badgeFont, Rectangle.Round(br), Color.FromArgb(200, 236, 250),
                TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter);
        }
    }

}

/// <summary>Interrupteur avec son libellé.</summary>
sealed class Toggle : Painted
{
    bool _on, _hover;
    public event EventHandler Changed;
    [DesignerSerializationVisibility(DesignerSerializationVisibility.Hidden)]
    public bool On
    {
        get => _on;
        set { if (_on == value) return; _on = value; AccessibleDescription = Lang.T(value ? "activé" : "désactivé"); Invalidate(); Changed?.Invoke(this, EventArgs.Empty); }
    }

    public Toggle()
    {
        Cursor = Cursors.Hand;
        Font = Theme.Font(9.5f);
        SetStyle(ControlStyles.Selectable, true);
        TabStop = true;
        AccessibleRole = AccessibleRole.CheckButton;
    }

    protected override void OnClick(EventArgs e) { On = !On; base.OnClick(e); }
    protected override AccessibleObject CreateAccessibilityInstance() => new PressAccess(this, () => { if (Enabled) On = !On; });
    protected override void OnMouseEnter(EventArgs e) { _hover = true; Invalidate(); base.OnMouseEnter(e); }
    protected override void OnMouseLeave(EventArgs e) { _hover = false; Invalidate(); base.OnMouseLeave(e); }
    protected override void OnGotFocus(EventArgs e) { Invalidate(); base.OnGotFocus(e); }
    protected override void OnLostFocus(EventArgs e) { Invalidate(); base.OnLostFocus(e); }
    protected override void OnEnabledChanged(EventArgs e) { Invalidate(); base.OnEnabledChanged(e); }
    protected override void OnKeyDown(KeyEventArgs e) { if (e.KeyCode == Keys.Space) { e.Handled = true; On = !On; } base.OnKeyDown(e); }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        Theme.Smooth(g);
        g.Clear(Parent?.BackColor ?? Theme.Bg);
        float h = Math.Min(Height * 0.72f, Font.Height * 1.15f), w = h * 1.85f, y = (Height - h) / 2;
        using (var track = Theme.Round(new RectangleF(1, y, w, h), h / 2))
        {
            using var b = new SolidBrush(_on ? Theme.Sheikah : _hover ? Theme.Border : Theme.Surface2);
            g.FillPath(b, track);
            using var pen = new Pen(Focused && ShowFocusCues ? Theme.Text : _on ? Theme.Sheikah : Theme.Border);
            g.DrawPath(pen, track);
        }
        float d = h * 0.7f, x = _on ? 1 + w - d - h * 0.15f : 1 + h * 0.15f;
        using (var k = new SolidBrush(Theme.Text)) g.FillEllipse(k, x, y + (h - d) / 2, d, d);
        int tx = (int)(w + h * 0.6f);
        TextRenderer.DrawText(g, Lang.T(Text), Font, new Rectangle(tx, 0, Width - tx, Height), Enabled ? Theme.Text : Theme.Muted,
            TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
    }
}

/// <summary>Liste déroulante sombre.</summary>
sealed class Picker : ComboBox
{
    public Picker()
    {
        DropDownStyle = ComboBoxStyle.DropDownList;
        DrawMode = DrawMode.OwnerDrawFixed;
        FlatStyle = FlatStyle.Flat;
        BackColor = Theme.Surface2;
        ForeColor = Theme.Text;
        Font = Theme.Font(9.5f);
    }

    protected override void WndProc(ref Message m)
    {
        base.WndProc(ref m);
        if (m.Msg != 0x0F) return;  // WM_PAINT : bordure et flèche claires du système recouvertes
        using var g = Graphics.FromHwnd(Handle);
        int w = SystemInformation.VerticalScrollBarWidth + 2;
        using (var b = new SolidBrush(Theme.Surface2)) g.FillRectangle(b, Width - w, 1, w - 1, Height - 2);
        using (var p = new Pen(Focused ? Theme.Sheikah : Theme.Border)) g.DrawRectangle(p, 0, 0, Width - 1, Height - 1);
        g.SmoothingMode = SmoothingMode.AntiAlias;
        float cx = Width - w / 2f, cy = Height / 2f, s = Height * 0.14f;
        using var arrow = new Pen(Theme.Muted, 1.6f);
        g.DrawLines(arrow, new[] { new PointF(cx - s, cy - s / 2), new PointF(cx, cy + s / 2), new PointF(cx + s, cy - s / 2) });
    }

    protected override void OnDrawItem(DrawItemEventArgs e)
    {
        bool sel = (e.State & DrawItemState.Selected) != 0;
        using (var b = new SolidBrush(sel ? Theme.Border : Theme.Surface2)) e.Graphics.FillRectangle(b, e.Bounds);
        if (e.Index >= 0) TextRenderer.DrawText(e.Graphics, Items[e.Index].ToString(), Font, e.Bounds, Theme.Text, TextFormatFlags.VerticalCenter | TextFormatFlags.EndEllipsis);
    }
}
