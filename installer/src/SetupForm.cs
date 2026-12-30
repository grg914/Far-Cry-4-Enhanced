using System.Drawing.Imaging;
using System.Runtime.InteropServices;

namespace FC4Enhanced.Setup;

/// <summary>
/// The installer window, drawn after the owner's mock-ups (FC4-Enhanced-Fenetres-4K):
/// 01 Emplacements, 02 Composants, 03 DLL NVIDIA, 04 Vérification, 05 Installation,
/// then the "Installation terminée" page. With --uninstall: the removal page.
/// Layout in 1280x720 units, scaled to the screen's DPI.
/// </summary>
public sealed class SetupForm : Form
{
    const float LW = 1280, LH = 720;
    static readonly string[] TabFiles = { "Emplacements", "Composants", "DLL-NVIDIA", "Verification", "Installation" };
    static string[] TabTitles => Lang.En
        ? new[] { "Locations", "Components", "NVIDIA DLLs", "Checks", "Installation" }
        : new[] { "Emplacements", "Composants", "DLL NVIDIA", "Vérification", "Installation" };
    static readonly string[] TabIcons = { "icon_folder", "icon_gear", "icon_dll", "icon_shield", "icon_download" };

    bool uninstallMode;
    readonly bool launchedForUninstall;
    readonly WorkPaths paths = new();
    InstallManifest? previous;
    readonly BuildInfo? build;
    readonly InstallOptions o;
    NvidiaScan scan;
    string scannedDir;
    List<CheckItem> checks = new();
    bool blocking = true;

    float scale = 1;
    int step, reached;
    bool running, finished, failed, purge;
    double progress;
    string current = "", status = "";
    readonly List<string> log = new();
    List<string> result = new();

    bool offscreen;
    Updates.Info? update;
    bool updateOpen, painting;
    PointF mouse = new(-1, -1);
    readonly List<(RectangleF Rect, Action Click)> hits = new();
    readonly Dictionary<string, TextBox> boxes = new();

    public SetupForm(bool uninstall)
    {
        uninstallMode = launchedForUninstall = uninstall;
        previous = paths.ReadManifest();
        build = Payload.Build;
        var p = previous?.Options;
        o = new InstallOptions
        {
            GameBin = GameLocator.Guess(previous),
            GoldenPath = GameLocator.FindUserFile(p?.GoldenPath, "FC4GoldenPath*.zip", "_FC4_GoldenPath.bin"),
            ImprovedGraphics = GameLocator.FindUserFile(p?.ImprovedGraphics, "Improved Graphics*.zip"),
            NvidiaDir = GameLocator.DefaultNvidiaDir(previous),
            ProjectGuid = Guid.TryParse(p?.ProjectGuid, out var g) ? g.ToString() : Guid.NewGuid().ToString(),
        };
        if (p != null)
        {
            o.FrameGeneration = p.FrameGeneration; o.NeuralRendering = p.NeuralRendering; o.Reflex2 = p.Reflex2;
            o.HdTextures = p.HdTextures; o.GoldenLighting = p.GoldenLighting; o.DiagnosticLog = p.DiagnosticLog;
            o.MethodEnhanced = p.MethodEnhanced; o.MethodMoteur = p.MethodMoteur; o.MethodHybride = p.MethodHybride;
        }
        scannedDir = o.NvidiaDir;
        scan = NvidiaScan.Run(o.NvidiaDir, build);

        o.Language = Lang.Code;
        SetWindowText();
        FormBorderStyle = FormBorderStyle.None;
        StartPosition = FormStartPosition.CenterScreen;
        AutoScaleMode = AutoScaleMode.None;
        DoubleBuffered = true;
        BackColor = Color.Black;
        try { Icon = Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }
        ClientSize = new Size((int)LW, (int)LH);

        AddBox("game", () => o.GameBin, v => o.GameBin = v);
        AddBox("golden", () => o.GoldenPath, v => o.GoldenPath = v);
        AddBox("graphics", () => o.ImprovedGraphics, v => o.ImprovedGraphics = v);
        AddBox("nvidia", () => o.NvidiaDir, v => o.NvidiaDir = v);
        AddBox("nvidia3", () => o.NvidiaDir, v => o.NvidiaDir = v);
        AddBox("guid", () => o.ProjectGuid, v => o.ProjectGuid = v);
    }

    // ------------------------------------------------------------------ window plumbing
    void AddBox(string key, Func<string> get, Action<string> set)
    {
        var box = new TextBox { BorderStyle = BorderStyle.None, BackColor = Skin.FieldColor, ForeColor = Skin.Text, Text = get(), Visible = false };
        box.TextChanged += (_, _) =>
        {
            set(box.Text);
            foreach (var other in boxes.Values.Where(b => b != box && b.Tag == (object)key)) other.Text = box.Text;
            if (key.StartsWith("nvidia")) foreach (var b in boxes) if (b.Key.StartsWith("nvidia") && b.Value != box && b.Value.Text != box.Text) b.Value.Text = box.Text;
            Invalidate();
        };
        boxes[key] = box;
        Controls.Add(box);
    }

    Dictionary<string, RectangleF> FieldRects()
    {
        var r = new Dictionary<string, RectangleF>();
        if (uninstallMode || offscreen || updateOpen) return r;
        if (step == 0)
            for (int i = 0; i < 4; i++) r[new[] { "game", "golden", "graphics", "nvidia" }[i]] = new RectangleF(620, 334 + i * 62, 420, 34);
        if (step == 2) { r["nvidia3"] = new RectangleF(540, 522, 540, 30); r["guid"] = new RectangleF(540, 590, 380, 30); }
        return r;
    }

    void PlaceBoxes()
    {
        var rects = FieldRects();
        foreach (var (key, box) in boxes)
        {
            if (!rects.TryGetValue(key, out var r)) { box.Visible = false; continue; }
            box.Font = new Font("Segoe UI", 13 * scale, FontStyle.Regular, GraphicsUnit.Pixel);
            int h = box.PreferredHeight;
            box.Bounds = new Rectangle((int)((r.X + 32) * scale), (int)((r.Y + r.Height / 2) * scale - h / 2f), (int)((r.Width - 40) * scale), h);
            box.Visible = true;
        }
    }

    void ApplyScale(int dpi)
    {
        var area = Screen.FromPoint(Cursor.Position).WorkingArea;
        scale = Math.Min(dpi / 96f, Math.Min(area.Width * 0.96f / LW, area.Height * 0.96f / LH));
        ClientSize = new Size((int)(LW * scale), (int)(LH * scale));
        RoundCorners();
        PlaceBoxes();
        Invalidate();
    }

    // Rounded window corners: Windows 11 draws them smooth (DWM); on Windows 10
    // the window is cut to a rounded region instead.
    [DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(IntPtr hwnd, int attribute, ref int value, int size);
    bool dwmCorners;

    void RoundCorners()
    {
        if (!IsHandleCreated) return;
        if (!dwmCorners)
        {
            int round = 2; // DWMWA_WINDOW_CORNER_PREFERENCE = 33, DWMWCP_ROUND = 2
            try { dwmCorners = DwmSetWindowAttribute(Handle, 33, ref round, sizeof(int)) == 0; } catch { }
        }
        if (dwmCorners) return;
        using var path = Skin.Round(new RectangleF(0, 0, ClientSize.Width, ClientSize.Height), 12 * scale);
        var old = Region;
        Region = new Region(path);
        old?.Dispose();
    }

    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        ApplyScale(DeviceDpi);
        CenterToScreen();
    }

    protected override async void OnShown(EventArgs e)
    {
        base.OnShown(e);
        if (build == null || launchedForUninstall || Environment.GetCommandLineArgs().Contains("--no-update-check")) return;
        update = await Updates.CheckAsync(build.Commit);
        Invalidate();
    }

    protected override void OnDpiChanged(DpiChangedEventArgs e)
    {
        base.OnDpiChanged(e);
        ApplyScale(e.DeviceDpiNew);
    }

    protected override void OnPaint(PaintEventArgs e)
    {
        var g = e.Graphics;
        Skin.Setup(g);
        g.ScaleTransform(scale, scale);
        hits.Clear();
        PaintAll(g);
    }

    protected override void OnMouseMove(MouseEventArgs e)
    {
        mouse = new PointF(e.X / scale, e.Y / scale);
        Cursor = hits.Any(h => h.Rect.Contains(mouse)) ? Cursors.Hand : Cursors.Default;
        Invalidate();
    }

    protected override void OnMouseLeave(EventArgs e) { mouse = new PointF(-1, -1); Invalidate(); }

    [DllImport("user32.dll")] static extern bool ReleaseCapture();
    [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr hWnd, int msg, IntPtr wParam, IntPtr lParam);

    protected override void OnMouseDown(MouseEventArgs e)
    {
        var p = new PointF(e.X / scale, e.Y / scale);
        if (e.Button == MouseButtons.Left && p.Y < 166 && !hits.Any(h => h.Rect.Contains(p)))
        {
            ReleaseCapture();
            SendMessage(Handle, 0xA1, (IntPtr)2, IntPtr.Zero); // drag by the header
        }
    }

    protected override void OnMouseClick(MouseEventArgs e)
    {
        if (e.Button != MouseButtons.Left) return;
        var p = new PointF(e.X / scale, e.Y / scale);
        for (int i = hits.Count - 1; i >= 0; i--)
            if (hits[i].Rect.Contains(p)) { hits[i].Click(); Invalidate(); return; }
    }

    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        if (running) { e.Cancel = true; return; }
        if (uninstallMode && finished) Installer.ScheduleSelfDelete(paths);
        base.OnFormClosing(e);
    }

    bool Hit(RectangleF r, Action click, bool enabled = true)
    {
        if (!enabled || offscreen || updateOpen && !painting) return false;
        hits.Add((r, click));
        return r.Contains(mouse);
    }

    // ------------------------------------------------------------------ navigation
    void Go(int target)
    {
        if (running || finished) return;
        step = Math.Clamp(target, 0, 4);
        reached = Math.Max(reached, step);
        if (step >= 1 && !string.Equals(scannedDir, o.NvidiaDir, StringComparison.OrdinalIgnoreCase)) Rescan();
        if (step >= 3) checks = Installer.Check(o, build, scan, paths, out blocking);
        PlaceBoxes();
        Invalidate();
    }

    void Rescan()
    {
        UseWaitCursor = true;
        try { scannedDir = o.NvidiaDir; scan = NvidiaScan.Run(o.NvidiaDir, build); }
        finally { UseWaitCursor = false; }
    }

    void BrowseFolder(string key)
    {
        using var dlg = new FolderBrowserDialog { UseDescriptionForTitle = true, Description = key == "game" ? Lang.T("Dossier de Far Cry 4 (ou son dossier bin)", "Far Cry 4 folder (or its bin folder)") : Lang.T("Dossier contenant les DLL NVIDIA", "Folder with the NVIDIA DLLs") };
        var box = boxes[key];
        if (Directory.Exists(box.Text)) dlg.InitialDirectory = box.Text;
        if (dlg.ShowDialog(this) != DialogResult.OK) return;
        box.Text = key == "game" ? GameLocator.ResolveBin(dlg.SelectedPath) ?? dlg.SelectedPath : dlg.SelectedPath;
        if (key.StartsWith("nvidia")) Rescan();
    }

    void BrowseFile(string key, string filter)
    {
        using var dlg = new OpenFileDialog { Filter = filter, CheckFileExists = true };
        var box = boxes[key];
        try { if (File.Exists(box.Text)) dlg.InitialDirectory = Path.GetDirectoryName(box.Text); } catch { }
        if (dlg.ShowDialog(this) == DialogResult.OK) box.Text = dlg.FileName;
    }

    void SetWindowText() => Text = uninstallMode
        ? Lang.T("Far Cry 4 Enhanced - Désinstallation", "Far Cry 4 Enhanced - Uninstall")
        : Lang.T("Far Cry 4 Enhanced - Installateur", "Far Cry 4 Enhanced - Setup");

    /// <summary>FR / EN switch in the header: texts, NVIDIA roles and checks follow at once.</summary>
    void SetLanguage(bool english)
    {
        if (Lang.En == english) return;
        Lang.En = english;
        o.Language = Lang.Code;
        SetWindowText();
        if (!uninstallMode && !running)
        {
            Rescan();
            if (step >= 3 && step <= 4) checks = Installer.Check(o, build, scan, paths, out blocking);
        }
        Invalidate();
    }

    void SwitchMode(bool uninstall)
    {
        if (running) return;
        uninstallMode = uninstall;
        previous = paths.ReadManifest();
        finished = failed = purge = false;
        progress = 0; status = ""; current = ""; log.Clear();
        if (!uninstall) { step = 0; reached = 0; }
        SetWindowText();
        PlaceBoxes();
        Invalidate();
    }

    public const string KoFiUrl = "https://ko-fi.com/grg914";

    // Owner's links (Golden Path, Improved Graphics) and NVIDIA's Streamline download page.
    static readonly Dictionary<string, string> DownloadPages = new()
    {
        ["golden"] = "https://downloads.fcmodding.com/fc4/golden-path-mod/",
        ["graphics"] = "https://www.nexusmods.com/farcry4/mods/115",
        ["nvidia"] = "https://developer.nvidia.com/rtx/streamline/get-started",
    };

    static void OpenUrl(string url)
    {
        try { System.Diagnostics.Process.Start(new System.Diagnostics.ProcessStartInfo(url) { UseShellExecute = true }); } catch { }
    }

    static void OpenKoFi() => OpenUrl(KoFiUrl);

    void StartInstall()
    {
        if (build == null || blocking || running) return;
        running = true; failed = false; log.Clear(); progress = 0; status = Lang.T("Installation en cours... Veuillez patienter.", "Installing... Please wait.");
        var engine = new Installer((text, fraction) => BeginInvoke(() =>
        {
            if (fraction >= 0) { progress = fraction; current = text; }
            log.Add($"[{DateTime.Now:HH:mm:ss}] {text.Trim()}");
            Invalidate();
        }));
        var options = o;
        Task.Run(() => engine.Install(options, build, scan, paths)).ContinueWith(t => BeginInvoke(() =>
        {
            running = false;
            if (t.Exception != null)
            {
                failed = true;
                status = Lang.T("Échec : ", "Failed: ") + t.Exception.InnerException?.Message;
                log.Add(status);
            }
            else { result = t.Result; finished = true; step = 5; }
            PlaceBoxes();
            Invalidate();
        }));
    }

    void StartUninstall()
    {
        if (running || finished) return;
        running = true; log.Clear(); status = Lang.T("Désinstallation en cours...", "Uninstalling...");
        var engine = new Installer((text, fraction) => BeginInvoke(() =>
        {
            if (fraction >= 0) progress = fraction;
            log.Add($"[{DateTime.Now:HH:mm:ss}] {text.Trim()}");
            Invalidate();
        }));
        bool all = purge;
        Task.Run(() => engine.Uninstall(paths, all)).ContinueWith(t => BeginInvoke(() =>
        {
            running = false;
            if (t.Exception != null) { failed = true; status = Lang.T("Échec : ", "Failed: ") + t.Exception.InnerException?.Message; }
            else
            {
                finished = true;
                status = t.Result.Count == 0 ? Lang.T("Far Cry 4 Enhanced a été retiré. Le jeu est revenu à l'origine.", "Far Cry 4 Enhanced was removed. The game is back to its original state.") : string.Join("\n", t.Result);
            }
            log.Add(status);
            Invalidate();
        }));
    }

    // ------------------------------------------------------------------ painting
    void PaintAll(Graphics g)
    {
        var all = new RectangleF(0, 0, LW, LH);
        Skin.Cover(g, "background.jpg", all);
        using (var shade = new SolidBrush(Color.FromArgb(70, 0, 0, 0))) g.FillRectangle(shade, all);
        Skin.Header(g, LW);
        var min = new RectangleF(1192, 8, 36, 26);
        var close = new RectangleF(1234, 8, 38, 26);
        Skin.WindowButton(g, min, false, Hit(min, () => WindowState = FormWindowState.Minimized));
        Skin.WindowButton(g, close, true, Hit(close, Close, !running));
        var kofi = new RectangleF(1018, 8, 166, 26);
        Skin.KoFi(g, kofi, Hit(kofi, OpenKoFi));
        var fr = new RectangleF(924, 8, 42, 26);
        var en = new RectangleF(968, 8, 42, 26);
        Skin.LangButton(g, fr, "FR", !Lang.En, Hit(fr, () => SetLanguage(false), !running));
        Skin.LangButton(g, en, "EN", Lang.En, Hit(en, () => SetLanguage(true), !running));
        // Direct uninstall from the setup window when the mod is installed (and back).
        if (!launchedForUninstall && !running && (uninstallMode ? !finished : File.Exists(paths.Manifest)))
        {
            var swap = new RectangleF(1018, 40, 166, 26);
            Skin.LangButton(g, swap, uninstallMode ? Lang.T("Installation", "Setup") : Lang.T("Désinstaller", "Uninstall"), false, Hit(swap, () => SwitchMode(!uninstallMode)));
        }

        if (update != null && !uninstallMode && !running)
        {
            var up = new RectangleF(846, 40, 166, 26);
            Skin.UpdateButton(g, up, Lang.T($"Mise à jour ({update.Ahead})", $"Update ({update.Ahead})"), Hit(up, () => ShowUpdate(true)));
        }
        if (updateOpen && update != null)
        {
            PaintPages(g);
            PaintUpdate(g);
            return;
        }
        PaintPages(g);
    }

    void PaintPages(Graphics g)
    {
        if (uninstallMode) { PaintUninstall(g); return; }

        for (int i = 0; i < 5; i++)
        {
            var r = new RectangleF(30 + i * 245, 176, 254, 46);
            int index = i;
            bool hover = Hit(r, () => Go(index), !running && !finished && i <= reached);
            Skin.Tab(g, r, $"0{i + 1}", TabTitles[i], TabIcons[i], step == i, finished || i < reached && i != step, hover);
        }
        if (step == 5) { PaintDone(g); return; }

        Skin.Panel(g, new RectangleF(40, 234, 1200, 392));
        switch (step)
        {
            case 0: PaintLocations(g); break;
            case 1: PaintComponents(g); break;
            case 2: PaintDlls(g); break;
            case 3: PaintChecks(g); break;
            case 4: PaintInstall(g); break;
        }
        Skin.Draw(g, "divider_lotus", 440, 650, 400);
        var back = new RectangleF(150, 644, 190, 62);
        Skin.NavButton(g, false, back, Hit(back, () => Go(step - 1), step > 0 && !running), step > 0 && !running);
        if (step < 4)
        {
            var next = new RectangleF(940, 644, 190, 62);
            Skin.NavButton(g, true, next, Hit(next, () => Go(step + 1)));
        }
        else
        {
            var install = new RectangleF(880, 650, 310, 52);
            bool can = build != null && !blocking && !running;
            Skin.InstallButton(g, install, Hit(install, StartInstall, can), can);
        }
    }

    void ShowUpdate(bool open)
    {
        updateOpen = open && update != null;
        PlaceBoxes();
        Invalidate();
    }

    /// <summary>Update panel: what changed on main since this setup was built.</summary>
    void PaintUpdate(Graphics g)
    {
        if (update == null) return;
        using (var dim = new SolidBrush(Color.FromArgb(190, 0, 0, 0))) g.FillRectangle(dim, 0, 166, LW, LH - 166);
        painting = true;
        try
        {
            var box = new RectangleF(200, 188, 880, 508);
            Skin.Panel(g, box);
            string since = build?.ShortCommit ?? "";
            Skin.Title(g, "icon_download", Lang.T("Mise à jour disponible", "Update available"),
                Lang.T($"{update.Ahead} changement(s) sur main depuis cette version ({since}).", $"{update.Ahead} change(s) on main since this version ({since})."), 234, 208);
            Skin.Draw(g, "divider_gold", 565, 262, 150);
            const int max = 10;
            float y = 284;
            foreach (var c in update.Changes.Take(max))
            {
                var when = c.Date == DateTime.MinValue ? "" : c.Date.ToLocalTime().ToString("dd/MM HH:mm");
                Skin.Label(g, when, new RectangleF(236, y, 96, 24), 13, Skin.Muted, FontStyle.Regular, StringAlignment.Near, true);
                Skin.Label(g, c.Sha, new RectangleF(334, y, 70, 24), 13, Skin.Gold, FontStyle.Bold, StringAlignment.Near, true);
                Skin.Label(g, c.Title, new RectangleF(406, y, 640, 24), 14, Skin.Text, FontStyle.Regular, StringAlignment.Near, true, true);
                y += 28;
            }
            if (update.Changes.Count > max)
                Skin.Label(g, Lang.T($"+ {update.Changes.Count - max} autre(s) : voir GitHub", $"+ {update.Changes.Count - max} more: see GitHub"), new RectangleF(406, y, 640, 24), 13, Skin.Muted, FontStyle.Italic, StringAlignment.Near, true);
            var repo = Updates.LocalRepo(build);
            Skin.Label(g, repo != null
                    ? Lang.T("« Mettre à jour » récupère main, reconstruit l'installateur sur ce PC puis l'ouvre (vos réglages sont gardés).", "\"Update\" pulls main, rebuilds the setup on this PC and opens it (your settings are kept).")
                    : Lang.T("Dépôt local introuvable : « Mettre à jour » ouvre la page des changements sur GitHub.", "Local repository not found: \"Update\" opens the changes on GitHub."),
                new RectangleF(236, 590, 808, 22), 13, Skin.Muted, FontStyle.Italic, StringAlignment.Center, true);
            var later = new RectangleF(300, 626, 190, 44);
            var web = new RectangleF(510, 626, 190, 44);
            var go = new RectangleF(720, 626, 260, 48);
            Skin.LangButton(g, later, Lang.T("Plus tard", "Later"), false, Hit(later, () => ShowUpdate(false)));
            Skin.LangButton(g, web, Lang.T("Voir sur GitHub", "See on GitHub"), false, Hit(web, () => OpenUrl(Updates.CommitsPage)));
            Skin.RedButton(g, go, Lang.T("Mettre à jour", "Update"), Hit(go, () => RunUpdate(repo)));
            var close = new RectangleF(1234, 8, 38, 26);
            Hit(close, Close);
        }
        finally { painting = false; }
    }

    void RunUpdate(string? repo)
    {
        if (running) return;
        if (repo == null || !Updates.StartRebuild(repo)) { OpenUrl(Updates.CommitsPage); return; }
        Close();
    }

    void PaintLocations(Graphics g)
    {
        Skin.Title(g, "icon_folder", Lang.T("01 – Emplacements", "01 – Locations"), Lang.T("Sélectionnez les dossiers et fichiers nécessaires à l'installation du mod Far Cry 4 Enhanced.", "Select the folders and files needed to install the Far Cry 4 Enhanced mod."), 74, 252);
        Skin.Draw(g, "divider_gold", 565, 300, 150);
        var rows = new (string Key, string Badge, string Title, string Desc, bool Folder)[]
        {
            ("game", "badge_game.jpg", Lang.T("Dossier Far Cry 4", "Far Cry 4 folder"), Lang.T("Dossier du jeu (ou son dossier bin).", "The game folder (or its bin folder)."), true),
            ("golden", "badge_golden.jpg", Lang.T("Fichier Golden Path", "Golden Path file"), Lang.T("Votre zip FC4 Golden Path (éclairage E3 2014). Facultatif.\nCliquez sur l'image pour le télécharger.", "Your FC4 Golden Path zip (E3 2014 lighting). Optional.\nClick the picture to download it."), false),
            ("graphics", "badge_graphics.jpg", Lang.T("Fichier Improved Graphics", "Improved Graphics file"), Lang.T("Votre zip Improved Graphics (textures HD). Facultatif.\nCliquez sur l'image pour le télécharger.", "Your Improved Graphics zip (HD textures). Optional.\nClick the picture to download it."), false),
            ("nvidia", "badge_nvidia.jpg", Lang.T("Dossier NVIDIA / Streamline", "NVIDIA / Streamline folder"), Lang.T("Dossier de vos DLL NVIDIA (DLSS, FG, Reflex 2).\nCliquez sur l'image : page Streamline.", "Folder with your NVIDIA DLLs (DLSS, FG, Reflex 2).\nClick the picture: Streamline page."), true),
        };
        for (int i = 0; i < rows.Length; i++)
        {
            var row = rows[i];
            float y = 334 + i * 62;
            var badge = new RectangleF(84, y - 4, 180, 44);
            Skin.Draw(g, row.Badge, badge.X, badge.Y, badge.Width, badge.Height);
            // Click on a mod / NVIDIA badge: its download page (files are never bundled).
            if (DownloadPages.TryGetValue(row.Key, out var page) && Hit(badge, () => OpenUrl(page)))
                using (var pen = new Pen(Skin.Gold, 2f)) g.DrawRectangle(pen, badge.X, badge.Y, badge.Width, badge.Height);
            Skin.Label(g, row.Title, new RectangleF(286, y - 6, 330, 22), 16, Skin.Text, FontStyle.Bold);
            Skin.Label(g, row.Desc, new RectangleF(286, y + 16, 330, 34), 11.5f, Skin.Muted);
            var field = new RectangleF(620, y, 420, 34);
            Skin.Field(g, field, offscreen ? boxes[row.Key].Text : null);
            var b = new RectangleF(1056, y - 1, 108, 36);
            string key = row.Key;
            bool folder = row.Folder;
            bool hover = Hit(b, () =>
            {
                if (folder) BrowseFolder(key);
                else BrowseFile(key, key == "golden" ? "Golden Path (*.zip;*.bin)|*.zip;*.bin|" + Lang.T("Tous les fichiers", "All files") + "|*.*" : "Improved Graphics (*.zip)|*.zip|" + Lang.T("Tous les fichiers", "All files") + "|*.*");
            });
            Skin.BrowseButton(g, b, hover);
            if (i < 3)
                using (var pen = new Pen(Color.FromArgb(60, Skin.GoldDim))) g.DrawLine(pen, 84, y + 52, 1196, y + 52);
        }
        var info = new RectangleF(84, 582, 1112, 34);
        Skin.Box(g, info);
        Skin.Draw(g, "icon_info", 96, 587, 24);
        Skin.Label(g, Lang.T("Les DLL NVIDIA et les mods ne sont pas fournis : ils sont copiés depuis vos propres fichiers.  Aucun fichier n'est modifié dans les dossiers sources.", "NVIDIA DLLs and mods are not included: they are copied from your own files.  Nothing is changed in the source folders."),
            new RectangleF(130, 582, 1060, 34), 12.5f, Skin.Text, vcenter: true);
    }

    sealed record ComponentRow(string Name, string Desc, string Tag, bool Available, Func<bool> Get, Action<bool>? Set);

    List<ComponentRow> Components() => new()
    {
        new("DLSS Super Resolution", Lang.T("Mise à l'échelle IA : Qualité, Équilibré, Performance, Ultra Performance.", "AI upscaling: Quality, Balanced, Performance, Ultra Performance."), "DLSS", scan.SrOk, () => true, null),
        new("DLAA", Lang.T("Anticrénelage IA en pleine résolution, qualité maximale.", "AI anti-aliasing at full resolution, best quality."), "DLAA", scan.SrOk, () => true, null),
        new("Frame Generation", Lang.T("x2 / x3 / x4 (x2 au départ). Méthode Enhanced, sortie DX12, sans HDR.", "x2 / x3 / x4 (x2 at first). Enhanced method, DX12 output, no HDR."), "FG", scan.FrameGenOk, () => o.FrameGeneration, v => o.FrameGeneration = v),
        new("DLSS Neural Rendering", Lang.T("Rendu neuronal NVIDIA (avec la méthode Hybride).", "NVIDIA neural rendering (with the Hybrid method)."), "NR", scan.NrOk && build?.Hybrid != false, () => o.NeuralRendering, v => o.NeuralRendering = v),
        new("Reflex 2 / Frame Warp", Lang.T("Expérimental, off au départ (menu). Méthode Enhanced, sans Frame Gen.", "Experimental, off at first (menu). Enhanced method, without Frame Gen."), "REFLEX 2", scan.WarpOk, () => o.Reflex2, v => o.Reflex2 = v),
        new(Lang.Component("Textures et arbres HD"), Lang.T("Depuis votre zip Improved Graphics (textures et modèles seulement).", "From your Improved Graphics zip (textures and models only)."), "HD", File.Exists(o.ImprovedGraphics) || Directory.Exists(o.ImprovedGraphics), () => o.HdTextures, v => o.HdTextures = v),
        new(Lang.Component("Éclairage E3 2014 + eau émeraude"), Lang.T("Depuis votre fichier Golden Path.", "From your Golden Path file."), "GOLDEN PATH", File.Exists(o.GoldenPath) || Directory.Exists(o.GoldenPath), () => o.GoldenLighting, v => o.GoldenLighting = v),
        new(Lang.T("Journal de diagnostic", "Diagnostic log"), Lang.T("fc4-enhanced.log, pour les rapports d'essai.", "fc4-enhanced.log, for test reports."), "LOG", true, () => o.DiagnosticLog, v => o.DiagnosticLog = v),
    };

    void PaintComponents(Graphics g)
    {
        Skin.Draw(g, "side_castle.jpg", 58, 250, 0, 362);
        Skin.Title(g, "icon_gear", Lang.T("Sélection des composants", "Choose components"), Lang.T("Choisissez les technologies à installer et les méthodes DLSS disponibles en jeu.", "Choose the technologies to install and the DLSS methods offered in game."), 290, 250);
        var list = Components();
        for (int i = 0; i < list.Count; i++)
        {
            var c = list[i];
            float y = 306 + i * 28.5f;
            var row = new RectangleF(290, y, 930, 26);
            bool hover = Hit(row, () => c.Set?.Invoke(!c.Get()), c.Set != null);
            if (hover || i % 2 == 0)
                using (var b = new SolidBrush(Color.FromArgb(hover ? 70 : 30, Skin.GoldDim))) g.FillRectangle(b, row);
            Skin.Draw(g, c.Get() ? "icon_checkbox_on" : "icon_checkbox_off", 298, y + 2, 22);
            Skin.Label(g, c.Name + (c.Set == null ? Lang.T("  (inclus)", "  (included)") : ""), new RectangleF(330, y, 300, 26), 14.5f, c.Set == null ? Skin.Gold : Skin.Text, FontStyle.Bold, vcenter: true);
            Skin.Label(g, c.Desc, new RectangleF(630, y, 470, 26), 12f, Skin.Muted, vcenter: true, ellipsis: true);
            Skin.Tag(g, new RectangleF(1110, y + 3, 100, 20), c.Available ? c.Tag : Lang.T("ABSENT", "MISSING"), c.Available);
        }
        Skin.Draw(g, "icon_gear", 298, 546, 40);
        Skin.Label(g, Lang.T("Méthodes DLSS", "DLSS methods"), new RectangleF(344, 538, 170, 26), 16, Skin.Text, FontStyle.Bold);
        Skin.Label(g, Lang.T("une, deux ou les trois", "one, two or all three"), new RectangleF(344, 562, 170, 20), 12, Skin.Muted, FontStyle.Italic);
        var methods = new (string Name, string Desc, Func<bool> Get, Action<bool> Set, bool Ok)[]
        {
            ("Enhanced", Lang.T("Qualité maximale", "Best quality"), () => o.MethodEnhanced, v => o.MethodEnhanced = v, true),
            (Lang.T("Moteur", "Engine"), Lang.T("Plus rapide, interface nette", "Faster, sharp interface"), () => o.MethodMoteur, v => o.MethodMoteur = v, true),
            (Lang.T("Hybride", "Hybrid"), Lang.T("Expérimental, requis pour NR", "Experimental, needed for NR"), () => o.MethodHybride, v => o.MethodHybride = v, build?.Hybrid != false),
        };
        for (int i = 0; i < methods.Length; i++)
        {
            var m = methods[i];
            var r = new RectangleF(520 + i * 236, 538, 224, 50);
            bool hover = Hit(r, () => m.Set(!m.Get()));
            Skin.Box(g, r, m.Get() || hover);
            Skin.Draw(g, m.Get() ? "icon_checkbox_on" : "icon_checkbox_off", r.X + 12, r.Y + 13, 24);
            Skin.Label(g, m.Name, new RectangleF(r.X + 46, r.Y + 4, 170, 24), 15.5f, Skin.Text, FontStyle.Bold);
            Skin.Label(g, m.Ok ? m.Desc : Lang.T("Build sans Hybride", "Build without Hybrid"), new RectangleF(r.X + 46, r.Y + 26, 175, 20), 11.5f, m.Ok ? Skin.Muted : Skin.Orange);
        }
        var first = o.MethodEnhanced ? "Enhanced" : o.MethodMoteur ? Lang.T("Moteur", "Engine") : o.MethodHybride ? Lang.T("Hybride", "Hybrid") : null;
        bool needsEnhanced = (o.FrameGeneration || o.Reflex2) && !o.MethodEnhanced;
        Skin.Label(g, first == null ? Lang.T("Cochez au moins une méthode.", "Tick at least one method.")
                : needsEnhanced ? Lang.T("Frame Generation et Reflex 2 demandent la méthode Enhanced : cochez-la pour les utiliser.", "Frame Generation and Reflex 2 need the Enhanced method: tick it to use them.")
                : Lang.T($"Au premier lancement : {first}. Le menu Enhanced en jeu passe de l'une à l'autre.", $"At first launch: {first}. The in-game Enhanced menu switches between them."),
            new RectangleF(520, 594, 700, 22), 12, first == null ? Skin.Red : needsEnhanced ? Skin.Orange : Skin.Gold, FontStyle.Italic);
    }

    void PaintDlls(Graphics g)
    {
        Skin.NvidiaSide(g, 58, 250, 210);
        var features = new (string Icon, string Name, bool Ok)[]
        {
            ("icon_layers", "DLSS / DLAA", scan.SrOk), ("icon_gear", "Neural Rendering (NR)", scan.NrOk && o.NeuralRendering),
            ("icon_mountain", "Reflex 2 / Frame Warp", scan.WarpOk && Installer.Needed(o, "nvngx_latewarp.dll")), ("icon_download", "Frame Generation (FG)", scan.FrameGenOk && Installer.Needed(o, "nvngx_dlssg.dll")),
        };
        for (int i = 0; i < features.Length; i++)
        {
            var r = new RectangleF(60, 440 + i * 34, 208, 30);
            Skin.Box(g, r, false, features[i].Ok ? Color.FromArgb(150, 24, 40, 14) : null);
            Skin.Draw(g, features[i].Icon, r.X + 6, r.Y + 4, 22);
            Skin.Label(g, features[i].Name, new RectangleF(r.X + 34, r.Y, 150, 30), 12, Skin.Text, vcenter: true);
            Skin.Draw(g, features[i].Ok ? "icon_check_circle" : "icon_radio_off", r.Right - 26, r.Y + 6, 18);
        }
        Skin.Draw(g, "mountains", 60, 584, 208);

        var table = new RectangleF(292, 250, 930, 262);
        Skin.Box(g, table);
        float[] cols = { 340, 548, 676, 770, 880 };
        string[] heads = { "DLL", Lang.T("Statut", "Status"), Lang.T("Taille", "Size"), "Version", Lang.T("Rôle / fonction", "Role / function") };
        for (int c = 0; c < cols.Length; c++) Skin.Label(g, heads[c], new RectangleF(cols[c], 252, 200, 24), 13, Skin.Gold, FontStyle.Bold, vcenter: true);
        using (var pen = new Pen(Color.FromArgb(100, Skin.GoldDim))) g.DrawLine(pen, 300, 277, 1214, 277);
        for (int i = 0; i < scan.Rows.Count; i++)
        {
            var row = scan.Rows[i];
            float y = 280 + i * 25.5f;
            Skin.Draw(g, "icon_dll", 308, y + 3, 20);
            Skin.Label(g, row.Name, new RectangleF(cols[0], y, 205, 25), 13, Skin.Text, vcenter: true);
            bool used = Installer.Needed(o, row.Name);
            var (text, color, icon) = !used ? (Lang.T("Non utilisée", "Not used"), Skin.Muted, "icon_radio_off") : row.Status switch
            {
                DllStatus.Found => (Lang.T("Trouvée", "Found"), Skin.Green, "icon_check_circle"),
                DllStatus.WrongVersion => (Lang.T("Autre version", "Other version"), Skin.Orange, "icon_info"),
                DllStatus.Unsigned => (Lang.T("Non signée", "Unsigned"), Skin.Red, "icon_info"),
                _ => (Lang.T("Absente", "Missing"), Skin.Muted, "icon_radio_off"),
            };
            Skin.Draw(g, icon, cols[1], y + 4, 18);
            Skin.Label(g, text, new RectangleF(cols[1] + 24, y, 110, 25), 13, color, FontStyle.Bold, vcenter: true);
            Skin.Label(g, row.Bytes > 0 ? $"{row.Bytes / 1048576.0:N1} " + Lang.T("Mo", "MB") : "-", new RectangleF(cols[2], y, 90, 25), 13, Skin.Text, vcenter: true);
            Skin.Label(g, row.Version.Length > 0 ? row.Version : "-", new RectangleF(cols[3], y, 106, 25), 12, Skin.Text, vcenter: true, ellipsis: true);
            Skin.Label(g, row.Role, new RectangleF(cols[4], y, 335, 25), 12, Skin.Muted, vcenter: true, ellipsis: true);
        }
        Skin.Label(g, Lang.T("Dossier source (DLL NVIDIA) :", "Source folder (NVIDIA DLLs):"), new RectangleF(298, 522, 240, 30), 13, Skin.Text, FontStyle.Bold, vcenter: true);
        Skin.Field(g, new RectangleF(540, 522, 540, 30), offscreen ? o.NvidiaDir : null);
        var b = new RectangleF(1096, 520, 108, 34);
        Skin.BrowseButton(g, b, Hit(b, () => BrowseFolder("nvidia3")));
        Skin.Label(g, Lang.T("Copiées dans :", "Copied to:"), new RectangleF(298, 556, 240, 30), 13, Skin.Text, FontStyle.Bold, vcenter: true);
        Skin.Field(g, new RectangleF(540, 556, 664, 30), paths.App, readOnly: true);
        Skin.Label(g, Lang.T("ID de projet NGX :", "NGX project ID:"), new RectangleF(298, 590, 240, 30), 13, Skin.Text, FontStyle.Bold, vcenter: true);
        Skin.Field(g, new RectangleF(540, 590, 380, 30), offscreen ? o.ProjectGuid : null);
        var fresh = new RectangleF(932, 590, 120, 30);
        bool hover = Hit(fresh, () => boxes["guid"].Text = Guid.NewGuid().ToString());
        Skin.Box(g, fresh, hover);
        Skin.Label(g, Lang.T("Nouveau", "New"), fresh, 13, Skin.Gold, FontStyle.Bold, StringAlignment.Center, true);
        if (scan.Truncated) Skin.Label(g, Lang.T("Dossier très grand : recherche arrêtée, choisir un dossier plus précis.", "Folder too big: search stopped, choose a narrower folder."), new RectangleF(1060, 588, 160, 34), 10.5f, Skin.Orange);
    }

    void PaintChecks(Graphics g)
    {
        Skin.Title(g, "icon_clipboard", Lang.T("Vérification de la configuration", "Configuration check"), Lang.T("Contrôle des prérequis, des fichiers et de la compatibilité avant l'installation.", "Checks the requirements, files and compatibility before installing."), 74, 252);
        var again = new RectangleF(1050, 256, 160, 30);
        bool hover = Hit(again, () => { Rescan(); checks = Installer.Check(o, build, scan, paths, out blocking); });
        Skin.Box(g, again, hover);
        Skin.Label(g, Lang.T("Vérifier à nouveau", "Check again"), again, 13, Skin.Gold, FontStyle.Bold, StringAlignment.Center, true);
        float rowH = Math.Min(40, 236f / Math.Max(1, checks.Count));
        for (int i = 0; i < checks.Count; i++)
        {
            var c = checks[i];
            var r = new RectangleF(84, 306 + i * rowH, 1112, rowH - 4);
            Skin.Box(g, r);
            Skin.Draw(g, "icon_" + c.Icon, r.X + 12, r.Y + (r.Height - 26) / 2, 26);
            Skin.Label(g, c.Title, new RectangleF(r.X + 52, r.Y, 300, r.Height), 15, Skin.Text, FontStyle.Bold, vcenter: true);
            Skin.Label(g, c.Detail, new RectangleF(r.X + 360, r.Y + 1, 600, r.Height), rowH < 36 ? 10.5f : 11.5f, Skin.Muted, vcenter: true);
            Skin.Pill(g, new RectangleF(r.Right - 112, r.Y + (r.Height - 26) / 2, 0, 26), c.State);
        }
        var summary = new RectangleF(84, 550, 1112, 64);
        bool warn = checks.Any(c => c.State == CheckState.Warning);
        Skin.Box(g, summary, false, blocking ? Color.FromArgb(170, 70, 16, 10) : Color.FromArgb(170, 26, 54, 12));
        Skin.Draw(g, blocking ? "icon_info" : "icon_check_circle", 100, 560, 44);
        Skin.Label(g, blocking ? Lang.T("Installation impossible pour l'instant", "Cannot install yet") : warn ? Lang.T("Vérifiez les avertissements", "Review the warnings") : Lang.T("Tout est prêt pour l'installation", "Everything is ready to install"),
            new RectangleF(160, 554, 900, 30), 20, blocking ? Skin.Red : Skin.Green, FontStyle.Bold);
        Skin.Label(g, blocking ? Lang.T("Corrigez les points « Bloquant », puis « Vérifier à nouveau ».", "Fix the \"Blocking\" items, then \"Check again\".")
                : warn ? Lang.T("Consultez les avertissements : certaines fonctions peuvent être indisponibles.", "Review the warnings: some features may be unavailable.")
                : Lang.T("Votre configuration est compatible. Vous pouvez passer à l'étape suivante.", "Your setup is compatible. You can go to the next step."),
            new RectangleF(160, 584, 1000, 24), 13, Skin.Text);
    }

    void PaintInstall(Graphics g)
    {
        Skin.Title(g, "icon_download", running ? Lang.T("Installation en cours...", "Installing...") : failed ? Lang.T("Installation interrompue", "Installation stopped") : Lang.T("Prêt à installer", "Ready to install"),
            running ? Lang.T("Application du mod Far Cry 4 Enhanced sur votre jeu.", "Applying the Far Cry 4 Enhanced mod to your game.") : Lang.T("Cliquez sur « Installer » pour appliquer le mod.", "Click \"Install\" to apply the mod."), 74, 252);
        Skin.Progress(g, new RectangleF(90, 318, 1000, 26), progress);
        Skin.Label(g, $"{progress * 100:0} %", new RectangleF(1100, 312, 110, 36), 24, Skin.Text, FontStyle.Bold, StringAlignment.Far, true);
        Skin.Draw(g, "icon_layers", 90, 352, 26);
        Skin.Label(g, Lang.T("Étape :", "Step:"), new RectangleF(124, 350, 80, 30), 13, Skin.Gold, FontStyle.Bold, vcenter: true);
        Skin.Label(g, current.Length > 0 ? current : Lang.T("en attente", "waiting"), new RectangleF(190, 350, 900, 30), 13, Skin.Text, vcenter: true, ellipsis: true);
        var box = new RectangleF(90, 386, 1110, 150);
        Skin.Box(g, box, false, Color.FromArgb(200, 12, 10, 9));
        var shown = log.Skip(Math.Max(0, log.Count - 7)).ToList();
        for (int i = 0; i < shown.Count; i++)
            Skin.Label(g, shown[i], new RectangleF(104, 392 + i * 20, 1080, 20), 12, (shown[i].Contains("Échec") || shown[i].Contains("Failed")) ? Skin.Red : Skin.Text, ellipsis: true);
        var statusBox = new RectangleF(90, 548, 1110, 64);
        Skin.Box(g, statusBox, false, failed ? Color.FromArgb(170, 70, 16, 10) : Color.FromArgb(170, 26, 54, 12));
        Skin.Draw(g, failed ? "icon_info" : "icon_check_circle", 104, 560, 40);
        Skin.Label(g, Lang.T("Statut", "Status"), new RectangleF(156, 552, 900, 26), 16, Skin.Text, FontStyle.Bold);
        Skin.Label(g, status.Length > 0 ? status : build == null ? Lang.T("Aperçu : cet exe ne contient pas le mod (construire avec build_installer.ps1).", "Preview: this exe does not contain the mod (build it with build_installer.ps1).")
                : Lang.T($"Version du mod {build.ShortCommit}. Le jeu sera modifié dans : {o.GameBin}", $"Mod version {build.ShortCommit}. The game will be changed in: {o.GameBin}"),
            new RectangleF(156, 578, 1030, 30), 13, failed ? Skin.Red : Skin.Text, ellipsis: true);
    }

    void PaintDone(Graphics g)
    {
        var panel = new RectangleF(250, 240, 780, 380);
        Skin.Panel(g, panel);
        Skin.Draw(g, "done_check", 540, 236, 200);
        Skin.Label(g, Lang.T("Installation terminée", "Installation complete"), new RectangleF(250, 338, 780, 44), 34, Skin.Gold, FontStyle.Bold, StringAlignment.Center);
        Skin.Label(g, Lang.T("Far Cry 4 Enhanced est installé. Lancez le jeu normalement depuis Ubisoft Connect.", "Far Cry 4 Enhanced is installed. Launch the game as usual from Ubisoft Connect."), new RectangleF(250, 382, 780, 24), 14, Skin.Text, align: StringAlignment.Center);
        var all = new[] { "DLSS / DLAA", "Frame Generation", "Neural Rendering", "Reflex 2 / Frame Warp", "Textures et arbres HD", "Éclairage E3 2014 + eau émeraude" };
        var box = new RectangleF(300, 414, 680, 196);
        Skin.Box(g, box);
        for (int i = 0; i < all.Length; i++)
        {
            float y = 420 + i * 31;
            bool on = result.Contains(all[i]);
            Skin.Draw(g, on ? "icon_check_circle" : "icon_radio_off", 320, y + 4, 22);
            Skin.Label(g, Lang.Component(all[i]), new RectangleF(354, y, 330, 30), 15, on ? Skin.Text : Skin.Muted, FontStyle.Bold, vcenter: true);
            Skin.Label(g, on ? Lang.T("installé", "installed") : Lang.T("non installé", "not installed"), new RectangleF(700, y, 260, 30), 13, on ? Skin.Green : Skin.Muted, vcenter: true);
        }
        Skin.Draw(g, "lotus", 400, 650, 60);
        Skin.Draw(g, "lotus", 820, 650, 60);
        var done = new RectangleF(490, 646, 300, 58);
        Skin.RedButton(g, done, Lang.T("Terminer", "Finish"), Hit(done, Close));
    }

    void PaintUninstall(Graphics g)
    {
        var panel = new RectangleF(190, 200, 900, 420);
        Skin.Panel(g, panel);
        Skin.Title(g, "icon_shield", Lang.T("Désinstaller Far Cry 4 Enhanced", "Uninstall Far Cry 4 Enhanced"), Lang.T("Le jeu revient à son état d'origine (proxy retiré, patch_hd d'origine remis).", "The game goes back to its original state (proxy removed, original patch_hd restored)."), 230, 220);
        var lines = new List<string>
        {
            previous != null ? Lang.T($"Version installée : {previous.Commit[..Math.Min(7, previous.Commit.Length)]} du {previous.InstalledUtc[..Math.Min(10, previous.InstalledUtc.Length)]}", $"Installed version: {previous.Commit[..Math.Min(7, previous.Commit.Length)]} of {previous.InstalledUtc[..Math.Min(10, previous.InstalledUtc.Length)]}") : Lang.T("Aucune installation enregistrée (nettoyage seulement).", "No recorded installation (cleanup only)."),
            Lang.T("Dossier du jeu : ", "Game folder: ") + (previous?.GameBin ?? "-"),
            Lang.T("Composants : ", "Components: ") + (previous?.Components.Count > 0 ? string.Join(", ", previous.Components.Select(Lang.Component)) : "-"),
        };
        for (int i = 0; i < lines.Count; i++) Skin.Label(g, lines[i], new RectangleF(236, 284 + i * 24, 820, 24), 13.5f, Skin.Text, ellipsis: true);
        var check = new RectangleF(232, 360, 820, 28);
        bool hover = Hit(check, () => purge = !purge, !running && !finished);
        Skin.Draw(g, purge ? "icon_checkbox_on" : "icon_checkbox_off", 236, 362, 22);
        Skin.Label(g, Lang.T("Supprimer aussi mes réglages du menu Enhanced, les journaux et les copies de mods importées", "Also delete my Enhanced menu settings, the logs and the imported mod copies"), new RectangleF(268, 360, 790, 28), 13.5f, hover ? Skin.Gold : Skin.Text, vcenter: true);
        Skin.Progress(g, new RectangleF(236, 400, 810, 22), progress);
        var box = new RectangleF(236, 432, 810, 110);
        Skin.Box(g, box, false, Color.FromArgb(200, 12, 10, 9));
        var shown = log.Skip(Math.Max(0, log.Count - 5)).ToList();
        for (int i = 0; i < shown.Count; i++) Skin.Label(g, shown[i], new RectangleF(248, 438 + i * 20, 790, 20), 12, Skin.Text, ellipsis: true);
        if (status.Length > 0) Skin.Label(g, status, new RectangleF(236, 548, 810, 56), 13, failed ? Skin.Red : Skin.Green, FontStyle.Bold);
        Skin.Draw(g, "divider_lotus", 440, 650, 400);
        var button = new RectangleF(490, 646, 300, 58);
        if (finished) Skin.RedButton(g, button, Lang.T("Fermer", "Close"), Hit(button, Close));
        else Skin.RedButton(g, button, Lang.T("Désinstaller", "Uninstall"), Hit(button, StartUninstall, !running), !running);
    }

    // ------------------------------------------------------------------ screenshots (CI)
    /// <summary>
    /// Renders every page at 1920x1080 (150 %) with sample values, for review without
    /// Windows UI: the French pages, then the English ones (prefix "en-").
    /// </summary>
    public static void RenderScreenshots(string folder)
    {
        Directory.CreateDirectory(folder);
        bool before = Lang.En;
        try
        {
            foreach (var english in new[] { false, true })
            {
                Lang.En = english;
                RenderPages(folder, english ? "en-" : "");
            }
        }
        finally { Lang.En = before; }
    }

    static void RenderPages(string folder, string prefix)
    {
        static void Save(SetupForm f, string file)
        {
            using var bmp = new Bitmap(1920, 1080);
            using var g = Graphics.FromImage(bmp);
            Skin.Setup(g);
            g.ScaleTransform(1.5f, 1.5f);
            using (var round = Skin.Round(new RectangleF(0, 0, LW, LH), 8)) g.SetClip(round);
            f.hits.Clear();
            f.PaintAll(g);
            bmp.Save(file, ImageFormat.Png);
        }
        using var form = new SetupForm(false) { offscreen = true, scale = 1.5f };
        form.o.GameBin = @"C:\Game\Far Cry 4\bin";
        form.o.GoldenPath = @"C:\Users\Joueur\Desktop\FC4GoldenPath_1.48.zip";
        form.o.ImprovedGraphics = @"C:\Users\Joueur\Desktop\Improved Graphics-115-1-1.zip";
        form.o.NvidiaDir = @"C:\Users\Joueur\Desktop\GAME\app\dlss\streamline-runtime new";
        foreach (var (key, value) in new[] { ("game", form.o.GameBin), ("golden", form.o.GoldenPath), ("graphics", form.o.ImprovedGraphics), ("nvidia", form.o.NvidiaDir), ("nvidia3", form.o.NvidiaDir) })
            form.boxes[key].Text = value;
        form.scannedDir = form.o.NvidiaDir;
        form.scan = NvidiaScan.Run(form.o.NvidiaDir, form.build);
        void Shot(string name) => Save(form, Path.Combine(folder, prefix + name + ".png"));
        for (int i = 0; i < 4; i++) { form.step = i; form.reached = i; if (i == 3) { form.checks = Installer.Check(form.o, form.build, form.scan, form.paths, out var b); form.blocking = b; } Shot($"0{i + 1}-{TabFiles[i]}"); }
        form.step = 4; form.reached = 4; form.running = true; form.progress = 0.62;
        var steps = Lang.En
            ? new[] { "Preparing the mod folder", "Copying DLSS (nvngx_dlss.dll)", "Copying Reflex 2 (nvngx_latewarp.dll)", "Copying the NR / Hybrid runtime", "Copying Frame Generation (Streamline)" }
            : new[] { "Préparation du dossier du mod", "Copie de DLSS (nvngx_dlss.dll)", "Copie de Reflex 2 (nvngx_latewarp.dll)", "Copie de la version NR / Hybride", "Copie de Frame Generation (Streamline)" };
        string[] times = { "14:27:09", "14:27:10", "14:27:12", "14:27:15", "14:27:19" };
        form.current = steps[^1];
        form.log.AddRange(steps.Select((t, i) => $"[{times[i]}] {t}"));
        form.status = Lang.T("Installation en cours... Veuillez patienter.", "Installing... Please wait.");
        Shot("05-Installation");
        form.running = false; form.finished = true; form.step = 5;
        form.result = new List<string> { "DLSS / DLAA", "Frame Generation", "Neural Rendering", "Reflex 2 / Frame Warp", "Textures et arbres HD" };
        Shot("06-Terminee");
        form.step = 0; form.finished = false; form.result = new();
        form.update = new Updates.Info(3, new[]
        {
            new Updates.Change("9a02483", new DateTime(2026, 12, 16, 21, 40, 0, DateTimeKind.Utc), Lang.T("Pass 309 : Reflex 2 expérimental, désactivé à l'installation (#116)", "Pass 309: Reflex 2 experimental, off at install (#116)")),
            new Updates.Change("122097d", new DateTime(2026, 12, 16, 21, 5, 0, DateTimeKind.Utc), Lang.T("Pass 308 : Frame Warp seulement en visée (#115)", "Pass 308: Frame Warp only while aiming (#115)")),
            new Updates.Change("7006d4c", new DateTime(2026, 12, 16, 18, 20, 0, DateTimeKind.Utc), Lang.T("Pass 303 : sensibilité par zoom (#110)", "Pass 303: sensitivity per zoom (#110)")),
        });
        form.updateOpen = true;
        Shot("08-MiseAJour");
        using var un = new SetupForm(true) { offscreen = true, scale = 1.5f };
        Save(un, Path.Combine(folder, prefix + "07-Desinstallation.png"));
    }
}
