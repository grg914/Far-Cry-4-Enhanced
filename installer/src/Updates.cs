using System.Net.Http;
using System.Text.Json;

namespace FC4Enhanced.Setup;

/// <summary>
/// Update check: compares the commit this setup was built from with main on the
/// public GitHub repository and lists what changed since. The update itself is a
/// rebuild on the owner's PC (git pull + build_installer.ps1), because the
/// setup carries the private d3d11.dll and is never published.
/// </summary>
static class Updates
{
    public const string Repo = "grg914/Far-Cry-4-Enhanced";
    public const string CommitsPage = "https://github.com/" + Repo + "/commits/main";

    public sealed record Change(string Sha, DateTime Date, string Title);
    public sealed record Info(int Ahead, IReadOnlyList<Change> Changes);

    /// <summary>Null when up to date, offline, or the build commit is not on GitHub.</summary>
    public static async Task<Info?> CheckAsync(string commit)
    {
        if (string.IsNullOrWhiteSpace(commit) || !commit.All(Uri.IsHexDigit)) return null;
        try
        {
            using var http = new HttpClient { Timeout = TimeSpan.FromSeconds(8) };
            http.DefaultRequestHeaders.UserAgent.ParseAdd("FC4Enhanced-Setup");
            http.DefaultRequestHeaders.Accept.ParseAdd("application/vnd.github+json");
            var json = await http.GetStringAsync($"https://api.github.com/repos/{Repo}/compare/{commit}...main").ConfigureAwait(false);
            return Parse(json);
        }
        catch { return null; }
    }

    public static Info? Parse(string json)
    {
        using var doc = JsonDocument.Parse(json);
        var root = doc.RootElement;
        int ahead = root.TryGetProperty("ahead_by", out var a) && a.ValueKind == JsonValueKind.Number ? a.GetInt32() : 0;
        if (ahead <= 0) return null;
        var list = new List<Change>();
        if (root.TryGetProperty("commits", out var commits) && commits.ValueKind == JsonValueKind.Array)
            foreach (var c in commits.EnumerateArray())
            {
                var sha = c.TryGetProperty("sha", out var s) ? s.GetString() ?? "" : "";
                if (!c.TryGetProperty("commit", out var body)) continue;
                var message = body.TryGetProperty("message", out var m) ? m.GetString() ?? "" : "";
                var title = message.Split('\n')[0].Trim();
                var date = DateTime.MinValue;
                if (body.TryGetProperty("committer", out var who) && who.TryGetProperty("date", out var d) && d.ValueKind == JsonValueKind.String)
                    DateTime.TryParse(d.GetString(), null, System.Globalization.DateTimeStyles.RoundtripKind, out date);
                list.Add(new Change(sha.Length >= 7 ? sha[..7] : sha, date, title));
            }
        list.Reverse(); // newest first
        return new Info(ahead, list);
    }

    /// <summary>The owner's clone: the folder recorded at build time, else the usual Desktop path.</summary>
    public static string? LocalRepo(BuildInfo? build)
    {
        var candidates = new[]
        {
            build?.Repo,
            Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), "far cry 4 test", "Far-Cry-4-Enhanced"),
        };
        foreach (var dir in candidates)
            if (!string.IsNullOrWhiteSpace(dir) && File.Exists(Path.Combine(dir, "installer", "build_installer.ps1"))) return dir;
        return null;
    }

    /// <summary>Opens a PowerShell window that pulls main, rebuilds the setup and starts it.</summary>
    public static bool StartRebuild(string repo)
    {
        string q(string s) => "'" + s.Replace("'", "''") + "'";
        var en = Lang.En;
        var script = string.Join("\r\n", new[]
        {
            "$ErrorActionPreference = 'Stop'",
            "try {",
            "$cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue",
            "if (-not $cmake) {",
            "    $vswhere = \"${env:ProgramFiles(x86)}\\Microsoft Visual Studio\\Installer\\vswhere.exe\"",
            "    $cmakePath = $null",
            "    if (Test-Path -LiteralPath $vswhere -PathType Leaf) { $cmakePath = & $vswhere -latest -products '*' -find '**\\CMake\\bin\\cmake.exe' | Select-Object -First 1 }",
            "    if (-not $cmakePath) { $standard = Join-Path $env:ProgramFiles 'CMake\\bin\\cmake.exe'; if (Test-Path -LiteralPath $standard -PathType Leaf) { $cmakePath = $standard } }",
            "    if ($cmakePath) { $env:Path = \"$(Split-Path -Parent $cmakePath);$env:Path\" }",
            "}",
            "Set-Location -LiteralPath " + q(repo),
            "git checkout main",
            "if ($LASTEXITCODE -ne 0) { throw 'git checkout main' }",
            "git pull --ff-only",
            "if ($LASTEXITCODE -ne 0) { throw 'git pull' }",
            "git log --oneline -1",
            "$exe = & (Join-Path " + q(repo) + " 'installer\\build_installer.ps1') -ConfirmPrivateLicense | Select-Object -Last 1",
            "if (-not $exe -or -not (Test-Path -LiteralPath $exe)) { throw 'build_installer.ps1' }",
            "Write-Host ''",
            "Write-Host " + q(en ? "New setup: " : "Nouvel installateur : ") + " -NoNewline; Write-Host $exe -ForegroundColor Green",
            "Start-Process -FilePath $exe -ArgumentList '--lang', " + q(Lang.Code),
            "} catch {",
            "Write-Host ''",
            "Write-Host (" + q(en ? "Update failed: " : "Mise a jour echouee : ") + " + $_) -ForegroundColor Red",
            "Write-Host " + q(en ? "Copy the last red lines for help." : "Copiez les dernieres lignes rouges pour de l'aide."),
            "}",
        });
        try
        {
            var file = Path.Combine(Path.GetTempPath(), "fc4e-update-" + Guid.NewGuid().ToString("N")[..8] + ".ps1");
            File.WriteAllText(file, script, new System.Text.UTF8Encoding(true));
            var psi = new System.Diagnostics.ProcessStartInfo("powershell.exe") { UseShellExecute = true };
            foreach (var arg in new[] { "-NoExit", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File", file }) psi.ArgumentList.Add(arg);
            System.Diagnostics.Process.Start(psi);
            return true;
        }
        catch { return false; }
    }
}
