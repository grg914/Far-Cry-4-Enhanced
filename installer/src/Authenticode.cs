using System.Runtime.InteropServices;
using System.Security.Cryptography.X509Certificates;

namespace FC4Enhanced.Setup;

/// <summary>Same rule as run_direct_dlaa.ps1 for the Streamline files: valid Authenticode signature by NVIDIA.</summary>
static class Authenticode
{
    public static bool SignedByNvidia(string path)
    {
        if (!OperatingSystem.IsWindows()) return false;
        try
        {
            if (Verify(path) != 0) return false;
#pragma warning disable SYSLIB0057 // signer of a PE file; no replacement API in .NET 10
            using var cert = new X509Certificate2(X509Certificate.CreateFromSignedFile(path));
#pragma warning restore SYSLIB0057
            return cert.Subject.Contains("NVIDIA", StringComparison.OrdinalIgnoreCase);
        }
        catch { return false; }
    }

    static readonly Guid GenericVerifyV2 = new("00AAC56B-CD44-11d0-8CC2-00C04FC295EE");

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct FileInfoW
    {
        public uint cbStruct;
        public string pcwszFilePath;
        public IntPtr hFile;
        public IntPtr pgKnownSubject;
    }

    [StructLayout(LayoutKind.Sequential)]
    struct TrustData
    {
        public uint cbStruct;
        public IntPtr pPolicyCallbackData;
        public IntPtr pSIPClientData;
        public uint dwUIChoice;          // 2 = WTD_UI_NONE
        public uint fdwRevocationChecks; // 0 = WTD_REVOKE_NONE (offline PCs)
        public uint dwUnionChoice;       // 1 = WTD_CHOICE_FILE
        public IntPtr pFile;
        public uint dwStateAction;       // 1 = verify, 2 = close
        public IntPtr hWVTStateData;
        public IntPtr pwszURLReference;
        public uint dwProvFlags;
        public uint dwUIContext;
        public IntPtr pSignatureSettings;
    }

    [DllImport("wintrust.dll", CharSet = CharSet.Unicode)]
    static extern int WinVerifyTrust(IntPtr hwnd, [MarshalAs(UnmanagedType.LPStruct)] Guid action, ref TrustData data);

    static int Verify(string path)
    {
        var file = new FileInfoW { cbStruct = (uint)Marshal.SizeOf<FileInfoW>(), pcwszFilePath = path };
        var filePtr = Marshal.AllocHGlobal(Marshal.SizeOf<FileInfoW>());
        try
        {
            Marshal.StructureToPtr(file, filePtr, false);
            var data = new TrustData
            {
                cbStruct = (uint)Marshal.SizeOf<TrustData>(), dwUIChoice = 2, fdwRevocationChecks = 0,
                dwUnionChoice = 1, pFile = filePtr, dwStateAction = 1,
            };
            int result = WinVerifyTrust(IntPtr.Zero, GenericVerifyV2, ref data);
            data.dwStateAction = 2;
            WinVerifyTrust(IntPtr.Zero, GenericVerifyV2, ref data);
            return result;
        }
        finally
        {
            Marshal.DestroyStructure<FileInfoW>(filePtr);
            Marshal.FreeHGlobal(filePtr);
        }
    }
}
