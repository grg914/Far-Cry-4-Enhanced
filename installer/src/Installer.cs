using System.Diagnostics;
using System.Text;
using System.Text.Json;
using Microsoft.Win32;

namespace FC4Enhanced.Setup;

/// <summary>
/// Install / uninstall engine, shared by the window and by quiet mode (CI).
/// Game folder: d3d11.dll + fc4-direct-dlaa.env + d3d11.dll.fc4-direct-dlaa.sha256,
/// the same three files and receipt format as private-ngx/proxy_files.ps1, so the
/// proxy is loaded however the game starts (Ubisoft Connect included) and the
/// trial launcher's -Uninstall recognises it. Everything else stays in
/// %LOCALAPPDATA%\FarCry4Enhanced. NVIDIA files are copied from the user's own
/// folder, never shipped in the setup.
/// </summary>
public sealed class Installer
{
    public const string ProxyName = "d3d11.dll";
    public const string EnvName = "fc4-direct-dlaa.env";
    public const string ReceiptName = "d3d11.dll.fc4-direct-dlaa.sha256";
    public const string UninstallKey = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\FarCry4Enhanced";

    readonly Action<string, double> report;
    public Installer(Action<string, double> report) { this.report = report; }

    public static int Route(InstallOptions o) => o.MethodEnhanced ? 0 : o.MethodMoteur ? 1 : o.MethodHybride ? 2 : 0;
    /// <summary>Is this NVIDIA file used by the components ticked on page 02?</summary>
    public static bool Needed(InstallOptions o, string dll) => dll.ToLowerInvariant() switch
    {
        "nvngx_dlss.dll" => true,
        "nvngx_dlssnr.dll" => o.NeuralRendering,
        // Frame Warp and Frame Generation run with the Enhanced method only.
        "nvngx_latewarp.dll" => o.Reflex2 && o.MethodEnhanced,
        _ => o.FrameGeneration && o.MethodEnhanced && NvidiaScan.FrameGenNames.Contains(dll, StringComparer.OrdinalIgnoreCase),
    };
    public static bool HybridOn(InstallOptions o, BuildInfo b) => b.Hybrid && (o.MethodHybride || o.NeuralRendering);

    // ------------------------------------------------------------------ checks (step 04)
    public static List<CheckItem> Check(InstallOptions o, BuildInfo? build, NvidiaScan scan, WorkPaths paths, out bool blocking)
    {
        var items = new List<CheckItem>();
        var bin = GameLocator.ResolveBin(o.GameBin);
        if (bin == null) items.Add(new("gamepad", Lang.T("Jeu détecté", "Game found"), Lang.T("FarCry4.exe introuvable : choisir le dossier du jeu (ou son dossier bin).", "FarCry4.exe not found: choose the game folder (or its bin folder)."), CheckState.Error));
        else
        {
            var running = GameLocator.Running();
            var qualified = GameLocator.QualifiedBuild(bin);
            var detail = $"Far Cry 4 {GameLocator.GameVersion(bin)}\n{bin}";
            if (running) detail += Lang.T("\nFermer le jeu avant d'installer.", "\nClose the game before installing.");
            if (!qualified) detail += Lang.T("\nVersion non qualifiée : proxy natif, menu Enhanced et DLSS indisponibles.", "\nUnqualified game build: native passthrough, Enhanced menu and DLSS unavailable.");
            items.Add(new("gamepad", Lang.T("Jeu détecté", "Game found"), detail, running ? CheckState.Error : qualified ? CheckState.Ok : CheckState.Warning));
        }

        if (GameLocator.RtssRunning())
            items.Add(new("info", "RivaTuner (RTSS)", Lang.T("Conflit possible (1 FPS) : détection d'application sur None pour FarCry4.exe, puis redémarrer le jeu.", "Possible conflict (1 FPS): set Application Detection Level to None for FarCry4.exe, then restart the game."), CheckState.Warning));

        var mods = new List<string>();
        var modState = CheckState.Ok;
        void Mod(string name, string source, bool wanted)
        {
            if (!wanted) { mods.Add(Lang.T($"{name} : non installé", $"{name}: not installed")); return; }
            if (string.IsNullOrWhiteSpace(source)) { mods.Add(Lang.T($"{name} : fichier non choisi (case ignorée)", $"{name}: no file chosen (option skipped)")); modState = CheckState.Warning; return; }
            if (File.Exists(source) || Directory.Exists(source)) mods.Add(Lang.T($"{name} : trouvé (vérifié à l'installation)", $"{name}: found (checked during install)"));
            else { mods.Add(Lang.T($"{name} : introuvable", $"{name}: not found")); modState = CheckState.Warning; }
        }
        Mod("Golden Path", o.GoldenPath, o.GoldenLighting);
        Mod("Improved Graphics", o.ImprovedGraphics, o.HdTextures);
        items.Add(new("layers", "Mods", string.Join("\n", mods), modState));

        var needed = scan.Rows.Select(r => r.Name).Where(n => Needed(o, n)).ToList();
        int ready = needed.Count(n => scan.Row(n)?.Ok == true);
        var dllState = !scan.SrOk ? CheckState.Error : ready < needed.Count ? CheckState.Warning : CheckState.Ok;
        var dllText = Lang.T($"{ready} / {needed.Count} fichiers prêts", $"{ready} / {needed.Count} files ready");
        if (!scan.SrOk) dllText += Lang.T("\nnvngx_dlss.dll exact introuvable : obligatoire.", "\nExact nvngx_dlss.dll not found: required.");
        else if (ready < needed.Count) dllText += Lang.T("\nLes options sans leurs fichiers seront ignorées.", "\nOptions without their files will be skipped.");
        if (o.NeuralRendering && build is { Hybrid: false }) { dllText += Lang.T("\nNR demande une build Hybride de l'installateur.", "\nNR needs a Hybrid build of the installer."); dllState = CheckState.Warning; }
        items.Add(new("dll", Lang.T("DLL NVIDIA", "NVIDIA DLLs"), dllText, dllState));

        if (bin != null)
        {
            var slot = ProxySlot(bin);
            items.Add(new("shield", Lang.T("Fichiers du jeu", "Game files"), slot switch
            {
                ProxyState.Free => Lang.T("Aucun d3d11.dll dans le jeu. patch_hd d'origine gardé dans\n", "No d3d11.dll in the game. Original patch_hd kept in\n") + Path.Combine(paths.Mods, "stock"),
                ProxyState.Ours => Lang.T("Far Cry 4 Enhanced déjà installé : mise à jour.", "Far Cry 4 Enhanced already installed: update."),
                _ => Lang.T("Un autre d3d11.dll est dans le dossier du jeu (ReShade ?) : le retirer d'abord.", "Another d3d11.dll is in the game folder (ReShade?): remove it first."),
            }, slot == ProxyState.Foreign ? CheckState.Error : CheckState.Ok));
            var writable = CanWrite(bin);
            long free = 0;
            try { free = new DriveInfo(Path.GetPathRoot(paths.Root)!).AvailableFreeSpace; } catch { }
            const long need = 600L << 20;
            items.Add(new("folder", Lang.T("Espace disque / droits d'écriture", "Disk space / write access"),
                Lang.T($"Espace libre : {free / (1L << 30):N1} Go (requis : environ 0,6 Go)\nDroits d'écriture dans le jeu : {(writable ? "OK" : "refusés, lancer l'installateur en administrateur")}",
                       $"Free space: {free / (1L << 30):N1} GB (needed: about 0.6 GB)\nWrite access to the game: {(writable ? "OK" : "denied, run the installer as administrator")}"),
                writable && free > need ? CheckState.Ok : CheckState.Error));
        }

        bool guidOk = Guid.TryParse(o.ProjectGuid, out var g) && g != Guid.Empty;
        items.Add(new("info", Lang.T("ID de projet NGX", "NGX project ID"), guidOk ? g.ToString() : Lang.T("GUID invalide.", "Invalid GUID."), guidOk ? CheckState.Ok : CheckState.Error));
        if (!o.MethodEnhanced && !o.MethodMoteur && !o.MethodHybride)
            items.Add(new("gear", Lang.T("Méthode DLSS", "DLSS method"), Lang.T("Cocher au moins une méthode.", "Tick at least one method."), CheckState.Error));
        else if (o.MethodHybride && build is { Hybrid: false })
            items.Add(new("gear", Lang.T("Méthode DLSS", "DLSS method"), Lang.T("Hybride demande une build Hybride de l'installateur.", "Hybrid needs a Hybrid build of the installer."), CheckState.Warning));
        else if ((o.FrameGeneration || o.Reflex2) && !o.MethodEnhanced)
            items.Add(new("gear", Lang.T("Méthode DLSS", "DLSS method"), Lang.T("Frame Generation et Reflex 2 ne marchent qu'avec la méthode Enhanced :\ncocher Enhanced pour les utiliser.", "Frame Generation and Reflex 2 only work with the Enhanced method:\ntick Enhanced to use them."), CheckState.Warning));
        if (build == null) items.Add(new("info", Lang.T("Installateur", "Installer"), Lang.T("Aperçu sans d3d11.dll : construire l'exe avec build_installer.ps1.", "Preview without d3d11.dll: build the exe with build_installer.ps1."), CheckState.Error));
        blocking = items.Any(i => i.State == CheckState.Error);
        return items;
    }

    static bool CanWrite(string dir)
    {
        try
        {
            var p = Path.Combine(dir, ".fc4e-write-test-" + Guid.NewGuid().ToString("N"));
            File.WriteAllText(p, "");
            File.Delete(p);
            return true;
        }
        catch { return false; }
    }

    public enum ProxyState { Free, Ours, Foreign }

    public static ProxyState ProxySlot(string bin)
    {
        var dll = Path.Combine(bin, ProxyName);
        var env = Path.Combine(bin, EnvName);
        var receipt = Path.Combine(bin, ReceiptName);
        if (!File.Exists(dll) && !File.Exists(env) && !File.Exists(receipt)) return ProxyState.Free;
        return ReadReceipt(bin) != null ? ProxyState.Ours : ProxyState.Foreign;
    }

    /// <summary>Hashes from a receipt that matches the files present, else null (proxy_files.ps1 rules).</summary>
    static string[]? ReadReceipt(string bin)
    {
        var receipt = new FileInfo(Path.Combine(bin, ReceiptName));
        if (!receipt.Exists || receipt.Length > 140 || receipt.Attributes.HasFlag(FileAttributes.ReparsePoint)) return null;
        var hashes = File.ReadAllLines(receipt.FullName).Where(l => l.Length > 0).ToArray();
        if (hashes.Length is < 1 or > 2 || !hashes.All(Hashes.IsSha256)) return null;
        var dll = Path.Combine(bin, ProxyName);
        var env = Path.Combine(bin, EnvName);
        if (File.Exists(dll) && !Hashes.Matches(dll, 0, hashes[0])) return null;
        if (File.Exists(env) && (hashes.Length < 2 || !Hashes.Matches(env, 0, hashes[1]))) return null;
        return hashes;
    }

    // ------------------------------------------------------------------ install
    public List<string> Install(InstallOptions o, BuildInfo build, NvidiaScan scan, WorkPaths paths)
    {
        var done = new List<string>();
        var bin = GameLocator.ResolveBin(o.GameBin) ?? throw new InvalidOperationException(Lang.T("Dossier du jeu invalide.", "Invalid game folder."));
        if (GameLocator.Running()) throw new InvalidOperationException(Lang.T("Fermer Far Cry 4 avant l'installation.", "Close Far Cry 4 before installing."));
        if (!scan.SrOk) throw new InvalidOperationException(Lang.T("nvngx_dlss.dll exact introuvable.", "Exact nvngx_dlss.dll not found."));
        if (!Guid.TryParse(o.ProjectGuid, out var guid) || guid == Guid.Empty) throw new InvalidOperationException(Lang.T("ID de projet NGX invalide.", "Invalid NGX project ID."));
        if (ProxySlot(bin) == ProxyState.Foreign) throw new InvalidOperationException(Lang.T("Un autre d3d11.dll est présent dans le jeu.", "Another d3d11.dll is in the game folder."));

        if (!GameLocator.QualifiedBuild(bin))
            Step(Lang.T("ATTENTION : version du jeu non qualifiée, menu Enhanced et DLSS indisponibles.", "WARNING: unqualified game build, Enhanced menu and DLSS unavailable."), -1);
        Step(Lang.T("Préparation du dossier du mod", "Preparing the mod folder"), 0.05);
        if (ProxySlot(bin) == ProxyState.Ours && !RemoveProxy(bin)) throw new InvalidOperationException(Lang.T("Ancien proxy modifié : vérifier le dossier du jeu.", "Previous proxy was modified: check the game folder."));
        foreach (var d in new[] { paths.Runtime, paths.RuntimeNr, paths.RuntimeFrameGen }) DeleteDir(d);
        Directory.CreateDirectory(paths.App);
        Directory.CreateDirectory(paths.NgxData);

        Step(Lang.T("Copie de DLSS (nvngx_dlss.dll)", "Copying DLSS (nvngx_dlss.dll)"), 0.15);
        CopyExact(scan.Sr!, paths.Runtime, "nvngx_dlss.dll", build.SrBytes, build.SrSha256);
        done.Add("DLSS / DLAA");
        if (Needed(o, "nvngx_latewarp.dll") && scan.WarpOk)
        {
            Step(Lang.T("Copie de Reflex 2 (nvngx_latewarp.dll)", "Copying Reflex 2 (nvngx_latewarp.dll)"), 0.25);
            CopyExact(scan.Warp!, paths.Runtime, "nvngx_latewarp.dll", NvidiaScan.WarpBytes, NvidiaScan.WarpSha256);
            done.Add("Reflex 2 / Frame Warp");
        }
        bool hybrid = HybridOn(o, build);
        if (hybrid)
        {
            Step(Lang.T("Copie de la version NR / Hybride", "Copying the NR / Hybrid runtime"), 0.35);
            CopyExact(scan.Sr!, paths.RuntimeNr, "nvngx_dlss.dll", build.SrBytes, build.SrSha256);
            if (o.NeuralRendering && scan.NrOk)
            {
                CopyExact(scan.Nr!, paths.RuntimeNr, "nvngx_dlssnr.dll", NvidiaScan.NrBytes, NvidiaScan.NrSha256);
                done.Add("Neural Rendering");
            }
        }
        if (Needed(o, "nvngx_dlssg.dll") && scan.FrameGenOk)
        {
            Step(Lang.T("Copie de Frame Generation (Streamline)", "Copying Frame Generation (Streamline)"), 0.5);
            foreach (var (name, source) in scan.FrameGenFiles)
            {
                var target = Path.Combine(paths.RuntimeFrameGen, name);
                Directory.CreateDirectory(paths.RuntimeFrameGen);
                File.Copy(source, target, false);
                if (!Authenticode.SignedByNvidia(target)) throw new InvalidOperationException(Lang.T("Signature NVIDIA perdue à la copie : ", "NVIDIA signature lost while copying: ") + name);
            }
            done.Add("Frame Generation");
        }

        Step(Lang.T("Réglages du menu Enhanced", "Enhanced menu settings"), 0.6);
        var route = Route(o);
        if (route == 2 && !hybrid) route = o.MethodEnhanced ? 0 : 1;
        var ini = new Dictionary<string, int> { ["dlss_route"] = route, ["hd_textures"] = 0, ["lighting"] = 0, ["water_color"] = 0 };
        Directory.CreateDirectory(paths.Mods);
        foreach (var name in new[] { "fc4e_mods.ps1", "mod-sources.json" })
        {
            var p = Path.Combine(paths.Mods, name);
            if (File.Exists(p)) File.Delete(p);
            Payload.Extract("payload/" + name, p);
        }
        var log = o.DiagnosticLog ? paths.Log : null;
        if (log != null)
        {
            Directory.CreateDirectory(paths.Logs);
            if (File.Exists(log)) File.Move(log, log + ".old", true);
        }
        Step(Lang.T("Import des mods choisis (Golden Path, Improved Graphics)", "Importing the chosen mods (Golden Path, Improved Graphics)"), 0.7);
        if (o.HdTextures && SourceDir(o.ImprovedGraphics) is { } ig && Mods(paths, bin, log, "-Import", "-SearchRoot", ig)) ini["hd_textures"] = 1;
        if (o.GoldenLighting && SourceDir(o.GoldenPath) is { } gp && Mods(paths, bin, log, "-Import", "-SearchRoot", gp)) { ini["lighting"] = 1; ini["water_color"] = 1; }
        // Frame Generation and Reflex 2 run with the Enhanced method only, never
        // together, FG on DX12 output with HDR off (menu rows lock them otherwise).
        // First launch: FG x2 when installed (recommended). Reflex 2 (Frame
        // Warp) starts off (Pass 309: the first-person weapon jerks with it);
        // its DLL is still copied so the menu row can turn it on.
        bool fg = done.Contains("Frame Generation");
        ini["frame_gen"] = fg && route == 0 ? 1 : 0;
        ini["latewarp_enhanced"] = 0;
        if (fg && route == 0) { ini["dx12"] = 1; ini["hdr"] = 0; }
        MenuIni.Set(paths.MenuIni, ini);
        Step(Lang.T("Application des mods au jeu (patch_hd)", "Applying the mods to the game (patch_hd)"), 0.8);
        if (!Mods(paths, bin, log, "-Apply")) throw new InvalidOperationException(Lang.T("Application des mods échouée (voir le journal).", "Applying the mods failed (see the log)."));
        if (ini["hd_textures"] == 1) done.Add("Textures et arbres HD");
        if (ini["lighting"] == 1) done.Add("Éclairage E3 2014 + eau émeraude");

        Step(Lang.T("Installation du proxy dans le jeu", "Installing the proxy in the game"), 0.9);
        var env = new StringBuilder();
        void Env(string k, string? v) { if (v != null) env.Append(k).Append('=').Append(v).Append("\r\n"); }
        Env("FC4_DIRECT_DLAA", "1");
        Env("FC4_DIRECT_DLAA_LOG", log);
        Env("FC4_DIRECT_HYBRID", hybrid ? "menu" : "off");
        Env("FC4_DIRECT_HYBRID_CONSENT", hybrid ? "1" : "0");
        Env("FC4_DIRECT_LATEWARP_CAPTURE", "0");
        Env("FC4_ENHANCED_NGX_HYBRID_RUNTIME", hybrid ? paths.RuntimeNr : null);
        Env("FC4_ENHANCED_NGX_RUNTIME", paths.Runtime);
        Env("FC4_ENHANCED_NGX_DATA", paths.NgxData);
        Env("FC4_ENHANCED_NGX_PROJECT_GUID", guid.ToString());
        Env("FC4_DIRECT_FRAMEGEN_DIR", done.Contains("Frame Generation") ? paths.RuntimeFrameGen : null);
        var envHash = InstallProxy(bin, build, env.ToString());

        Step(Lang.T("Enregistrement de la désinstallation", "Registering the uninstaller"), 0.97);
        var self = Environment.ProcessPath;
        if (self != null && !string.Equals(Path.GetFullPath(self), Path.GetFullPath(paths.Uninstaller), StringComparison.OrdinalIgnoreCase))
            File.Copy(self, paths.Uninstaller, true);
        var manifest = new InstallManifest
        {
            Commit = build.Commit, InstalledUtc = DateTime.UtcNow.ToString("o"), GameBin = bin,
            D3d11Sha256 = build.D3d11Sha256, EnvSha256 = envHash, Components = done, Options = o,
        };
        File.WriteAllText(paths.Manifest, JsonSerializer.Serialize(manifest, Json.Options));
        Register(paths, build);
        Step(Lang.T("Installation terminée", "Installation complete"), 1);
        return done;
    }

    void Step(string text, double fraction) => report(text, fraction);

    static string? SourceDir(string path)
    {
        if (string.IsNullOrWhiteSpace(path)) return null;
        if (Directory.Exists(path)) return Path.GetFullPath(path);
        return File.Exists(path) ? Path.GetDirectoryName(Path.GetFullPath(path)) : null;
    }

    static void CopyExact(string source, string dir, string name, long bytes, string sha)
    {
        Directory.CreateDirectory(dir);
        var target = Path.Combine(dir, name);
        var temp = target + ".fc4e-copy";
        File.Copy(source, temp, true);
        if (!Hashes.Matches(temp, bytes, sha)) { File.Delete(temp); throw new InvalidOperationException(Lang.T("Copie altérée : ", "Corrupted copy: ") + name); }
        File.Move(temp, target, true);
    }

    /// <summary>Same staging and order as Install-FC4ProxyFiles: receipt, env, then the DLL last.</summary>
    static string InstallProxy(string bin, BuildInfo build, string envText)
    {
        var stage = Path.Combine(bin, ".fc4-stage-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(stage);
        var moved = new List<string>();
        try
        {
            var dll = Path.Combine(stage, "proxy");
            Payload.Extract("payload/d3d11.dll", dll);
            if (!Hashes.Matches(dll, 0, build.D3d11Sha256)) throw new InvalidOperationException(Lang.T("d3d11.dll de l'installateur altéré.", "The installer's d3d11.dll is corrupted."));
            var env = Path.Combine(stage, "env");
            File.WriteAllText(env, envText, new UTF8Encoding(false));
            var envHash = Hashes.Sha256(env);
            var receipt = Path.Combine(stage, "receipt");
            File.WriteAllText(receipt, build.D3d11Sha256.ToUpperInvariant() + "\r\n" + envHash.ToUpperInvariant() + "\r\n", Encoding.ASCII);
            foreach (var (src, name) in new[] { (receipt, ReceiptName), (env, EnvName), (dll, ProxyName) })
            {
                var dst = Path.Combine(bin, name);
                File.Move(src, dst);
                moved.Add(dst);
            }
            return envHash;
        }
        catch
        {
            foreach (var p in moved) try { File.Delete(p); } catch { }
            throw;
        }
        finally { DeleteDir(stage); }
    }

    static bool RemoveProxy(string bin)
    {
        if (ProxySlot(bin) == ProxyState.Free) return true;
        if (ReadReceipt(bin) == null) return false;
        foreach (var n in new[] { ProxyName, EnvName, ReceiptName })
        {
            var p = Path.Combine(bin, n);
            if (File.Exists(p)) File.Delete(p);
        }
        return true;
    }

    bool Mods(WorkPaths paths, string bin, string? log, params string[] args)
    {
        var script = Path.Combine(paths.Mods, "fc4e_mods.ps1");
        if (!File.Exists(script)) return true;
        var psi = new ProcessStartInfo("powershell.exe")
        {
            UseShellExecute = false, CreateNoWindow = true, RedirectStandardOutput = true, RedirectStandardError = true,
        };
        foreach (var a in new[] { "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-File", script }) psi.ArgumentList.Add(a);
        foreach (var a in args) psi.ArgumentList.Add(a);
        psi.ArgumentList.Add("-GameBin"); psi.ArgumentList.Add(bin);
        if (log != null) { psi.ArgumentList.Add("-Log"); psi.ArgumentList.Add(log); }
        using var p = Process.Start(psi)!;
        var stdout = p.StandardOutput.ReadToEndAsync();
        var stderr = p.StandardError.ReadToEndAsync();
        p.WaitForExit();
        foreach (var line in (stdout.Result + "\n" + stderr.Result).Split('\n').Select(l => l.Trim()).Where(l => l.Length > 0))
            report("  " + line, -1);
        return p.ExitCode == 0;
    }

    static void Register(WorkPaths paths, BuildInfo build)
    {
        if (!OperatingSystem.IsWindows()) return;
        using var key = Registry.CurrentUser.CreateSubKey(UninstallKey);
        key.SetValue("DisplayName", "Far Cry 4 Enhanced");
        // Windows "Apps" line: author only (owner's choice); the build commit stays in Comments and install.json.
        key.DeleteValue("DisplayVersion", false);
        key.SetValue("Publisher", "grg914");
        key.SetValue("Comments", "Far Cry 4 Enhanced (mod), build " + build.ShortCommit);
        key.SetValue("DisplayIcon", paths.Uninstaller);
        key.SetValue("InstallLocation", paths.App);
        key.SetValue("UninstallString", $"\"{paths.Uninstaller}\" --uninstall");
        key.SetValue("QuietUninstallString", $"\"{paths.Uninstaller}\" --uninstall --quiet");
        key.SetValue("NoModify", 1, RegistryValueKind.DWord);
        key.SetValue("NoRepair", 1, RegistryValueKind.DWord);
        key.SetValue("EstimatedSize", (int)(DirSize(paths.App) / 1024), RegistryValueKind.DWord);
    }

    static long DirSize(string dir) =>
        Directory.Exists(dir) ? new DirectoryInfo(dir).EnumerateFiles("*", SearchOption.AllDirectories).Sum(f => f.Length) : 0;

    static void DeleteDir(string dir)
    {
        if (Directory.Exists(dir)) Directory.Delete(dir, true);
    }

    // ------------------------------------------------------------------ uninstall
    /// <summary>Puts the game back as it was. purge also removes menu settings, logs and imported mod copies.</summary>
    public List<string> Uninstall(WorkPaths paths, bool purge, string? gameBin = null)
    {
        var notes = new List<string>();
        if (GameLocator.Running()) throw new InvalidOperationException(Lang.T("Fermer Far Cry 4 avant la désinstallation.", "Close Far Cry 4 before uninstalling."));
        var manifest = paths.ReadManifest();
        // No manifest (install stopped before the end): look for the game where the
        // installer would; the proxy is only removed if its receipt matches.
        var bin = GameLocator.ResolveBin(gameBin ?? manifest?.GameBin) ?? GameLocator.ResolveBin(GameLocator.Guess(manifest));
        if (bin != null)
        {
            report(Lang.T("Remise du patch_hd d'origine", "Restoring the original patch_hd"), 0.2);
            if (!Mods(paths, bin, null, "-Restore")) notes.Add(Lang.T("patch_hd : restauration à vérifier (fc4e_mods.ps1 -Restore).", "patch_hd: restore to check (fc4e_mods.ps1 -Restore)."));
            report(Lang.T("Retrait du proxy du jeu", "Removing the proxy from the game"), 0.5);
            if (!RemoveProxy(bin)) notes.Add(Lang.T("d3d11.dll modifié depuis l'installation : laissé en place dans ", "d3d11.dll changed since install: left in ") + bin);
        }
        else notes.Add(Lang.T("Dossier du jeu introuvable : proxy non retiré.", "Game folder not found: proxy not removed."));
        report(Lang.T("Suppression des fichiers du mod", "Removing the mod files"), 0.7);
        foreach (var d in new[] { paths.Runtime, paths.RuntimeNr, paths.RuntimeFrameGen, paths.NgxData }) DeleteDir(d);
        if (File.Exists(paths.Manifest)) File.Delete(paths.Manifest);
        if (purge)
        {
            DeleteDir(paths.Logs);
            DeleteDir(paths.Mods);
            if (File.Exists(paths.MenuIni)) File.Delete(paths.MenuIni);
        }
        if (OperatingSystem.IsWindows()) Registry.CurrentUser.DeleteSubKeyTree(UninstallKey, false);
        // The copy of the setup in app\ is removed now, or after exit when it is this process.
        var self = Environment.ProcessPath;
        if (File.Exists(paths.Uninstaller) && (self == null || !string.Equals(Path.GetFullPath(self), Path.GetFullPath(paths.Uninstaller), StringComparison.OrdinalIgnoreCase)))
        {
            File.Delete(paths.Uninstaller);
            if (Directory.Exists(paths.App) && !Directory.EnumerateFileSystemEntries(paths.App).Any()) Directory.Delete(paths.App);
        }
        report(Lang.T("Désinstallation terminée", "Uninstall complete"), 1);
        return notes;
    }

    /// <summary>The uninstaller lives in app\: remove it once this process has exited.</summary>
    public static void ScheduleSelfDelete(WorkPaths paths)
    {
        var self = Environment.ProcessPath;
        if (self == null || !string.Equals(Path.GetFullPath(self), Path.GetFullPath(paths.Uninstaller), StringComparison.OrdinalIgnoreCase)) return;
        var psi = new ProcessStartInfo("cmd.exe") { UseShellExecute = false, CreateNoWindow = true };
        psi.ArgumentList.Add("/c");
        psi.ArgumentList.Add($"ping -n 3 127.0.0.1 >nul & del /f /q \"{paths.Uninstaller}\" & rmdir \"{paths.App}\"");
        Process.Start(psi);
    }
}
