using System.Text.Json;
using System.Text.Json.Serialization;

namespace FC4Enhanced.Setup;

/// <summary>Facts about the private d3d11.dll embedded in this setup (payload/build.json).</summary>
public sealed class BuildInfo
{
    [JsonPropertyName("commit")] public string Commit { get; set; } = "";
    [JsonPropertyName("hybrid")] public bool Hybrid { get; set; }
    [JsonPropertyName("d3d11_sha256")] public string D3d11Sha256 { get; set; } = "";
    // Exact nvngx_dlss.dll the proxy was compiled against (FC4_NGX_PINNED_DLL_SHA256).
    [JsonPropertyName("sr_sha256")] public string SrSha256 { get; set; } = "";
    [JsonPropertyName("sr_bytes")] public long SrBytes { get; set; }
    [JsonPropertyName("built_utc")] public string BuiltUtc { get; set; } = "";
    // Owner's clone the setup was built from (for the update button); may be absent.
    [JsonPropertyName("repo")] public string? Repo { get; set; }

    public string ShortCommit => Commit.Length >= 7 ? Commit[..7] : Commit;
}

/// <summary>What the user chose in the five steps (also the --config file of quiet mode).</summary>
public sealed class InstallOptions
{
    public string GameBin { get; set; } = "";
    public string GoldenPath { get; set; } = "";       // FC4GoldenPath zip, _FC4_GoldenPath.bin or their folder; empty = none
    public string ImprovedGraphics { get; set; } = ""; // Improved Graphics zip or its folder; empty = none
    public string NvidiaDir { get; set; } = "";
    public string ProjectGuid { get; set; } = "";
    public bool FrameGeneration { get; set; } = true;
    public bool NeuralRendering { get; set; } = true;
    public bool Reflex2 { get; set; } = true;
    public bool HdTextures { get; set; } = true;
    public bool GoldenLighting { get; set; } = true;   // E3 2014 lighting + emerald water
    public bool MethodEnhanced { get; set; } = true;
    public bool MethodMoteur { get; set; } = true;
    public bool MethodHybride { get; set; } = true;
    public bool DiagnosticLog { get; set; } = true;
    public string Language { get; set; } = "";         // "fr" or "en" (installer window); empty = Windows language
}

/// <summary>Written to app\install.json: what to remove at uninstall, and the choices to offer again.</summary>
public sealed class InstallManifest
{
    public int Schema { get; set; } = 1;
    public string Commit { get; set; } = "";
    public string InstalledUtc { get; set; } = "";
    public string GameBin { get; set; } = "";
    public string D3d11Sha256 { get; set; } = "";
    public string EnvSha256 { get; set; } = "";
    public List<string> Components { get; set; } = new();
    public InstallOptions Options { get; set; } = new();
}

public enum CheckState { Ok, Warning, Error }

public sealed record CheckItem(string Icon, string Title, string Detail, CheckState State);

static class Json
{
    public static readonly JsonSerializerOptions Options = new() { WriteIndented = true, PropertyNameCaseInsensitive = true };
}
