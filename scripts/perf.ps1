# 速度の計測器（docs/performance.md）。場面は scripts/perf-scenarios.ps1 に定義する（足すのはそのファイルだけ）。
#   使い方:
#     powershell -NoProfile -ExecutionPolicy Bypass -File scripts\perf.ps1                      # 全部の場面
#     ... -File scripts\perf.ps1 -Select P2,P4.txt            # 名前の先頭が合う場面だけ
#     ... -File scripts\perf.ps1 -Select P2 -Compare out\perf\<前の回>\result.json   # 前と後の比較も出す
#     ... -File scripts\perf.ps1 -Diff <前の result.json> -With <後の result.json>   # 測らずに 2 つの結果を比べる
#     ... -File scripts\perf.ps1 -UpdateSummary               # docs/perf/summary.json と docs/performance.md の表を更新する
#     ... -File scripts\perf.ps1 -List                        # 場面の一覧
#   -Exe を省くとこの checkout の build\nem.exe（Release）を測る。Windows PowerShell 5.1 で動かす。
#   隔離（NEM_HOME・USERPROFILE・LOCALAPPDATA・NEM_NO_SHELL_REGISTER・NEM_NO_CLIPBOARD）は呼ぶ人の環境に依らず自分で行う。
#   打鍵は自分が起こした nem の窓へ PostMessage で送る（実入力は注入しない）。nem は同時に 1 つだけで、必ず終わらせる。
param(
    [string]$Exe = "",
    [string[]]$Select = @(),
    [string]$Label = "",
    [string]$OutDir = "",
    [string]$Compare = "",
    [string]$Diff = "",
    [string]$With = "",
    [switch]$UpdateSummary,
    [switch]$List,
    [switch]$Quick,                 # 繰り返しを減らす（道具の確かめ用。表には使わない）
    [double]$BusyThreshold = 12,    # 計測の前後の CPU の使用率（%）がこれより高い回は採らない
    [int]$Retries = 2
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
. (Join-Path $PSScriptRoot "perf-lib.ps1")
. (Join-Path $PSScriptRoot "perf-report.ps1")
. (Join-Path $PSScriptRoot "perf-scenarios.ps1")

# powershell -File は "P2,P4" を 1 つの文字列で渡すので分ける
$Select = @($Select | ForEach-Object { $_ -split ',' } | Where-Object { $_ })

if ($Diff) {
    if (-not $With) { throw "-Diff には -With <後の result.json> が要る" }
    $rows = Compare-Results (Read-ResultFile (Resolve-Path -LiteralPath $Diff).Path) (Read-ResultFile (Resolve-Path -LiteralPath $With).Path)
    Write-Output (Format-CompareTable $rows)
    exit 0
}

$scenarios = @(Get-PerfScenarios -Quick:$Quick)
if ($Select.Count -gt 0) {
    $scenarios = @($scenarios | Where-Object { $id = $_.Id; @($Select | Where-Object { $id -eq $_ -or $id.StartsWith("$_.") }).Count -gt 0 })
}
if ($List) { $scenarios | ForEach-Object { "{0,-28} {1}" -f $_.Id, $_.Title }; exit 0 }
if ($scenarios.Count -eq 0) { throw "合う場面が無い: $($Select -join ',')" }

if (-not $Exe) {
    # 出力の場所はビルドの道具で変わる（Ninja: build\、Visual Studio: build\Release\。build.ps1 の Find-Exe と同じ）
    $Exe = Join-Path $root "build\Release\nem.exe"
    if (-not (Test-Path -LiteralPath $Exe)) { $Exe = Join-Path $root "build\nem.exe" }
}
if (-not (Test-Path -LiteralPath $Exe)) { throw "nem.exe が無い: $Exe（先にビルドする）" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path

$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
if (-not $OutDir) {
    $name = $stamp
    if ($Label) { $name = "$stamp-$Label" }
    $OutDir = Join-Path $root "out\perf\$name"
}
$OutDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutDir)
New-Item -ItemType Directory -Force -Path (Join-Path $OutDir "logs") | Out-Null

# ---- 測定の条件 ----
function Get-RunConditions {
    $cpu = @(Get-CimInstance Win32_Processor)[0]
    $os = Get-CimInstance Win32_OperatingSystem
    $video = @(Get-CimInstance Win32_VideoController | Where-Object { $_.CurrentHorizontalResolution })
    $buildType = ""
    $cache = Join-Path (Split-Path -Parent $Exe) "CMakeCache.txt"
    if (-not (Test-Path -LiteralPath $cache)) { $cache = Join-Path (Split-Path -Parent (Split-Path -Parent $Exe)) "CMakeCache.txt" }
    if (Test-Path -LiteralPath $cache) {
        $m = [regex]::Match([System.IO.File]::ReadAllText($cache), 'CMAKE_BUILD_TYPE:\w+=(\w*)')
        if ($m.Success) { $buildType = $m.Groups[1].Value }
        if (-not $buildType -and (Split-Path -Leaf (Split-Path -Parent $Exe)) -eq "Release") { $buildType = "Release" }
    }
    $commit = (& git -C $root rev-parse --short HEAD)
    $dirty = @(& git -C $root status --porcelain --untracked-files=no -- src CMakeLists.txt).Count -gt 0
    $webviewVersion = ""
    $key = "HKLM:\SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}"
    if (Test-Path $key) { $webviewVersion = (Get-ItemProperty $key).pv }
    return [ordered]@{
        date = (Get-Date -Format "yyyy-MM-dd HH:mm")
        commit = $commit; sourceDirty = $dirty; buildType = $buildType; exeBytes = (Get-Item -LiteralPath $Exe).Length
        os = "$($os.Caption) $($os.Version)"; cpu = $cpu.Name.Trim(); logicalProcessors = [int]$cpu.NumberOfLogicalProcessors
        memoryGB = [Math]::Round($os.TotalVisibleMemorySize / 1MB, 1)
        display = (@($video | ForEach-Object { "$($_.Name) $($_.CurrentHorizontalResolution)x$($_.CurrentVerticalResolution) $($_.CurrentRefreshRate)Hz" }) -join "; ")
        powerPlan = ((& powercfg /getactivescheme) -replace '^.*\((.*)\).*$', '$1')
        webView2Runtime = $webviewVersion
        otherNem = @(Get-Process -Name nem -ErrorAction SilentlyContinue).Count
        otherWebView2Processes = @(Get-Process -Name msedgewebview2 -ErrorAction SilentlyContinue).Count
    }
}

# ---- 場面の実行 ----

# 記録の打鍵の番号 → 手順の名前 を使って、手順ごとの指標にまとめる
function Add-KeyMetrics($set, $info, $log, $labels) {
    $frequency = [double]$log.start.qpcFrequency
    $bySteps = [ordered]@{}
    foreach ($sample in $log.samples) {
        if ($sample.keys -lt 1) { continue }
        if ($sample.keys -gt 1) { $info.mergedSamples++ }
        $index = [int]$sample.closed
        if (-not $labels.ContainsKey($index)) { continue }
        $label = $labels[$index]
        if (-not $bySteps.Contains($label.step)) { $bySteps[$label.step] = New-Object System.Collections.Generic.List[object] }
        $bySteps[$label.step].Add(@{ sample = $sample; postQpc = $label.postQpc })
    }
    foreach ($step in $bySteps.Keys) {
        $items = $bySteps[$step]
        $spanNames = @{}
        foreach ($item in $items) { foreach ($p in $item.sample.spans.PSObject.Properties) { $spanNames[$p.Name] = $true } }
        foreach ($item in $items) {
            $s = $item.sample
            $drawn = $s.painted -and -not $s.occluded
            if ($s.occluded) { $info.occludedSamples++ } elseif ($s.painted) { $info.visibleSamples++ }
            if (-not $s.painted) { $info.unpaintedSamples++ }
            # 打鍵の処理の途中に割り込んだ描画は、隠れた状態ではその描画の時間（EndDraw の待ちを含む）を処理の時間から引く
            $nested = 0.0
            if ($s.occluded -and $s.PSObject.Properties["nestedDrawMs"]) { $nested = [double]$s.nestedDrawMs }
            Add-Metric $set "$step/handle" ($s.handleMs - $nested)
            if ($s.PSObject.Properties["toDrawMs"]) { Add-Metric $set "$step/toDraw" ($s.toDrawMs - $nested) }
            if ($s.paints -gt 1) { $info.nestedPaintSamples++; Add-Metric $set "$step/paintsPerKey" $s.paints "count" }
            if ($drawn) {
                Add-Metric $set "$step/total" $s.totalMs
                Add-Metric $set "$step/paint" $s.paintMs
                Add-Metric $set "$step/postToDrawn" (($s.endQpc - $item.postQpc) * 1000.0 / $frequency)
            }
            foreach ($name in $spanNames.Keys) {
                # 隠れている窓の描画の区間は描画の時間として扱わない
                if ($name.StartsWith("draw.") -and -not $drawn) { continue }
                $property = $s.spans.PSObject.Properties[$name]
                $value = 0.0
                if ($property) { $value = [double]$property.Value[0] }
                Add-Metric $set "$step/span:$name" $value
                if ($property -and $name -like "buffer.*") { Add-Metric $set "$step/calls:$name" ([double]$property.Value[1]) "calls" }
            }
        }
    }
}

function Invoke-KeysScenario($scenario, $isolation, $set, $info, $logPath) {
    $filesDir = Join-Path $isolation.root "f"
    $file = $null
    if ($scenario.File) { $file = New-PerfFile $filesDir $scenario.File }
    $labels = @{}
    $session = Start-NemSession $Exe $file $logPath $scenario.Env $filesDir
    $clock = [System.Diagnostics.Stopwatch]::StartNew()
    try {
        [System.Threading.Thread]::Sleep(700)   # 起動の後の描画と後片付けを済ませる
        Send-PerfMessage $session 4 | Out-Null  # 画面・格子・隠れの記録
        Connect-NemInput $session
        foreach ($step in $scenario.Steps) {
            if ($session.process.HasExited) { $info.aborted = "nem が終了した（手順 $($step.Name) の前）"; break }
            if ($clock.Elapsed.TotalSeconds -gt 150) { $info.skippedSteps += $step.Name; continue }
            switch ($step.Action) {
                "memory" {
                    [System.Threading.Thread]::Sleep(2000)
                    $views = @(Get-OwnWebViewProcesses $isolation.root | ForEach-Object { [int]$_.ProcessId })
                    $nem = Get-ProcessMemory @([int]$session.process.Id)
                    $web = Get-ProcessMemory $views
                    foreach ($k in "privateWorkingSet", "commit", "workingSet") {
                        Add-Metric $set "$($step.Name)/nem.$k" $nem[$k] "MB"
                        Add-Metric $set "$($step.Name)/webview2.$k" $web[$k] "MB"
                        Add-Metric $set "$($step.Name)/total.$k" ($nem[$k] + $web[$k]) "MB"
                    }
                    Add-Metric $set "$($step.Name)/webview2.processes" $web.count "count"
                    continue
                }
                "idle" {
                    Disconnect-NemInput $session
                    [System.Threading.Thread]::Sleep(5000)
                    Send-PerfMessage $session 2 | Out-Null   # 数をここで 0 に戻す
                    $views = @(Get-OwnWebViewProcesses $isolation.root | ForEach-Object { [int]$_.ProcessId })
                    $n0 = Get-CpuSnapshot @([int]$session.process.Id); $w0 = Get-CpuSnapshot $views
                    $wall = [System.Diagnostics.Stopwatch]::StartNew()
                    Start-Sleep -Seconds $step.Seconds
                    $seconds = $wall.Elapsed.TotalSeconds
                    $n1 = Get-CpuSnapshot @([int]$session.process.Id); $w1 = Get-CpuSnapshot $views
                    Add-Metric $set "$($step.Name)/nem.cpuMsPer10s" (($n1.cpuMs - $n0.cpuMs) * 10 / $seconds)
                    Add-Metric $set "$($step.Name)/webview2.cpuMsPer10s" (($w1.cpuMs - $w0.cpuMs) * 10 / $seconds)
                    Add-Metric $set "$($step.Name)/nem.megaCyclesPer10s" (($n1.megaCycles - $n0.megaCycles) * 10 / $seconds) "Mcycles"
                    Add-Metric $set "$($step.Name)/webview2.megaCyclesPer10s" (($w1.megaCycles - $w0.megaCycles) * 10 / $seconds) "Mcycles"
                    Send-PerfMessage $session 2 | Out-Null
                    $last = @((Read-NemLog $logPath).counts)
                    if ($last.Count -gt 0) {
                        foreach ($p in $last[$last.Count - 1].counts.PSObject.Properties) { Add-Metric $set "$($step.Name)/count:$($p.Name)" ([double]$p.Value) "count" }
                    }
                    Connect-NemInput $session
                    continue
                }
                "jsbench" {
                    Send-PerfMessage $session 3 $step.Count 60000 | Out-Null
                    Send-PerfMessage $session 2 | Out-Null
                    foreach ($bench in (Read-NemLog $logPath).benches) {
                        foreach ($v in $bench.samplesMs) { Add-Metric $set "$($step.Name)/$($bench.name)" ([double]$v) }
                    }
                    continue
                }
                "sleep" { Start-Sleep -Milliseconds $step.Milliseconds; continue }
                default {
                    $repeat = 1
                    if ($step.Repeat) { $repeat = [int]$step.Repeat }
                    $budget = 15
                    if ($step.MaxSeconds) { $budget = [int]$step.MaxSeconds }
                    $timeout = 60
                    if ($step.Timeout) { $timeout = [int]$step.Timeout }
                    $measure = $true
                    if ($step.ContainsKey("Measure")) { $measure = [bool]$step.Measure }
                    $stepClock = [System.Diagnostics.Stopwatch]::StartNew()
                    $failed = $false
                    for ($i = 0; $i -lt $repeat -and -not $failed; $i++) {
                        if ($i -gt 0 -and $stepClock.Elapsed.TotalSeconds -gt $budget) { break }
                        $phases = @(@{ keys = $step.Before; measured = $false }, @{ keys = $step.Keys; measured = $measure }, @{ keys = $step.After; measured = $false })
                        foreach ($phase in $phases) {
                            if ($failed -or -not $phase.keys) { continue }
                            foreach ($key in (Expand-Keys $phase.keys)) {
                                $sent = Send-NemKey $session $key $timeout
                                if ($phase.measured) { $labels[$sent.index] = @{ step = $step.Name; postQpc = $sent.postQpc } }
                                if (-not $sent.ok) {
                                    Add-Metric $set "$($step.Name)/timeoutAfter" $sent.ms
                                    $info.aborted = "手順 $($step.Name) の打鍵 $key が $([int]($sent.ms / 1000)) 秒で終わらない"
                                    $failed = $true
                                    break
                                }
                            }
                        }
                    }
                    if ($failed) { break }
                }
            }
            if ($info.aborted) { break }
        }
        if ($session.contaminated) { $info.contaminated = $true }
    } finally {
        Stop-NemSession $session $isolation.root
    }
    $log = Read-NemLog $logPath
    if ($log.env) {
        $info.window = "$($log.env.cols)x$($log.env.rows) cells, $($log.env.clientWidth)x$($log.env.clientHeight)px, dpi $($log.env.dpi), monitor $($log.env.monitorWidth)x$($log.env.monitorHeight) $($log.env.monitorHz)Hz"
        $info.occludedAtStart = [bool]$log.env.occluded
    }
    foreach ($c in $log.counts) { if ($c.counts.PSObject.Properties["key.nested"]) { $info.nestedKeys += [int]$c.counts.PSObject.Properties["key.nested"].Value } }
    Add-KeyMetrics $set $info $log $labels
}

# nem.exe と同梱の JS を新しい場所へ写す（新しい exe として起こすため）
function New-ExeCopy([string]$tempRoot) {
    $copy = Join-Path $tempRoot ("x" + [System.Guid]::NewGuid().ToString("N").Substring(0, 6))
    New-Item -ItemType Directory -Force -Path (Join-Path $copy "nem-resources\modes") | Out-Null
    Copy-Item -LiteralPath $Exe -Destination (Join-Path $copy "nem.exe")
    Copy-Item -Path (Join-Path $root "external\nem.mac\Resources\modes\*.js") -Destination (Join-Path $copy "nem-resources\modes")
    return (Join-Path $copy "nem.exe")
}

# 起動の場面: 起こす → 起動を終えた後の最初の描画まで → 終える、を繰り返す。
#   Firsts 回の first = 新しい写しの nem.exe と、空の WebView2 の利用者データ（OS を起こした直後の冷えた状態そのものではない）。
#   続く Runs 回の again = 直前の写しと利用者データでの 2 回目以降。Warmup は again の前の捨てる 1 回。
function Invoke-LaunchScenario($scenario, $isolation, $set, $info, $logPath) {
    $filesDir = Join-Path $isolation.root "f"
    $file = $null
    if ($scenario.File) { $file = New-PerfFile $filesDir $scenario.File }
    $launchExe = $Exe
    $firsts = 0
    if ($scenario.Firsts) { $firsts = [int]$scenario.Firsts }
    $variants = @()
    for ($i = 0; $i -lt $firsts; $i++) { $variants += "first" }
    if ($scenario.Warmup) { $variants += "warmup" }
    for ($i = 0; $i -lt $scenario.Runs; $i++) { $variants += "again" }
    $clock = [System.Diagnostics.Stopwatch]::StartNew()
    for ($run = 0; $run -lt $variants.Count; $run++) {
        $variant = $variants[$run]
        if ($run -gt 0 -and $clock.Elapsed.TotalSeconds -gt 140 -and $set.values.Contains("again/mark:ready")) { break }
        if ($variant -eq "first") {
            $launchExe = New-ExeCopy $isolation.root
            Remove-Item -LiteralPath (Join-Path $isolation.root "l") -Recurse -Force -ErrorAction SilentlyContinue
            New-Item -ItemType Directory -Force -Path (Join-Path $isolation.root "l") | Out-Null
        }
        $session = Start-NemSession $launchExe $file $logPath $scenario.Env $filesDir 150
        try {
            # 起動を終えた後の最初の描画を待つ
            $deadline = [DateTime]::UtcNow.AddSeconds(90)
            do {
                [System.Threading.Thread]::Sleep(100)
                Send-PerfMessage $session 2 0 60000 | Out-Null
                $log = Read-NemLog $logPath
            } until ((Get-Mark $log "paint.firstAfterStartup") -or [DateTime]::UtcNow -gt $deadline)
            [System.Threading.Thread]::Sleep(300)
            if ($scenario.Memory -and $run -eq $variants.Count - 1) {
                [System.Threading.Thread]::Sleep(2000)
                $views = @(Get-OwnWebViewProcesses $isolation.root | ForEach-Object { [int]$_.ProcessId })
                $nem = Get-ProcessMemory @([int]$session.process.Id)
                $web = Get-ProcessMemory $views
                foreach ($k in "privateWorkingSet", "commit", "workingSet") {
                    Add-Metric $set "memory/nem.$k" $nem[$k] "MB"
                    Add-Metric $set "memory/webview2.$k" $web[$k] "MB"
                    Add-Metric $set "memory/total.$k" ($nem[$k] + $web[$k]) "MB"
                }
                Add-Metric $set "memory/webview2.processes" $web.count "count"
            }
        } finally {
            Stop-NemSession $session $isolation.root
        }
        if ($variant -eq "warmup") { continue }
        $log = Read-NemLog $logPath
        $frequency = [double]$log.start.qpcFrequency
        Add-Metric $set "$variant/spawnToProcessStart" (($log.start.processStartQpc - $session.spawnQpc) * 1000.0 / $frequency)
        Add-Metric $set "$variant/spawnToReadySeenOutside" $session.readyExternalMs
        foreach ($m in $log.marks) { Add-Metric $set "$variant/mark:$($m.name)" $m.atMs }
        $final = Get-Mark $log "paint.firstAfterStartup"
        if (-not $final) { $info.aborted = "起動の後の最初の描画の印が無い"; break }
        if ($file) {
            # ファイルを開き始める直前の印は remote。開く時間・開いてから最初に描き終わるまで
            $begin = (Get-Mark $log "remote").atMs
            Add-Metric $set "$variant/open.findFile" ((Get-Mark $log "startupFiles").atMs - $begin)
            Add-Metric $set "$variant/open.toFirstDrawn" ($final.atMs - $begin)
        }
        foreach ($p in $final.totals.PSObject.Properties) { Add-Metric $set "$variant/span:$($p.Name)" ([double]$p.Value[0]) }
        foreach ($s in $log.samples) { if ($s.occluded) { $info.occludedSamples++ } else { $info.visibleSamples++ } }
    }
}

# 測定器の影響: 計測の有効と無効を交互に起こし、外の時計だけで比べる。
#   起動（起こしてから nem.ready を外から見るまで）と、打鍵の束（C-f を続けて送り、閉じるまで）。
function Invoke-OverheadScenario($scenario, $isolation, $set, $info, $logPath) {
    $filesDir = Join-Path $isolation.root "f"
    $file = New-PerfFile $filesDir $scenario.File
    for ($run = 0; $run -le $scenario.Runs; $run++) {
        foreach ($mode in "off", "on") {
            $log = $null
            if ($mode -eq "on") { $log = $logPath }
            $session = Start-NemSession $Exe $file $log $null $filesDir
            try {
                [System.Threading.Thread]::Sleep(700)
                Connect-NemInput $session
                $state = New-Object byte[] 256
                [NemPerfNative]::GetKeyboardState($state) | Out-Null
                $state[0x11] = 0x80; $state[0xA2] = 0x80
                [NemPerfNative]::SetKeyboardState($state) | Out-Null
                $scan = [NemPerfNative]::MapVirtualKeyW([uint32][char]'F', 0)
                $watch = [System.Diagnostics.Stopwatch]::StartNew()
                for ($i = 0; $i -lt $scenario.Burst; $i++) {
                    [NemPerfNative]::PostMessage($session.hwnd, [uint32]0x100, [IntPtr][int][char]'F', [IntPtr]([long]1 -bor ([long]$scan -shl 16))) | Out-Null
                }
                # 打鍵の束の後ろに閉じる依頼を積む（本文は変えていないので確かめずに閉じる）。打鍵はすべてこの前に順に処理される。
                #   窓が壊れた時点で止める（その後の WebView2 の後片付けは時間が揺れるので含めない）
                [NemPerfNative]::PostMessage($session.hwnd, [uint32]0x10, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
                while ([NemPerfNative]::IsWindow($session.hwnd) -and $watch.Elapsed.TotalSeconds -lt 90) { [System.Threading.Thread]::Sleep(1) }
                $elapsed = $watch.Elapsed.TotalMilliseconds
                $closed = -not [NemPerfNative]::IsWindow($session.hwnd)
                $exited = $session.process.WaitForExit(30000)
                $state[0x11] = 0; $state[0xA2] = 0
                [NemPerfNative]::SetKeyboardState($state) | Out-Null
                if (-not $closed -or -not $exited) { $info.aborted = "束の後に窓が閉じない・終わらない"; break }
                if ($run -gt 0) {   # 最初の 1 組は慣らし
                    Add-Metric $set "$mode/spawnToReadySeenOutside" $session.readyExternalMs
                    Add-Metric $set "$mode/burstToWindowClosed" $elapsed
                }
            } finally {
                Stop-NemSession $session $isolation.root
            }
        }
        if ($info.aborted) { break }
    }
}

function Invoke-SizesScenario($set) {
    $dir = Split-Path -Parent $Exe
    foreach ($name in "nem.exe", "nem-mcp.exe", "nem-agent.exe") {
        $p = Join-Path $dir $name
        if (Test-Path -LiteralPath $p) { Add-Metric $set "size/$name" ((Get-Item -LiteralPath $p).Length / 1KB) "KB" }
    }
    $modes = @(Get-ChildItem -Path (Join-Path $root "external\nem.mac\Resources\modes\*.js"))
    Add-Metric $set "size/nem-resources(modes)" (($modes | Measure-Object -Property Length -Sum).Sum / 1KB) "KB"
    $total = ($modes | Measure-Object -Property Length -Sum).Sum
    foreach ($name in "nem.exe", "nem-mcp.exe", "nem-agent.exe") { $p = Join-Path $dir $name; if (Test-Path -LiteralPath $p) { $total += (Get-Item -LiteralPath $p).Length } }
    Add-Metric $set "size/installedTotal" ($total / 1KB) "KB"
}

# 1 つの場面を、ミューテックスを取り、負荷を確かめて走らせる。負荷が高い回はやり直し、直らなければ「採らない」と印を付ける。
function Invoke-Batch($scenario, $isolation) {
    $logPath = Join-Path $OutDir "logs\$($scenario.Id).jsonl"
    $result = $null
    for ($attempt = 0; $attempt -le $Retries; $attempt++) {
        $mutex = New-Object System.Threading.Mutex($false, 'Global\nem-win-build')
        try { [void]$mutex.WaitOne() } catch [System.Threading.AbandonedMutexException] { }
        try {
            $before = Wait-Quiet $BusyThreshold 45
            $set = New-MetricSet
            $info = @{ occludedSamples = 0; visibleSamples = 0; nestedKeys = 0; nestedPaintSamples = 0; unpaintedSamples = 0; mergedSamples = 0; skippedSteps = @(); aborted = $null; contaminated = $false; window = $null; occludedAtStart = $null }
            $held = [System.Diagnostics.Stopwatch]::StartNew()
            $a = [NemPerfNative]::SystemTimes()
            try {
                switch ($scenario.Kind) {
                    "launch" { Invoke-LaunchScenario $scenario $isolation $set $info $logPath }
                    "overhead" { Invoke-OverheadScenario $scenario $isolation $set $info $logPath }
                    "sizes" { Invoke-SizesScenario $set }
                    default { Invoke-KeysScenario $scenario $isolation $set $info $logPath }
                }
            } catch {
                $info.aborted = "$($_.Exception.Message) @ $($_.InvocationInfo.ScriptLineNumber)"
                if ($script:LiveProcess -and -not $script:LiveProcess.HasExited) { $script:LiveProcess.Kill() }
                Wait-WebViewGone $isolation.root
            }
            $during = Get-BusyBetween $a ([NemPerfNative]::SystemTimes())
            $holdSeconds = [Math]::Round($held.Elapsed.TotalSeconds, 1)
            $after = Get-CpuBusy 1000
            $compilersAfter = Get-CompilerNames
        } finally {
            $mutex.ReleaseMutex(); $mutex.Dispose()
        }
        $high = (-not $before.quiet) -or ($after -gt $BusyThreshold) -or ($compilersAfter.Count -gt 0)
        $batch = [ordered]@{ cpuBefore = $before.busy; cpuDuring = $during; cpuAfter = $after; heldSeconds = $holdSeconds; attempt = $attempt + 1; rejected = $high
                             compilers = (@($before.compilers) + @($compilersAfter) | Sort-Object -Unique) -join "," }
        $result = [ordered]@{ title = $scenario.Title; group = $scenario.Group; kind = $scenario.Kind; batch = $batch; info = $info; metrics = (ConvertTo-MetricSummary $set) }
        if (-not $high -or $scenario.Kind -eq "sizes") { $batch.rejected = $false; break }
        Write-PerfLog "$($scenario.Id): 負荷が高い（前 $($before.busy)% / 後 $after%）。やり直す"
        Start-Sleep -Seconds 10
    }
    return $result
}

$conditions = Get-RunConditions
Write-PerfLog "対象 $Exe（$($conditions.buildType)）commit $($conditions.commit) → $OutDir"
if ($conditions.buildType -ne "Release") { Write-PerfLog "WARN: Release でないビルドを測っている" }
$isolation = Enter-Isolation
[NemPerfNative]::timeBeginPeriod(1) | Out-Null
[NemPerfNative]::SetThreadExecutionState([uint32]2147483651) | Out-Null   # ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED
$results = [ordered]@{ schema = "nem-perf/1"; run = $conditions; scenarios = [ordered]@{} }
try {
    foreach ($scenario in $scenarios) {
        Write-PerfLog "$($scenario.Id): $($scenario.Title)"
        $r = Invoke-Batch $scenario $isolation
        $results.scenarios[$scenario.Id] = $r
        $note = ""
        if ($r.info.aborted) { $note += " 中断: $($r.info.aborted)" }
        if ($r.batch.rejected) { $note += " 【採らない: 負荷が高い】" }
        if ($r.info.occludedSamples) { $note += " 隠れ $($r.info.occludedSamples) 件" }
        if ($r.info.contaminated) { $note += " 【打鍵の数が合わない】" }
        Write-PerfLog ("  CPU 前 {0}% 中 {1}% 後 {2}% 保持 {3}s 指標 {4}{5}" -f $r.batch.cpuBefore, $r.batch.cpuDuring, $r.batch.cpuAfter, $r.batch.heldSeconds, $r.metrics.Count, $note)
        Write-Utf8File (Join-Path $OutDir "result.json") ($results | ConvertTo-Json -Depth 8)
        Start-Sleep -Seconds 2   # 他の役がミューテックスを取る間
    }
} finally {
    if ($script:LiveProcess -and -not $script:LiveProcess.HasExited) { $script:LiveProcess.Kill() }
    [NemPerfNative]::SetThreadExecutionState([uint32]2147483648) | Out-Null   # ES_CONTINUOUS（戻す）
    [NemPerfNative]::timeEndPeriod(1) | Out-Null
    Wait-WebViewGone $isolation.root
    Exit-Isolation $isolation
}

$resultPath = Join-Path $OutDir "result.json"
Write-PerfLog "結果: $resultPath"
Write-Output (Format-RunSummary (Read-ResultFile $resultPath))

if ($Compare) {
    $rows = Compare-Results (Read-ResultFile (Resolve-Path -LiteralPath $Compare).Path) (Read-ResultFile $resultPath)
    $table = Format-CompareTable $rows
    Write-Utf8File (Join-Path $OutDir "compare.md") $table
    Write-Output $table
}
if ($UpdateSummary) {
    if ($Quick) { throw "-Quick の結果は表に使わない" }
    Update-PerfSummary (Join-Path $root "docs\perf\summary.json") (Join-Path $root "docs\performance.md") (Read-ResultFile $resultPath)
}
exit 0
