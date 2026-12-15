# Pass 267: synthetic end-to-end test of private-ngx/fc4e_mods.ps1 (no game
# file, no third-party mod): a tiny stock patch_hd and a mod zip with one new
# entry, one changed entry and one configuration file (XML, must be left out).
# Import, Apply, re-Apply, Status, Restore, refusals.
# Pass 273: a synthetic Golden Path file (bytes + two zip packages, zipped)
# for the lighting and water_color rows, and the archive key of a real path.
# Runs under Windows PowerShell 5.1 (the owner's) in CI, and under pwsh.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem

$root = Join-Path ([IO.Path]::GetTempPath()) ('fc4e-mods-test-' + [Guid]::NewGuid().ToString('N'))
$tool = Join-Path $root 'tool'; $game = Join-Path $root 'game'; $search = Join-Path $root 'search'; $local = Join-Path $root 'local'
foreach ($d in $tool, (Join-Path $game 'bin'), (Join-Path $game 'data_win32'), $search, $local) { New-Item -ItemType Directory -Path $d -Force | Out-Null }
$failures = 0
$originalLocalAppData = $env:LOCALAPPDATA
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
function Bytes([string]$Text) { , [Text.Encoding]::ASCII.GetBytes($Text) }  # a byte[] even for one byte
# Package zip from @{ path = bytes } (forward slashes, like the .a3 files).
function Zip-Bytes($Files) {
    $m = New-Object IO.MemoryStream
    $z = New-Object IO.Compression.ZipArchive($m, [IO.Compression.ZipArchiveMode]::Create, $true)
    foreach ($k in $Files.Keys) { $s = $z.CreateEntry($k).Open(); $s.Write($Files[$k], 0, $Files[$k].Length); $s.Dispose() }
    $z.Dispose()
    $m.ToArray()
}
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
    $repo = Split-Path -Parent $PSScriptRoot
    # The script's own FAT helper (C# between its here-string markers).
    $source = [IO.File]::ReadAllText((Join-Path $repo 'private-ngx\fc4e_mods.ps1'))
    $begin = $source.IndexOf("@'") + 2; $end = $source.IndexOf("'@", $begin)
    Add-Type -TypeDefinition $source.Substring($begin, $end - $begin)
    Check ([Fc4Fat]::KeyText([Fc4Fat]::PathKey('engine/settings/pc/defaultrenderconfig.xml')) -eq '5c8ccadf9d542a47' -and
        [Fc4Fat]::KeyText([Fc4Fat]::PathKey('ENGINE\Settings\defaultrenderconfig.xml')) -eq '9b0bae4645efeaf5') 'archive key of a game path'
    # Golden Path: the lighting file takes the place of a stock entry, water adds two.
    $lightPath = 'generated/worlds/test/test.managers.fcb'
    $lightKey = [Fc4Fat]::PathKey($lightPath)
    $stockEntries += @{ Key = $lightKey; Data = (Bytes 'stock lighting') }
    Write-Pair (Join-Path $game 'data_win32') $stockEntries
    $golden = [ordered]@{
        lighting = [ordered]@{ $lightPath = (Bytes 'E3 lighting'); 'info.xml' = (Bytes '<PackageInfo/>'); '01.jpeg' = (Bytes 'jpeg') }
        water_color = [ordered]@{ 'graphics/_materials/a.material.bin' = (Bytes 'water a'); 'graphics/_materials/b.material.bin' = (Bytes 'water b'); 'above.jpg' = (Bytes 'jpg') }
        mouse_fix = [ordered]@{ 'actionmaps/' = (Bytes ''); 'actionmaps/inputactionmapcommon.xml' = (Bytes '<Root><MouseFilter fixed="1"/></Root>'); 'info.xml' = (Bytes '<PackageInfo/>') }
        no_intro = [ordered]@{ 'empty.bik' = (Bytes 'BIKi empty video'); 'info.xml' = (Bytes '<PackageInfo/>') }
        sharp_sights = [ordered]@{ 'reticle_01.xbt' = (Bytes 'TBX sharp reticle'); 'info.xml' = (Bytes '<PackageInfo/>') }
    }
    # Pass 287: packages whose files sit under another name than their archive path.
    $entries = @{
        no_intro = @(@('empty.bik', 'ui/singleplayer/video/nvidia.bik'), @('empty.bik', 'ui/singleplayer/video/ubisoftlogo.bik'))
        sharp_sights = @(, @('reticle_01.xbt', 'graphics/_common/_textures/weapons/_shared/reticle_01.xbt'))
    }
    $gp = New-Object IO.MemoryStream
    $gp.Write((Bytes 'IMCF test header'), 0, 16)
    $goldenPins = [ordered]@{}
    foreach ($id in $golden.Keys) {
        $gp.Write((New-Object byte[] 5000), 0, 5000)
        $z = Zip-Bytes $golden[$id]
        $files = @(foreach ($k in $golden[$id].Keys) { if ($k -like 'generated/*' -or $k -like 'graphics/*' -or $k -like 'actionmaps/?*') {
            [ordered]@{ path = $k; key = [Fc4Fat]::KeyText([Fc4Fat]::PathKey($k)); size = $golden[$id][$k].Length; sha256 = (Sha $golden[$id][$k]) } } })
        if ($entries.Contains($id)) { $files = @(foreach ($pair in $entries[$id]) { $b = $golden[$id][$pair[0]]
            [ordered]@{ path = $pair[1]; entry = $pair[0]; key = [Fc4Fat]::KeyText([Fc4Fat]::PathKey($pair[1])); size = $b.Length; sha256 = (Sha $b) } }) }
        $goldenPins[$id] = [ordered]@{ title = "test $id"; package = "$id.a3"; offset = $gp.Position; size = $z.Length; sha256 = (Sha $z); files = $files }
        $gp.Write($z, 0, $z.Length)
    }
    $binBytes = $gp.ToArray()
    $goldenZip = Join-Path $search 'gp\FC4GoldenPath_test.zip'
    New-Item -ItemType Directory -Path (Split-Path -Parent $goldenZip) -Force | Out-Null
    [IO.File]::WriteAllBytes($goldenZip, (Zip-Bytes ([ordered]@{ '_FC4_GoldenPath.bin' = $binBytes; 'readme.txt' = (Bytes 'x') })))
    $stockMap = [ordered]@{}; foreach ($e in $stockEntries) { $stockMap['{0:x16}' -f $e.Key] = Sha $e.Data }
    $pins = [ordered]@{
        stock = [ordered]@{ fat = (ShaFile (Join-Path $game 'data_win32\patch_hd.fat')); dat = (ShaFile (Join-Path $game 'data_win32\patch_hd.dat')); entries = $stockMap }
        archives = [ordered]@{
            graphics = [ordered]@{ title = 'test graphics'; zip = 'Improved Graphics-115-*.zip'; inner = 'Far Cry 4/data_win32/patch_hd'
                fat = [ordered]@{ size = (Get-Item (Join-Path $modDir 'patch_hd.fat')).Length; sha256 = (ShaFile (Join-Path $modDir 'patch_hd.fat')) }
                dat = [ordered]@{ size = (Get-Item (Join-Path $modDir 'patch_hd.dat')).Length; sha256 = (ShaFile (Join-Path $modDir 'patch_hd.dat')) } }
        }
        golden = [ordered]@{ title = 'test golden'; zip = 'FC4GoldenPath*.zip'; inner = '_FC4_GoldenPath.bin'; size = $binBytes.Length; sha256 = (Sha $binBytes); packages = $goldenPins }
    }
    # Only the disposable fixture copy gets an isolated known-folder resolver.
    # Never use or delete the real user's LocalApplicationData during tests.
    $resolver = '$local = [Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData)'
    if ([regex]::Matches($source, [regex]::Escape($resolver)).Count -ne 1) { throw 'Unexpected production work-root resolver' }
    $fixtureSource = $source.Replace($resolver, '$local = $env:LOCALAPPDATA')
    [IO.File]::WriteAllText((Join-Path $tool 'fc4e_mods.ps1'), $fixtureSource)
    [IO.File]::WriteAllText((Join-Path $tool 'mod-sources.json'), ($pins | ConvertTo-Json -Depth 8))
    $shell = if ($PSVersionTable.PSEdition -eq 'Core') { 'pwsh' } else { 'powershell.exe' }
    $env:LOCALAPPDATA = $local
    $script = Join-Path $tool 'fc4e_mods.ps1'
    $bin = Join-Path $game 'bin'
    $fatPath = Join-Path $game 'data_win32\patch_hd.fat'; $datPath = Join-Path $game 'data_win32\patch_hd.dat'
    $stockHash = "$(ShaFile $fatPath) $(ShaFile $datPath)"
    function Run([string[]]$More) { $out = & $shell -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $script @More -GameBin $bin 2>&1 | Out-String; Write-Host $out; @{ Code = $LASTEXITCODE; Text = $out } }

    $r = Run @('-Import', '-SearchRoot', $search)
    Check ($r.Code -eq 0 -and $r.Text -match 'import graphics extrait' -and $r.Text -match 'import lighting extrait' -and $r.Text -match 'import mouse_fix extrait' -and $r.Text -match 'import no_intro extrait' -and $r.Text -match '6/6 sources') 'import finds the zips'
    $ini = Join-Path $local 'FarCry4Enhanced\fc4-enhanced-menu.ini'
    [IO.File]::WriteAllText($ini, "dlss_mode=1`r`nhd_textures=1`r`n")
    $r = Run @('-Apply')
    Check ($r.Code -eq 0 -and $r.Text -match 'mods=graphics entrees=4' -and $r.Text -match 'xml_ignores=1') 'apply merges stock + mod, leaves the XML out'
    $keys = Read-Keys $fatPath
    $want = @('0000000155555555', '1111111122222222', '3333333344444444', [Fc4Fat]::KeyText($lightKey)) | Sort-Object
    Check (($keys -join ',') -eq ($want -join ',')) 'merged index sorted with every file'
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
    # Pass 273: Golden Path rows. Apply imports the chosen packages itself.
    foreach ($id in 'lighting', 'water_color') { Remove-Item -LiteralPath (Join-Path $local "FarCry4Enhanced\mods\sources\$id") -Recurse -Force }
    [IO.File]::WriteAllText($ini, " hd_textures = 01 `r`nlighting = 1`r`nwater_color=1`r`nLIGHTING=0`r`n")
    $r = Run @('-Apply', '-SearchRoot', $search)
    Check ($r.Code -eq 0 -and $r.Text -match 'import lighting extrait' -and $r.Text -match 'import water_color extrait' -and
        $r.Text -match 'mods=graphics\+lighting\+water_color entrees=6' -and $r.Text -match 'lighting \+0/~1' -and $r.Text -match 'water_color \+2/~0') 'golden packages merged with the textures'
    $text = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($datPath))
    Check ($text -match 'E3 lighting' -and $text -notmatch 'stock lighting' -and $text -match 'water b' -and $text -match 'changed by the mod' -and
        $text -notmatch 'PackageInfo|jpeg') 'lighting replaces the stock file, previews left out'
    Check ((Read-Keys $fatPath) -contains [Fc4Fat]::KeyText([Fc4Fat]::PathKey('graphics\_materials\a.material.bin'))) 'water file under its archive key'
    [IO.File]::WriteAllText($ini, "hd_textures=0`r`nlighting=1`r`nwater_color=0`r`n")
    $r = Run @('-Apply')
    Check ($r.Code -eq 0 -and $r.Text -match 'mods=lighting entrees=3' -and $r.Text -notmatch 'extrait') 'lighting alone, sources kept'
    $r = Run @('-Status')
    Check ($r.Text -match 'source lighting : presente' -and $r.Text -match 'source water_color : presente' -and $r.Text -match 'source mouse_fix : presente') 'status shows the golden sources'
    # Pass 285: Mouse Fix is an XML action map: taken as is (only archive XML is left out).
    [IO.File]::WriteAllText($ini, "mouse_fix=1`r`n")
    $r = Run @('-Apply')
    Check ($r.Code -eq 0 -and $r.Text -match 'mods=mouse_fix entrees=4' -and $r.Text -match 'mouse_fix \+1/~0' -and $r.Text -match 'mouse_fix=1') 'mouse fix alone'
    $text = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($datPath))
    Check ($text -match 'MouseFilter fixed' -and $text -notmatch 'PackageInfo' -and
        (Read-Keys $fatPath) -contains [Fc4Fat]::KeyText([Fc4Fat]::PathKey('actionmaps\inputactionmapcommon.xml'))) 'action map under its archive key'
    Check ([Fc4Fat]::KeyText([Fc4Fat]::PathKey('actionmaps/inputactionmapcommon.xml')) -eq '36a67ce0d3c22326') 'real action map key'
    # Pass 287: one zip entry under two archive paths, and the sights texture.
    [IO.File]::WriteAllText($ini, "no_intro=1`r`nsharp_sights=1`r`n")
    $r = Run @('-Apply')
    Check ($r.Code -eq 0 -and $r.Text -match 'mods=no_intro\+sharp_sights' -and $r.Text -match 'no_intro \+2/~0' -and $r.Text -match 'sharp_sights \+1/~0') 'startup videos and sights'
    $keys = Read-Keys $fatPath
    Check ($keys -contains [Fc4Fat]::KeyText([Fc4Fat]::PathKey('ui\singleplayer\video\nvidia.bik')) -and $keys -contains [Fc4Fat]::KeyText([Fc4Fat]::PathKey('ui\singleplayer\video\ubisoftlogo.bik')) -and
        $keys -contains [Fc4Fat]::KeyText([Fc4Fat]::PathKey('graphics\_common\_textures\weapons\_shared\reticle_01.xbt'))) 'videos and sight under their archive keys'
    Check ([Fc4Fat]::KeyText([Fc4Fat]::PathKey('ui/singleplayer/video/nvidia.bik')) -eq 'c4710f2280612707') 'real video key'
    [IO.File]::WriteAllText($ini, "hd_textures=0`r`nlighting=1`r`nwater_color=0`r`n")
    $r = Run @('-Apply')
    Set-Content -LiteralPath (Join-Path $local "FarCry4Enhanced\mods\sources\lighting\$([Fc4Fat]::KeyText($lightKey)).bin") -Value 'E3 lightinX' -NoNewline
    $r = Run @('-Apply')
    Check ($r.Code -eq 0 -and $r.Text -match 'sources absentes \(lighting\)' -and "$(ShaFile $fatPath) $(ShaFile $datPath)" -eq $stockHash) 'altered golden source is refused'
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
    $env:LOCALAPPDATA = $originalLocalAppData
    Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failures) { Write-Host "test_fc4e_mods failed ($failures)"; exit 1 }
Write-Host 'test_fc4e_mods passed'
exit 0
