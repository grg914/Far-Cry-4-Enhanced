using System.Diagnostics;

namespace FC4Enhanced.Setup;

public enum DllStatus { Found, WrongVersion, Unsigned, Missing }

public sealed record DllRow(string Name, string Role, string Feature, DllStatus Status, string? Path, long Bytes, string Version)
{
    public bool Ok => Status == DllStatus.Found;
}

/// <summary>
/// Finds the NVIDIA files in the folder the user chose. Nothing is bundled: the
/// rules are those of run_direct_dlaa.ps1 (exact reviewed SR / NR / Latewarp
/// files, Streamline set from the folder of the newest sl.interposer.dll plus the
/// newest nvngx_dlssg.dll, all NVIDIA-signed).
/// </summary>
public sealed class NvidiaScan
{
    public const string ReviewedSrSha256 = "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e";
    public const string NrSha256 = "2bc19bc09a7b89dd44f73e2ac0108fcc586e2154bdd0830f242f4f040e28789f";
    public const long NrBytes = 266424944;
    public const string WarpSha256 = "4cd075c1602458f731480db39c8c84965fb15c36e77c5ecc3304a6c199a893d2";
    public const long WarpBytes = 931952;
    public static readonly string[] FrameGenNames = { "sl.interposer.dll", "sl.common.dll", "sl.dlss_g.dll", "sl.reflex.dll", "sl.pcl.dll", "nvngx_dlssg.dll" };

    public List<DllRow> Rows { get; } = new();
    public string? Sr => Row("nvngx_dlss.dll")?.Path;
    public string? Nr => Row("nvngx_dlssnr.dll") is { Ok: true } r ? r.Path : null;
    public string? Warp => Row("nvngx_latewarp.dll") is { Ok: true } r ? r.Path : null;
    public bool SrOk => Row("nvngx_dlss.dll")?.Ok == true;
    public bool NrOk => Nr != null;
    public bool WarpOk => Warp != null;
    public bool FrameGenOk => FrameGenNames.All(n => Row(n)?.Ok == true);
    public Dictionary<string, string> FrameGenFiles => FrameGenNames.ToDictionary(n => n, n => Row(n)!.Path!);
    public bool Truncated { get; private set; }

    public DllRow? Row(string name) => Rows.FirstOrDefault(r => r.Name == name);

    public static NvidiaScan Run(string? folder, BuildInfo? build)
    {
        var scan = new NvidiaScan();
        var found = new Dictionary<string, List<FileInfo>>(StringComparer.OrdinalIgnoreCase);
        var wanted = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { "nvngx_dlss.dll", "nvngx_dlssnr.dll", "nvngx_latewarp.dll" };
        foreach (var n in FrameGenNames) wanted.Add(n);
        if (!string.IsNullOrWhiteSpace(folder) && Directory.Exists(folder))
            scan.Truncated = !Walk(new DirectoryInfo(folder), 0, wanted, found, new int[1]);

        string srHash = build?.SrSha256 ?? ReviewedSrSha256;
        long srBytes = build?.SrBytes ?? 58956912;
        scan.Rows.Add(Pinned(found, "nvngx_dlss.dll", "DLSS Super Resolution / DLAA", "DLSS", srBytes, srHash));
        scan.Rows.Add(Pinned(found, "nvngx_dlssnr.dll", Lang.T("DLSS Neural Rendering (méthode Hybride)", "DLSS Neural Rendering (Hybrid method)"), "NR", NrBytes, NrSha256));
        var warp = Pinned(found, "nvngx_latewarp.dll", "Reflex 2 / Frame Warp (Enhanced)", "Reflex 2", WarpBytes, WarpSha256);
        // Frame Warp is only reviewed with one exact SR file (direct_ngx_backend.cpp pinWarp).
        if (warp.Ok && !string.Equals(srHash, ReviewedSrSha256, StringComparison.OrdinalIgnoreCase))
            warp = warp with { Status = DllStatus.WrongVersion };
        scan.Rows.Add(warp);

        // Streamline: one release, from the folder of the newest interposer.
        var interposer = Newest(found, "sl.interposer.dll");
        foreach (var (name, role) in new[] {
            ("sl.interposer.dll", "Frame Gen - Streamline interposition"), ("sl.common.dll", Lang.T("Frame Gen - Streamline commun", "Frame Gen - Streamline common")),
            ("sl.dlss_g.dll", "Frame Gen - Streamline DLSS-G"), ("sl.reflex.dll", "Frame Gen - Streamline Reflex"),
            ("sl.pcl.dll", Lang.T("Frame Gen - Streamline latence (PCL)", "Frame Gen - Streamline latency (PCL)")) })
        {
            FileInfo? f = null;
            if (interposer != null)
            {
                var p = System.IO.Path.Combine(interposer.DirectoryName!, name);
                if (File.Exists(p)) f = new FileInfo(p);
            }
            scan.Rows.Add(Signed(f, name, role, "FG"));
        }
        scan.Rows.Add(Signed(Newest(found, "nvngx_dlssg.dll"), "nvngx_dlssg.dll", "Frame Generation x2/x3/x4 (Enhanced)", "FG"));
        return scan;
    }

    static bool Walk(DirectoryInfo dir, int depth, HashSet<string> wanted, Dictionary<string, List<FileInfo>> found, int[] visited)
    {
        if (++visited[0] > 20000) return false;
        try
        {
            foreach (var f in dir.EnumerateFiles())
                if (wanted.Contains(f.Name) && !f.Attributes.HasFlag(FileAttributes.ReparsePoint))
                {
                    if (!found.TryGetValue(f.Name, out var list)) found[f.Name] = list = new();
                    list.Add(f);
                }
            if (depth >= 6) return true;
            foreach (var d in dir.EnumerateDirectories())
            {
                if (d.Name.Equals(".git", StringComparison.OrdinalIgnoreCase) || d.Attributes.HasFlag(FileAttributes.ReparsePoint)) continue;
                if (!Walk(d, depth + 1, wanted, found, visited)) return false;
            }
        }
        catch (UnauthorizedAccessException) { }
        catch (IOException) { }
        return true;
    }

    static string VersionOf(FileInfo f)
    {
        try { return FileVersionInfo.GetVersionInfo(f.FullName).FileVersion?.Replace(", ", ".") ?? ""; } catch { return ""; }
    }

    static Version ParsedVersion(FileInfo f)
    {
        try
        {
            var v = FileVersionInfo.GetVersionInfo(f.FullName);
            return new Version(v.FileMajorPart, v.FileMinorPart, v.FileBuildPart, v.FilePrivatePart);
        }
        catch { return new Version(0, 0); }
    }

    static FileInfo? Newest(Dictionary<string, List<FileInfo>> found, string name) =>
        found.TryGetValue(name, out var list) ? list.OrderByDescending(ParsedVersion).ThenByDescending(f => f.LastWriteTimeUtc).First() : null;

    static DllRow Pinned(Dictionary<string, List<FileInfo>> found, string name, string role, string feature, long bytes, string sha)
    {
        if (!found.TryGetValue(name, out var list)) return new DllRow(name, role, feature, DllStatus.Missing, null, 0, "");
        foreach (var f in list.Where(f => f.Length == bytes))
            if (Hashes.Matches(f.FullName, bytes, sha)) return new DllRow(name, role, feature, DllStatus.Found, f.FullName, f.Length, VersionOf(f));
        var other = list[0];
        return new DllRow(name, role, feature, DllStatus.WrongVersion, other.FullName, other.Length, VersionOf(other));
    }

    static DllRow Signed(FileInfo? f, string name, string role, string feature)
    {
        if (f == null) return new DllRow(name, role, feature, DllStatus.Missing, null, 0, "");
        var status = Authenticode.SignedByNvidia(f.FullName) ? DllStatus.Found : DllStatus.Unsigned;
        return new DllRow(name, role, feature, status, f.FullName, f.Length, VersionOf(f));
    }
}
