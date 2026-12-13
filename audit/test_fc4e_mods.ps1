# Pass 267: synthetic end-to-end test of private-ngx/fc4e_mods.ps1 (no game
# file, no third-party mod): a tiny stock patch_hd and a mod zip with one new
# entry, one changed entry and one configuration file (XML, must be left out).
# Import, Apply, re-Apply, Status, Restore, refusals.
# Runs under Windows PowerShell 5.1 (the owner's) in CI, and under pwsh.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$root = Join-Path ([IO.Path]::GetTempPath()) ('fc4e-mods-test-' + [Guid]::NewGuid().ToString('N'))
$tool = Join-Path $root 'tool'; $game = Join-Path $root 'game'; $search = Join-Path $root 'search'; $local = Join-Path $root 'local'
foreach ($d in $tool, (Join-Path $game 'bin'), (Join-Path $game 'data_win32'), $search, $local) { New-Item -ItemType Directory -Path $d -Force | Out-Null }
$failures = 0
function Check([bool]$Ok, [string]$What) { if (-not $Ok) { Write-Host "FAIL $What"; $script:failures++ } else { Write-Host "ok   $What" } }
function Sha([byte[]]$Data) { $s = [Security.Cryptography.SHA256]::Create(); try { -join ($s.ComputeHash($Data) | ForEach-Object { $_.ToString('x2') }) } finally { $s.Dispose() } }
function ShaFile([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() }

# entries: ordered list of @{ Key = [uint64]; Data = [byte[]] } -> FAT2 v9 pair
function Write-Pair([string]$Dir, $Entries) {
    New-Item -ItemType Directory -Path $Dir -Force | Out-Null
    $dat = New-Object IO.MemoryStream; $fat = New-Object IO.MemoryStream; $w = New-Object IO.BinaryWriter($fat)
    $w.Write([uint32]0x46415432); $w.Write([uint32]9); $w.Write([uint32]769); $w.Write([uint32]0); $w.Write([uint32]0); $w.Write([uint32]$Entries.Count)
    foreach ($e in ($Entries | Sort-Object { $_.Key })) {
        $pos = $dat.Position
        $dat.Write($e.Data, 0, $e.Data.Length)
        $pad = (16 - ($dat.Position % 16)) % 16; if ($pad) { $dat.Write((New-Object byte[] $pad), 0, $pad) }
        $w.Write([uint32]($e.Key -shr 32)); $w.Write([uint32]($e.Key -band [uint64]4294967295)); $w.Write([uint32]0)
        $w.Write([uint32]($pos -shr 2)); $w.Write([uint32]$e.Data.Length)
    }
    $w.Write([uint64]0)
    [IO.File]::WriteAllBytes((Join-Path $Dir 'patch_hd.fat'), $fat.ToArray())
    [IO.File]::WriteAllBytes((Join-Path $Dir 'patch_hd.dat'), $dat.ToArray())
}
function Bytes([string]$Text) { [Text.Encoding]::ASCII.GetBytes($Text) }
function Read-Keys([string]$Fat) {
    $b = [IO.File]::ReadAllBytes($Fat); $n = [BitConverter]::ToUInt32($b, 20)
    @(for ($i = 0; $i -lt $n; $i++) { '{0:x8}{1:x8}' -f [BitConverter]::ToUInt32($b, 24 + 20 * $i), [BitConverter]::ToUInt32($b, 28 + 20 * $i) })
}

try {
    $stockEntries = @(@{ Key = [uint64]'0x1111111122222222'; Data = (Bytes 'stock one') }, @{ Key = [uint64]'0x3333333344444444'; Data = (Bytes 'stock two, longer than sixteen bytes') })
    Write-Pair (Join-Path $game 'data_win32') $stockEntries
    $modEntries = @($stockEntries[0], @{ Key = [uint64]'0x3333333344444444'; Data = (Bytes 'changed by the mod') }, @{ Key = [uint64]'0x0000000155555555'; Data = (Bytes 'new file') },
        @{ Key = [uint64]'0x0000000266666666'; Data = (Bytes '<Profile Quality="high"><RenderQuality Hdr="1"/></Profile>') })
    $modDir = Join-Path $root 'modsrc\Far Cry 4\data_win32'
    Write-Pair $modDir $modEntries
    $zip = Join-Path $search 'sub\Improved Graphics-115-test.zip'
    New-Item -ItemType Directory -Path (Split-Path -Parent $zip) -Force | Out-Null
    [IO.Compression.ZipFile]::CreateFromDirectory((Join-Path $root 'modsrc'), $zip)
    $stockMap = [ordered]@{}; foreach ($e in $stockEntries) { $stockMap['{0:x16}' -f $e.Key] = Sha $e.Data }
    $pins = [ordered]@{
        stock = [ordered]@{ fat = (ShaFile (Join-Path $game 'data_win32\patch_hd.fat')); dat = (ShaFile (Join-Path $game 'data_win32\patch_hd.dat')); entries = $stockMap }
        archives = [ordered]@{
            graphics = [ordered]@{ title = 'test graphics'; zip = 'Improved Graphics-115-*.zip'; inner = 'Far Cry 4/data_win32/patch_hd'
                fat = [ordered]@{ size = (Get-Item (Join-Path $modDir 'patch_hd.fat')).Length; sha256 = (ShaFile (Join-Path $modDir 'patch_hd.fat')) }
                dat = [ordered]@{ size = (Get-Item (Join-Path $modDir 'patch_hd.dat')).Length; sha256 = (ShaFile (Join-Path $modDir 'patch_hd.dat')) } }
        }
    }
    $repo = Split-Path -Parent $PSScriptRoot
    Copy-Item -LiteralPath (Join-Path $repo 'private-ngx\fc4e_mods.ps1') -Destination $tool
    [IO.File]::WriteAllText((Join-Path $tool 'mod-sources.json'), ($pins | ConvertTo-Json -Depth 6))
    $shell = if ($PSVersionTable.PSEdition -eq 'Core') { 'pwsh' } else { 'powershell.exe' }
    $env:LOCALAPPDATA = $local
    $script = Join-Path $tool 'fc4e_mods.ps1'
    $bin = Join-Path $game 'bin'
    $fatPath = Join-Path $game 'data_win32\patch_hd.fat'; $datPath = Join-Path $game 'data_win32\patch_hd.dat'
    $stockHash = "$(ShaFile $fatPath) $(ShaFile $datPath)"
    function Run([string[]]$More) { $out = & $shell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $script @More -GameBin $bin 2>&1 | Out-String; Write-Host $out; @{ Code = $LASTEXITCODE; Text = $out } }

    $r = Run @('-Import', '-SearchRoot', $search)
    Check ($r.Code -eq 0 -and $r.Text -match 'import graphics extrait' -and $r.Text -match '1/1 source') 'import finds the zip'
    $ini = Join-Path $local 'FarCry4Enhanced\fc4-enhanced-menu.ini'
    [IO.File]::WriteAllText($ini, "dlss_mode=1`r`nhd_textures=1`r`n")
    $r = Run @('-Apply')
    Check ($r.Code -eq 0 -and $r.Text -match 'mods=graphics entrees=3' -and $r.Text -match 'xml_ignores=1') 'apply merges stock + mod, leaves the XML out'
    $keys = Read-Keys $fatPath
    Check (($keys -join ',') -eq '0000000155555555,1111111122222222,3333333344444444') 'merged index sorted with every file'
    $dat = [IO.File]::ReadAllBytes($datPath)
    Check ([Text.Encoding]::ASCII.GetString($dat) -match 'changed by the mod' -and [Text.Encoding]::ASCII.GetString($dat) -notmatch 'stock two' -and [Text.Encoding]::ASCII.GetString($dat) -notmatch 'Profile') 'changed entry comes from the mod, no XML'
    Check (Test-Path (Join-Path $local 'FarCry4Enhanced\mods\stock\stock.sha256')) 'stock pair kept'
    $r = Run @('-Apply')
    Check ($r.Code -eq 0 -and $r.Text -match 'deja en place') 'second apply does nothing'
    $r = Run @('-Status')
    Check ($r.Text -match 'construit par Enhanced') 'status recognises the merged pair'
    $r = Run @('-Restore')
    Check ($r.Code -eq 0 -and "$(ShaFile $fatPath) $(ShaFile $datPath)" -eq $stockHash) 'restore puts the stock pair back'
    [IO.File]::WriteAllText($ini, "hd_textures=0`r`n")
    $r = Run @('-Apply')
    Check ($r.Code -eq 0 -and $r.Text -match 'desactive' -and "$(ShaFile $fatPath) $(ShaFile $datPath)" -eq $stockHash) 'row off keeps the stock pair'
    Remove-Item -LiteralPath (Join-Path $local 'FarCry4Enhanced\mods\sources') -Recurse -Force
    [IO.File]::WriteAllText($ini, "hd_textures=1`r`n")
    $r = Run @('-Apply')
    Check ($r.Code -eq 0 -and $r.Text -match 'sources absentes \(graphics\)' -and "$(ShaFile $fatPath) $(ShaFile $datPath)" -eq $stockHash) 'missing source keeps the stock pair'
    Remove-Item -LiteralPath (Join-Path $local 'FarCry4Enhanced\mods\stock') -Recurse -Force
    [IO.File]::WriteAllBytes($datPath, (Bytes 'not a stock archive at all'))
    $r = Run @('-Import', '-SearchRoot', $search)
    $r = Run @('-Apply')
    Check ($r.Code -eq 1 -and $r.Text -match "n'est pas celui d'origine|FAT non pris en charge|Entree FAT invalide") 'unknown patch_hd is refused'
} finally {
    Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failures) { Write-Host "test_fc4e_mods failed ($failures)"; exit 1 }
Write-Host 'test_fc4e_mods passed'
exit 0
