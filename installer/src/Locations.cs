using System.Diagnostics;
using Microsoft.Win32;

namespace FC4Enhanced.Setup;

/// <summary>Folders of the installed mod (same layout as private-ngx/fc4_paths.ps1).</summary>
public sealed class WorkPaths
{
    // Same folder as fc4_paths.ps1, fc4e_mods.ps1 and the in-game menu.
    public string Root { get; } = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "FarCry4Enhanced");
    public string App => Path.Combine(Root, "app");
    public string Runtime => Path.Combine(App, "runtime");
    public string RuntimeNr => Path.Combine(App, "runtime-nr");
    public string RuntimeFrameGen => Path.Combine(App, "runtime-framegen");
    public string NgxData => Path.Combine(App, "ngx-data");
    public string Manifest => Path.Combine(App, "install.json");
    public string Uninstaller => Path.Combine(App, "FarCry4Enhanced-Setup.exe");
    public string Logs => Path.Combine(Root, "logs");
    public string Log => Path.Combine(Logs, "fc4-enhanced.log");
    public string Mods => Path.Combine(Root, "mods");
    public string MenuIni => Path.Combine(Root, "fc4-enhanced-menu.ini");

    public InstallManifest? ReadManifest()
    {
        try { return File.Exists(Manifest) ? System.Text.Json.JsonSerializer.Deserialize<InstallManifest>(File.ReadAllText(Manifest), Json.Options) : null; }
        catch { return null; }
    }
}

static class GameLocator
{
    /// <summary>The bin folder for a path that is the bin folder or the game folder, else null.</summary>
    public static string? ResolveBin(string? path)
    {
        if (string.IsNullOrWhiteSpace(path)) return null;
        try
        {
            var full = Path.GetFullPath(path.Trim().Trim('"'));
            if (File.Exists(Path.Combine(full, "FarCry4.exe"))) return full.TrimEnd('\\');
            var bin = Path.Combine(full, "bin");
            if (File.Exists(Path.Combine(bin, "FarCry4.exe"))) return bin;
        }
        catch { }
        return null;
    }

    public static string Guess(InstallManifest? previous)
    {
        var candidates = new List<string?> { previous?.GameBin, @"C:\Game\Far Cry 4\bin" };
        if (OperatingSystem.IsWindows())
        {
            foreach (var hive in new[] { Registry.LocalMachine, Registry.CurrentUser })
                foreach (var keyPath in new[] { @"SOFTWARE\WOW6432Node\Ubisoft\Launcher\Installs", @"SOFTWARE\Ubisoft\Launcher\Installs" })
                {
                    try
                    {
                        using var key = hive.OpenSubKey(keyPath);
                        if (key == null) continue;
                        foreach (var id in key.GetSubKeyNames())
                        {
                            using var game = key.OpenSubKey(id);
                            if (game?.GetValue("InstallDir") is string dir && dir.Contains("Far Cry 4", StringComparison.OrdinalIgnoreCase))
                                candidates.Add(dir);
                        }
                    }
                    catch { }
                }
            var pf86 = Environment.GetFolderPath(Environment.SpecialFolder.ProgramFilesX86);
            candidates.Add(Path.Combine(pf86, @"Ubisoft\Ubisoft Game Launcher\games\Far Cry 4"));
            candidates.Add(@"C:\Games\Far Cry 4");
            candidates.Add(@"D:\Games\Far Cry 4");
        }
        foreach (var c in candidates)
            if (ResolveBin(c) is { } bin) return bin;
        return "";
    }

    public static string GameVersion(string bin)
    {
        try { return FileVersionInfo.GetVersionInfo(Path.Combine(bin, "FarCry4.exe")).FileVersion ?? ""; } catch { return ""; }
    }

    public static bool Running() => Process.GetProcessesByName("FarCry4").Length > 0;

    /// <summary>The owner's own copy of a mod: a file matching one pattern in Desktop / Downloads / Documents (2 levels).</summary>
    public static string FindUserFile(string? previous, params string[] patterns)
    {
        if (!string.IsNullOrWhiteSpace(previous) && (File.Exists(previous) || Directory.Exists(previous))) return previous;
        var roots = new[]
        {
            Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory),
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Downloads"),
            Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments),
        };
        foreach (var root in roots.Where(Directory.Exists))
            foreach (var pattern in patterns)
            {
                try
                {
                    var hit = Directory.EnumerateFiles(root, pattern, new EnumerationOptions { RecurseSubdirectories = true, MaxRecursionDepth = 2, IgnoreInaccessible = true }).FirstOrDefault();
                    if (hit != null) return hit;
                }
                catch { }
            }
        return "";
    }

    public static string DefaultNvidiaDir(InstallManifest? previous)
    {
        if (!string.IsNullOrWhiteSpace(previous?.Options.NvidiaDir) && Directory.Exists(previous.Options.NvidiaDir)) return previous.Options.NvidiaDir;
        // Same default as neural_runtime_pairs.ps1 (the owner's DLSS stash).
        var stash = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), @"GAME\app\dlss\streamline-runtime new");
        return Directory.Exists(stash) ? stash : "";
    }
}

/// <summary>Edits fc4-enhanced-menu.ini keys and keeps every other line (the in-game menu owns the file).</summary>
static class MenuIni
{
    public static void Set(string path, IReadOnlyDictionary<string, int> values)
    {
        var lines = File.Exists(path) ? File.ReadAllLines(path).ToList() : new List<string>();
        lines.RemoveAll(l =>
        {
            var eq = l.IndexOf('=');
            return eq > 0 && values.ContainsKey(l[..eq].Trim());
        });
        foreach (var (k, v) in values) lines.Add($"{k}={v}");
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        File.WriteAllLines(path, lines, new System.Text.ASCIIEncoding());
    }

    public static int? Get(string path, string key)
    {
        if (!File.Exists(path)) return null;
        foreach (var l in File.ReadAllLines(path))
        {
            var eq = l.IndexOf('=');
            if (eq > 0 && l[..eq].Trim() == key && int.TryParse(l[(eq + 1)..].Trim(), out var v)) return v;
        }
        return null;
    }
}
