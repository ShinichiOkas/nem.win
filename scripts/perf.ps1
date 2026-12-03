# nem の速さと軽さの測定（docs/performance-next.md）。旧版の scripts/perf.ps1（main）と同じ項目・同じ中身のファイルで測る。
#   pwsh -File scripts\perf.ps1 [-Exe build\nem.exe] [-Select startup,keys,big,long,replace,memory,size] [-Label 名前]
# exe と nem-resources を一時フォルダに写して測る。窓は画面の外・非アクティブ（NEM_SHELL_OFFSCREEN=1）。
# 打鍵は自分が起こした窓へ WM_COPYDATA で差し込む（src/shell/ShellPerf.h。修飾キーの実際の状態を読まない・実入力は注入しない）。
# 値は「中核の列へ積んだ時刻 → その打鍵を含む写しを描き終えた時刻（EndDraw・Present の後）」の ms。
# 起動した nem は自分で閉じる。シェル・端末・compile・grep のコマンドは走らせない。
param(
    [string]$Exe = "",
    [string[]]$Select = @("startup", "keys", "big", "replace", "memory", "size"),
    [string]$Label = "run",
    [string]$OutDir = "",
    [string[]]$BigCases = @(),     # big の場面を絞る（例 js.100000,c.100000）
    [switch]$OpenOnly,           # big は開くところまで
    [string[]]$KeyKinds = @(),   # keys の場面を絞る（例 js,c）。50 ms を超えた打鍵は何打目かも出す
    [ValidateSet("close", "kill")][string]$StopMode = "close",   # 前の nem の終わらせ方。close は WM_CLOSE（利用者の普通の終了）、kill は落ちた時
    [int]$GapMs = 700,           # 起動の場面で、前の nem が終わってから次を起こすまで
    [int]$AgainCount = 7,        # 起動の場面の「2 回目以降」の回数
    [switch]$AgainOnly,          # 起動の場面は空の起動の「2 回目以降」だけ（引数の違いを比べる用）
    [switch]$Budget              # 回帰の予算の確かめ（regress の段）。主な 4 測定だけを測り、予算（下の $budgets）を超えれば失敗（exit 1）にする
)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "lib\only-filter.ps1")
$Select = @(ConvertTo-NemNames (@($Select) + @($args)))   # "a,b"・"a","b"（シェルが引用符つきの 1 語で渡す）・-Select a b を全部読む
$BigCases = @(ConvertTo-NemNames $BigCases)
$KeyKinds = @(ConvertTo-NemNames $KeyKinds)
$knownSelect = @("startup", "keys", "big", "long", "replace", "memory", "size")
$badSelect = @($Select | Where-Object { $knownSelect -notcontains $_ })
if ($Select.Count -eq 0 -or $badSelect.Count -gt 0) { Write-Host "FAIL perf: 知らない -Select: $($badSelect -join ',')（既知: $($knownSelect -join ',')）。測る項目が 0 件になる指定は失敗"; exit 1 }
# -Budget: 起動（空の起動の 2 回目以降の「最初の描画」と「最初の打鍵が画面に出る」）・巨大ファイル（10 万行の .txt）を開く・そのスクロール（C-v）だけを、3 回ぶんで測る（約 40 秒）。
if ($Budget) { $Select = @("startup", "big"); $BigCases = @("txt.100000"); $AgainCount = 3; $AgainOnly = $true }
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if (-not $OutDir) { $OutDir = Join-Path $root ("out\perf\" + (Get-Date -Format "yyyyMMdd-HHmmss") + "-" + $Label) }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

Add-Type -TypeDefinition @"
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
public static class NemPerf {
  delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc p, IntPtr l);
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll", EntryPoint="PostMessageW")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [StructLayout(LayoutKind.Sequential)] struct CDS { public IntPtr dwData; public int cbData; public IntPtr lpData; }
  [DllImport("user32.dll", EntryPoint="SendMessageTimeoutW")] static extern IntPtr SendMessageTimeout(IntPtr h, uint m, IntPtr w, ref CDS l, uint flags, uint ms, out IntPtr r);
  [DllImport("kernel32.dll")] static extern bool GetSystemTimes(out long idle, out long kernel, out long user);
  public static IntPtr Find(uint pid) {
    IntPtr found = IntPtr.Zero;
    EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p);
      if (p == pid && IsWindowVisible(h)) { var s = new StringBuilder(64); GetClassNameW(h, s, 64); if (s.ToString() == "NemFrame") { found = h; return false; } }
      return true; }, IntPtr.Zero);
    return found;
  }
  public static double CpuPercent(int ms) {
    long i0, k0, u0, i1, k1, u1; GetSystemTimes(out i0, out k0, out u0); Thread.Sleep(ms); GetSystemTimes(out i1, out k1, out u1);
    double total = (k1 - k0) + (u1 - u0); return total <= 0 ? 0 : 100.0 * (total - (i1 - i0)) / total;
  }
  public class Draw { public long Seq, Begin, End; public string Title; }
  public class Log {
    string path; FileStream fs; byte[] buf = new byte[65536]; List<byte> line = new List<byte>();
    public List<long[]> Pushes = new List<long[]>();
    public List<Draw> Draws = new List<Draw>();
    public Log(string p) { path = p; }
    public void Pump() {
      if (fs == null) { if (!File.Exists(path)) return; fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete); }
      int n;
      while ((n = fs.Read(buf, 0, buf.Length)) > 0) {
        for (int i = 0; i < n; i++) {
          if (buf[i] != 10) { line.Add(buf[i]); continue; }
          string s = Encoding.UTF8.GetString(line.ToArray()); line.Clear();
          var a = s.Split(new char[]{' '}, 5);
          if (a[0] == "P") Pushes.Add(new long[]{ long.Parse(a[1]), long.Parse(a[2]) });
          else if (a[0] == "D") Draws.Add(new Draw{ Seq = long.Parse(a[1]), Begin = long.Parse(a[2]), End = long.Parse(a[3]), Title = a.Length > 4 ? a[4] : "" });
        }
      }
    }
    public void Close() { if (fs != null) fs.Dispose(); }
    // 差し込んで通し番号と積んだ時刻を返す（UI が受け取るまで待つ）。失敗は null
    public long[] Send(IntPtr h, string kind, string text, int timeoutMs) {
      Pump(); int before = Pushes.Count;
      var c = new CDS(); c.dwData = (IntPtr)(kind == "K" ? 0x4E454D4B : 0x4E454D54); c.cbData = text.Length * 2; c.lpData = Marshal.StringToHGlobalUni(text);
      IntPtr r; SendMessageTimeout(h, 0x004A, IntPtr.Zero, ref c, 0, (uint)timeoutMs, out r); Marshal.FreeHGlobal(c.lpData);
      var sw = Stopwatch.StartNew();
      while (true) { Pump(); if (Pushes.Count > before) return Pushes[before]; if (sw.ElapsedMilliseconds > 2000) return null; Thread.Sleep(1); }
    }
    // seq を処理した後の最初の描画。title があれば題にそれを含む描画
    public Draw WaitDraw(long seq, string title, int timeoutMs) {
      var sw = Stopwatch.StartNew(); int i = 0;
      while (true) {
        Pump();
        for (; i < Draws.Count; i++) { var d = Draws[i]; if (d.Seq >= seq && (title == null || d.Title.Contains(title))) return d; }
        if (sw.ElapsedMilliseconds > timeoutMs) return null;
        Thread.Sleep(1);
      }
    }
  }
}
"@

. (Join-Path $PSScriptRoot "lock.ps1")

$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("npf" + $PID)
$bin = Join-Path $tmp "bin"
$work = Join-Path $tmp "w"
New-Item -ItemType Directory -Force -Path $bin, $work | Out-Null
Copy-Item -LiteralPath $Exe -Destination $bin
$res = Join-Path (Split-Path $Exe -Parent) "nem-resources"
Copy-Item -LiteralPath $res -Destination $bin -Recurse
$runExe = Join-Path $bin (Split-Path $Exe -Leaf)

$results = New-Object System.Collections.Generic.List[object]
$script:cpu = 0.0
$script:free = 0.0

function Add-Result([string]$id, [string]$name, [double[]]$values, [string]$unit = "ms") {
    if (-not $values -or $values.Count -eq 0) {
        $results.Add([pscustomobject]@{ id = $id; name = $name; n = 0; median = $null; p95 = $null; max = $null; unit = $unit; cpu = $script:cpu; freeGB = $script:free })
        Write-Host ("[perf] {0} {1}: 値なし（時間切れ）" -f $id, $name)
        return
    }
    $s = @($values | Sort-Object)
    $n = $s.Count
    if ($n % 2) { $med = $s[($n - 1) / 2] } else { $med = ($s[$n / 2 - 1] + $s[$n / 2]) / 2 }
    $p95 = $s[[Math]::Max(0, [int][Math]::Ceiling(0.95 * $n) - 1)]
    $row = [pscustomobject]@{ id = $id; name = $name; n = $n; median = [Math]::Round($med, 2); p95 = [Math]::Round($p95, 2); max = [Math]::Round($s[$n - 1], 2); unit = $unit; cpu = $script:cpu; freeGB = $script:free }
    $results.Add($row)
    Write-Host ("[perf] {0} {1}: n={2} median={3} p95={4} max={5} {6} (cpu {7}%)" -f $id, $name, $n, $row.median, $row.p95, $row.max, $unit, $script:cpu)
}

function Measure-Load {
    $script:cpu = [Math]::Round([NemPerf]::CpuPercent(500), 0)
    $script:free = [Math]::Round((Get-NemFreeCommitGB), 1)
}

# ---- 測定用のファイル（旧版の scripts/perf-scenarios.ps1 と同じ中身。UTF-8・LF） ----
function Get-TextLine([int]$i) { return "$i : nem は軽快なエディタです。起動は速く、打鍵はすぐ画面に出ます。The quick brown fox jumps over the lazy dog ($i)." }
function Get-JsLine([int]$i) {
    switch ($i % 10) {
        0 { return "// 関数 $i : 日本語のコメント。値を 2 倍にして返す" }
        1 { return "function value$i(input, options) {" }
        2 { return "  const label = `"項目 $i の値`";" }
        3 { return "  let total = input * 2 + $i;" }
        4 { return "  if (options && options.verbose) {" }
        5 { return "    console.log(label, total);" }
        6 { return "  }" }
        7 { return "  return total;" }
        8 { return "}" }
        default { return "" }
    }
}
function Get-CLine([int]$i) {
    switch ($i % 10) {
        0 { return "/* 関数 $i : 日本語のコメント。値を 2 倍にして返す */" }
        1 { return "static int value$i(int input, const char *options) {" }
        2 { return "    const char *label = `"項目 $i の値`";" }
        3 { return "    int total = input * 2 + $i;" }
        4 { return "    if (options && options[0]) {" }
        5 { return "        printf(`"%s %d\n`", label, total);" }
        6 { return "    }" }
        7 { return "    return total;" }
        8 { return "}" }
        default { return "" }
    }
}
function Get-MdLine([int]$i) {
    switch ($i % 10) {
        0 { return "## 見出し $i" }
        1 { return "" }
        2 { return "本文の段落です。**強調**と ``code`` と [リンク](https://example.com/$i) を含みます。" }
        3 { return "- 項目 $i の 1 つ目。The quick brown fox." }
        4 { return "- 項目 $i の 2 つ目" }
        5 { return "" }
        6 { return '```js' }
        7 { return "const value$i = $i * 2;" }
        8 { return '```' }
        default { return "" }
    }
}
function New-PerfFile([string]$name, [string]$kind, [int]$lines, [int]$needles = 0) {
    $path = Join-Path $work $name
    $text = New-Object System.Text.StringBuilder
    $every = 0; $placed = 0
    if ($needles) { $every = [Math]::Max(1, [int][Math]::Floor($lines / $needles)) }
    for ($i = 0; $i -lt $lines; $i++) {
        switch ($kind) {
            "js" { $line = Get-JsLine $i }
            "c" { $line = Get-CLine $i }
            "md" { $line = Get-MdLine $i }
            "ascii" { $line = "$i : The quick brown fox jumps over the lazy dog. Pack my box with five dozen liquor jugs ($i)." }
            default { $line = Get-TextLine $i }
        }
        if ($every -gt 0 -and $placed -lt $needles -and ($i % $every) -eq ($every - 1)) { $line += " needle"; $placed++ }
        [void]$text.Append($line).Append("`n")
    }
    [void]$text.Append("ZZEND`n")
    [System.IO.File]::WriteAllText($path, $text.ToString(), (New-Object System.Text.UTF8Encoding($false)))
    # 一度読んでから返す: 書いた直後の 1 回目の読みは OS の側で止まることがある（JS の中身の 10 万行は nem と無関係に約 5.9 秒）
    [void][System.IO.File]::ReadAllBytes($path)
    return $path
}

# ---- nem を起こす・閉じる ----
$script:runNo = 0
$script:launched = New-Object System.Collections.Generic.List[System.Diagnostics.Process]
function Start-Nem([string[]]$files = @(), [string]$profile = "shared") {
    $script:runNo++
    $logPath = Join-Path $tmp ("perf-{0}.log" -f $script:runNo)
    $home1 = Join-Path $tmp ("home-{0}" -f $script:runNo)
    $local = Join-Path $tmp ("local-" + $profile)
    New-Item -ItemType Directory -Force -Path $home1, $local | Out-Null
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $runExe
    $psi.UseShellExecute = $false
    $psi.WorkingDirectory = $work
    foreach ($f in $files) { $psi.ArgumentList.Add($f) }
    $e = $psi.Environment
    $e["NEM_HOME"] = Join-Path $home1 ".nem"
    $e["USERPROFILE"] = $home1
    $e["LOCALAPPDATA"] = $local
    $e["NEM_NO_SHELL_REGISTER"] = "1"
    $e["NEM_NO_CLIPBOARD"] = "1"
    $e["NEM_NO_ACTIVATE"] = "1"
    $e["NEM_SHELL_OFFSCREEN"] = "1"
    $e["NEM_PERF_LOG"] = $logPath
    $stagePath = Join-Path $tmp ("stage-{0}.log" -f $script:runNo)
    $e["NEM_STARTUP_LOG"] = $stagePath
    foreach ($k in "NEM_SOCKET", "NEM_SELFTEST_LIVE_LLM", "NEM_SNAPSHOT", "NEM_SHELL_LOG", "NEM_TEST_HANDOFF") { [void]$e.Remove($k) }
    $p = [System.Diagnostics.Process]::Start($psi)
    $script:launched.Add($p)
    $created = $p.StartTime.ToFileTimeUtc()
    $h = [IntPtr]::Zero
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    while ($h -eq [IntPtr]::Zero -and $sw.ElapsedMilliseconds -lt 15000) {
        if ($p.HasExited) { throw "nem が終わった（exit=$($p.ExitCode)）" }
        $h = [NemPerf]::Find([uint32]$p.Id)
        if ($h -eq [IntPtr]::Zero) { Start-Sleep -Milliseconds 2 }
    }
    if ($h -eq [IntPtr]::Zero) { throw "窓が出ない" }
    return [pscustomobject]@{ P = $p; H = $h; Log = (New-Object NemPerf+Log($logPath)); Created = $created; Stages = $stagePath }
}
function Get-Tree([int]$rootPid) {
    $all = @(Get-CimInstance Win32_Process -Property ProcessId, ParentProcessId, Name)
    $ids = New-Object System.Collections.Generic.List[int]
    $ids.Add($rootPid)
    for ($i = 0; $i -lt $ids.Count; $i++) {
        foreach ($c in $all) { if ($c.ParentProcessId -eq $ids[$i] -and -not $ids.Contains([int]$c.ProcessId) -and $c.Name -like "msedgewebview2*") { $ids.Add([int]$c.ProcessId) } }
    }
    return $ids
}
function Stop-Nem($n) {
    if (-not $n) { return }
    $n.Log.Close()
    if (-not $n.P.HasExited -and $StopMode -eq "close") {
        # 利用者の普通の終了（× と同じ WM_CLOSE）。保存していないバッファがあると終了の確かめが出るので、待っても終わらなければ下で終了する
        [void][NemPerf]::PostMessage($n.H, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
        [void]$n.P.WaitForExit(3000)
    }
    if (-not $n.P.HasExited) {
        if ($StopMode -eq "close") { Write-Host "[perf] WM_CLOSE で終わらないので終了させる（pid $($n.P.Id)）" }
        $n.P.Kill()
        [void]$n.P.WaitForExit(5000)
    }
}

# 1 打（kind K = キー名・T = 確定文字列）。返すのは ms。時間切れは $null
function Send-Key($n, [string]$kind, [string]$text, [int]$timeout = 60000, [string]$title = $null) {
    $push = $n.Log.Send($n.H, $kind, $text, $timeout)
    if ($null -eq $push) { return $null }
    $t = $title
    if (-not $t) { $t = [NullString]::Value }
    $d = $n.Log.WaitDraw($push[0], $t, $timeout)
    if ($null -eq $d) { return $null }
    $script:lastDraw = ($d.End - $d.Begin) / 10000.0
    Start-Sleep -Milliseconds 25   # 前の Present が次の打鍵の描画を待たせないように 1 コマ超あける
    return ($d.End - $push[1]) / 10000.0
}
function Send-Quiet($n, [object[]]$keys) {
    foreach ($k in $keys) {
        if ($k.StartsWith("text:")) { [void](Send-Key $n "T" $k.Substring(5)) } else { [void](Send-Key $n "K" $k) }
    }
}
function Measure-Keys($n, [string]$id, [string]$name, [string[]]$keys, [int]$repeat, [string[]]$before = @(), [string[]]$after = @(), [double]$maxSec = 8, [int]$timeout = 60000) {
    $values = New-Object System.Collections.Generic.List[double]
    $draws = New-Object System.Collections.Generic.List[double]
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    for ($r = 0; $r -lt $repeat; $r++) {
        if ($before.Count) { Send-Quiet $n $before }
        foreach ($k in $keys) {
            if ($k.StartsWith("text:")) { $v = Send-Key $n "T" $k.Substring(5) $timeout } else { $v = Send-Key $n "K" $k $timeout }
            if ($null -ne $v) { $values.Add($v); $draws.Add($script:lastDraw) }
            if ($null -ne $v -and $v -gt 50) { Write-Host ("[perf]   長い 1 打: {0} #{1} {2} = {3:N1} ms（描画 {4:N1}）" -f $id, $values.Count, $k, $v, $script:lastDraw) }
        }
        if ($after.Count) { Send-Quiet $n $after }
        if ($sw.Elapsed.TotalSeconds -gt $maxSec) { break }
    }
    Add-Result $id $name $values.ToArray()
    if ($draws.Count) { Add-Result "$id.draw" "$name（うち描画）" $draws.ToArray() }
}
function Wait-Ready($n, [string]$title = $null) {
    $v = Send-Key $n "K" "C-g" 60000 $title
    if ($null -eq $v) { throw "起動の後の打鍵が処理されない" }
}
function Open-File($n, [string]$id, [string]$name, [string]$leaf) {
    Send-Quiet $n @("C-x", "C-f", "text:$leaf")
    $v = Send-Key $n "K" "RET" 90000 $leaf
    if ($null -ne $v) { Add-Result $id $name @($v) } else { Add-Result $id $name @() }
}

# ---- 場面 ----
function Invoke-Startup {
    foreach ($case in @(@{ id = "startup.empty"; file = $null }, @{ id = "startup.file"; file = "start.js" })) {
        $files = @()
        if ($case.file) { $files = @(New-PerfFile "start.js" "js" 200) }
        if ($AgainOnly -and $case.file) { continue }
        $phases = @("first", "again"); if ($AgainOnly) { $phases = @("again") }
        foreach ($phase in $phases) {
            $count = $AgainCount; if ($phase -eq "first") { $count = 3 }
            if ($phase -eq "again") { $w = Start-Nem $files "warm"; Wait-Ready $w; Start-Sleep -Milliseconds 800; Stop-Nem $w; Start-Sleep -Milliseconds 1200 }
            $firstDraw = @(); $ready = @(); $fileShown = @()
            $stages = [ordered]@{}
            for ($i = 0; $i -lt $count; $i++) {
                $profile = "warm"; if ($phase -eq "first") { $profile = "fresh-$($case.id)-$i" }
                $n = Start-Nem $files $profile
                try {
                    $push = $n.Log.Send($n.H, "K", "C-g", 60000)
                    $d = $null; if ($push) { $d = $n.Log.WaitDraw($push[0], [NullString]::Value, 60000) }
                    $n.Log.Pump()
                    if ($n.Log.Draws.Count) { $firstDraw += ($n.Log.Draws[0].End - $n.Created) / 10000.0 }
                    if ($d) { $ready += ($d.End - $n.Created) / 10000.0 }
                    if ($case.file) {
                        $fd = $n.Log.WaitDraw(0, "start.js", 60000)
                        if ($fd) { $fileShown += ($fd.End - $n.Created) / 10000.0 }
                    }
                    Start-Sleep -Milliseconds 300
                    # 起動の段（NEM_STARTUP_LOG。測定の口を持たない版では空）。打鍵が効くまで 2 秒を超えた回は全部の段を出す
                    $one = @()
                    if (Test-Path -LiteralPath $n.Stages) {
                        foreach ($line in @(Get-Content -LiteralPath $n.Stages)) {
                            $a = $line -split ' '
                            $ms = ([long]$a[1] - $n.Created) / 10000.0
                            if (-not $stages.Contains($a[0])) { $stages[$a[0]] = New-Object System.Collections.Generic.List[double] }
                            $stages[$a[0]].Add($ms)
                            $one += "{0}={1:N0}" -f $a[0], $ms
                        }
                    }
                    if ($d -and (($d.End - $n.Created) / 10000.0) -gt 2000) { Write-Host ("[perf]   遅い回 #{0}: ready={1:N0} {2}" -f $i, (($d.End - $n.Created) / 10000.0), ($one -join " ")) }
                } finally { Stop-Nem $n }
                Start-Sleep -Milliseconds $GapMs
            }
            $label = "2 回目以降"; if ($phase -eq "first") { $label = "初回（空の LOCALAPPDATA）" }
            $what = "空の起動"; if ($case.file) { $what = "200 行の .js を指定した起動" }
            Add-Result "$($case.id).$phase.firstdraw" "$what・$label → 最初の描画の終わり" $firstDraw
            Add-Result "$($case.id).$phase.ready" "$what・$label → 最初の打鍵が画面に出る" $ready
            Write-Host ("[perf]   ready の各回: " + (($ready | ForEach-Object { [Math]::Round($_) }) -join " "))
            if ($case.file) { Add-Result "$($case.id).$phase.fileshown" "$what・$label → ファイルが画面に出る" $fileShown }
            foreach ($k in @($stages.Keys)) { Add-Result "$($case.id).$phase.stage.$k" "$what・$label の段 $k（プロセスの開始から）" $stages[$k].ToArray() }
        }
    }
}

function Invoke-Keys {
    foreach ($kind in "txt", "ascii", "js", "c", "md") {
        if ($KeyKinds.Count -and $KeyKinds -notcontains $kind) { continue }
        $ext = $kind; if ($kind -eq "ascii") { $ext = "txt" }
        $fk = $kind; if ($kind -eq "txt") { $fk = "text" }
        $leaf = "keys-$kind.$ext"
        $path = New-PerfFile $leaf $fk 200
        $n = Start-Nem @($path) "warm"
        try {
            Wait-Ready $n $leaf
            Start-Sleep -Milliseconds 500
            $p = "keys.$kind"
            Measure-Keys $n "$p.type" ".$ext($kind) 文字の入力" @("text:a") 40
            Measure-Keys $n "$p.del" ".$ext($kind) DEL" @("DEL") 30
            Measure-Keys $n "$p.cf" ".$ext($kind) C-f" @("C-f") 30
            Measure-Keys $n "$p.cn" ".$ext($kind) C-n" @("C-n") 40
            Measure-Keys $n "$p.ce" ".$ext($kind) C-e" @("C-e") 20 @("C-a")
            Measure-Keys $n "$p.ja" ".$ext($kind) 日本語の確定の挿入（10 字）" @("text:日本語の確定した文章") 20
            Measure-Keys $n "$p.ret" ".$ext($kind) RET" @("RET") 15
            if ($kind -eq "js" -or $kind -eq "c") {
                Measure-Keys $n "$p.tab" ".$ext($kind) TAB（字下げ）" @("TAB") 20 @("C-n")
                Measure-Keys $n "$p.brace" ".$ext($kind) } （electric の字下げ）" @("text:}") 12 @() @("DEL")
            }
            Measure-Keys $n "$p.mx" ".$ext($kind) M-x の開始" @("M-x") 12 @() @("C-g")
            Measure-Keys $n "$p.mxtab" ".$ext($kind) M-x forw の TAB" @("TAB") 10 @("M-x", "text:forw") @("C-g")
        } finally { Stop-Nem $n }
    }
}

function Invoke-Big {
    foreach ($kind in "txt", "js", "c", "md") {
        $fk = $kind; if ($kind -eq "txt") { $fk = "text" }
        $sizes = @(100000)
        if ($kind -eq "txt" -or $kind -eq "js") { $sizes = @(1000, 10000, 100000) }
        foreach ($lines in $sizes) {
            if ($BigCases.Count -and $BigCases -notcontains "$kind.$lines") { continue }
            $leaf = "big$lines.$kind"
            [void](New-PerfFile $leaf $fk $lines)
            $n = Start-Nem @() "warm"
            try {
                Wait-Ready $n
                Start-Sleep -Milliseconds 800
                $p = "big.$kind.$lines"
                Open-File $n "$p.open" "$lines 行の .$kind を C-x C-f で開いて描く" $leaf
                Start-Sleep -Milliseconds 300
                if ($Budget) { Measure-Keys $n "$p.cv" ".$kind 10 万行 C-v（スクロール）" @("C-v") 5; continue }
                if ($lines -ne 100000 -or $OpenOnly) { continue }
                Measure-Keys $n "$p.ins" ".$kind 10 万行 挿入@先頭" @("text:a") 8
                Measure-Keys $n "$p.del" ".$kind 10 万行 削除@先頭" @("DEL") 8
                Measure-Keys $n "$p.cf" ".$kind 10 万行 C-f" @("C-f") 10
                Measure-Keys $n "$p.cn" ".$kind 10 万行 C-n" @("C-n") 20
                Measure-Keys $n "$p.cv" ".$kind 10 万行 C-v" @("C-v") 10
                Measure-Keys $n "$p.end" ".$kind 10 万行 M->（初回）" @("M->") 1
                Measure-Keys $n "$p.top" ".$kind 10 万行 M-<" @("M-<") 3 @() @("M->")
                Send-Quiet $n @("M-g", "g", "text:50000", "RET")
                Measure-Keys $n "$p.midins" ".$kind 10 万行 挿入@中ほど" @("text:a") 8
                Measure-Keys $n "$p.middel" ".$kind 10 万行 削除@中ほど" @("DEL") 8
                Measure-Keys $n "$p.undo" ".$kind 10 万行 C-x u（挿入の取り消し）" @("u") 3 @("text:a", "C-x")
                Send-Quiet $n @("M-<")
                Measure-Keys $n "$p.isearchstart" ".$kind 10 万行 C-s（開始）" @("C-s") 1
                Measure-Keys $n "$p.isearch" ".$kind 10 万行 C-s の 1 字（末尾の ZZEND を探す）" @("text:Z", "text:Z", "text:E", "text:N", "text:D") 1 @() @() 60
                # 確かめ: 検索で末尾の ZZEND の後ろに居るはず。印を打って保存し、ファイルを見る
                Send-Quiet $n @("RET", "text:@@", "C-x", "C-s")
                $tail = [System.IO.File]::ReadAllText((Join-Path $work $leaf))
                Write-Host ("[perf] 確かめ big.{0}: 末尾が ZZEND@@ = {1}" -f $kind, $tail.TrimEnd("`n").EndsWith("ZZEND@@"))
            } catch { Write-Host "[perf] big.$kind.$lines FAIL: $_" } finally { Stop-Nem $n }
        }
    }
}

# とても長い 1 行（K-DISP-3）。minjs は詰めた JS の形、ja は日本語、ascii は英字。折り返しと横送り（C-x x t）の両方
function New-LongFile([string]$name, [string]$kind, [int]$bytes) {
    $path = Join-Path $work $name
    $unit = switch ($kind) {
        "minjs" { 'var a1=function(x){return x*2+"s"};/*c*/if(a1(3)>4){a1(5)}' }
        "ja" { 'nem は軽快なエディタです。起動は速く、打鍵はすぐ画面に出ます。' }
        "md" { '本文 **強調** と `code` と [リンク](https://example.com/a) と *斜体* の続き。' }
        default { 'The quick brown fox jumps over the lazy dog. ' }
    }
    $n = [int][Math]::Ceiling($bytes / [System.Text.Encoding]::UTF8.GetByteCount($unit))
    $text = (New-Object System.Text.StringBuilder).Insert(0, $unit, $n).Append("`nZZEND`n").ToString()
    [System.IO.File]::WriteAllText($path, $text, (New-Object System.Text.UTF8Encoding($false)))
    [void][System.IO.File]::ReadAllBytes($path)
    return $path
}
function Invoke-Long {
    foreach ($case in @(@("ascii", "txt", 1), @("ascii", "txt", 4), @("ja", "txt", 3), @("minjs", "js", 1), @("minjs", "js", 4), @("md", "md", 1))) {
        $kind = $case[0]; $ext = $case[1]; $mb = $case[2]
        foreach ($mode in "wrap", "trunc") {
            $id = "long.$kind.${mb}mb.$mode"
            if ($BigCases.Count -and $BigCases -notcontains "$kind.$mb.$mode") { continue }
            $leaf = "long-$kind-$mb-$mode.$ext"
            [void](New-LongFile $leaf $kind ($mb * 1MB))
            $n = Start-Nem @() "warm"
            try {
                Wait-Ready $n
                Start-Sleep -Milliseconds 800
                Open-File $n "$id.open" "$mb MB の 1 行（$kind・.$ext・$mode）を開いて描く" $leaf
                Start-Sleep -Milliseconds 300
                if ($OpenOnly) { continue }
                if ($mode -eq "trunc") { Send-Quiet $n @("C-x", "x", "t") }
                Measure-Keys $n "$id.cf" "$id C-f（行頭）" @("C-f") 10
                Measure-Keys $n "$id.ins" "$id 挿入（行頭の近く）" @("text:a") 8
                Measure-Keys $n "$id.del" "$id DEL（行頭の近く）" @("DEL") 8
                if ($mode -eq "wrap") { Measure-Keys $n "$id.cn" "$id C-n" @("C-n") 10; Measure-Keys $n "$id.cv" "$id C-v" @("C-v") 5 }
                Measure-Keys $n "$id.ce" "$id C-e（行末へ）" @("C-e") 1
                Measure-Keys $n "$id.endins" "$id 挿入（行末）" @("text:a") 8
                Measure-Keys $n "$id.enddel" "$id DEL（行末）" @("DEL") 8
                Measure-Keys $n "$id.cb" "$id C-b（行末）" @("C-b") 10
                if ($mode -eq "wrap") { Measure-Keys $n "$id.cp" "$id C-p（行末）" @("C-p") 10 }
                Measure-Keys $n "$id.ca" "$id C-a" @("C-a") 1
            } catch { Write-Host "[perf] $id FAIL: $_" } finally { Stop-Nem $n }
        }
    }
}

function Get-Counts([string]$path) {
    $t = [System.IO.File]::ReadAllText($path)
    return @([regex]::Matches($t, " pin\b").Count, [regex]::Matches($t, " needle\b").Count)
}
function Invoke-Replace {
    foreach ($case in @(@(1000, 100), @(10000, 10), @(10000, 100), @(10000, 1000), @(100000, 10), @(100000, 100))) {
        $lines = $case[0]; $needles = $case[1]
        $leaf = "rep$lines-$needles.txt"
        $path = New-PerfFile $leaf "text" $lines $needles
        $n = Start-Nem @($path) "warm"
        try {
            Wait-Ready $n $leaf
            Start-Sleep -Milliseconds 300
            Send-Quiet $n @("M-%", "text:needle", "RET", "text:pin", "RET")
            $v = Send-Key $n "T" "!" 120000
            $vals = @(); if ($null -ne $v) { $vals = @($v) }
            Add-Result "replace.$lines.$needles" "全置換 $lines 行・$needles 件（! → 描き終わり）" $vals
            Send-Quiet $n @("C-x", "C-s")
            $after = Get-Counts $path
            Send-Quiet $n @("C-x")
            $u = Send-Key $n "K" "u" 120000
            $vals = @(); if ($null -ne $u) { $vals = @($u) }
            Add-Result "replace.$lines.$needles.undo" "全置換 $lines 行・$needles 件の取り消し 1 回" $vals
            Send-Quiet $n @("C-x", "C-s")
            Write-Host ("[perf] 確かめ replace {0} 行 {1} 件: 置換の後 pin={2} needle={3} / 取り消しの後 pin={4} needle={5}" -f $lines, $needles, $after[0], $after[1], (Get-Counts $path)[0], (Get-Counts $path)[1])
        } catch { Write-Host "[perf] replace.$lines.$needles FAIL: $_" } finally { Stop-Nem $n }
    }
}

function Add-Memory($n, [string]$id, [string]$name) {
    $ids = Get-Tree $n.P.Id
    $perf = @(Get-CimInstance Win32_PerfRawData_PerfProc_Process -Property IDProcess, WorkingSetPrivate, PrivateBytes)
    $own = 0.0; $ownC = 0.0; $kid = 0.0; $kidC = 0.0
    foreach ($x in $perf) {
        if ($ids.Contains([int]$x.IDProcess)) {
            if ([int]$x.IDProcess -eq $n.P.Id) { $own += $x.WorkingSetPrivate / 1MB; $ownC += $x.PrivateBytes / 1MB }
            else { $kid += $x.WorkingSetPrivate / 1MB; $kidC += $x.PrivateBytes / 1MB }
        }
    }
    Add-Result "$id.ws" "$name private working set 合計" @($own + $kid) "MB"
    Add-Result "$id.commit" "$name commit 合計" @($ownC + $kidC) "MB"
    Add-Result "$id.own.ws" "$name nem だけ private WS" @($own) "MB"
    Add-Result "$id.own.commit" "$name nem だけ commit" @($ownC) "MB"
    Add-Result "$id.procs" "$name WebView2 の子の数" @($ids.Count - 1) "個"
}
function Invoke-Memory {
    $cases = @(
        @{ id = "mem.empty"; name = "空の起動"; kind = $null; lines = 0 },
        @{ id = "mem.js1k"; name = "1000 行の .js"; kind = "js"; lines = 1000 },
        @{ id = "mem.js100k"; name = "10 万行の .js（末尾まで送った後）"; kind = "js"; lines = 100000 },
        @{ id = "mem.txt100k"; name = "10 万行の .txt"; kind = "text"; lines = 100000 }
    )
    foreach ($c in $cases) {
        $files = @(); $leaf = $null
        if ($c.kind) { $ext = $c.kind; if ($ext -eq "text") { $ext = "txt" }; $leaf = "$($c.id).$ext"; $files = @(New-PerfFile $leaf $c.kind $c.lines) }
        $n = Start-Nem $files "warm"
        try {
            if ($leaf) { Wait-Ready $n $leaf } else { Wait-Ready $n }
            if ($c.id -eq "mem.js100k") { Send-Quiet $n @("M->") }
            Start-Sleep -Seconds 4
            Add-Memory $n $c.id $c.name
            if ($c.id -eq "mem.empty") {
                $ids = Get-Tree $n.P.Id
                $before = @{}; foreach ($i in $ids) { try { $before[$i] = (Get-Process -Id $i).TotalProcessorTime.TotalMilliseconds } catch {} }
                Start-Sleep -Seconds 10
                $own = 0.0; $kid = 0.0
                foreach ($i in $before.Keys) { try { $d = (Get-Process -Id $i).TotalProcessorTime.TotalMilliseconds - $before[$i]; if ($i -eq $n.P.Id) { $own += $d } else { $kid += $d } } catch {} }
                Add-Result "idle.own" "待機中の CPU（10 秒）nem" @($own)
                Add-Result "idle.webview" "待機中の CPU（10 秒）WebView2 の子の合計" @($kid)
            }
        } catch { Write-Host "[perf] $($c.id) FAIL: $_" } finally { Stop-Nem $n }
    }
}

function Invoke-Size {
    # 配布の大きさは起動版の置き先（exe と同じ場所の配るもの）を数える。-Exe が build のときは配る物だけ
    $dir = Split-Path $Exe -Parent
    $total = 0
    foreach ($f in "nem.exe", "nem-agent.exe", "nem-mcp.exe") {
        $p = Join-Path $dir $f
        if (Test-Path -LiteralPath $p) { $len = (Get-Item -LiteralPath $p).Length; $total += $len; Add-Result "size.$f" "$f の大きさ" @($len / 1MB) "MB" }
    }
    $js = (Get-ChildItem -LiteralPath (Join-Path $dir "nem-resources") -Recurse -File | Measure-Object Length -Sum).Sum
    Add-Result "size.js" "同梱の資源（nem-resources）" @($js / 1KB) "KB"
    Add-Result "size.total" "配布の合計（exe 3 本＋資源）" @(($total + $js) / 1MB) "MB"
}

$lockWanted = $true
try {
    foreach ($s in $Select) {
        $lock = Enter-NemLock
        try {
            Measure-Load
            Write-Host ("[perf] == {0} (cpu {1}% / commit の残り {2} GB)" -f $s, $script:cpu, $script:free)
            switch ($s) {
                "startup" { Invoke-Startup }
                "keys" { Invoke-Keys }
                "big" { Invoke-Big }
                "long" { Invoke-Long }
                "replace" { Invoke-Replace }
                "memory" { Invoke-Memory }
                "size" { Invoke-Size }
            }
            Measure-Load
            Write-Host ("[perf] == {0} done (cpu {1}% / commit の残り {2} GB)" -f $s, $script:cpu, $script:free)
        } finally { Exit-NemLock $lock }
        $results | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $OutDir "result.json") -Encoding utf8
    }
} finally {
    foreach ($p in $script:launched) { if (-not $p.HasExited) { $p.Kill(); [void]$p.WaitForExit(3000) } }
    Start-Sleep -Milliseconds 800
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
    Write-Host "[perf] result: $(Join-Path $OutDir 'result.json')"
}
if ($results.Count -eq 0) { Write-Host "FAIL perf: 測った値が 0 件（-BigCases・-KeyKinds の指定が場面に当たらない）"; exit 1 }
if ($Budget) {
    # 予算（ms の中央値の上限）。2026-12-03 の実測（中央値: 最初の描画 305・最初の打鍵 326・10 万行を開く 86〜100・C-v 1.7〜1.9 ms）の 3 倍前後（C-v は絶対値が小さいので 5 倍）の緩い値。揺れる環境で誤検出しないための値で、桁の悪化（描画の取りこぼし・巨大ファイルの O(n^2) など）を捕まえる
    $budgets = [ordered]@{
        "startup.empty.again.firstdraw" = 1000
        "startup.empty.again.ready"    = 1000
        "big.txt.100000.open"          = 400
        "big.txt.100000.cv"            = 10
    }
    # 予算の掛け率（試験用: tests\perf-budget が極端に小さい値で、予算超過が失敗になることを確かめる）
    $scale = 1.0
    if ($env:NEM_PERF_BUDGET_SCALE) { $scale = [double]$env:NEM_PERF_BUDGET_SCALE }
    foreach ($k in @($budgets.Keys)) { $budgets[$k] = $budgets[$k] * $scale }
    $budgetFailed = 0
    foreach ($k in $budgets.Keys) {
        $row = @($results | Where-Object { $_.id -eq $k })[0]
        if (-not $row -or $null -eq $row.median) { Write-Host "FAIL perf-budget ${k}: 測れていない（値なし・時間切れ）"; $budgetFailed++ }
        elseif ([double]$row.median -gt [double]$budgets[$k]) { Write-Host ("FAIL perf-budget {0}: 中央値 {1} ms が予算 {2} ms を超えた" -f $k, $row.median, $budgets[$k]); $budgetFailed++ }
        else { Write-Host ("PASS perf-budget {0}: 中央値 {1} ms <= 予算 {2} ms" -f $k, $row.median, $budgets[$k]) }
    }
    if ($budgetFailed) { exit 1 }
    Write-Host "perf-budget: すべて予算内"
}
