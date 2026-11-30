# この PC の順番待ち: ビルドもアプリを起こす試験も、これを取ってから走らせる。コミットの残り（CommitLimit − CommittedBytes）に応じる。
#   20 GB 以上 … 全役で同時に 4 本まで（ビルドの並列は 12）
#   20 GB 未満 … 同時に 1 本（並列 4）。3 GB 未満なら放して待つ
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
function Enter-NemLock([int]$MinFreeGB = 3, [int]$TimeoutSec = 1800) {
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
                $need = 1
                if ($free -lt 20) { $need = 4 }   # 残りが少ないときは 4 枠とも取って 1 本だけにする
                $deadline = (Get-Date).AddSeconds(60)
                while ($taken.Count -lt $need -and (Get-Date) -lt $deadline) {
                    foreach ($i in 0..3) {
                        if ($taken.Count -ge $need) { break }
                        if ($taken -contains $i) { continue }
                        if (Wait-NemMutex $slots[$i] 200) { $taken += $i }
                    }
                }
                if ($taken.Count -ge $need -and (Get-NemFreeCommitGB) -ge $MinFreeGB) {
                    $jobs = 4
                    if ($need -eq 1) { $jobs = 12 }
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
