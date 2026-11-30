# scripts/perf.ps1 の部品（隔離・起動・打鍵・記録の読み取り・集計・比較・表）。単独では走らせない。
#   Windows PowerShell 5.1 で動くこと。このファイルは UTF-8 BOM 付き。

Add-Type -TypeDefinition @"
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class NemPerfNative {
    public delegate bool EnumProc(IntPtr hwnd, IntPtr lParam);
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc proc, IntPtr lParam);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr hwnd, StringBuilder name, int max);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "PostMessageW")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr GetPropW(IntPtr hWnd, string name);
    [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr hWnd);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern uint RegisterWindowMessageW(string name);
    [DllImport("user32.dll", SetLastError = true)] public static extern IntPtr SendMessageTimeoutW(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam, uint flags, uint timeout, out IntPtr result);
    [DllImport("user32.dll")] public static extern bool AttachThreadInput(uint idAttach, uint idAttachTo, bool fAttach);
    [DllImport("user32.dll")] public static extern bool GetKeyboardState(byte[] state);
    [DllImport("user32.dll")] public static extern bool SetKeyboardState(byte[] state);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern short VkKeyScanW(char ch);
    [DllImport("user32.dll")] public static extern uint MapVirtualKeyW(uint code, uint mapType);
    [StructLayout(LayoutKind.Sequential)] public struct MSG { public IntPtr hwnd; public uint message; public IntPtr wParam; public IntPtr lParam; public uint time; public int x; public int y; }
    [DllImport("user32.dll")] public static extern bool PeekMessage(out MSG msg, IntPtr hWnd, uint min, uint max, uint remove);
    [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
    [DllImport("kernel32.dll")] static extern bool GetSystemTimes(out long idle, out long kernel, out long user);
    [DllImport("kernel32.dll")] public static extern bool QueryProcessCycleTime(IntPtr process, out ulong cycles);
    [DllImport("winmm.dll")] public static extern uint timeBeginPeriod(uint ms);
    [DllImport("winmm.dll")] public static extern uint timeEndPeriod(uint ms);
    // 測定の間は画面を消さない（点いている画面を保つだけで、消えた画面は点けない）。flags = 0x80000003 で保ち、0x80000000 で戻す
    [DllImport("kernel32.dll")] public static extern uint SetThreadExecutionState(uint flags);

    // この pid の nem の主窓（クラス名が NemWinMain で始まる）。無ければ 0
    public static IntPtr FindMainWindow(uint pid) {
        IntPtr found = IntPtr.Zero;
        EnumWindows(delegate(IntPtr hwnd, IntPtr l) {
            uint owner; GetWindowThreadProcessId(hwnd, out owner);
            if (owner != pid) return true;
            var name = new StringBuilder(256); GetClassNameW(hwnd, name, 256);
            if (!name.ToString().StartsWith("NemWinMain")) return true;
            found = hwnd; return false;
        }, IntPtr.Zero);
        return found;
    }
    // {idle, total} の累計（100ns）
    public static long[] SystemTimes() {
        long idle, kernel, user; GetSystemTimes(out idle, out kernel, out user);
        return new long[] { idle, kernel + user };
    }
}
"@

$script:Invariant = [System.Globalization.CultureInfo]::InvariantCulture

function Write-PerfLog([string]$text) { Write-Host ("[perf] " + $text) }

function Write-Utf8File([string]$path, [string]$text) {
    $dir = Split-Path -Parent $path
    if ($dir) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }
    [System.IO.File]::WriteAllText($path, $text, (New-Object System.Text.UTF8Encoding($false)))
}

# ---- 負荷 ----

# この間のシステム全体の CPU の使用率（%）
function Get-CpuBusy([int]$ms = 1000) {
    $a = [NemPerfNative]::SystemTimes()
    Start-Sleep -Milliseconds $ms
    $b = [NemPerfNative]::SystemTimes()
    return (Get-BusyBetween $a $b)
}

function Get-BusyBetween($a, $b) {
    $total = $b[1] - $a[1]
    if ($total -le 0) { return 0.0 }
    return [Math]::Round(100.0 * (1.0 - ($b[0] - $a[0]) / [double]$total), 1)
}

function Get-CompilerNames {
    $p = @(Get-Process -Name cl, link, MSBuild, ninja, cmake, nem-selftest, nem-spec -ErrorAction SilentlyContinue)
    return ,@($p | ForEach-Object { $_.ProcessName } | Sort-Object -Unique)
}

# 負荷が下がるまで待つ。戻りは {busy; compilers; quiet}
function Wait-Quiet([double]$threshold, [int]$maxSeconds) {
    $deadline = [DateTime]::UtcNow.AddSeconds($maxSeconds)
    while ($true) {
        $compilers = Get-CompilerNames
        $busy = Get-CpuBusy 1000
        $quiet = ($busy -le $threshold) -and ($compilers.Count -eq 0)
        if ($quiet -or [DateTime]::UtcNow -ge $deadline) { return @{ busy = $busy; compilers = $compilers; quiet = $quiet } }
        Write-PerfLog "負荷が下がるのを待つ（CPU $busy% / $($compilers -join ',')）"
        Start-Sleep -Seconds 5
    }
}

# ---- 隔離 ----
# 利用者の状態に触れないための環境。呼ぶ人が何を設定していても、この中の値に差し替え、終わったら戻す。
#   NEM_HOME・USERPROFILE・LOCALAPPDATA（WebView2 の利用者データ）を自分の一時フォルダへ向ける。
#   シェルへの登録とクリップボードは止める。外へ通信する口（NEM_SELFTEST_LIVE_LLM・NEM_SOCKET）は消す。
function Enter-Isolation {
    $root = Join-Path ([System.IO.Path]::GetTempPath()) ("npf" + $PID)
    foreach ($sub in "h", "u", "l", "f") { New-Item -ItemType Directory -Force -Path (Join-Path $root $sub) | Out-Null }
    # PSModuleAnalysisCachePath: USERPROFILE を差し替えた子の PowerShell が、解析キャッシュを作業フォルダ（作業ツリー）に作らないように
    $set = @{
        "NEM_HOME" = (Join-Path $root "h"); "USERPROFILE" = (Join-Path $root "u"); "LOCALAPPDATA" = (Join-Path $root "l")
        "PSModuleAnalysisCachePath" = (Join-Path $root "ModuleAnalysisCache")
        "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"
        "NEM_SELFTEST_LIVE_LLM" = $null; "NEM_SOCKET" = $null; "NEM_RESOURCES" = $null; "NEM_SNAPSHOT" = $null
        # NEM_SNAPSHOT_PNG: 撮影の起動と同じく、nem は前面もキー入力も取らず、ほかの窓の下に出る（W-30）。
        #   利用者がそのとき打った字が測定の窓に入らないようにするため。このファイルは作らない（撮影の依頼を送らない）
        "NEM_SNAPSHOT_PNG" = (Join-Path $root "snapshot.png"); "NEM_INSTALL_CHECK" = $null
        "NEM_PERF_LOG" = $null; "NEM_PERF_TEST_DELAY_MS" = $null; "NEM_PERF_NO_FLUSH" = $null
    }
    $saved = @{}
    foreach ($key in $set.Keys) {
        $saved[$key] = [System.Environment]::GetEnvironmentVariable($key)
        [System.Environment]::SetEnvironmentVariable($key, $set[$key])
    }
    return @{ root = $root; saved = $saved }
}

function Exit-Isolation($isolation) {
    foreach ($key in $isolation.saved.Keys) { [System.Environment]::SetEnvironmentVariable($key, $isolation.saved[$key]) }
    Remove-Item -LiteralPath $isolation.root -Recurse -Force -ErrorAction SilentlyContinue
    if (Test-Path -LiteralPath $isolation.root) { Write-PerfLog "WARN: 一時フォルダを消せません: $($isolation.root)" }
}

# ---- プロセス ----

# 自分の一時フォルダの利用者データで動いている WebView2 のプロセス（利用者の nem のものは含まない）
function Get-OwnWebViewProcesses([string]$root) {
    # 呼ぶ側は @() で受ける
    $leaf = Split-Path -Leaf $root
    return Get-CimInstance Win32_Process -Filter "Name='msedgewebview2.exe'" |
        Where-Object { $_.CommandLine -and $_.CommandLine.IndexOf("\$leaf\", [System.StringComparison]::OrdinalIgnoreCase) -ge 0 }
}

function Wait-WebViewGone([string]$root, [int]$seconds = 15) {
    $deadline = [DateTime]::UtcNow.AddSeconds($seconds)
    while ([DateTime]::UtcNow -lt $deadline) {
        if (@(Get-OwnWebViewProcesses $root).Count -eq 0) { return }
        Start-Sleep -Milliseconds 300
    }
    foreach ($p in @(Get-OwnWebViewProcesses $root)) {
        Write-PerfLog "WARN: 自分の WebView2 が残ったので終わらせる: pid $($p.ProcessId)"
        Stop-Process -Id $p.ProcessId -Force -ErrorAction SilentlyContinue
    }
}

# nem を起こし、nem.ready が立つまで待つ。戻りはセッション
function Start-NemSession([string]$exe, [string]$file, [string]$logPath, [hashtable]$extraEnv, [string]$filesDir, [int]$timeoutSec = 90) {
    if ($logPath) { Remove-Item -LiteralPath $logPath -Force -ErrorAction SilentlyContinue }
    $env:NEM_PERF_LOG = $logPath
    $saved = @{}
    if ($extraEnv) {
        foreach ($k in $extraEnv.Keys) { $saved[$k] = [System.Environment]::GetEnvironmentVariable($k); [System.Environment]::SetEnvironmentVariable($k, [string]$extraEnv[$k]) }
    }
    try {
        $info = New-Object System.Diagnostics.ProcessStartInfo
        $info.FileName = $exe
        if ($file) { $info.Arguments = "`"$file`"" }
        $info.UseShellExecute = $false
        $info.WorkingDirectory = $filesDir
        $spawn = [System.Diagnostics.Stopwatch]::GetTimestamp()
        $process = [System.Diagnostics.Process]::Start($info)
    } finally {
        foreach ($k in $saved.Keys) { [System.Environment]::SetEnvironmentVariable($k, $saved[$k]) }
        $env:NEM_PERF_LOG = $null
    }
    $script:LiveProcess = $process
    $session = @{ process = $process; spawnQpc = $spawn; hwnd = [IntPtr]::Zero; log = $logPath; keys = 0; attached = $false; readyExternalMs = $null }
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    while ($watch.Elapsed.TotalSeconds -lt $timeoutSec) {
        if ($process.HasExited) { throw "nem は起動の途中で終了した（exit=$($process.ExitCode)）" }
        if ($session.hwnd -eq [IntPtr]::Zero) { $session.hwnd = [NemPerfNative]::FindMainWindow([uint32]$process.Id) }
        if ($session.hwnd -ne [IntPtr]::Zero -and [NemPerfNative]::GetPropW($session.hwnd, "nem.ready") -ne [IntPtr]::Zero) {
            $now = [System.Diagnostics.Stopwatch]::GetTimestamp()
            $session.readyExternalMs = ($now - $spawn) * 1000.0 / [System.Diagnostics.Stopwatch]::Frequency
            return $session
        }
        [System.Threading.Thread]::Sleep(1)
    }
    throw "nem.ready が $timeoutSec 秒で立たない"
}

$script:PerfMessageId = [NemPerfNative]::RegisterWindowMessageW("nem.perf")

# nem.perf を送って返り値を返す。nem が応えなければ $null
function Send-PerfMessage($session, [int]$command, [long]$argument = 0, [int]$timeoutMs = 2000) {
    $result = [IntPtr]::Zero
    $sent = [NemPerfNative]::SendMessageTimeoutW($session.hwnd, $script:PerfMessageId, [IntPtr]$command, [IntPtr]$argument, [uint32]0, [uint32]$timeoutMs, [ref]$result)
    if ($sent -eq [IntPtr]::Zero) { return $null }
    return [long]$result
}

function Connect-NemInput($session) {
    if ($session.attached) { return }
    $msg = New-Object NemPerfNative+MSG
    [NemPerfNative]::PeekMessage([ref]$msg, [IntPtr]::Zero, 0, 0, 0) | Out-Null
    $targetPid = [uint32]0
    $tid = [NemPerfNative]::GetWindowThreadProcessId($session.hwnd, [ref]$targetPid)
    if (-not [NemPerfNative]::AttachThreadInput([NemPerfNative]::GetCurrentThreadId(), $tid, $true)) { throw "AttachThreadInput に失敗" }
    $session.attached = $true
    $session.tid = $tid
}

function Disconnect-NemInput($session) {
    if (-not $session.attached) { return }
    [NemPerfNative]::AttachThreadInput([NemPerfNative]::GetCurrentThreadId(), $session.tid, $false) | Out-Null
    $session.attached = $false
}

$script:NamedKeys = @{ 'SPC' = 0x20; 'RET' = 0x0D; 'TAB' = 0x09; 'ESC' = 0x1B; 'DEL' = 0x08; '<f1>' = 0x70; '<f3>' = 0x72; '<f4>' = 0x73
    '<left>' = 0x25; '<up>' = 0x26; '<right>' = 0x27; '<down>' = 0x28; '<home>' = 0x24; '<end>' = 0x23; '<prior>' = 0x21; '<next>' = 0x22; '<deletechar>' = 0x2E }

# キーの並び（'C-x' 'u' 'text:abc'）を 1 打ずつの単位に開く
function Expand-Keys($tokens) {
    $out = New-Object System.Collections.Generic.List[string]
    foreach ($t in $tokens) {
        if ($null -eq $t) { continue }
        if ($t.StartsWith("text:")) {
            foreach ($ch in $t.Substring(5).ToCharArray()) { if ($ch -eq ' ') { $out.Add('SPC') } else { $out.Add("char:$ch") } }
        } else { $out.Add($t) }
    }
    return ,$out.ToArray()
}

# 1 打を nem の窓へ送り（PostMessage だけ）、nem がその打鍵を処理して描き終える（描くものが無ければ処理し終える）まで待つ。
# 戻りは {ok; postQpc; ms（送ってから待ち終えるまで。道具の側の時計）}
function Send-NemKey($session, [string]$key, [int]$timeoutSec) {
    $state = $null
    $down = [long]0; $downMsg = 0; $vk = 0
    $session.keys++
    $expected = $session.keys
    if ($key.StartsWith("char:")) {
        $post = [System.Diagnostics.Stopwatch]::GetTimestamp()
        [NemPerfNative]::PostMessage($session.hwnd, [uint32]0x102, [IntPtr][int][char]$key.Substring(5), [IntPtr]1) | Out-Null
    } else {
        $ctrl = $false; $meta = $false; $shift = $false
        $name = $key
        while ($name.Length -gt 2 -and $name.Substring(1, 1) -eq '-') {
            switch -CaseSensitive ($name.Substring(0, 1)) {
                'C' { $ctrl = $true }
                'M' { $meta = $true }
                'S' { $shift = $true }
                default { throw "知らない修飾: '$key'" }
            }
            $name = $name.Substring(2)
        }
        if ($script:NamedKeys.ContainsKey($name)) { $vk = $script:NamedKeys[$name] }
        elseif ($name.Length -eq 1) {
            $r = [NemPerfNative]::VkKeyScanW([char]$name)
            if ($r -eq -1) { throw "キーが無い: '$name'" }
            $vk = $r -band 0xFF
            if (($r -shr 8) -band 1) { $shift = $true }
        } else { throw "知らないキー: '$key'" }
        $scan = [NemPerfNative]::MapVirtualKeyW([uint32]$vk, 0)
        $down = [long]1 -bor ([long]$scan -shl 16)
        $downMsg = 0x100; $upMsg = 0x101
        if ($meta) { $down = $down -bor 0x20000000; $downMsg = 0x104; $upMsg = 0x105 }
        $state = New-Object byte[] 256
        [NemPerfNative]::GetKeyboardState($state) | Out-Null
        foreach ($m in 0x10, 0x11, 0x12, 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5) { $state[$m] = 0 }
        if ($shift) { $state[0x10] = 0x80; $state[0xA0] = 0x80 }
        if ($ctrl) { $state[0x11] = 0x80; $state[0xA2] = 0x80 }
        if ($meta) { $state[0x12] = 0x80; $state[0xA4] = 0x80 }
        [NemPerfNative]::SetKeyboardState($state) | Out-Null
        $post = [System.Diagnostics.Stopwatch]::GetTimestamp()
        [NemPerfNative]::PostMessage($session.hwnd, [uint32]$downMsg, [IntPtr]$vk, [IntPtr]$down) | Out-Null
    }
    $watch = [System.Diagnostics.Stopwatch]::StartNew()
    $ok = $false
    while ($watch.Elapsed.TotalSeconds -lt $timeoutSec) {
        [System.Threading.Thread]::Sleep(1)
        $closed = Send-PerfMessage $session 1 0 1000
        if ($null -ne $closed -and $closed -ge $expected) {
            if ($closed -gt $expected) { $session.contaminated = $true; $session.keys = $closed }
            $ok = $true
            break
        }
        if ($session.process.HasExited) { break }
    }
    $elapsed = $watch.Elapsed.TotalMilliseconds
    if ($null -ne $state) {
        [NemPerfNative]::PostMessage($session.hwnd, [uint32]$upMsg, [IntPtr]$vk, [IntPtr]($down -bor 0xC0000000L)) | Out-Null
        foreach ($m in 0x10, 0x11, 0x12, 0xA0, 0xA2, 0xA4) { $state[$m] = 0 }
        [NemPerfNative]::SetKeyboardState($state) | Out-Null
    }
    return @{ ok = $ok; postQpc = $post; ms = $elapsed; index = $expected }
}

function Stop-NemSession($session, [string]$root) {
    if ($null -eq $session) { return }
    Disconnect-NemInput $session
    if (-not $session.process.HasExited) {
        if ($session.log) { Send-PerfMessage $session 2 0 5000 | Out-Null }
        # 自分が起こした nem だけを終わらせる
        $session.process.Kill()
        $session.process.WaitForExit(10000) | Out-Null
    }
    $script:LiveProcess = $null
    if ($root) { Wait-WebViewGone $root }
}

# 記録（JSON の行）を読む
function Read-NemLog([string]$path) {
    $out = @{ start = $null; marks = @(); samples = @(); benches = @(); env = $null; counts = @() }
    if (-not (Test-Path -LiteralPath $path)) { return $out }
    $marks = New-Object System.Collections.Generic.List[object]
    $samples = New-Object System.Collections.Generic.List[object]
    $benches = New-Object System.Collections.Generic.List[object]
    $counts = New-Object System.Collections.Generic.List[object]
    foreach ($line in [System.IO.File]::ReadAllLines($path, [System.Text.Encoding]::UTF8)) {
        if (-not $line) { continue }
        $o = $line | ConvertFrom-Json
        switch ($o.ev) {
            "start" { $out.start = $o }
            "mark" { $marks.Add($o) }
            "sample" { $samples.Add($o) }
            "bench" { $benches.Add($o) }
            "env" { $out.env = $o }
            "counts" { $counts.Add($o) }
        }
    }
    $out.marks = $marks.ToArray(); $out.samples = $samples.ToArray(); $out.benches = $benches.ToArray(); $out.counts = $counts.ToArray()
    return $out
}

function Get-Mark($log, [string]$name) {
    foreach ($m in $log.marks) { if ($m.name -eq $name) { return $m } }
    return $null
}

# ---- メモリ・CPU ----

function Get-ProcessMemory([int[]]$ids) {
    $sum = @{ privateWorkingSet = 0.0; commit = 0.0; workingSet = 0.0; count = 0 }
    if ($ids.Count -eq 0) { return $sum }
    $where = ($ids | ForEach-Object { "IDProcess=$_" }) -join " OR "
    foreach ($r in @(Get-CimInstance -Query "SELECT IDProcess,WorkingSetPrivate,PrivateBytes,WorkingSet FROM Win32_PerfRawData_PerfProc_Process WHERE $where")) {
        $sum.privateWorkingSet += $r.WorkingSetPrivate / 1MB
        $sum.commit += $r.PrivateBytes / 1MB
        $sum.workingSet += $r.WorkingSet / 1MB
        $sum.count++
    }
    return $sum
}

function Get-CpuSnapshot([int[]]$ids) {
    $cpu = 0.0; $cycles = [double]0
    foreach ($id in $ids) {
        $p = Get-Process -Id $id -ErrorAction SilentlyContinue
        if (-not $p) { continue }
        $cpu += $p.TotalProcessorTime.TotalMilliseconds
        $c = [uint64]0
        if ([NemPerfNative]::QueryProcessCycleTime($p.Handle, [ref]$c)) { $cycles += [double]$c }
    }
    return @{ cpuMs = $cpu; megaCycles = $cycles / 1e6 }
}

# ---- 集計 ----

function New-MetricSet { return @{ values = [ordered]@{}; units = @{} } }

function Add-Metric($set, [string]$key, [double]$value, [string]$unit = "ms") {
    if (-not $set.values.Contains($key)) { $set.values[$key] = New-Object System.Collections.Generic.List[double]; $set.units[$key] = $unit }
    $set.values[$key].Add($value)
}

# 中央値（偶数個なら中の 2 つの平均）・p95（順位は切り上げ）・最大・最小
function Get-Stats($list) {
    $a = [double[]]$list.ToArray()
    [Array]::Sort($a)
    $n = $a.Length
    if ($n % 2 -eq 1) { $median = $a[($n - 1) / 2] } else { $median = ($a[$n / 2 - 1] + $a[$n / 2]) / 2.0 }
    $rank = [int][Math]::Ceiling(0.95 * $n) - 1
    if ($rank -lt 0) { $rank = 0 }
    return [ordered]@{ n = $n; median = [Math]::Round($median, 3); p95 = [Math]::Round($a[$rank], 3); max = [Math]::Round($a[$n - 1], 3); min = [Math]::Round($a[0], 3) }
}

function ConvertTo-MetricSummary($set) {
    $out = [ordered]@{}
    foreach ($key in $set.values.Keys) {
        $s = Get-Stats $set.values[$key]
        $s["unit"] = $set.units[$key]
        $out[$key] = $s
    }
    return $out
}

# ---- JSON（5.1 の ConvertFrom-Json の戻りを入れ子の辞書にする） ----
function ConvertTo-OrderedTree($o) {
    if ($o -is [System.Management.Automation.PSCustomObject]) {
        $h = [ordered]@{}
        foreach ($p in $o.PSObject.Properties) { $h[$p.Name] = ConvertTo-OrderedTree $p.Value }
        return $h
    }
    if ($o -is [object[]]) { return ,@($o | ForEach-Object { ConvertTo-OrderedTree $_ }) }
    return $o
}

function Read-ResultFile([string]$path) {
    return ConvertTo-OrderedTree ([System.IO.File]::ReadAllText($path, [System.Text.Encoding]::UTF8) | ConvertFrom-Json)
}

# ---- 前後の比較 ----
# 2 つの結果で同じ場面・同じ指標を並べる。区間（span:）は差の大きいものだけ。
function Compare-Results($before, $after, [double]$spanThresholdMs = 1.0) {
    $rows = New-Object System.Collections.Generic.List[object]
    foreach ($id in $after.scenarios.Keys) {
        if (-not $before.scenarios.Contains($id)) { continue }
        $a = $before.scenarios[$id].metrics
        $b = $after.scenarios[$id].metrics
        foreach ($key in $b.Keys) {
            if (-not $a.Contains($key)) { continue }
            $x = [double]$a[$key].median; $y = [double]$b[$key].median
            if ($key -match '(^|/)span:' -and [Math]::Abs($y - $x) -lt $spanThresholdMs) { continue }
            if ($x -ne 0) { $ratio = [Math]::Round(100.0 * ($y - $x) / $x, 1) } else { $ratio = $null }
            $rows.Add([pscustomobject]@{ scenario = $id; metric = $key; unit = $b[$key].unit; before = $x; after = $y; changePercent = $ratio; beforeP95 = [double]$a[$key].p95; afterP95 = [double]$b[$key].p95 })
        }
    }
    return ,$rows.ToArray()
}

function Format-Number($v) {
    if ($null -eq $v) { return "-" }
    $d = [double]$v
    if ([Math]::Abs($d) -ge 100) { return $d.ToString("0", $script:Invariant) }
    if ([Math]::Abs($d) -ge 10) { return $d.ToString("0.0", $script:Invariant) }
    return $d.ToString("0.00", $script:Invariant)
}

function Format-CompareTable($rows, [switch]$SummaryOnly) {
    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("| 場面 | 指標 | 前（中央値） | 後（中央値） | 差 | 前 p95 | 後 p95 |")
    $lines.Add("|---|---|---:|---:|---:|---:|---:|")
    foreach ($r in $rows) {
        if ($SummaryOnly -and $r.metric -match '(^|/)span:') { continue }
        if ($null -eq $r.changePercent) { $change = "-" } else { $change = $r.changePercent.ToString("+0.0;-0.0;0.0", $script:Invariant) + "%" }
        $lines.Add("| $($r.scenario) | $($r.metric) | $(Format-Number $r.before) | $(Format-Number $r.after) | $change | $(Format-Number $r.beforeP95) | $(Format-Number $r.afterP95) |")
    }
    return ($lines -join "`n")
}
