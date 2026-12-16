using System.Reflection;
using System.Security.Cryptography;
using System.Text.Json;

namespace FC4Enhanced.Setup;

/// <summary>Files embedded at build time. A setup built without PayloadDir is a preview (no install).</summary>
static class Payload
{
    static readonly Assembly Self = typeof(Payload).Assembly;

    public static Stream? Open(string name) => Self.GetManifestResourceStream(name);

    public static bool Has(string name) => Self.GetManifestResourceInfo(name) != null;

    public static BuildInfo? Build { get; } = LoadBuild();

    static BuildInfo? LoadBuild()
    {
        using var s = Open("payload/build.json");
        if (s == null || !Has("payload/d3d11.dll")) return null;
        var info = JsonSerializer.Deserialize<BuildInfo>(s, Json.Options);
        if (info == null || !Hashes.IsSha256(info.D3d11Sha256) || !Hashes.IsSha256(info.SrSha256) || info.SrBytes <= 0)
            throw new InvalidDataException("payload/build.json incomplet.");
        return info;
    }

    public static void Extract(string name, string destination)
    {
        using var s = Open(name) ?? throw new FileNotFoundException(Lang.T("Ressource absente de l'installateur : ", "Missing installer resource: ") + name);
        using var f = new FileStream(destination, FileMode.CreateNew, FileAccess.Write);
        s.CopyTo(f);
    }
}

static class Hashes
{
    public static bool IsSha256(string? s) => s != null && s.Length == 64 && s.All(Uri.IsHexDigit);

    public static string Sha256(string path)
    {
        using var f = File.OpenRead(path);
        return Convert.ToHexString(SHA256.HashData(f)).ToLowerInvariant();
    }

    /// <summary>Regular file (no link), exact size, exact SHA-256.</summary>
    public static bool Matches(string? path, long bytes, string sha256)
    {
        if (string.IsNullOrEmpty(path)) return false;
        var info = new FileInfo(path);
        if (!info.Exists || info.Attributes.HasFlag(FileAttributes.ReparsePoint) || (bytes > 0 && info.Length != bytes)) return false;
        return string.Equals(Sha256(path), sha256, StringComparison.OrdinalIgnoreCase);
    }
}
