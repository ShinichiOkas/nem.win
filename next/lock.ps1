# この PC の順番待ち（全役で同時に 1 つ）: ビルドもアプリを起こす試験も、名前付きミューテックス Global\nem-win-build の中で行う。
# 取った直後にコミットの残り（CommitLimit − CommittedBytes）が 3 GB 未満なら、放して待つ（利用者が同じ PC で作業する）。
#   . (Join-Path $PSScriptRoot "lock.ps1")
#   $lock = Enter-NemLock; try { ... } finally { Exit-NemLock $lock }
function Enter-NemLock([int]$MinFreeGB = 3, [int]$TimeoutSec = 1200) {
    $mutex = New-Object System.Threading.Mutex($false, "Global\nem-win-build")
    $start = Get-Date
    $said = $false
    while ($true) {
        $held = $false
        try { $held = $mutex.WaitOne([TimeSpan]::FromSeconds(30)) } catch [System.Threading.AbandonedMutexException] { $held = $true }
        if ($held) {
            $mem = Get-CimInstance -ClassName Win32_PerfRawData_PerfOS_Memory
            $free = ($mem.CommitLimit - $mem.CommittedBytes) / 1GB
            if ($free -ge $MinFreeGB) { return $mutex }
            $mutex.ReleaseMutex()
            if (-not $said) { Write-Host ("[lock] waiting: commit headroom {0:N1} GB < {1} GB" -f $free, $MinFreeGB); $said = $true }
            Start-Sleep -Seconds 10
        }
        if (((Get-Date) - $start).TotalSeconds -gt $TimeoutSec) { $mutex.Dispose(); throw "[lock] timeout (mutex Global\nem-win-build / commit headroom)" }
    }
}
function Exit-NemLock($mutex) {
    if ($mutex) { $mutex.ReleaseMutex(); $mutex.Dispose() }
}
