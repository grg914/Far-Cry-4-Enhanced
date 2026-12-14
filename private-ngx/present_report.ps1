# Read only the explicit diagnostic lines from the current launch log.
# Never pool different driver levels, native frames or output paths.
function Write-FC4PresentReport([string[]]$Lines) {
    $latency=@{}
    $pacing=@{}
    foreach ($line in $Lines) {
        if ($line -cmatch '^pacing path=(native|motor|scaled|dlaa) backend=(none|sr12|direct|bypass|pre|post) mix=(0|25|50|75|100) output=(game|dx12_sdr|dx12_hdr) applied=(-1|[012]) frames=120 fps=(\d+\.\d+) p50_ms=(\d+\.\d+) p95_ms=(\d+\.\d+) p99_ms=(\d+\.\d+) max_ms=(\d+\.\d+)$') {
            $path=$Matches[1]; $backend=$Matches[2]; $mix=$Matches[3]; $output=$Matches[4]; $level=[int]$Matches[5]
            $fps=[double]$Matches[6];$median=[double]$Matches[7];$p95=[double]$Matches[8]
            $p99=[double]$Matches[9];$peak=[double]$Matches[10]
            if ($fps -le 0 -or $median -gt $p95 -or $p95 -gt $p99 -or $p99 -gt $peak) {continue}
            $driver=@('non mesure','Off','On','Boost')[$level+1]
            $key="$path / $backend / NR $mix% / $output / Reflex $driver"
            $pacing[$key]=("Derniere serie de 120 images ({0}) : {1:N2} FPS, mediane {2:N2} ms, P95 {3:N2} ms, P99 {4:N2} ms, max {5:N2} ms" -f $key,$fps,$median,$p95,$p99,$peak)
        } elseif ($line -cmatch '\bmode=(armed|native)\b.*\bpc_latency_ms=(\d+\.\d+)\b.*\breflex_applied=([012])\b') {
            $ms=[double]$Matches[2]
            if ($ms -le 0 -or $ms -ge 1000) {continue}
            $key=$Matches[1]+' / Reflex '+@('Off','On','Boost')[[int]$Matches[3]]
            if (-not $latency.ContainsKey($key)) { $latency[$key]=@{sum=0.0;n=0} }
            $latency[$key].sum+=$ms
            $latency[$key].n++
        }
    }
    foreach ($key in ($pacing.Keys | Sort-Object)) { Write-Host $pacing[$key] }
    foreach ($key in ($latency.Keys | Sort-Object)) {
        $sample=$latency[$key]
        Write-Host ("Latence des marqueurs PC ({0}, n={1}) : {2:N1} ms" -f $key,$sample.n,($sample.sum/$sample.n))
    }
}
