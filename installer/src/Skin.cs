using System.Drawing.Drawing2D;
using System.Drawing.Text;

namespace FC4Enhanced.Setup;

/// <summary>
/// Pictures cut from the owner's graphics packs (installer/assets, see
/// tools/cut_assets.py) and the pieces the packs do not hold, drawn here:
/// blank step tabs, panels, fields, progress track, text buttons, window buttons.
/// All coordinates are in the 1280x720 layout of the mock-ups.
/// </summary>
static class Skin
{
    public static readonly Color Gold = Color.FromArgb(232, 176, 74);
    public static readonly Color GoldDim = Color.FromArgb(150, 112, 52);
    public static readonly Color Text = Color.FromArgb(242, 232, 214);
    public static readonly Color Muted = Color.FromArgb(190, 178, 160);
    public static readonly Color Green = Color.FromArgb(124, 214, 58);
    public static readonly Color Orange = Color.FromArgb(240, 150, 40);
    public static readonly Color Red = Color.FromArgb(226, 70, 44);
    public static readonly Color FieldColor = Color.FromArgb(24, 19, 16);

    static readonly Dictionary<string, Image> Cache = new();

    public static Image Img(string name)
    {
        if (Cache.TryGetValue(name, out var img)) return img;
        var file = name.Contains('.') ? name : name + ".png";
        using var s = Payload.Open("assets/" + file) ?? throw new FileNotFoundException("asset " + file);
        img = Image.FromStream(s);
        Cache[name] = img;
        return img;
    }

    public static Font Font(float px, FontStyle style = FontStyle.Regular, string family = "Segoe UI") =>
        FontCache(family, px, style);

    static readonly Dictionary<(string, float, FontStyle), Font> Fonts = new();
    static Font FontCache(string family, float px, FontStyle style)
    {
        if (!Fonts.TryGetValue((family, px, style), out var f))
        {
            try { f = new Font(family, px, style, GraphicsUnit.Pixel); }
            catch { f = new Font(FontFamily.GenericSansSerif, px, style, GraphicsUnit.Pixel); }
            Fonts[(family, px, style)] = f;
        }
        return f;
    }

    public static void Setup(Graphics g)
    {
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.InterpolationMode = InterpolationMode.HighQualityBicubic;
        g.PixelOffsetMode = PixelOffsetMode.HighQuality;
        g.TextRenderingHint = TextRenderingHint.AntiAliasGridFit;
    }

    /// <summary>Draws an image with its own aspect ratio, width given (height 0) or height given (width 0).</summary>
    public static RectangleF Draw(Graphics g, string name, float x, float y, float w, float h = 0)
    {
        var img = Img(name);
        if (h <= 0) h = w * img.Height / img.Width;
        if (w <= 0) w = h * img.Width / img.Height;
        var r = new RectangleF(x, y, w, h);
        g.DrawImage(img, r);
        return r;
    }

    public static void Cover(Graphics g, string name, RectangleF area)
    {
        var img = Img(name);
        float s = Math.Max(area.Width / img.Width, area.Height / img.Height);
        float w = img.Width * s, h = img.Height * s;
        g.DrawImage(img, area.X + (area.Width - w) / 2, area.Y + (area.Height - h) / 2, w, h);
    }

    public static GraphicsPath Round(RectangleF r, float radius)
    {
        var p = new GraphicsPath();
        float d = radius * 2;
        p.AddArc(r.X, r.Y, d, d, 180, 90);
        p.AddArc(r.Right - d, r.Y, d, d, 270, 90);
        p.AddArc(r.Right - d, r.Bottom - d, d, d, 0, 90);
        p.AddArc(r.X, r.Bottom - d, d, d, 90, 90);
        p.CloseFigure();
        return p;
    }

    /// <summary>The dark main panel with a gold frame and the red corner ornaments.</summary>
    public static void Panel(Graphics g, RectangleF r, bool corners = true)
    {
        using var path = Round(r, 6);
        using var fill = new LinearGradientBrush(r, Color.FromArgb(232, 20, 15, 12), Color.FromArgb(232, 10, 8, 7), 90f);
        g.FillPath(fill, path);
        using var glow = new Pen(Color.FromArgb(60, Gold), 5);
        g.DrawPath(glow, path);
        using var pen = new Pen(GoldDim, 1.5f);
        g.DrawPath(pen, path);
        if (!corners) return;
        Draw(g, "corner_tl", r.X - 6, r.Y - 6, 120);
        Draw(g, "corner_tr", r.Right - 114, r.Y - 6, 120);
    }

    /// <summary>A row or inner box: thin gold outline on a darker fill.</summary>
    public static void Box(Graphics g, RectangleF r, bool highlight = false, Color? tint = null)
    {
        using var path = Round(r, 5);
        var c = tint ?? (highlight ? Color.FromArgb(200, 70, 44, 14) : Color.FromArgb(170, 26, 21, 18));
        using var fill = new SolidBrush(c);
        g.FillPath(fill, path);
        using var pen = new Pen(highlight ? Gold : Color.FromArgb(120, GoldDim), highlight ? 1.6f : 1f);
        g.DrawPath(pen, path);
    }

    public static void Field(Graphics g, RectangleF r, string? text = null, bool readOnly = false)
    {
        using var path = Round(r, 4);
        using var fill = new SolidBrush(readOnly ? Color.FromArgb(200, 16, 13, 11) : FieldColor);
        g.FillPath(fill, path);
        using var pen = new Pen(Color.FromArgb(200, GoldDim), 1.2f);
        g.DrawPath(pen, path);
        Draw(g, "icon_folder", r.X + 7, r.Y + (r.Height - 18) / 2, 18);
        if (text != null)
            Label(g, text, new RectangleF(r.X + 32, r.Y, r.Width - 38, r.Height), 13, Text, align: StringAlignment.Near, vcenter: true, ellipsis: true);
    }

    /// <summary>Step tab: chevron, dark when waiting, red-orange when active, check when done.</summary>
    public static void Tab(Graphics g, RectangleF r, string number, string title, string icon, bool active, bool done, bool hover)
    {
        float n = 14;
        using var path = new GraphicsPath();
        path.AddPolygon(new[]
        {
            new PointF(r.X, r.Y), new PointF(r.Right - n, r.Y), new PointF(r.Right, r.Y + r.Height / 2),
            new PointF(r.Right - n, r.Bottom), new PointF(r.X, r.Bottom), new PointF(r.X + n, r.Y + r.Height / 2),
        });
        if (active)
        {
            using var glow = new Pen(Color.FromArgb(90, Orange), 6);
            g.DrawPath(glow, path);
            using var fill = new LinearGradientBrush(r, Color.FromArgb(255, 196, 48, 24), Color.FromArgb(255, 120, 18, 10), 90f);
            g.FillPath(fill, path);
        }
        else
        {
            using var fill = new LinearGradientBrush(r, Color.FromArgb(hover ? 250 : 235, 40, 32, 26), Color.FromArgb(235, 16, 12, 10), 90f);
            g.FillPath(fill, path);
        }
        using var pen = new Pen(active ? Color.FromArgb(255, 245, 200, 110) : GoldDim, active ? 2f : 1.3f);
        g.DrawPath(pen, path);
        Draw(g, icon, r.X + n + 14, r.Y + (r.Height - 26) / 2, 26);
        var text = new RectangleF(r.X + n + 48, r.Y, r.Width - n - 60, r.Height);
        Label(g, number, text, 17, active ? Color.White : Gold, FontStyle.Bold, StringAlignment.Near, true);
        var numWidth = g.MeasureString(number + " ", Font(17, FontStyle.Bold)).Width;
        Label(g, title, new RectangleF(text.X + numWidth - 4, r.Y, text.Width - numWidth, r.Height), 15, active ? Color.White : Text, FontStyle.Regular, StringAlignment.Near, true);
        if (done && !active) Draw(g, "icon_check_circle", r.Right - n - 26, r.Y + (r.Height - 20) / 2, 20);
    }

    /// <summary>Text button in the style of the pack's red "Installer" / "Terminer".</summary>
    public static void RedButton(Graphics g, RectangleF r, string text, bool hover, bool enabled = true)
    {
        using var path = Round(r, 8);
        if (enabled)
        {
            using var glow = new Pen(Color.FromArgb(hover ? 140 : 80, Orange), 7);
            g.DrawPath(glow, path);
        }
        using var fill = new LinearGradientBrush(r, enabled ? Color.FromArgb(214, 52, 26) : Color.FromArgb(80, 60, 50),
            enabled ? Color.FromArgb(120, 16, 10) : Color.FromArgb(50, 40, 34), 90f);
        g.FillPath(fill, path);
        using var pen = new Pen(enabled ? Color.FromArgb(250, 210, 120) : GoldDim, 2f);
        g.DrawPath(pen, path);
        Label(g, text, r, r.Height * 0.45f, enabled ? Color.White : Muted, FontStyle.Bold, StringAlignment.Center, true);
    }

    public static void ImageButton(Graphics g, string name, RectangleF r, bool hover, bool enabled = true)
    {
        var img = Img(name);
        if (!enabled)
        {
            using var attributes = new System.Drawing.Imaging.ImageAttributes();
            var m = new System.Drawing.Imaging.ColorMatrix { Matrix33 = 0.35f };
            attributes.SetColorMatrix(m);
            g.DrawImage(img, Rectangle.Round(r), 0, 0, img.Width, img.Height, GraphicsUnit.Pixel, attributes);
            return;
        }
        if (hover)
        {
            var grow = RectangleF.Inflate(r, r.Width * 0.015f, r.Height * 0.03f);
            g.DrawImage(img, grow);
        }
        else g.DrawImage(img, r);
    }

    public static void Pill(Graphics g, RectangleF r, CheckState state)
    {
        if (state == CheckState.Ok) { Draw(g, "pill_ok", r.X, r.Y, 0, r.Height); return; }
        var c = state == CheckState.Warning ? Orange : Red;
        var w = r.Height * 2.5f;
        var box = new RectangleF(r.X, r.Y, w, r.Height);
        using var path = Round(box, r.Height / 2);
        using var fill = new SolidBrush(Color.FromArgb(70, c));
        g.FillPath(fill, path);
        using var pen = new Pen(c, 1.5f);
        g.DrawPath(pen, path);
        Label(g, state == CheckState.Warning ? Lang.T("À voir", "Check") : Lang.T("Bloquant", "Blocking"), box, r.Height * 0.42f, c, FontStyle.Bold, StringAlignment.Center, true);
    }

    public static void Tag(Graphics g, RectangleF r, string text, bool on)
    {
        var c = on ? Green : Muted;
        using var path = new GraphicsPath();
        float s = 6;
        path.AddPolygon(new[] { new PointF(r.X + s, r.Y), new PointF(r.Right, r.Y), new PointF(r.Right - s, r.Bottom), new PointF(r.X, r.Bottom) });
        using var fill = new SolidBrush(Color.FromArgb(40, c));
        g.FillPath(fill, path);
        using var pen = new Pen(c, 1.2f);
        g.DrawPath(pen, path);
        Label(g, text, r, 11.5f, c, FontStyle.Bold, StringAlignment.Center, true);
    }

    public static void Progress(Graphics g, RectangleF r, double fraction)
    {
        using var path = Round(r, r.Height / 2);
        using var track = new SolidBrush(Color.FromArgb(230, 14, 11, 9));
        g.FillPath(track, path);
        var img = Img("progress.jpg");
        // The mock-up bar: its left 80 % is the red striped fill.
        var w = (float)(r.Width * Math.Clamp(fraction, 0, 1));
        if (w > 2)
        {
            var state = g.Save();
            g.SetClip(path);
            float srcW = img.Width * 0.80f * Math.Min(1f, w / r.Width / 0.80f);
            g.DrawImage(img, new RectangleF(r.X, r.Y, w, r.Height), new RectangleF(0, 0, Math.Max(8, srcW), img.Height), GraphicsUnit.Pixel);
            g.Restore(state);
        }
        using var pen = new Pen(Gold, 1.6f);
        g.DrawPath(pen, path);
    }

    /// <summary>"Soutenir sur Ko-fi" (Ko-fi blue, white cup).</summary>
    public static void KoFi(Graphics g, RectangleF r, bool hover)
    {
        using var path = Round(r, r.Height / 2);
        using var fill = new SolidBrush(hover ? Color.FromArgb(255, 64, 190, 240) : Color.FromArgb(235, 41, 171, 224));
        g.FillPath(fill, path);
        using var pen = new Pen(Color.FromArgb(200, 255, 255, 255), 1.2f);
        g.DrawPath(pen, path);
        // Cup: body, handle and a small heart.
        float x = r.X + 12, y = r.Y + r.Height / 2 - 6;
        using var white = new SolidBrush(Color.White);
        g.FillRectangle(white, x, y, 12, 10);
        g.DrawArc(pen, x + 10, y + 1, 6, 6, -90, 180);
        using var red = new SolidBrush(Color.FromArgb(255, 94, 91));
        g.FillEllipse(red, x + 3, y + 2, 3.5f, 3.5f);
        g.FillEllipse(red, x + 5.5f, y + 2, 3.5f, 3.5f);
        g.FillPolygon(red, new[] { new PointF(x + 3, y + 4.2f), new PointF(x + 9, y + 4.2f), new PointF(x + 6, y + 7.5f) });
        Label(g, Lang.T("Soutenir sur Ko-fi", "Support on Ko-fi"), new RectangleF(r.X + 30, r.Y, r.Width - 34, r.Height), 12.5f, Color.White, FontStyle.Bold, StringAlignment.Near, true);
    }

    public static void WindowButton(Graphics g, RectangleF r, bool close, bool hover)
    {
        using var path = Round(r, 4);
        using var fill = new SolidBrush(hover ? (close ? Color.FromArgb(220, 180, 30, 20) : Color.FromArgb(200, 70, 56, 40)) : Color.FromArgb(150, 12, 10, 8));
        g.FillPath(fill, path);
        using var pen = new Pen(Color.FromArgb(230, 240, 228, 210), 1.6f);
        var c = new PointF(r.X + r.Width / 2, r.Y + r.Height / 2);
        if (close)
        {
            g.DrawLine(pen, c.X - 5, c.Y - 5, c.X + 5, c.Y + 5);
            g.DrawLine(pen, c.X - 5, c.Y + 5, c.X + 5, c.Y - 5);
        }
        else g.DrawLine(pen, c.X - 6, c.Y + 3, c.X + 6, c.Y + 3);
    }

    public static void Label(Graphics g, string text, RectangleF r, float px, Color color, FontStyle style = FontStyle.Regular,
        StringAlignment align = StringAlignment.Near, bool vcenter = false, bool ellipsis = false)
    {
        using var format = new StringFormat
        {
            Alignment = align, LineAlignment = vcenter ? StringAlignment.Center : StringAlignment.Near,
            Trimming = ellipsis ? StringTrimming.EllipsisPath : StringTrimming.Word,
            FormatFlags = ellipsis ? StringFormatFlags.NoWrap : 0,
        };
        using var shadow = new SolidBrush(Color.FromArgb(160, 0, 0, 0));
        var font = Font(px, style);
        g.DrawString(text, font, shadow, new RectangleF(r.X + 1, r.Y + 1, r.Width, r.Height), format);
        using var brush = new SolidBrush(color);
        g.DrawString(text, font, brush, r, format);
    }

    public static void Title(Graphics g, string icon, string title, string subtitle, float x, float y)
    {
        Draw(g, icon, x, y, 46);
        Label(g, title, new RectangleF(x + 60, y - 4, 800, 34), 26, Text, FontStyle.Bold);
        Label(g, subtitle, new RectangleF(x + 60, y + 28, 860, 22), 14, Muted, FontStyle.Italic);
    }

    // ------------------------------------------------------------------ language-dependent pieces
    // French: the owner's images as they are. English: text-free copies made by
    // tools/english_assets.py, with the text drawn here.
    static readonly Color ButtonText = Color.FromArgb(244, 238, 226);
    static readonly Color Chevron = Color.FromArgb(246, 196, 72);

    public static void Header(Graphics g, float width)
    {
        if (!Lang.En) { Draw(g, "header.jpg", 0, 0, width); return; }
        Draw(g, "header_blank.jpg", 0, 0, width);
        Label(g, "Mod Installer", new RectangleF(width / 2 - 140, 112, 280, 38), 23, Color.White, FontStyle.Bold | FontStyle.Italic, StringAlignment.Center, true);
    }

    /// <summary>"FR" / "EN" switch next to Ko-fi.</summary>
    public static void LangButton(Graphics g, RectangleF r, string text, bool active, bool hover)
    {
        using var path = Round(r, r.Height / 2);
        using var fill = new SolidBrush(active ? Color.FromArgb(240, Gold) : hover ? Color.FromArgb(200, 70, 56, 40) : Color.FromArgb(160, 12, 10, 8));
        g.FillPath(fill, path);
        using var pen = new Pen(active ? Color.FromArgb(250, 230, 170) : Gold, 1.2f);
        g.DrawPath(pen, path);
        Label(g, text, r, 12.5f, active ? Color.FromArgb(30, 20, 10) : Text, FontStyle.Bold, StringAlignment.Center, true);
    }

    /// <summary>Header pill shown when main has changes this setup does not carry.</summary>
    public static void UpdateButton(Graphics g, RectangleF r, string text, bool hover)
    {
        using var path = Round(r, r.Height / 2);
        using var fill = new SolidBrush(hover ? Color.FromArgb(240, 120, 190, 50) : Color.FromArgb(220, 70, 130, 30));
        g.FillPath(fill, path);
        using var pen = new Pen(Color.FromArgb(230, 200, 250, 160), 1.2f);
        g.DrawPath(pen, path);
        Label(g, text, r, 12.5f, Color.White, FontStyle.Bold, StringAlignment.Center, true);
    }

    /// <summary>"Retour" / "Suivant" (Back / Next).</summary>
    public static void NavButton(Graphics g, bool next, RectangleF r, bool hover, bool enabled = true)
    {
        if (!Lang.En) { ImageButton(g, next ? "btn_next" : "btn_back", r, hover, enabled); return; }
        ImageButton(g, "btn_dark_blank", r, hover, enabled);
        float cy = r.Y + r.Height * 0.46f, s = r.Height * 0.15f;
        float cx = r.X + r.Width * (next ? 0.78f : 0.26f);
        using var pen = new Pen(enabled ? Chevron : Color.FromArgb(90, Chevron), r.Height * 0.06f) { StartCap = LineCap.Round, EndCap = LineCap.Round, LineJoin = LineJoin.Round };
        float d = next ? s * 0.55f : -s * 0.55f;
        g.DrawLines(pen, new[] { new PointF(cx - d, cy - s), new PointF(cx + d, cy), new PointF(cx - d, cy + s) });
        var text = next ? new RectangleF(r.X + r.Width * 0.18f, r.Y, r.Width * 0.50f, r.Height * 0.92f)
                        : new RectangleF(r.X + r.Width * 0.36f, r.Y, r.Width * 0.46f, r.Height * 0.92f);
        Label(g, next ? "Next" : "Back", text, r.Height * 0.32f, enabled ? ButtonText : Color.FromArgb(90, ButtonText), FontStyle.Bold, StringAlignment.Center, true);
    }

    public static void InstallButton(Graphics g, RectangleF r, bool hover, bool enabled)
    {
        if (!Lang.En) { ImageButton(g, "btn_install", r, hover, enabled); return; }
        ImageButton(g, "btn_install_blank", r, hover, enabled);
        var c = enabled ? Color.White : Color.FromArgb(100, Color.White);
        using var pen = new Pen(Color.FromArgb(enabled ? 170 : 60, 255, 240, 220), 1.4f);
        float x = r.X + r.Width * 0.40f;
        g.DrawLine(pen, x, r.Y + r.Height * 0.36f, x, r.Y + r.Height * 0.62f);
        Label(g, "Install", new RectangleF(r.X + r.Width * 0.42f, r.Y, r.Width * 0.38f, r.Height * 0.96f), r.Height * 0.46f, c, FontStyle.Bold, StringAlignment.Center, true);
    }

    public static void BrowseButton(Graphics g, RectangleF r, bool hover)
    {
        if (!Lang.En) { ImageButton(g, "btn_browse", r, hover); return; }
        ImageButton(g, "btn_browse_blank", r, hover);
        Label(g, "Browse", new RectangleF(r.X + r.Width * 0.36f, r.Y, r.Width * 0.58f, r.Height * 0.96f), r.Height * 0.38f, ButtonText, FontStyle.Bold, StringAlignment.Center, true);
    }

    /// <summary>The NVIDIA panel of page 03: logo, "DLL libraries" and its line of text.</summary>
    public static void NvidiaSide(Graphics g, float x, float y, float w)
    {
        if (!Lang.En) { Draw(g, "side_nvidia.jpg", x, y, w); return; }
        using (var black = new SolidBrush(Color.Black)) g.FillRectangle(black, x, y, w, 164);
        Draw(g, "side_nvidia_logo.jpg", x, y, w);
        Label(g, "DLL libraries", new RectangleF(x + 8, y + 54, w - 8, 28), 19, Color.FromArgb(240, 222, 184), FontStyle.Bold);
        Draw(g, "divider_gold", x + (w - 140) / 2, y + 80, 140);
        Label(g, "Select and check the NVIDIA libraries needed by the Far Cry 4 Enhanced mod.", new RectangleF(x + 8, y + 104, w - 10, 58), 12.5f, Text);
    }
}
