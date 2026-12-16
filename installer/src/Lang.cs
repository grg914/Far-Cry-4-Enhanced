using System.Runtime.InteropServices;

namespace FC4Enhanced.Setup;

/// <summary>Installer language (owner's request): French or English, switch in the header.</summary>
public static class Lang
{
    public static bool En { get; set; } = !SystemIsFrench();

    public static string T(string fr, string en) => En ? en : fr;

    public static string Code => En ? "en" : "fr";

    /// <summary>"fr" or "en" (any case); anything else keeps the current language.</summary>
    public static void Apply(string? code)
    {
        if (string.Equals(code, "en", StringComparison.OrdinalIgnoreCase)) En = true;
        else if (string.Equals(code, "fr", StringComparison.OrdinalIgnoreCase)) En = false;
    }

    /// <summary>Component names are stored in French (manifest keys); shown translated.</summary>
    public static string Component(string key) => key switch
    {
        "Textures et arbres HD" => T(key, "HD textures and trees"),
        "Éclairage E3 2014 + eau émeraude" => T(key, "E3 2014 lighting + emerald water"),
        _ => key,
    };

    [DllImport("kernel32.dll")] static extern ushort GetUserDefaultUILanguage();

    static bool SystemIsFrench()
    {
        try { return OperatingSystem.IsWindows() && (GetUserDefaultUILanguage() & 0x3FF) == 0x0C; }
        catch { return true; }
    }
}
