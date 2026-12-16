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
    public static bool HybridOn(InstallOptions o, BuildInfo b) => b.Hybrid && (o.MethodHybride || o.NeuralRendering);

    // ------------------------------------------------------------------ checks (step 04)
    public static List<CheckItem> Check(InstallOptions o, BuildInfo? build, NvidiaScan scan, WorkPaths paths, out bool blocking)
    {
        var items = new List<CheckItem>();
        var bin = GameLocator.ResolveBin(o.GameBin);
        if (bin == null) items.Add(new("gamepad", "Jeu détecté", "FarCry4.exe introuvable : choisir le dossier du jeu (ou son dossier bin).", CheckState.Error));
        else
        {
            var running = GameLocator.Running();
            items.Add(new("gamepad", "Jeu détecté", $"Far Cry 4 {GameLocator.GameVersion(bin)}\n{bin}" + (running ? "\nFermer le jeu avant d'installer." : ""), running ? CheckState.Error : CheckState.Ok));
        }

        var mods = new List<string>();
        var modState = CheckState.Ok;
        void Mod(string name, string source, bool wanted)
        {
            if (!wanted) { mods.Add($"{name} : non installé"); return; }
            if (string.IsNullOrWhiteSpace(source)) { mods.Add($"{name} : fichier non choisi (case ignorée)"); modState = CheckState.Warning; return; }
            if (File.Exists(source) || Directory.Exists(source)) mods.Add($"{name} : trouvé (vérifié à l'installation)");
            else { mods.Add($"{name} : introuvable"); modState = CheckState.Warning; }
        }
        Mod("Golden Path", o.GoldenPath, o.GoldenLighting);
        Mod("Improved Graphics", o.ImprovedGraphics, o.HdTextures);
        items.Add(new("layers", "Mods", string.Join("\n", mods), modState));

        var needed = new List<string> { "nvngx_dlss.dll" };
        if (o.NeuralRendering) needed.Add("nvngx_dlssnr.dll");
        if (o.Reflex2) needed.Add("nvngx_latewarp.dll");
        if (o.FrameGeneration) needed.AddRange(NvidiaScan.FrameGenNames);
        int ready = needed.Count(n => scan.Row(n)?.Ok == true);
        var dllState = !scan.SrOk ? CheckState.Error : ready < needed.Count ? CheckState.Warning : CheckState.Ok;
        var dllText = $"{ready} / {needed.Count} fichiers prêts";
        if (!scan.SrOk) dllText += "\nnvngx_dlss.dll exact introuvable : obligatoire.";
        else if (ready < needed.Count) dllText += "\nLes options sans leurs fichiers seront ignorées.";
        if (o.NeuralRendering && build is { Hybrid: false }) { dllText += "\nNR demande une build Hybride de l'installateur."; dllState = CheckState.Warning; }
        items.Add(new("dll", "DLL NVIDIA", dllText, dllState));

        if (bin != null)
        {
            var slot = ProxySlot(bin);
            items.Add(new("shield", "Fichiers du jeu", slot switch
            {
                ProxyState.Free => "Aucun d3d11.dll dans le jeu. patch_hd d'origine gardé dans\n" + Path.Combine(paths.Mods, "stock"),
                ProxyState.Ours => "Far Cry 4 Enhanced déjà installé : mise à jour.",
                _ => "Un autre d3d11.dll est dans le dossier du jeu (ReShade ?) : le retirer d'abord.",
            }, slot == ProxyState.Foreign ? CheckState.Error : CheckState.Ok));
            var writable = CanWrite(bin);
            long free = 0;
            try { free = new DriveInfo(Path.GetPathRoot(paths.Root)!).AvailableFreeSpace; } catch { }
            const long need = 600L << 20;
            items.Add(new("folder", "Espace disque / droits d'écriture",
                $"Espace libre : {free / (1L << 30):N1} Go (requis : environ 0,6 Go)\nDroits d'écriture dans le jeu : {(writable ? "OK" : "refusés, lancer l'installateur en administrateur")}",
                writable && free > need ? CheckState.Ok : CheckState.Error));
        }

        bool guidOk = Guid.TryParse(o.ProjectGuid, out var g) && g != Guid.Empty;
        items.Add(new("info", "ID de projet NGX", guidOk ? g.ToString() : "GUID invalide.", guidOk ? CheckState.Ok : CheckState.Error));
        if (!o.MethodEnhanced && !o.MethodMoteur && !o.MethodHybride)
            items.Add(new("gear", "Méthode DLSS", "Cocher au moins une méthode.", CheckState.Error));
        else if (o.MethodHybride && build is { Hybrid: false })
            items.Add(new("gear", "Méthode DLSS", "Hybride demande une build Hybride de l'installateur.", CheckState.Warning));
        else if ((o.FrameGeneration || o.Reflex2) && !o.MethodEnhanced)
            items.Add(new("gear", "Méthode DLSS", "Frame Generation et Reflex 2 ne marchent qu'avec la méthode Enhanced :\ncocher Enhanced pour les utiliser.", CheckState.Warning));
        if (build == null) items.Add(new("info", "Installateur", "Aperçu sans d3d11.dll : construire l'exe avec build_installer.ps1.", CheckState.Error));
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
        var bin = GameLocator.ResolveBin(o.GameBin) ?? throw new InvalidOperationException("Dossier du jeu invalide.");
        if (GameLocator.Running()) throw new InvalidOperationException("Fermer Far Cry 4 avant l'installation.");
        if (!scan.SrOk) throw new InvalidOperationException("nvngx_dlss.dll exact introuvable.");
        if (!Guid.TryParse(o.ProjectGuid, out var guid) || guid == Guid.Empty) throw new InvalidOperationException("ID de projet NGX invalide.");
        if (ProxySlot(bin) == ProxyState.Foreign) throw new InvalidOperationException("Un autre d3d11.dll est présent dans le jeu.");

        Step("Préparation du dossier du mod", 0.05);
        if (ProxySlot(bin) == ProxyState.Ours && !RemoveProxy(bin)) throw new InvalidOperationException("Ancien proxy modifié : vérifier le dossier du jeu.");
        foreach (var d in new[] { paths.Runtime, paths.RuntimeNr, paths.RuntimeFrameGen }) DeleteDir(d);
        Directory.CreateDirectory(paths.App);
        Directory.CreateDirectory(paths.NgxData);

        Step("Copie de DLSS (nvngx_dlss.dll)", 0.15);
        CopyExact(scan.Sr!, paths.Runtime, "nvngx_dlss.dll", build.SrBytes, build.SrSha256);
        done.Add("DLSS / DLAA");
        if (o.Reflex2 && scan.WarpOk)
        {
            Step("Copie de Reflex 2 (nvngx_latewarp.dll)", 0.25);
            CopyExact(scan.Warp!, paths.Runtime, "nvngx_latewarp.dll", NvidiaScan.WarpBytes, NvidiaScan.WarpSha256);
            done.Add("Reflex 2 / Frame Warp");
        }
        bool hybrid = HybridOn(o, build);
        if (hybrid)
        {
            Step("Copie de la version NR / Hybride", 0.35);
            CopyExact(scan.Sr!, paths.RuntimeNr, "nvngx_dlss.dll", build.SrBytes, build.SrSha256);
            if (o.NeuralRendering && scan.NrOk)
            {
                CopyExact(scan.Nr!, paths.RuntimeNr, "nvngx_dlssnr.dll", NvidiaScan.NrBytes, NvidiaScan.NrSha256);
                done.Add("Neural Rendering");
            }
        }
        if (o.FrameGeneration && scan.FrameGenOk)
        {
            Step("Copie de Frame Generation (Streamline)", 0.5);
            foreach (var (name, source) in scan.FrameGenFiles)
            {
                var target = Path.Combine(paths.RuntimeFrameGen, name);
                Directory.CreateDirectory(paths.RuntimeFrameGen);
                File.Copy(source, target, false);
                if (!Authenticode.SignedByNvidia(target)) throw new InvalidOperationException("Signature NVIDIA perdue à la copie : " + name);
            }
            done.Add("Frame Generation");
        }

        Step("Réglages du menu Enhanced", 0.6);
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
        Step("Import des mods choisis (Golden Path, Improved Graphics)", 0.7);
        if (o.HdTextures && SourceDir(o.ImprovedGraphics) is { } ig && Mods(paths, bin, log, "-Import", "-SearchRoot", ig)) ini["hd_textures"] = 1;
        if (o.GoldenLighting && SourceDir(o.GoldenPath) is { } gp && Mods(paths, bin, log, "-Import", "-SearchRoot", gp)) { ini["lighting"] = 1; ini["water_color"] = 1; }
        // Frame Generation and Reflex 2 run with the Enhanced method only, never
        // together, FG on DX12 output with HDR off (menu rows lock them otherwise).
        // First launch: FG x2 when installed (recommended), else Reflex 2.
        bool fg = done.Contains("Frame Generation"), warp = done.Contains("Reflex 2 / Frame Warp");
        ini["frame_gen"] = fg && route == 0 ? 1 : 0;
        ini["latewarp_enhanced"] = warp && route == 0 && !fg ? 1 : 0;
        if (fg && route == 0) { ini["dx12"] = 1; ini["hdr"] = 0; }
        MenuIni.Set(paths.MenuIni, ini);
        Step("Application des mods au jeu (patch_hd)", 0.8);
        if (!Mods(paths, bin, log, "-Apply")) throw new InvalidOperationException("Application des mods échouée (voir le journal).");
        if (ini["hd_textures"] == 1) done.Add("Textures et arbres HD");
        if (ini["lighting"] == 1) done.Add("Éclairage E3 2014 + eau émeraude");

        Step("Installation du proxy dans le jeu", 0.9);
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

        Step("Enregistrement de la désinstallation", 0.97);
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
        Step("Installation terminée", 1);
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
        if (!Hashes.Matches(temp, bytes, sha)) { File.Delete(temp); throw new InvalidOperationException("Copie altérée : " + name); }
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
            if (!Hashes.Matches(dll, 0, build.D3d11Sha256)) throw new InvalidOperationException("d3d11.dll de l'installateur altéré.");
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
        key.SetValue("DisplayVersion", build.ShortCommit);
        key.SetValue("Publisher", "Far Cry 4 Enhanced (mod)");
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
        if (GameLocator.Running()) throw new InvalidOperationException("Fermer Far Cry 4 avant la désinstallation.");
        var manifest = paths.ReadManifest();
        var bin = GameLocator.ResolveBin(gameBin ?? manifest?.GameBin);
        if (bin != null)
        {
            report("Remise du patch_hd d'origine", 0.2);
            if (!Mods(paths, bin, null, "-Restore")) notes.Add("patch_hd : restauration à vérifier (fc4e_mods.ps1 -Restore).");
            report("Retrait du proxy du jeu", 0.5);
            if (!RemoveProxy(bin)) notes.Add("d3d11.dll modifié depuis l'installation : laissé en place dans " + bin);
        }
        else notes.Add("Dossier du jeu introuvable : proxy non retiré.");
        report("Suppression des fichiers du mod", 0.7);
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
        report("Désinstallation terminée", 1);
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
