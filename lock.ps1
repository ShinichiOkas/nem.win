# この PC の順番待ち: ビルドもアプリを起こす試験も、これを取ってから走らせる。コミットの残り（CommitLimit − CommittedBytes）に応じる。
#   空き 9 GB 以上 … 同時に 3〜4 本（並列 12）。7〜9 GB … 2 本（並列 8）。7 GB 未満 … 1 本（並列 4）
#   1.2〜3 GB … 1 本（並列 1）。1.2 GB 未満なら放して待つ（Windows はページファイルを自動で広げる）
# 残りは変わるので、取るたびに測る。枠は名前付きミューテックス 4 つ（セマフォと違い、持ち主が落ちても返る）。
# 枠を取るのは入口の Global\nem-win-build を持つ 1 人だけ（4 つ要る人どうしで取り合って止まらない）。
#   . (Join-Path $PSScriptRoot "lock.ps1")
#   $lock = Enter-NemLock; try { ... $lock.Jobs ... } finally { Exit-NemLock $lock }
function Get-NemFreeCommitGB {
    $mem = Get-CimInstance -ClassName Win32_PerfRawData_PerfOS_Memory
    return ($mem.CommitLimit - $mem.CommittedBytes) / 1GB
}
function Wait-NemMutex($mutex, [int]$ms) {
    try { return $mutex.WaitOne($ms) } catch [System.Threading.AbandonedMutexException] { return $true }
}
function Enter-NemLock([double]$MinFreeGB = 1.2, [int]$TimeoutSec = 1800) {
    $start = Get-Date
    $said = $false
    $gate = New-Object System.Threading.Mutex($false, "Global\nem-win-build")
    $slots = @(1..4 | ForEach-Object { New-Object System.Threading.Mutex($false, "Global\nem-win-build-slot-$_") })
    while ($true) {
        if (((Get-Date) - $start).TotalSeconds -gt $TimeoutSec) { throw "[lock] timeout (Global\nem-win-build / commit headroom)" }
        if (-not (Wait-NemMutex $gate 30000)) { continue }
        $taken = @()
        try {
            $free = Get-NemFreeCommitGB
            if ($free -ge $MinFreeGB) {
                $allowed = [Math]::Max(1, [Math]::Min(4, [int][Math]::Floor(($free - 3) / 2)))   # 2 GB につき 1 本
                $need = 1
                if ($allowed -eq 2) { $need = 2 } elseif ($allowed -eq 1) { $need = 4 }
                $deadline = (Get-Date).AddSeconds(60)
                while ($taken.Count -lt $need -and (Get-Date) -lt $deadline) {
                    foreach ($i in 0..3) {
                        if ($taken.Count -ge $need) { break }
                        if ($taken -contains $i) { continue }
                        if (Wait-NemMutex $slots[$i] 200) { $taken += $i }
                    }
                }
                if ($taken.Count -ge $need -and (Get-NemFreeCommitGB) -ge $MinFreeGB) {
                    $jobs = 12
                    if ($need -eq 2) { $jobs = 8 } elseif ($need -eq 4) { $jobs = 4 }
                    if ($free -lt 3) { $jobs = 1 }   # 残りがわずかでも、軽い並列で進める
                    return [pscustomobject]@{ Slots = @($taken | ForEach-Object { $slots[$_] }); Jobs = $jobs; FreeGB = $free }
                }
                foreach ($i in $taken) { $slots[$i].ReleaseMutex() }
            } elseif (-not $said) {
                Write-Host ("[lock] waiting: commit headroom {0:N1} GB < {1} GB" -f $free, $MinFreeGB)
                $said = $true
            }
        } finally {
            $gate.ReleaseMutex()
        }
        Start-Sleep -Seconds 5
    }
}
function Exit-NemLock($lock) {
    if ($lock) { foreach ($s in $lock.Slots) { $s.ReleaseMutex() } }
}
