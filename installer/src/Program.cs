using System.Text.Json;

namespace FC4Enhanced.Setup;

static class Program
{
    /// <summary>
    /// No argument: the five-step window. --uninstall: removal window (Apps &amp; features).
    /// Quiet mode for tests and scripts:
    ///   --install --quiet --config options.json [--report out.txt]
    ///   --uninstall --quiet [--purge] [--report out.txt]
    ///   --screenshots folder   (renders every page to PNG, no install)
    /// Exit code 0 = success.
    /// </summary>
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
            Console.WriteLine(lines[^1]);
        }
        try
        {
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
                    foreach (var n in engine.Uninstall(paths, Flag("--purge"))) Note("ATTENTION " + n, -1);
                    Installer.ScheduleSelfDelete(paths);
                    return 0;
                }
                if (Flag("--install"))
                {
                    var config = Value("--config") ?? throw new ArgumentException("--config manquant");
                    var options = JsonSerializer.Deserialize<InstallOptions>(File.ReadAllText(config), Json.Options)!;
                    var build = Payload.Build ?? throw new InvalidOperationException("Installateur sans d3d11.dll (aperçu).");
                    var scan = NvidiaScan.Run(options.NvidiaDir, build);
                    foreach (var r in scan.Rows) Note($"dll {r.Name} {r.Status} {r.Path}", -1);
                    foreach (var c in Installer.Check(options, build, scan, paths, out var blocking))
                        Note($"check {c.State} {c.Title} : {c.Detail.Replace('\n', ' ')}", -1);
                    var done = engine.Install(options, build, scan, paths);
                    Note("installed " + string.Join(", ", done), -1);
                    return 0;
                }
                throw new ArgumentException("--install ou --uninstall attendu avec --quiet");
            }
            ApplicationConfiguration.Initialize();
            Application.Run(new SetupForm(Flag("--uninstall")));
            return 0;
        }
        catch (Exception e)
        {
            Note("ERREUR " + e.Message, -1);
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
