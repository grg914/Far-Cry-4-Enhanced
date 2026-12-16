using System.Text.Json;

namespace FC4Enhanced.Setup;

static class Program
{
    /// <summary>
    /// No argument: the five-step window. --uninstall: removal window (Apps &amp; features).
    /// Quiet mode for tests and scripts:
    ///   --install --quiet --config options.json [--report out.txt]
    ///   --uninstall --quiet [--purge] [--report out.txt]
    ///   --screenshots folder   (renders every page to PNG in French and English, no install)
    ///   --lang fr|en           (window language; default: remembered choice, else Windows language)
    /// Exit code 0 = success.
    /// </summary>
    /// <summary>Console text without accents: PowerShell decodes the output with the
    /// OEM code page and showed "DÚsinstallation". The --report file stays UTF-8.</summary>
    static string Ascii(string text)
    {
        var sb = new System.Text.StringBuilder(text.Length);
        string decomposed;
        try { decomposed = text.Normalize(System.Text.NormalizationForm.FormD); } catch { decomposed = text; }
        foreach (var c in decomposed)
        {
            if (System.Globalization.CharUnicodeInfo.GetUnicodeCategory(c) == System.Globalization.UnicodeCategory.NonSpacingMark) continue;
            sb.Append(c switch { '«' or '»' => '"', '’' => '\'', '–' or '—' => '-', _ => c < 128 ? c : '?' });
        }
        return sb.ToString();
    }

    [STAThread]
    static int Main(string[] args)
    {
        bool Flag(string f) => args.Contains(f, StringComparer.OrdinalIgnoreCase);
        string? Value(string f)
        {
            int i = Array.FindIndex(args, a => a.Equals(f, StringComparison.OrdinalIgnoreCase));
            return i >= 0 && i + 1 < args.Length ? args[i + 1] : null;
        }
        var reportPath = Value("--report");
        var lines = new List<string>();
        void Note(string text, double fraction)
        {
            lines.Add(fraction >= 0 ? $"[{fraction * 100,3:0}%] {text}" : text);
            Console.WriteLine(Ascii(lines[^1]));
        }
        try
        {
            // Window language: --lang, else the choice saved at the last install, else Windows.
            Lang.Apply(Value("--lang") ?? (Flag("--quiet") || Value("--screenshots") != null ? null : new WorkPaths().ReadManifest()?.Options?.Language));
            if (Value("--screenshots") is { } shots)
            {
                ApplicationConfiguration.Initialize();
                SetupForm.RenderScreenshots(shots);
                return 0;
            }
            if (Flag("--quiet"))
            {
                var paths = new WorkPaths();
                var engine = new Installer(Note);
                if (Flag("--uninstall"))
                {
                    foreach (var n in engine.Uninstall(paths, Flag("--purge"))) Note(Lang.T("ATTENTION ", "WARNING ") + n, -1);
                    Installer.ScheduleSelfDelete(paths);
                    return 0;
                }
                if (Flag("--install"))
                {
                    var config = Value("--config") ?? throw new ArgumentException(Lang.T("--config manquant", "--config missing"));
                    var options = JsonSerializer.Deserialize<InstallOptions>(File.ReadAllText(config), Json.Options)!;
                    Lang.Apply(options.Language);
                    var build = Payload.Build ?? throw new InvalidOperationException(Lang.T("Installateur sans d3d11.dll (aperçu).", "Installer without d3d11.dll (preview)."));
                    var scan = NvidiaScan.Run(options.NvidiaDir, build);
                    foreach (var r in scan.Rows) Note($"dll {r.Name} {r.Status} {r.Path}", -1);
                    foreach (var c in Installer.Check(options, build, scan, paths, out var blocking))
                        Note($"check {c.State} {c.Title} : {c.Detail.Replace('\n', ' ')}", -1);
                    var done = engine.Install(options, build, scan, paths);
                    Note("installed " + string.Join(", ", done), -1);
                    return 0;
                }
                throw new ArgumentException(Lang.T("--install ou --uninstall attendu avec --quiet", "--install or --uninstall expected with --quiet"));
            }
            ApplicationConfiguration.Initialize();
            Application.Run(new SetupForm(Flag("--uninstall")));
            return 0;
        }
        catch (Exception e)
        {
            Note(Lang.T("ERREUR ", "ERROR ") + e.Message, -1);
            if (!Flag("--quiet") && Value("--screenshots") == null)
                MessageBox.Show(e.Message, "Far Cry 4 Enhanced", MessageBoxButtons.OK, MessageBoxIcon.Error);
            return 1;
        }
        finally
        {
            if (reportPath != null) File.WriteAllLines(reportPath, lines);
        }
    }
}
