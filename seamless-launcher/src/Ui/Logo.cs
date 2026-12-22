using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;

namespace SeamlessLauncher;

/// <summary>
/// Logo du projet, dessiné par nos soins (aucun élément de Nintendo) : deux anneaux liés, or et bleu, au-dessus d'un horizon.
/// Le même dessin sert à la fenêtre et à l'icône de l'exécutable (tools : BOTW-Seamless-Coop.exe --write-icon).
/// </summary>
static class Logo
{
    public static Bitmap Draw(int n)
    {
        var bmp = new Bitmap(n, n);
        using var g = Graphics.FromImage(bmp);
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.PixelOffsetMode = PixelOffsetMode.HighQuality;
        float u = n / 256f;
        using (var tile = Theme.Round(new RectangleF(4 * u, 4 * u, 248 * u, 248 * u), 52 * u))
        {
            using var sky = new LinearGradientBrush(new RectangleF(0, 0, n, n), Color.FromArgb(24, 62, 78), Color.FromArgb(12, 18, 26), LinearGradientMode.Vertical);
            g.FillPath(sky, tile);
            var state = g.Save();
            g.SetClip(tile);
            using (var far = new SolidBrush(Color.FromArgb(30, 78, 88)))
                g.FillClosedCurve(far, new[] { P(-20, 200), P(50, 168), P(120, 190), P(190, 160), P(280, 196), P(280, 290), P(-20, 290) }, FillMode.Winding, 0.4f);
            using (var near = new SolidBrush(Color.FromArgb(15, 40, 48)))
                g.FillClosedCurve(near, new[] { P(-20, 222), P(70, 206), P(160, 224), P(280, 204), P(280, 300), P(-20, 300) }, FillMode.Winding, 0.4f);
            g.Restore(state);
        }
        using var gold = new Pen(Theme.Accent, 21 * u);
        using var blue = new Pen(Theme.Sheikah, 21 * u);
        var a = new RectangleF(42 * u, 62 * u, 104 * u, 104 * u);
        var b = new RectangleF(110 * u, 62 * u, 104 * u, 104 * u);
        g.DrawEllipse(gold, a);
        g.DrawEllipse(blue, b);
        g.DrawArc(gold, a, -75, 60);   // l'or repasse devant en haut : les anneaux sont liés
        return bmp;
        PointF P(float x, float y) => new(x * u, y * u);
    }

    public static void WriteIcon(string path)
    {
        int[] sizes = { 16, 24, 32, 48, 64, 256 };
        using var f = new BinaryWriter(File.Create(path));
        f.Write((short)0); f.Write((short)1); f.Write((short)sizes.Length);
        var images = new byte[sizes.Length][];
        int at = 6 + 16 * sizes.Length;
        for (int i = 0; i < sizes.Length; i++)
        {
            using var m = new MemoryStream();
            using (var b = Draw(sizes[i])) b.Save(m, System.Drawing.Imaging.ImageFormat.Png);
            images[i] = m.ToArray();
            f.Write((byte)(sizes[i] & 255)); f.Write((byte)(sizes[i] & 255)); f.Write((short)0);
            f.Write((short)1); f.Write((short)32); f.Write(images[i].Length); f.Write(at);
            at += images[i].Length;
        }
        foreach (var i in images) f.Write(i);
    }
}
