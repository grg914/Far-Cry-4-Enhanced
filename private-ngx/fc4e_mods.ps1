# Pass 256: the owner's third-party mods, chosen in the in-game Enhanced menu
# (rows "Mod : ..."), merged into data_win32\patch_hd.fat/.dat before Far Cry 4
# starts. Private and local: the mod files come from the owner's own PC, are
# checked against the pins of mod-sources.json and are never published.
#
#   -Import   find the owner's mod files (Desktop, Downloads, Documents or
#             -SearchRoot), check them and copy what is needed to
#             %LOCALAPPDATA%\FarCry4Enhanced\mods\sources
#   -Apply    build data_win32\patch_hd from the stock one plus the mods chosen
#             in fc4-enhanced-menu.ini (mods_graphics, mods_blood, mods_weapons);
#             the stock pair is kept in mods\stock the first time
#   -Restore  put the stock patch_hd back (run_direct_dlaa.ps1 does it at the end)
#   -Status   show the choice, the sources found and the game's current patch_hd
#
# Same merge rules as native-builder/build.py (FAT2 version 9): the stock
# entries are kept, then each mod's entries that are new or differ from stock;
# two mods changing the same file differently is refused. Entries are written
# sorted by file id, 16-byte aligned, and every payload is read back and
# compared before the game's files are replaced.
[CmdletBinding()]
param(
    [switch]$Import,
    [string[]]$SearchRoot,
    [switch]$Apply,
    [switch]$Restore,
    [switch]$Status,
    [string]$GameBin = 'C:\Game\Far Cry 4\bin',
    [string]$Log
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Note([string]$Text) {
    Write-Host $Text
    if ($Log) { try { Add-Content -LiteralPath $Log -Value ('mods_script ' + $Text) } catch { } }
}

$work = if ($env:LOCALAPPDATA) { Join-Path $env:LOCALAPPDATA 'FarCry4Enhanced' } else { Join-Path $env:USERPROFILE 'AppData\Local\FarCry4Enhanced' }
$modsRoot = Join-Path $work 'mods'
$sources = Join-Path $modsRoot 'sources'
$stockDir = Join-Path $modsRoot 'stock'
$appliedFile = Join-Path $modsRoot 'applied.txt'
$ini = Join-Path $work 'fc4-enhanced-menu.ini'
$pinsPath = Join-Path $PSScriptRoot 'mod-sources.json'
if (-not (Test-Path -LiteralPath $pinsPath -PathType Leaf)) { throw "mod-sources.json introuvable a cote du script ($PSScriptRoot)." }
$pins = Get-Content -LiteralPath $pinsPath -Raw | ConvertFrom-Json
$data = Join-Path (Split-Path -Parent $GameBin) 'data_win32'
$gameFat = Join-Path $data 'patch_hd.fat'
$gameDat = Join-Path $data 'patch_hd.dat'

if (-not ('Fc4Fat' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Security.Cryptography;
using System.Text;

public class Fc4Fat {
    public class Entry {
        public ulong Key; public uint Flags; public long Offset; public uint Length;
        public string Dat; public byte[] Raw; public string Sha; public string From;
    }
    public uint Platform;
    public Dictionary<ulong, Entry> Entries = new Dictionary<ulong, Entry>();

    // FAT2 version 9: 24-byte header, 20-byte entries, 8 zero bytes.
    public static Fc4Fat Read(string fat, string dat) {
        byte[] b = File.ReadAllBytes(fat);
        long size = new FileInfo(dat).Length;
        if (b.Length < 32) throw new InvalidDataException("FAT trop court : " + fat);
        uint sig = BitConverter.ToUInt32(b, 0), ver = BitConverter.ToUInt32(b, 4), sub = BitConverter.ToUInt32(b, 12),
            subs = BitConverter.ToUInt32(b, 16), n = BitConverter.ToUInt32(b, 20);
        if (sig != 0x46415432 || ver != 9 || sub != 0 || subs != 0 || b.LongLength != 32L + 20L * n || BitConverter.ToUInt64(b, b.Length - 8) != 0)
            throw new InvalidDataException("FAT non pris en charge : " + fat);
        Fc4Fat r = new Fc4Fat();
        r.Platform = BitConverter.ToUInt32(b, 8);
        for (int i = 0; i < n; ++i) {
            int at = 24 + 20 * i;
            uint a = BitConverter.ToUInt32(b, at), h = BitConverter.ToUInt32(b, at + 4), x = BitConverter.ToUInt32(b, at + 8),
                o = BitConverter.ToUInt32(b, at + 12), z = BitConverter.ToUInt32(b, at + 16);
            Entry e = new Entry();
            e.Key = ((ulong)a << 32) | h; e.Flags = x; e.Offset = ((long)o << 2) | (long)(z >> 30); e.Length = z & 0x3fffffff; e.Dat = dat;
            if (r.Entries.ContainsKey(e.Key) || e.Offset + e.Length > size || (x & 3) > 1) throw new InvalidDataException("Entree FAT invalide : " + fat);
            r.Entries[e.Key] = e;
        }
        return r;
    }

    public static string Hex(byte[] d) { StringBuilder s = new StringBuilder(d.Length * 2); foreach (byte c in d) s.Append(c.ToString("x2")); return s.ToString(); }
    public static string KeyText(ulong k) { return k.ToString("x16"); }

    static byte[] ReadPayload(FileStream f, Entry e) {
        byte[] d = new byte[e.Length];
        f.Position = e.Offset;
        int got = 0;
        while (got < d.Length) { int c = f.Read(d, got, d.Length - got); if (c <= 0) throw new EndOfStreamException(e.Dat); got += c; }
        return d;
    }

    // SHA-256 of every stored payload (as stored: compressed entries stay compressed).
    public void HashAll() {
        using (SHA256 sha = SHA256.Create())
        using (FileStream f = File.OpenRead(Entries.Count > 0 ? First().Dat : null)) {
            foreach (Entry e in Entries.Values) e.Sha = Hex(sha.ComputeHash(ReadPayload(f, e)));
        }
    }
    Entry First() { foreach (Entry e in Entries.Values) return e; return null; }

    // Stock entries + each mod's new or changed entries + raw files. Returns the chosen set.
    public static SortedDictionary<ulong, Entry> Merge(Fc4Fat stock, string[] names, Fc4Fat[] mods, ulong[] rawKeys, string[] rawFiles, string[] rawNames, out string report) {
        SortedDictionary<ulong, Entry> chosen = new SortedDictionary<ulong, Entry>();
        foreach (Entry e in stock.Entries.Values) { e.From = "stock"; chosen[e.Key] = e; }
        StringBuilder rep = new StringBuilder();
        for (int m = 0; m < mods.Length; ++m) {
            int added = 0, changed = 0;
            foreach (Entry e in mods[m].Entries.Values) {
                Entry have;
                bool known = chosen.TryGetValue(e.Key, out have);
                if (known && have.Sha == e.Sha) continue;           // same as stock (or as another mod)
                if (known && have.From != "stock") throw new InvalidDataException("Conflit " + KeyText(e.Key) + " entre " + have.From + " et " + names[m]);
                if (known) changed++; else added++;
                e.From = names[m]; chosen[e.Key] = e;
            }
            rep.Append(names[m] + " +" + added + "/~" + changed + " ");
        }
        using (SHA256 sha = SHA256.Create()) {
            for (int i = 0; i < rawKeys.Length; ++i) {
                Entry have;
                if (chosen.TryGetValue(rawKeys[i], out have) && have.From != "stock") throw new InvalidDataException("Conflit " + KeyText(rawKeys[i]) + " entre " + have.From + " et " + rawNames[i]);
                Entry e = new Entry();
                e.Key = rawKeys[i]; e.Raw = File.ReadAllBytes(rawFiles[i]); e.Length = (uint)e.Raw.Length; e.Sha = Hex(sha.ComputeHash(e.Raw)); e.From = rawNames[i];
                chosen[e.Key] = e;
                rep.Append(rawNames[i] + " +1 ");
            }
        }
        report = rep.ToString().Trim();
        return chosen;
    }

    // Writes the pair (new files only), then reads it back and compares every payload.
    public static void Write(SortedDictionary<ulong, Entry> chosen, uint platform, string fatOut, string datOut) {
        Dictionary<string, FileStream> open = new Dictionary<string, FileStream>(StringComparer.OrdinalIgnoreCase);
        MemoryStream fat = new MemoryStream();
        BinaryWriter w = new BinaryWriter(fat);
        w.Write(0x46415432u); w.Write(9u); w.Write(platform); w.Write(0u); w.Write(0u); w.Write((uint)chosen.Count);
        try {
            using (FileStream dest = new FileStream(datOut, FileMode.CreateNew, FileAccess.Write, FileShare.None, 1 << 20)) {
                byte[] zero = new byte[16];
                foreach (KeyValuePair<ulong, Entry> kv in chosen) {
                    Entry e = kv.Value;
                    long pos = dest.Position;
                    if (pos > 0x3ffffffffL || e.Length > 0x3fffffff) throw new InvalidDataException("Archive trop grande");
                    byte[] d = e.Raw;
                    if (d == null) {
                        FileStream s;
                        if (!open.TryGetValue(e.Dat, out s)) { s = File.OpenRead(e.Dat); open[e.Dat] = s; }
                        d = ReadPayload(s, e);
                    }
                    dest.Write(d, 0, d.Length);
                    dest.Write(zero, 0, (int)((16 - dest.Position % 16) % 16));
                    w.Write((uint)(kv.Key >> 32)); w.Write((uint)kv.Key); w.Write(e.Raw != null ? 0u : e.Flags);
                    w.Write((uint)(pos >> 2)); w.Write((uint)(((pos & 3) << 30) | e.Length));
                }
                dest.Flush(true);
            }
        } finally { foreach (FileStream s in open.Values) s.Dispose(); }
        w.Write(0UL);
        File.WriteAllBytes(fatOut, fat.ToArray());
        Fc4Fat check = Read(fatOut, datOut);
        check.HashAll();
        if (check.Entries.Count != chosen.Count) throw new InvalidDataException("Index reconstruit incorrect");
        foreach (KeyValuePair<ulong, Entry> kv in chosen) {
            Entry o;
            if (!check.Entries.TryGetValue(kv.Key, out o) || o.Sha != kv.Value.Sha || o.Flags != (kv.Value.Raw != null ? 0u : kv.Value.Flags))
                throw new InvalidDataException("Contenu reconstruit different : " + KeyText(kv.Key));
        }
    }
}
'@
}

function Sha256([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() }
function Game-Running { [bool](Get-Process -Name 'FarCry4' -ErrorAction SilentlyContinue) }

# ------------------------------------------------------------------ choice
function Read-Choice {
    $c = [ordered]@{ graphics = 0; blood = 0; weapons = 0 }
    if (Test-Path -LiteralPath $ini -PathType Leaf) {
        foreach ($line in Get-Content -LiteralPath $ini) {
            if ($line -match '^mods_graphics=([01])$') { $c.graphics = [int]$Matches[1] }
            elseif ($line -match '^mods_blood=([01])$') { $c.blood = [int]$Matches[1] }
            elseif ($line -match '^mods_weapons=([012])$') { $c.weapons = [int]$Matches[1] }
        }
    }
    $c
}
function Choice-Text($c) { "graphics=$($c.graphics) blood=$($c.blood) weapons=$(@('jeu','fc4e','competent')[$c.weapons])" }

# ------------------------------------------------------------------ sources
function Source-Dir([string]$Id) { Join-Path $sources $Id }
function Test-ArchiveSource([string]$Id) {
    $spec = $pins.archives.$Id
    $dir = Source-Dir $Id
    foreach ($ext in 'fat', 'dat') {
        $p = Join-Path $dir "patch_hd.$ext"
        if (-not (Test-Path -LiteralPath $p -PathType Leaf)) { return $false }
        if ((Get-Item -LiteralPath $p).Length -ne $spec.$ext.size) { return $false }
    }
    $true
}
function Test-BloodSource {
    $p = Join-Path (Source-Dir 'blood') 'decal.ndb'
    (Test-Path -LiteralPath $p -PathType Leaf) -and (Sha256 $p) -eq $pins.files.blood.sha256
}

function Search-Roots {
    if ($SearchRoot) { return @($SearchRoot | Where-Object { Test-Path -LiteralPath $_ -PathType Container }) }
    $r = @([Environment]::GetFolderPath('Desktop'), (Join-Path $env:USERPROFILE 'Downloads'), [Environment]::GetFolderPath('MyDocuments'))
    @($r | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Container) } | Select-Object -Unique)
}
function Find-Files([string]$Filter) {
    foreach ($root in Search-Roots) {
        Get-ChildItem -LiteralPath $root -Recurse -File -Filter $Filter -ErrorAction SilentlyContinue |
            Where-Object { -not $_.FullName.StartsWith($modsRoot, [StringComparison]::OrdinalIgnoreCase) }
    }
}

function Import-Archive([string]$Id) {
    $spec = $pins.archives.$Id
    if (Test-ArchiveSource $Id) { Note "import $Id deja present"; return $true }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $dir = Source-Dir $Id
    $temp = "$dir.tmp"
    # Already extracted copies (a patch_hd.fat of the right size and hash with its .dat).
    $candidates = @(Find-Files 'patch_hd.fat' | Where-Object { $_.Length -eq $spec.fat.size })
    foreach ($f in $candidates) {
        $d = [IO.Path]::ChangeExtension($f.FullName, '.dat')
        if ((Sha256 $f.FullName) -ne $spec.fat.sha256 -or -not (Test-Path -LiteralPath $d -PathType Leaf) -or (Get-Item -LiteralPath $d).Length -ne $spec.dat.size) { continue }
        if ((Sha256 $d) -ne $spec.dat.sha256) { continue }
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
        New-Item -ItemType Directory -Path $temp | Out-Null
        Copy-Item -LiteralPath $f.FullName -Destination (Join-Path $temp 'patch_hd.fat')
        Copy-Item -LiteralPath $d -Destination (Join-Path $temp 'patch_hd.dat')
        if (Test-Path -LiteralPath $dir) { Remove-Item -LiteralPath $dir -Recurse -Force }
        Rename-Item -LiteralPath $temp -NewName (Split-Path -Leaf $dir)
        Note "import $Id copie de $($f.DirectoryName)"
        return $true
    }
    foreach ($zip in @(Find-Files $spec.zip)) {
        $z = $null
        try {
            $z = [IO.Compression.ZipFile]::OpenRead($zip.FullName)
            $found = @{}
            foreach ($e in $z.Entries) {
                $name = $e.FullName.Replace('\', '/')
                foreach ($ext in 'fat', 'dat') { if ($name -ieq "$($spec.inner).$ext" -and $e.Length -eq $spec.$ext.size) { $found[$ext] = $e } }
            }
            if ($found.Count -ne 2) { continue }
            if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
            New-Item -ItemType Directory -Path $temp | Out-Null
            foreach ($ext in 'fat', 'dat') { [IO.Compression.ZipFileExtensions]::ExtractToFile($found[$ext], (Join-Path $temp "patch_hd.$ext")) }
        } finally { if ($z) { $z.Dispose() } }
        if ((Sha256 (Join-Path $temp 'patch_hd.fat')) -ne $spec.fat.sha256 -or (Sha256 (Join-Path $temp 'patch_hd.dat')) -ne $spec.dat.sha256) {
            Remove-Item -LiteralPath $temp -Recurse -Force
            Note "import $Id $($zip.Name) : contenu different de la version attendue, ignore"
            continue
        }
        if (Test-Path -LiteralPath $dir) { Remove-Item -LiteralPath $dir -Recurse -Force }
        Rename-Item -LiteralPath $temp -NewName (Split-Path -Leaf $dir)
        Note "import $Id extrait de $($zip.FullName)"
        return $true
    }
    Note "import $Id introuvable ($($spec.title), fichier $($spec.zip))"
    $false
}

function Read-BloodPackage([string]$Path) {
    $spec = $pins.files.blood
    if ((Get-Item -LiteralPath $Path).Length -ne $spec.package_size -or (Sha256 $Path) -ne $spec.package_sha256) { return $false }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $dir = Source-Dir 'blood'
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    $out = Join-Path $dir 'decal.ndb'
    $z = [IO.Compression.ZipFile]::OpenRead($Path)
    try {
        $e = $z.Entries | Where-Object { $_.FullName.Replace('\', '/') -ieq $spec.inner } | Select-Object -First 1
        if (-not $e -or $e.Length -ne $spec.size) { return $false }
        [IO.Compression.ZipFileExtensions]::ExtractToFile($e, $out, $true)
    } finally { $z.Dispose() }
    if ((Sha256 $out) -ne $spec.sha256) { Remove-Item -LiteralPath $out -Force; return $false }
    $true
}
function Import-Blood {
    $spec = $pins.files.blood
    if (Test-BloodSource) { Note 'import blood deja present'; return $true }
    foreach ($p in @(Find-Files $spec.package)) { if (Read-BloodPackage $p.FullName) { Note "import blood lu dans $($p.FullName)"; return $true } }
    # RAR from Nexus Mods: Windows' own tar.exe reads RAR on recent Windows 11.
    $tar = if ($env:SystemRoot) { Join-Path $env:SystemRoot 'System32\tar.exe' } else { $null }
    foreach ($rar in @(Find-Files $spec.rar)) {
        if (-not $tar -or -not (Test-Path -LiteralPath $tar -PathType Leaf)) { break }
        $temp = Join-Path $modsRoot ('rar-' + [Guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $temp | Out-Null
        try {
            & $tar -xf $rar.FullName -C $temp 2>&1 | Out-Null
            foreach ($p in @(Get-ChildItem -LiteralPath $temp -Recurse -File -Filter '*.a3')) {
                if (Read-BloodPackage $p.FullName) { Note "import blood extrait de $($rar.FullName)"; return $true }
            }
        } finally { Remove-Item -LiteralPath $temp -Recurse -Force -ErrorAction SilentlyContinue }
    }
    Note "import blood introuvable ($($spec.title) : $($spec.package) ou l'archive .rar)"
    $false
}

# ------------------------------------------------------------------ stock patch_hd
function Load-Fat([string]$Fat, [string]$Dat) { $f = [Fc4Fat]::Read($Fat, $Dat); $f.HashAll(); $f }
function Test-StockEntries($fat) {
    $want = $pins.stock.entries
    $keys = @($want.PSObject.Properties.Name)
    if ($fat.Entries.Count -ne $keys.Count) { return $false }
    foreach ($e in $fat.Entries.Values) {
        $k = [Fc4Fat]::KeyText($e.Key)
        if (-not ($want.PSObject.Properties.Name -contains $k) -or $want.$k -ne $e.Sha) { return $false }
    }
    $true
}
function Applied-Record {
    if (-not (Test-Path -LiteralPath $appliedFile -PathType Leaf)) { return $null }
    (Get-Content -LiteralPath $appliedFile | Select-Object -First 1)
}
# Makes sure mods\stock holds the game's own pair; returns its folder.
function Ensure-Stock {
    $sf = Join-Path $stockDir 'patch_hd.fat'; $sd = Join-Path $stockDir 'patch_hd.dat'; $mark = Join-Path $stockDir 'stock.sha256'
    if ((Test-Path -LiteralPath $mark) -and (Test-Path -LiteralPath $sf) -and (Test-Path -LiteralPath $sd)) {
        $m = (Get-Content -LiteralPath $mark -Raw).Trim()
        if ($m -eq "$(Sha256 $sf) $(Sha256 $sd)") { return $stockDir }
        throw "Copie d'origine de patch_hd alteree dans $stockDir."
    }
    if (-not (Test-Path -LiteralPath $gameFat) -or -not (Test-Path -LiteralPath $gameDat)) { throw "patch_hd introuvable dans $data." }
    $hf = Sha256 $gameFat; $hd = Sha256 $gameDat
    $isStock = ($hf -eq $pins.stock.fat -and $hd -eq $pins.stock.dat)
    if (-not $isStock) { $isStock = Test-StockEntries (Load-Fat $gameFat $gameDat) }
    if (-not $isStock) {
        $rec = Applied-Record
        if ($rec -and $rec -match "fat=$hf dat=$hd") { throw "Le patch_hd du jeu vient d'Enhanced mais la copie d'origine manque : Ubisoft Connect > Far Cry 4 > Verifier les fichiers, puis relancer." }
        throw "Le patch_hd du jeu n'est pas celui d'origine (fat $hf). Un autre mod est installe ? Ubisoft Connect > Far Cry 4 > Verifier les fichiers, puis relancer."
    }
    $temp = "$stockDir.tmp"
    if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Recurse -Force }
    New-Item -ItemType Directory -Path $temp | Out-Null
    Copy-Item -LiteralPath $gameFat -Destination (Join-Path $temp 'patch_hd.fat')
    Copy-Item -LiteralPath $gameDat -Destination (Join-Path $temp 'patch_hd.dat')
    if ("$(Sha256 (Join-Path $temp 'patch_hd.fat')) $(Sha256 (Join-Path $temp 'patch_hd.dat'))" -ne "$hf $hd") { throw 'Copie de patch_hd alteree.' }
    Set-Content -LiteralPath (Join-Path $temp 'stock.sha256') -Value "$hf $hd" -Encoding ASCII
    if (Test-Path -LiteralPath $stockDir) { Remove-Item -LiteralPath $stockDir -Recurse -Force }
    Rename-Item -LiteralPath $temp -NewName (Split-Path -Leaf $stockDir)
    Note "stock copie d'origine gardee ($hf)"
    $stockDir
}

# Replaces the game's pair with $Fat/$Dat (same folder as the game's files, moved in place).
function Install-Pair([string]$Fat, [string]$Dat, [string]$Record) {
    if (Game-Running) { throw 'Far Cry 4 tourne encore.' }
    Move-Item -LiteralPath $Dat -Destination $gameDat -Force
    Move-Item -LiteralPath $Fat -Destination $gameFat -Force
    New-Item -ItemType Directory -Path $modsRoot -Force | Out-Null
    Set-Content -LiteralPath $appliedFile -Value "$Record fat=$(Sha256 $gameFat) dat=$(Sha256 $gameDat)" -Encoding ASCII
}

function Do-Restore {
    if (-not (Test-Path -LiteralPath (Join-Path $stockDir 'stock.sha256'))) { Note 'restore rien a faire (aucune copie d''origine, patch_hd jamais modifie)'; return }
    $stock = Ensure-Stock
    $want = (Get-Content -LiteralPath (Join-Path $stock 'stock.sha256') -Raw).Trim()
    if ((Test-Path -LiteralPath $gameFat) -and (Test-Path -LiteralPath $gameDat) -and "$(Sha256 $gameFat) $(Sha256 $gameDat)" -eq $want) {
        Set-Content -LiteralPath $appliedFile -Value 'stock' -Encoding ASCII
        Note 'restore patch_hd deja d''origine'; return
    }
    $nf = "$gameFat.fc4e-new"; $nd = "$gameDat.fc4e-new"
    Copy-Item -LiteralPath (Join-Path $stock 'patch_hd.fat') -Destination $nf -Force
    Copy-Item -LiteralPath (Join-Path $stock 'patch_hd.dat') -Destination $nd -Force
    if ("$(Sha256 $nf) $(Sha256 $nd)" -ne $want) { Remove-Item -LiteralPath $nf, $nd -Force; throw 'Copie d''origine alteree pendant la restauration.' }
    Install-Pair $nf $nd 'stock'
    Set-Content -LiteralPath $appliedFile -Value 'stock' -Encoding ASCII
    Note 'restore patch_hd d''origine remis'
}

function Do-Apply {
    $c = Read-Choice
    $text = Choice-Text $c
    if ($c.graphics -eq 0 -and $c.blood -eq 0 -and $c.weapons -eq 0) { Note "apply $text : aucun mod"; Do-Restore; return }
    $stock = Ensure-Stock
    $names = @(); $mods = @(); $missing = @()
    $ids = @(); if ($c.graphics) { $ids += 'graphics' }; if ($c.weapons -eq 1) { $ids += 'fc4e' }; if ($c.weapons -eq 2) { $ids += 'competent' }
    foreach ($id in $ids) {
        if (-not (Test-ArchiveSource $id)) { $missing += $id; continue }
        $dir = Source-Dir $id
        $f = Join-Path $dir 'patch_hd.fat'; $d = Join-Path $dir 'patch_hd.dat'
        if ((Sha256 $f) -ne $pins.archives.$id.fat.sha256 -or (Sha256 $d) -ne $pins.archives.$id.dat.sha256) { $missing += $id; continue }
        $names += $id; $mods += (Load-Fat $f $d)
    }
    $rawKeys = @(); $rawFiles = @(); $rawNames = @()
    if ($c.blood) {
        if (Test-BloodSource) { $rawKeys += [Convert]::ToUInt64($pins.files.blood.key, 16); $rawFiles += (Join-Path (Source-Dir 'blood') 'decal.ndb'); $rawNames += 'blood' }
        else { $missing += 'blood' }
    }
    $used = (@($names) + @($rawNames)) -join '+'
    if (-not $used) { Note "apply $text : sources absentes ($($missing -join ', ')), lancer fc4e_mods.ps1 -Import"; Do-Restore; return }
    $record = "mods=$used" + $(if ($missing) { " missing=$($missing -join '+')" } else { '' })
    $rec = Applied-Record
    if ($rec -and $rec.StartsWith("$record fat=") -and (Test-Path -LiteralPath $gameFat) -and $rec -eq "$record fat=$(Sha256 $gameFat) dat=$(Sha256 $gameDat)") {
        Note "apply $text : deja en place ($record)"; return
    }
    $base = Load-Fat (Join-Path $stock 'patch_hd.fat') (Join-Path $stock 'patch_hd.dat')
    $report = ''
    $chosen = [Fc4Fat]::Merge($base, [string[]]$names, [Fc4Fat[]]$mods, [UInt64[]]$rawKeys, [string[]]$rawFiles, [string[]]$rawNames, [ref]$report)
    $nf = "$gameFat.fc4e-new"; $nd = "$gameDat.fc4e-new"
    foreach ($p in $nf, $nd) { if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force } }
    try { [Fc4Fat]::Write($chosen, $base.Platform, $nf, $nd) }
    catch { foreach ($p in $nf, $nd) { if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force } }; throw }
    Install-Pair $nf $nd $record
    Note "apply $text : $record entrees=$($chosen.Count) ($report)"
}

function Do-Status {
    $c = Read-Choice
    Note "status choix $(Choice-Text $c)"
    foreach ($id in 'graphics', 'fc4e', 'competent') { Note ("status source {0} : {1}" -f $id, $(if (Test-ArchiveSource $id) { 'presente' } else { 'absente' })) }
    Note ("status source blood : {0}" -f $(if (Test-BloodSource) { 'presente' } else { 'absente' }))
    $rec = Applied-Record
    Note "status dernier passage : $(if ($rec) { $rec } else { 'aucun' })"
    if ((Test-Path -LiteralPath $gameFat) -and (Test-Path -LiteralPath $gameDat)) {
        $hf = Sha256 $gameFat; $hd = Sha256 $gameDat
        $state = if ($hf -eq $pins.stock.fat -and $hd -eq $pins.stock.dat) { "d'origine (empreinte connue)" }
                 elseif ($rec -and $rec -match "fat=$hf dat=$hd") { 'construit par Enhanced' }
                 elseif (Test-StockEntries (Load-Fat $gameFat $gameDat)) { "d'origine (contenu identique)" }
                 else { 'inconnu' }
        Note "status patch_hd du jeu : $state (fat $hf, $((Get-Item -LiteralPath $gameDat).Length) octets)"
    } else { Note "status patch_hd introuvable dans $data" }
}

try {
    New-Item -ItemType Directory -Path $sources -Force | Out-Null
    if ($Import) { $ok = @((Import-Archive 'graphics'), (Import-Archive 'fc4e'), (Import-Archive 'competent'), (Import-Blood)); Note "import termine : $(@($ok | Where-Object { $_ }).Count)/4 sources" }
    if ($Restore) { Do-Restore }
    if ($Apply) { Do-Apply }
    if ($Status -or -not ($Import -or $Apply -or $Restore)) { Do-Status }
    exit 0
} catch {
    Note "erreur : $($_.Exception.Message)"
    exit 1
}
