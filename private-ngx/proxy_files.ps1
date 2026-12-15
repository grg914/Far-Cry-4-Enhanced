# Private trial only. Publish the verified DLL last, never overwrite a sibling.
function Test-FC4ProxyFile([string]$Path,[string]$Digest) {
    $item=Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
    if (-not $item -or $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { return $false }
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -eq $Digest
}
function Assert-FC4ProxyVacant([string]$Bin) {
    foreach ($name in 'd3d11.dll','fc4-direct-dlaa.env','d3d11.dll.fc4-direct-dlaa.sha256') {
        if (Test-Path -LiteralPath (Join-Path $Bin $name)) { throw "Fichier deja present : $name. Verifier ou utiliser -Uninstall." }
    }
}
function Install-FC4ProxyFiles([string]$Bin,[string]$Source,[string]$Digest,[string]$Config) {
    Assert-FC4ProxyVacant $Bin
    if ($Digest -notmatch '\A[a-fA-F0-9]{64}\z' -or -not (Test-FC4ProxyFile $Source $Digest)) { throw 'Proxy source incompatible.' }
    $dll=Join-Path $Bin 'd3d11.dll'
    $envPath=Join-Path $Bin 'fc4-direct-dlaa.env'
    $receipt=$dll+'.fc4-direct-dlaa.sha256'
    $stage=Join-Path $Bin ('.fc4-stage-'+[Guid]::NewGuid().ToString('N'))
    $null=New-Item -Path $stage -ItemType Directory
    $moved=@()
    try {
        $copy=Join-Path $stage 'proxy'
        $settings=Join-Path $stage 'env'
        $proof=Join-Path $stage 'receipt'
        [IO.File]::Copy($Source,$copy,$false)
        if (-not (Test-FC4ProxyFile $copy $Digest)) { throw 'Copie proxy alteree.' }
        [IO.File]::WriteAllText($settings,$Config,(New-Object Text.UTF8Encoding($false)))
        $configHash=(Get-FileHash -LiteralPath $settings -Algorithm SHA256).Hash
        [IO.File]::WriteAllLines($proof,[string[]]@($Digest,$configHash),[Text.Encoding]::ASCII)
        $proofHash=(Get-FileHash -LiteralPath $proof -Algorithm SHA256).Hash
        foreach ($part in @(
            @{src=$proof;dst=$receipt;hash=$proofHash},
            @{src=$settings;dst=$envPath;hash=$configHash},
            @{src=$copy;dst=$dll;hash=$Digest}
        )) {
            [IO.File]::Move($part.src,$part.dst)
            $moved+= $part
            if (-not (Test-FC4ProxyFile $part.dst $part.hash)) { throw 'Publication du proxy incomplete.' }
        }
    } catch {
        for ($i=$moved.Count-1; $i -ge 0; --$i) {
            $part=$moved[$i]
            if (Test-FC4ProxyFile $part.dst $part.hash) { Remove-Item -LiteralPath $part.dst -Force }
        }
        throw
    } finally { Remove-Item -LiteralPath $stage -Recurse -Force }
}
function Remove-FC4ProxyFiles([string]$Bin) {
    $dll=Join-Path $Bin 'd3d11.dll'
    $envPath=Join-Path $Bin 'fc4-direct-dlaa.env'
    $receipt=$dll+'.fc4-direct-dlaa.sha256'
    $item=Get-Item -LiteralPath $receipt -Force -ErrorAction SilentlyContinue
    if (-not $item) { return -not ((Test-Path -LiteralPath $dll) -or (Test-Path -LiteralPath $envPath)) }
    if ($item.PSIsContainer -or $item.Length -gt 140 -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { return $false }
    $hashes=@([IO.File]::ReadAllLines($receipt))
    if ($hashes.Count -notin @(1,2)) {return $false}
    foreach ($hash in $hashes) {if ($hash -notmatch '\A[a-fA-F0-9]{64}\z') {return $false}}
    if (Test-Path -LiteralPath $dll) {
        if (-not (Test-FC4ProxyFile $dll $hashes[0])) { return $false }
        Remove-Item -LiteralPath $dll -Force
    }
    if (Test-Path -LiteralPath $envPath) {
        # A legacy receipt authenticates only the DLL.
        if ($hashes.Count -lt 2 -or -not (Test-FC4ProxyFile $envPath $hashes[1])) { return $false }
        Remove-Item -LiteralPath $envPath -Force
    }
    Remove-Item -LiteralPath $receipt -Force
    return $true
}
