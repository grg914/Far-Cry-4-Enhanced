# Owner-operated read-only corpus preparation. No game installation or launch.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$GameRoot,
    [Parameter(Mandatory=$true)][string]$MinHookRoot,
    [string]$Previous,
    [string]$Blockers,
    [ValidateSet(128,256,512)][int]$MaxEntryMiB=128
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
if ($env:OS -ne 'Windows_NT' -or -not [Environment]::Is64BitProcess) { throw 'Native Windows x64 required.' }
Get-Command git,cmake,python -ErrorAction Stop | Out-Null
function Invoke-Checked([string]$Exe,[string[]]$Arguments) {
    & $Exe @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Exe failed ($LASTEXITCODE)." }
}
function Git-Text([string]$Dir,[string[]]$Arguments) {
    $value = & git -C $Dir @Arguments
    if ($LASTEXITCODE -ne 0) { throw "Git failed in $Dir." }
    return ($value -join "`n").Trim()
}
$repo=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$game=(Resolve-Path -LiteralPath $GameRoot).Path
$min=(Resolve-Path -LiteralPath $MinHookRoot).Path
$commit=Git-Text $repo @('rev-parse','HEAD')
if ($commit -notmatch '^[0-9a-f]{40}$' -or (Git-Text $repo @('status','--porcelain','--untracked-files=no'))) { throw 'Use a clean tracked checkout.' }
if ((Git-Text $min @('rev-parse','HEAD')) -ne 'c3fcafdc10146beb5919319d0683e44e3c30d537' -or
    (Git-Text $min @('status','--porcelain','--untracked-files=all'))) { throw 'Expected clean pinned MinHook checkout.' }
$work=Join-Path $env:LOCALAPPDATA ('FC4Corpus\'+$commit.Substring(0,12)+'-'+[Guid]::NewGuid().ToString('N'))
# Reject output beneath either input tree before creating the directory.
foreach ($root in @($repo,$game)) {
    if ($work.StartsWith($root.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)) { throw 'Output must be outside game and repository.' }
}
New-Item -ItemType Directory -Path $work | Out-Null
$build=Join-Path $work 'build'
Invoke-Checked cmake @('-S',(Join-Path $repo 'native-runtime'),'-B',$build,'-A','x64',"-DMINHOOK_SOURCE_DIR=$min")
Invoke-Checked cmake @('--build',$build,'--config','Release','--target','offline_shader_corpus','--parallel','4')
$analyzer=Join-Path $build 'Release\offline_shader_corpus.exe'
if ((Git-Text $repo @('rev-parse','HEAD')) -ne $commit -or (Git-Text $repo @('status','--porcelain','--untracked-files=no'))) { throw 'Source changed during build.' }
$full=Join-Path $work 'FC4-Corpus.json'
$summary=Join-Path $work 'FC4-Corpus-Summary.json'
$scanArgs=@((Join-Path $PSScriptRoot 'shader_corpus_audit.py'),'--game',$game,'--analyzer',$analyzer,'--output',$full,'--summary',$summary,'--max-entry-mib',"$MaxEntryMiB")
if ($Previous) { $scanArgs+=@('--previous',(Resolve-Path -LiteralPath $Previous).Path) }
if ($Blockers) { $scanArgs+=@('--blockers',(Resolve-Path -LiteralPath $Blockers).Path) }
& python @scanArgs
$code=$LASTEXITCODE
Write-Host "Private corpus workspace: $work"
if (Test-Path -LiteralPath $summary -PathType Leaf) { Write-Host "Return compact summary first: $summary" }
if ($code -ne 0) { throw "Corpus scan incomplete or failed ($code); preserve reports for triage, do not treat as complete." }
