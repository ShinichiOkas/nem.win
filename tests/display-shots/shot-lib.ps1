# 実機の撮影の共通部品（dot-source して使う）。nem.exe を試験の形（画面の外・前面もキー入力も取らない・NEM_SNAPSHOT）で起こし、
# 窓へ PostMessage（合成のマウス・文字）を送り、描いた絵（スワップチェーンのバックバッファを中で BMP に書いたもの。
# PrintWindow・画面の写しではない。エコー・モードラインも写る）を段ごとに取り、画素の数で比べる。
# SendInput・SendKeys・keybd_event・SetCursorPos・mouse_event は使わない。起こしたプロセスだけを終わらせる。
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.IO;
using System.Runtime.InteropServices;
public static class NemShotWin {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc p, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll", EntryPoint="PostMessageW")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  public static IntPtr Find(uint pid) {
    IntPtr found = IntPtr.Zero;
    EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p); if (p == pid && IsWindowVisible(h)) { found = h; return false; } return true; }, IntPtr.Zero);
    return found;
  }
  [DllImport("user32.dll", EntryPoint="SendMessageTimeoutW")] public static extern IntPtr SendMessageTimeout(IntPtr h, uint m, IntPtr w, IntPtr l, uint flags, uint timeoutMs, out IntPtr result);
  // WM_NULL を送り、窓のスレッドがメッセージの取り出しまで来たら戻る（応答が止まっていれば timeoutMs で戻る）。SMTO_BLOCK|SMTO_ABORTIFHUNG
  public static bool Idle(IntPtr h, uint timeoutMs) { IntPtr r; return SendMessageTimeout(h, 0, IntPtr.Zero, IntPtr.Zero, 3, timeoutMs, out r) != IntPtr.Zero; }
  public static IntPtr Lp(int x, int y) { return (IntPtr)(((y & 0xFFFF) << 16) | (x & 0xFFFF)); }
}
// 32 ビットの BMP（上から下。NEM_SNAPSHOT の書き方）
public class NemBmp {
  public int W, H; public byte[] D;
  public static NemBmp Load(string path) {
    byte[] b;
    try { using (var fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) { b = new byte[fs.Length]; int n = 0; while (n < b.Length) { int r = fs.Read(b, n, b.Length - n); if (r <= 0) break; n += r; } if (n != b.Length) return null; } }
    catch (Exception) { return null; }   // 書き込みの最中・差し替えの最中（共有違反・アクセス拒否・ファイルなし）は「まだ読めない」。例外で台本を落とさない
    if (b.Length < 54 || b[0] != 0x42 || b[1] != 0x4D) return null;
    int off = BitConverter.ToInt32(b, 10), w = BitConverter.ToInt32(b, 18), h = -BitConverter.ToInt32(b, 22);
    if (w <= 0 || h <= 0 || b.Length != off + (long)w * h * 4) return null;   // 書きかけ
    var o = new NemBmp { W = w, H = h, D = new byte[(long)w * h * 4] };
    Array.Copy(b, off, o.D, 0, o.D.Length);
    return o;
  }
  public int Px(int x, int y) { int i = (y * W + x) * 4; return (D[i + 2] << 16) | (D[i + 1] << 8) | D[i]; }
  static bool Near(int a, int b, int tol) { return Math.Abs(((a >> 16) & 255) - ((b >> 16) & 255)) <= tol && Math.Abs(((a >> 8) & 255) - ((b >> 8) & 255)) <= tol && Math.Abs((a & 255) - (b & 255)) <= tol; }
  public int Count(int x0, int y0, int x1, int y1, int rgb, int tol) {
    int c = 0;
    for (int y = Math.Max(0, y0); y < Math.Min(H, y1); y++) for (int x = Math.Max(0, x0); x < Math.Min(W, x1); x++) if (Near(Px(x, y), rgb, tol)) c++;
    return c;
  }
  public int Diff(NemBmp o, int x0, int y0, int x1, int y1) {
    if (o == null || o.W != W || o.H != H) return int.MaxValue;
    int c = 0;
    for (int y = Math.Max(0, y0); y < Math.Min(H, y1); y++) for (int x = Math.Max(0, x0); x < Math.Min(W, x1); x++) if (Px(x, y) != o.Px(x, y)) c++;
    return c;
  }
  // 暗い所と明るい所の差が大きい画素（字）の数。背景色 bg から tol を超えて違う画素
  public int NotBg(int x0, int y0, int x1, int y1, int bg, int tol) {
    int c = 0;
    for (int y = Math.Max(0, y0); y < Math.Min(H, y1); y++) for (int x = Math.Max(0, x0); x < Math.Min(W, x1); x++) if (!Near(Px(x, y), bg, tol)) c++;
    return c;
  }
}
"@

$script:NemShotTmpRoot = $null
. (Join-Path $PSScriptRoot "..\..\scripts\lib\remove-nem-tree.ps1")   # Remove-NemTree（junction を残したまま木を消さない）
if (-not (Get-Command Enter-NemLock -ErrorAction SilentlyContinue)) { . (Join-Path $PSScriptRoot "..\..\scripts\lock.ps1") }

. (Join-Path $PSScriptRoot "..\..\scripts\lib\clear-stale-shots.ps1")   # Clear-NemStaleShots（更新から 2 時間以上たち中のプロセスが無い nemshot-* だけを Remove-NemTree で消す）
$null = Clear-NemStaleShots

function Start-NemShot {
    param([string]$Exe, [string]$Init, [string]$Theme = "light", [hashtable]$Env = @{}, [hashtable]$Files = @{}, [int]$Scale = 100)
    # 順番待ち（この PC の資源）を先に取る。待つ間に例外（時間切れ）になっても、環境変数も一時フォルダもまだ触っていない。
    # 取った後は、どこで失敗しても環境変数を戻し・起こしたプロセスを終わらせ・ロックと一時フォルダを返す（try/finally）。
    $lock = Enter-NemLock
    $name = $null; $tmp = $null; $p = $null; $ok = $false
    $saved = @{}
    try {
        $name = "nemshot-" + $PID + "-" + [guid]::NewGuid().ToString("N").Substring(0, 8)
        $tmp = Join-Path ([System.IO.Path]::GetTempPath()) $name
        New-Item -ItemType Directory -Force -Path (Join-Path $tmp "nemhome"), (Join-Path $tmp "local") | Out-Null
        $utf8 = New-Object System.Text.UTF8Encoding($false)
        # Files の名前は一時の置き場からの相対（サブフォルダ可）。内容と Env の値の {TMP} は、その置き場の絶対パス（/ 区切り）に置き換わる
        $tmpSlash = $tmp.Replace('\', '/')
        foreach ($k in $Files.Keys) {
            $dest = Join-Path $tmp $k
            New-Item -ItemType Directory -Force -Path (Split-Path $dest -Parent) | Out-Null
            [System.IO.File]::WriteAllText($dest, $Files[$k].Replace("{TMP}", $tmpSlash), $utf8)
        }
        [System.IO.File]::WriteAllText((Join-Path $tmp "nemhome\init.js"), $Init.Replace("{TMP}", $tmp.Replace('\', '/')), $utf8)
        $bmp = Join-Path $tmp "shot.bmp"
        $envs = @{ NEM_HOME = (Join-Path $tmp "nemhome"); USERPROFILE = $tmp; LOCALAPPDATA = (Join-Path $tmp "local"); NEM_NO_SHELL_REGISTER = "1"
            NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1"; NEM_SNAPSHOT = $bmp; NEM_SHELL_THEME = $Theme; NEM_TEST_SCALE = [string]$Scale }
        foreach ($k in $Env.Keys) { $envs[$k] = ([string]$Env[$k]).Replace("{TMP}", $tmp) }
        try {
            foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
            $p = Start-Process -FilePath $Exe -WorkingDirectory $tmp -PassThru
            $null = $p.Handle
        } finally {
            foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }   # 設定の途中で失敗しても、設定した分は必ず戻す
        }
        $h = [IntPtr]::Zero
        # 窓が出るまで最大 30 秒（負荷の下の起動を見込む）
        for ($i = 0; $i -lt 600 -and $h -eq [IntPtr]::Zero; $i++) { Start-Sleep -Milliseconds 50; if ($p.HasExited) { break }; $h = [NemShotWin]::Find([uint32]$p.Id) }
        $ok = $true
        return [pscustomobject]@{ Process = $p; Hwnd = $h; Tmp = $tmp; Bmp = $bmp; Lock = $lock; Name = $name }
    } finally {
        if (-not $ok) {   # 失敗: この関数が起こした物だけ片付ける
            if ($p -and -not $p.HasExited) { try { $p.Kill(); $p.WaitForExit(5000) | Out-Null } catch {} }
            Exit-NemLock $lock
            if ($tmp) { $null = Remove-NemTree $tmp -Retry 20 -DelayMs 500 }
        }
    }
}

# この窓（nem.exe）の WebView2 の子（msedgewebview2.exe。利用者データの置き場がこの一時フォルダの下）。コマンドラインに一意の一時の名前を持つ物だけ
function Get-NemShotWebViewProcs($s) {
    if (-not $s.Name) { return @() }
    return @(Get-CimInstance -ClassName Win32_Process -Filter "Name = 'msedgewebview2.exe'" -ErrorAction SilentlyContinue |
        Where-Object { $_.CommandLine -and $_.CommandLine.Contains($s.Name) })
}

function Stop-NemShot($s) {
    if ($s.Process -and -not $s.Process.HasExited) {
        if ($s.Hwnd -ne [IntPtr]::Zero) { [NemShotWin]::PostMessage($s.Hwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
        if (-not $s.Process.WaitForExit(4000)) { $s.Process.Kill(); $s.Process.WaitForExit(5000) | Out-Null }   # この台本が起こした窓だけ
    }
    # nem.exe の終了の後も、WebView2 の子が利用者データ（この一時フォルダの local\）を握っていることがある。自然に終わるのを待ち、残れば
    # この一時の名前のコマンドラインを持つ子だけを終わらせ、再試行つきで消す（junction は先に外す）
    $until = [DateTime]::UtcNow.AddSeconds(6)
    while ([DateTime]::UtcNow -lt $until -and @(Get-NemShotWebViewProcs $s).Count -gt 0) { Start-Sleep -Milliseconds 200 }
    foreach ($w in @(Get-NemShotWebViewProcs $s)) { try { Stop-Process -Id $w.ProcessId -Force -ErrorAction Stop } catch {} }
    Exit-NemLock $s.Lock
    $gone = Remove-NemTree $s.Tmp -Retry 20 -DelayMs 500
    if (-not $gone) { Write-Host "WARN: 撮影の一時フォルダを消せなかった（握っているプロセスが残っている）: $($s.Tmp)" }
}
# 描いた絵が落ち着くまで待って（同じ絵が 2 回続き、かつ $Ready が真）取る。起動の直後は JS の init.js が済むまで別の絵（*scratch*）で
# 落ち着くので、$Ready（絵を受けて真偽を返す。既定: 本文に字がある）が真になるまで待つ。無ければ最後の絵（または $null）
function Get-NemBmp($s, [int]$SettleMs = 500, [int]$TimeoutMs = 30000, [scriptblock]$Ready = $null) {
    # 先に、窓のスレッドがメッセージの取り出しまで来るのを待つ（WM_NULL の同期送り。負荷・JS の往復で詰まっている最中の絵を取らない。最大 5 秒）
    if ($s.Hwnd -ne [IntPtr]::Zero) { $null = [NemShotWin]::Idle($s.Hwnd, 5000) }
    $until = [DateTime]::UtcNow.AddMilliseconds($TimeoutMs)
    $prev = $null
    $last = $null
    while ([DateTime]::UtcNow -lt $until) {
        Start-Sleep -Milliseconds $SettleMs
        $b = [NemBmp]::Load($s.Bmp)
        if ($b) { $last = $b }
        if ($b -and $prev -and $b.Diff($prev, 0, 0, $b.W, $b.H) -eq 0) {
            if (-not $Ready -or (& $Ready $b)) { return $b }
        }
        $prev = $b
    }
    return $last
}

function Save-NemPng($b, [string]$Png) {
    $bm = New-Object System.Drawing.Bitmap($b.W, $b.H, [System.Drawing.Imaging.PixelFormat]::Format32bppRgb)
    $r = New-Object System.Drawing.Rectangle(0, 0, $b.W, $b.H)
    $d = $bm.LockBits($r, [System.Drawing.Imaging.ImageLockMode]::WriteOnly, $bm.PixelFormat)
    [System.Runtime.InteropServices.Marshal]::Copy($b.D, 0, $d.Scan0, $b.D.Length)
    $bm.UnlockBits($d)
    $bm.Save($Png, [System.Drawing.Imaging.ImageFormat]::Png)
    $bm.Dispose()
}

# 合成のマウス（PostMessage）。kind: down|up|move|dbl。ボタンは左
function Send-NemMouse($s, [string]$Kind, [int]$X, [int]$Y, [bool]$Held = $false) {
    $lp = [NemShotWin]::Lp($X, $Y)
    switch ($Kind) {
        "down" { [NemShotWin]::PostMessage($s.Hwnd, 0x0201, [IntPtr]1, $lp) | Out-Null }
        "up"   { [NemShotWin]::PostMessage($s.Hwnd, 0x0202, [IntPtr]0, $lp) | Out-Null }
        "move" { [NemShotWin]::PostMessage($s.Hwnd, 0x0200, $(if ($Held) { [IntPtr]1 } else { [IntPtr]0 }), $lp) | Out-Null }
        "dbl"  { [NemShotWin]::PostMessage($s.Hwnd, 0x0203, [IntPtr]1, $lp) | Out-Null }
    }
    Start-Sleep -Milliseconds 40
}

function Send-NemChars($s, [string]$Text) {
    foreach ($c in $Text.ToCharArray()) { [NemShotWin]::PostMessage($s.Hwnd, 0x0102, [IntPtr][int]$c, [IntPtr]1) | Out-Null; Start-Sleep -Milliseconds 15 }
    Start-Sleep -Milliseconds 300
}

# モードラインの帯: 下（エコーの行）から上へ、左端の画素が背景と違う最初の行が帯の下端、そこから上へ背景に戻る手前までが帯。
# 戻り値は帯の上端・下端・中ほどの y と、エコー行の上端の y（左端 x=2 は本文の字・カーソルより左なので、本文では背景のまま）
function Get-NemLayout($b) {
    $bg = $b.Px(2, $b.H - 1)
    $y = $b.H - 1
    while ($y -gt 0 -and $b.Px(2, $y) -eq $bg) { $y-- }
    $modeBottom = $y
    $top = $modeBottom
    while ($top -gt 0 -and $b.Px(2, $top - 1) -ne $bg) { $top-- }
    return [pscustomobject]@{ Bg = $bg; ModeTop = $top; ModeBottom = $modeBottom; ModeMid = [int](($top + $modeBottom) / 2); EchoTop = $modeBottom + 1 }
}