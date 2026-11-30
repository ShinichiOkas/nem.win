# nem.exe を起こし、キー列を窓へ送って PNG に撮る（out/snapshot.png）。
# 人の目視に回さない: 撮った画像をエージェントが Read して確かめる。
#   使い方: powershell -NoProfile -ExecutionPolicy Bypass -File scripts\snapshot.ps1 [-Exe <nem.exe>] [-Out <png>]
#             [-File <開くファイル>] [-Keys 'C-x 2','C-e' | -Command <M-x で呼ぶ名前>]
#   -Keys は空白区切りのキー（C- M- S- の前置き、SPC RET TAB ESC DEL <f1> <f3> <f4> <up> <down> <left> <right> <home> <end>
#   <prior> <next> <deletechar>、1 文字）。
#   'text:abc' の要素は文字としてそのまま打つ（空白も文字になる）。'sleep:2000' はその間（ミリ秒）待つ（子の出力を待つとき）。
#   窓の操作の要素（どれも nem の窓へメッセージを送るだけで、利用者のマウスや前面の窓には触れない）:
#     'close'（閉じるボタン＝WM_CLOSE）・'sysclose'（Alt+F4・タスクバーの「閉じる」＝WM_SYSCOMMAND SC_CLOSE）
#     'close-preview'（プレビューの窓の閉じるボタン）・'windows'（この nem の主窓とプレビューの窓の数と、生きているかを出す）
#     'minimize'（主窓を最小化する）・'state'（主窓が最小化されているかを出す）
#     'queryendsession'・'queryendsession:logoff'・'queryendsession:closeapp'（WM_QUERYENDSESSION を送り、返り値と OS に登録した理由を出す）
#     'endsession:cancel'・'endsession:end'（WM_ENDSESSION）。どれも nem の窓へのメッセージだけで、実際のシャットダウンは起こさない
#     'click:桁,行'・'rclick:桁,行'（左・右ボタンの押下と解放）・'wheel:桁,行,delta'（delta は 1 目盛り 120。正は奥へ＝上へ）。
#     桁は格子の左端からの小数（'click:3.2,0' は 3 桁目の字の左寄り）、行は画面の行（0 始まり。下の 1 行はミニバッファ）。
#     利用者のマウスは動かさない（実入力は注入せず、nem の窓へメッセージを送る）
#     フレーム（OS の窓）が複数のとき: 打鍵はいまのフレームの窓へ送る（実機の打鍵は焦点の窓に届く）。
#     'frames'（フレームの窓の一覧: 番号は見つけた順・タイトル・いまのフレームか・前面か）
#     'frame:N'（N 番の窓に WM_SETFOCUS を送る＝利用者がその窓へ移った）・'close:N'（N 番の窓の閉じるボタン）
#     撮影はいまのフレームを -Out に、2 枚以上なら各フレームを <Out>.fN.png にも撮る。
#   撮影の nem は前面もキー入力も取らず、ほかの窓の下に出る（利用者がそのとき打った字が撮影の窓に入らないように。
#   NEM_SNAPSHOT_PNG を立てた起動の nem の動き）。撮影の後に、撮影の窓が前面になっていたかを出す。
#   実入力（SendKeys・keybd_event）は前面の別の窓へ漏れるので使わない。PostMessage で nem の窓へだけ送り、
#   修飾キーは入力状態を nem のスレッドにつないで SetKeyboardState で立てる。
#   -NoWait は修飾の無いキーと text: に使う（nem が読むのが後になると、修飾キーの入力状態はもう戻している）。
#   画面が消えている・窓が隠れていると窓の面は更新されず、写しは白くなる。そのときは nem にいまのコマを画面外の PNG へ描かせる
#   （NEM_SNAPSHOT_PNG とメッセージ "nem.snapshot"。タイトルバーは写らない）。
param(
    [string]$Exe = "",
    [string]$Out = "",
    [string]$File = "",
    [string[]]$Keys = @(),
    [string]$Command = "find-file",
    [int]$SettleMs = 1500,
    [switch]$NoWait   # 起動の完了を待たず、窓が出たらすぐ打鍵を送る（起動の直後に打つ利用者の再現）
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrEmpty($Out)) { $Out = Join-Path $root "out\snapshot.png" }

# exe の探し方: 引数 > 置き先（AGENT_INSTALL_DIR > ~/.local/bin）> build
#   置き先を先にする: build の exe を起こすと、ファイルの関連付け（HKCU）が build を指す。
if ([string]::IsNullOrEmpty($Exe)) {
    $cands = @()
    if ($env:AGENT_INSTALL_DIR) { $cands += (Join-Path $env:AGENT_INSTALL_DIR "nem.exe") }
    $cands += (Join-Path $env:USERPROFILE ".local\bin\nem.exe")
    $cands += (Join-Path $root "build\Release\nem.exe")
    $cands += (Join-Path $root "build\nem.exe")
    foreach ($c in $cands) { if (Test-Path -LiteralPath $c) { $Exe = $c; break } }
}
if ([string]::IsNullOrEmpty($Exe) -or -not (Test-Path -LiteralPath $Exe)) {
    Write-Host "[snapshot] FAIL: nem.exe not found (build first: install.bat)"
    exit 1
}

Add-Type -AssemblyName System.Drawing
Add-Type -Namespace NemSnap -Name Native -MemberDefinition @"
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);
[DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint nFlags);
[DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
[DllImport("user32.dll", CharSet = CharSet.Unicode, EntryPoint = "PostMessageW")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr GetPropW(IntPtr hWnd, string name);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern uint RegisterWindowMessageW(string name);
[DllImport("user32.dll")] public static extern IntPtr SendMessageTimeoutW(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam, uint flags, uint timeout, out IntPtr result);
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
[DllImport("user32.dll")] public static extern bool AttachThreadInput(uint idAttach, uint idAttachTo, bool fAttach);
[DllImport("user32.dll")] public static extern bool GetKeyboardState(byte[] state);
[DllImport("user32.dll")] public static extern bool SetKeyboardState(byte[] state);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern short VkKeyScanW(char ch);
[DllImport("user32.dll")] public static extern uint MapVirtualKeyW(uint code, uint mapType);
[DllImport("user32.dll")] public static extern bool PeekMessage(out MSG msg, IntPtr hWnd, uint min, uint max, uint remove);
[DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowExW(IntPtr parent, IntPtr after, string className, string title);
[DllImport("user32.dll")] public static extern bool IsIconic(IntPtr hWnd);
[DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hWnd);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassNameW(IntPtr hWnd, System.Text.StringBuilder name, int count);
[DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr hWnd, System.Text.StringBuilder text, int count);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr hWnd, ref POINT point);
[DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr context);
public struct POINT { public int X, Y; }
[DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)] public static extern bool ShutdownBlockReasonQuery(IntPtr hWnd, System.Text.StringBuilder buffer, ref uint length);
public struct RECT { public int Left, Top, Right, Bottom; }
public struct MSG { public IntPtr hwnd; public uint message; public IntPtr wParam; public IntPtr lParam; public uint time; public int x; public int y; }
"@

function Send-Text([string]$text) {
    foreach ($ch in $text.ToCharArray()) {
        # 空白は実機と同じくキーで送る。NemWin は SPC を WM_KEYDOWN で受けるため、WM_CHAR だけの空白は端末や本文に入らない。
        if ($ch -eq ' ') { Send-Key 'SPC'; continue }
        [NemSnap.Native]::PostMessage($script:hwnd, [uint32]0x102, [IntPtr][int]$ch, [IntPtr]1) | Out-Null
        Start-Sleep -Milliseconds 20
    }
}

function Wait-Processed {
    $result = [IntPtr]::Zero
    [NemSnap.Native]::SendMessageTimeoutW($script:hwnd, [uint32]0, [IntPtr]::Zero, [IntPtr]::Zero, [uint32]0, [uint32]5000, [ref]$result) | Out-Null
}

# この nem のプロセスのプレビューの窓（クラス NemWinPreview）。他のプロセス（利用者の nem）の窓は数えない。
function Get-PreviewWindows {
    $found = @()
    $after = [IntPtr]::Zero
    while ($true) {
        $after = [NemSnap.Native]::FindWindowExW([IntPtr]::Zero, $after, "NemWinPreview", [NullString]::Value)
        if ($after -eq [IntPtr]::Zero) { break }
        $owner = [uint32]0
        [NemSnap.Native]::GetWindowThreadProcessId($after, [ref]$owner) | Out-Null
        if ($owner -eq $script:process.Id) { $found += $after }
    }
    return ,$found
}

# この nem のフレームの窓（見えているもの）。番号は見つけた順で、閉じた窓の番号は使い回さない
function Get-FrameWindows {
    $after = [IntPtr]::Zero
    while ($true) {
        $after = [NemSnap.Native]::FindWindowExW([IntPtr]::Zero, $after, $script:frameClass, [NullString]::Value)
        if ($after -eq [IntPtr]::Zero) { break }
        $owner = [uint32]0
        [NemSnap.Native]::GetWindowThreadProcessId($after, [ref]$owner) | Out-Null
        if ($owner -eq $script:process.Id -and [NemSnap.Native]::IsWindowVisible($after) -and -not $script:knownFrames.Contains($after)) {
            $script:knownFrames.Add($after)
        }
    }
    return @($script:knownFrames | Where-Object { [NemSnap.Native]::IsWindowVisible($_) })
}

# 打鍵の宛て先をいまのフレームの窓にする
function Select-CurrentFrame {
    $message = [NemSnap.Native]::RegisterWindowMessageW("nem.currentFrame")
    foreach ($w in @(@($script:hwnd) + (Get-FrameWindows))) {
        $result = [IntPtr]::Zero
        $sent = [NemSnap.Native]::SendMessageTimeoutW($w, $message, [IntPtr]::Zero, [IntPtr]::Zero, [uint32]0, [uint32]5000, [ref]$result)
        if ($sent -ne [IntPtr]::Zero -and $result -ne [IntPtr]::Zero) { $script:hwnd = $result; break }
    }
    Get-FrameWindows | Out-Null
}

# 撮影の窓が前面になっていないか（どのフレームもプレビューも）
function Test-Foreground {
    $front = [NemSnap.Native]::GetForegroundWindow()
    $owner = [uint32]0
    [NemSnap.Native]::GetWindowThreadProcessId($front, [ref]$owner) | Out-Null
    if ($owner -eq $script:process.Id -and -not $script:tookForeground) {
        $script:tookForeground = $true
        Write-Host "[snapshot] FOREGROUND: a nem window ('$(Get-Title $front)') became foreground; last element: $script:lastElement"
    }
}

function Get-Title([IntPtr]$w) {
    $text = New-Object System.Text.StringBuilder 512
    [NemSnap.Native]::GetWindowTextW($w, $text, 512) | Out-Null
    return $text.ToString()
}

function Invoke-FrameToken([string]$token) {
    if ($token -eq 'frames') {
        $visible = Get-FrameWindows
        $list = foreach ($w in $visible) {
            $n = $script:knownFrames.IndexOf($w) + 1
            "#$n '$(Get-Title $w)'$(if ($w -eq $script:hwnd) { ' current' })$(if ([NemSnap.Native]::GetForegroundWindow() -eq $w) { ' FOREGROUND' })"
        }
        Write-Host "[snapshot] frames: $($visible.Count) [$($list -join '; ')]"
        return $true
    }
    if ($token -notmatch '^(frame|close):(\d+)$') { return $false }
    $kind = $Matches[1]; $target = $script:knownFrames[[int]$Matches[2] - 1]
    if ($kind -eq 'frame') { Send-MessageTo $target 0x7 0 0 }   # WM_SETFOCUS
    else { [NemSnap.Native]::PostMessage($target, [uint32]0x10, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
    Start-Sleep -Milliseconds 300
    return $true
}

function Send-MessageTo([IntPtr]$w, [uint32]$message, [long]$wParam, [long]$lParam) {
    $result = [IntPtr]::Zero
    [NemSnap.Native]::SendMessageTimeoutW($w, $message, [IntPtr]$wParam, [IntPtr]$lParam, [uint32]0, [uint32]5000, [ref]$result) | Out-Null
}

# メッセージを送って返り値を返す（nem が応えなければ例外）
function Send-Message([uint32]$message, [long]$wParam, [long]$lParam) {
    $result = [IntPtr]::Zero
    $sent = [NemSnap.Native]::SendMessageTimeoutW($script:hwnd, $message, [IntPtr]$wParam, [IntPtr]$lParam, [uint32]0, [uint32]5000, [ref]$result)
    if ($sent -eq [IntPtr]::Zero) { throw "message 0x$($message.ToString('X')) was not answered" }
    return [long]$result
}

# OS に登録されている「終了を止める理由」。無ければ (none)、読めなければエラー番号
function Get-BlockReason {
    $buffer = New-Object System.Text.StringBuilder 512
    $length = [uint32]512
    if ([NemSnap.Native]::ShutdownBlockReasonQuery($script:hwnd, $buffer, [ref]$length)) { return $buffer.ToString() }
    return "(none; error $([System.Runtime.InteropServices.Marshal]::GetLastWin32Error()))"
}

# 格子の位置（桁は小数・行は整数）をクライアント座標の画素にする。1 マスの大きさは nem に尋ねる（"nem.cell"）
function Get-CellPoint([double]$column, [int]$row) {
    $packed = Send-Message ([NemSnap.Native]::RegisterWindowMessageW("nem.cell")) 0 0
    if ($packed -eq 0) { throw "nem did not answer nem.cell (older nem.exe?)" }
    $cellWidth = ($packed -shr 32) / 1000.0
    $cellHeight = ($packed -band 0xFFFFFFFFL) / 1000.0
    return @([int][Math]::Floor($column * $cellWidth), [int][Math]::Floor(($row + 0.5) * $cellHeight))
}

function Join-Point([int]$x, [int]$y) { return [long]((([long]$y -band 0xFFFF) -shl 16) -bor ([long]$x -band 0xFFFF)) }

# マウスの要素。扱ったら $true
function Invoke-MouseToken([string]$token) {
    if ($token -notmatch '^(click|rclick|wheel):(.+)$') { return $false }
    $kind = $Matches[1]
    $parts = $Matches[2] -split ','
    $client = Get-CellPoint ([double]::Parse($parts[0], [System.Globalization.CultureInfo]::InvariantCulture)) ([int]$parts[1])
    if ($kind -eq 'wheel') {
        # WM_MOUSEWHEEL の座標は画面のもの。nem と同じ画素（モニターごとの DPI）で変える
        $previous = [NemSnap.Native]::SetThreadDpiAwarenessContext([IntPtr](-4))
        $point = New-Object NemSnap.Native+POINT
        $point.X = $client[0]; $point.Y = $client[1]
        [NemSnap.Native]::ClientToScreen($script:hwnd, [ref]$point) | Out-Null
        [NemSnap.Native]::SetThreadDpiAwarenessContext($previous) | Out-Null
        $wParam = [long]([int]$parts[2]) -shl 16
        [NemSnap.Native]::PostMessage($script:hwnd, [uint32]0x20A, [IntPtr]$wParam, [IntPtr](Join-Point $point.X $point.Y)) | Out-Null
    } else {
        $down, $up, $held = if ($kind -eq 'click') { 0x201, 0x202, 1 } else { 0x204, 0x205, 2 }
        $lParam = [IntPtr](Join-Point $client[0] $client[1])
        [NemSnap.Native]::PostMessage($script:hwnd, [uint32]$down, [IntPtr]$held, $lParam) | Out-Null
        [NemSnap.Native]::PostMessage($script:hwnd, [uint32]$up, [IntPtr]::Zero, $lParam) | Out-Null
    }
    Wait-Processed
    Start-Sleep -Milliseconds 200   # 描き直し（次の要素は描いた画面を指す）
    return $true
}

# 窓の操作の要素。扱ったら $true
function Invoke-WindowToken([string]$token) {
    switch -Exact ($token) {
        'close'    { [NemSnap.Native]::PostMessage($script:hwnd, [uint32]0x10, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
        'sysclose' { [NemSnap.Native]::PostMessage($script:hwnd, [uint32]0x112, [IntPtr]0xF060, [IntPtr]::Zero) | Out-Null }
        'close-preview' {
            $pv = Get-PreviewWindows
            if ($pv.Count -eq 0) { Write-Host "[snapshot] close-preview: no preview window" }
            else { [NemSnap.Native]::PostMessage($pv[0], [uint32]0x10, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null }
        }
        'windows' {
            $script:process.Refresh()
            Write-Host "[snapshot] windows: running=$(-not $script:process.HasExited) previews=$((Get-PreviewWindows).Count)"
            return $true
        }
        'minimize' { [NemSnap.Native]::ShowWindow($script:hwnd, 7) | Out-Null }   # SW_SHOWMINNOACTIVE
        'state' { Write-Host "[snapshot] state: minimized=$([NemSnap.Native]::IsIconic($script:hwnd))"; return $true }
        'queryendsession' { Write-Host "[snapshot] $token -> $(Send-Message 0x11 0 0); block reason: $(Get-BlockReason)" }
        'queryendsession:logoff' { Write-Host "[snapshot] $token -> $(Send-Message 0x11 0 0x80000000L); block reason: $(Get-BlockReason)" }
        'queryendsession:closeapp' { Write-Host "[snapshot] $token -> $(Send-Message 0x11 0 1); block reason: $(Get-BlockReason)" }
        'endsession:cancel' { Send-Message 0x16 0 0 | Out-Null; Write-Host "[snapshot] $token; block reason: $(Get-BlockReason)" }
        'endsession:end' { Send-Message 0x16 1 0 | Out-Null; Write-Host "[snapshot] $token sent" }
        default { return $false }
    }
    # 処理を終えるまで待つ（閉じて終わる場合は、プロセスが消えるのを少し待つ）
    Start-Sleep -Milliseconds 150
    Wait-Processed
    Start-Sleep -Milliseconds 250
    return $true
}

function Send-Key([string]$token) {
    $ctrl = $false; $meta = $false; $shift = $false
    $name = $token
    while ($name.Length -gt 2 -and $name.Substring(1, 1) -eq '-') {
        switch -CaseSensitive ($name.Substring(0, 1)) {
            'C' { $ctrl = $true }
            'M' { $meta = $true }
            'S' { $shift = $true }
            default { throw "unknown modifier in '$token'" }
        }
        $name = $name.Substring(2)
    }
    $named = @{ 'SPC' = 0x20; 'RET' = 0x0D; 'TAB' = 0x09; 'ESC' = 0x1B; 'DEL' = 0x08; '<f1>' = 0x70; '<f3>' = 0x72; '<f4>' = 0x73
                '<left>' = 0x25; '<up>' = 0x26; '<right>' = 0x27; '<down>' = 0x28
                '<home>' = 0x24; '<end>' = 0x23; '<prior>' = 0x21; '<next>' = 0x22; '<deletechar>' = 0x2E }
    if ($named.ContainsKey($name)) {
        $vk = $named[$name]
    } elseif ($name.Length -eq 1) {
        $r = [NemSnap.Native]::VkKeyScanW([char]$name)
        if ($r -eq -1) { throw "no key for '$name'" }
        $vk = $r -band 0xFF
        if (($r -shr 8) -band 1) { $shift = $true }
    } else { throw "unknown key '$token'" }

    $scan = [NemSnap.Native]::MapVirtualKeyW([uint32]$vk, 0)
    $down = [long]1 -bor ([long]$scan -shl 16)
    $downMsg = 0x100; $upMsg = 0x101
    if ($meta) { $down = $down -bor 0x20000000; $downMsg = 0x104; $upMsg = 0x105 }
    $up = $down -bor 0xC0000000L

    $state = New-Object byte[] 256
    [NemSnap.Native]::GetKeyboardState($state) | Out-Null
    foreach ($m in 0x10, 0x11, 0x12, 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5) { $state[$m] = 0 }
    if ($shift) { $state[0x10] = 0x80; $state[0xA0] = 0x80 }
    if ($ctrl) { $state[0x11] = 0x80; $state[0xA2] = 0x80 }
    if ($meta) { $state[0x12] = 0x80; $state[0xA4] = 0x80 }
    [NemSnap.Native]::SetKeyboardState($state) | Out-Null
    [NemSnap.Native]::PostMessage($script:hwnd, [uint32]$downMsg, [IntPtr]$vk, [IntPtr]$down) | Out-Null
    Start-Sleep -Milliseconds 120
    # nem が打鍵を読み終えるまで修飾キーを立てたままにする。時間だけで待つと、nem が遅れたとき C-g がただの g になる。
    # WM_NULL は nem が次のメッセージを取りに来たときに返る。2 回目が返れば、打鍵の処理は終わっている。
    Wait-Processed
    Start-Sleep -Milliseconds 30
    Wait-Processed
    [NemSnap.Native]::PostMessage($script:hwnd, [uint32]$upMsg, [IntPtr]$vk, [IntPtr]$up) | Out-Null
    foreach ($m in 0x10, 0x11, 0x12, 0xA0, 0xA2, 0xA4) { $state[$m] = 0 }
    Start-Sleep -Milliseconds 30
    [NemSnap.Native]::SetKeyboardState($state) | Out-Null
    Start-Sleep -Milliseconds 60
}

# 利用者の状態に触れない: NEM_HOME の指定が無ければ一時フォルダを状態の置き場にする（撮影の後に消す）。
# シェルへの登録（関連付け・ジャンプリストなど HKCU への書き込み）はいつも止める。
# 利用者のクリップボードも読まない・書かない（nem の中の kill ring だけで切り取りと貼り付けを確かめる）。
$ownHome = $null
$previousHome = $env:NEM_HOME
$previousNoShell = $env:NEM_NO_SHELL_REGISTER
$previousNoClipboard = $env:NEM_NO_CLIPBOARD
$env:NEM_NO_CLIPBOARD = "1"
if ([string]::IsNullOrEmpty($env:NEM_HOME)) {
    $ownHome = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-snapshot-home-" + $PID + "-" + [System.Guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Force -Path $ownHome | Out-Null
    $env:NEM_HOME = $ownHome
}
$env:NEM_NO_SHELL_REGISTER = "1"
$Out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Out)
$offscreen = "$Out.offscreen.png"
$previousSnapshotPng = $env:NEM_SNAPSHOT_PNG
$env:NEM_SNAPSHOT_PNG = $offscreen
Remove-Item -LiteralPath $offscreen -Force -ErrorAction SilentlyContinue

Write-Host "[snapshot] start $Exe"
$startArgs = @{ FilePath = $Exe; PassThru = $true }
if (-not [string]::IsNullOrEmpty($File)) { $startArgs.ArgumentList = "`"$File`"" }
$p = Start-Process @startArgs
$script:process = $p
$attached = $false
try {
    # 窓が出るまで待つ（最大 10 秒）
    $script:hwnd = [IntPtr]::Zero
    $pollMs = if ($NoWait) { 2 } else { 100 }
    $deadline = [DateTime]::UtcNow.AddSeconds(10)
    while ([DateTime]::UtcNow -lt $deadline) {
        Start-Sleep -Milliseconds $pollMs
        $p.Refresh()
        if ($p.MainWindowHandle -ne [IntPtr]::Zero) { $script:hwnd = $p.MainWindowHandle; break }
    }
    if ($script:hwnd -eq [IntPtr]::Zero) { Write-Host "[snapshot] FAIL: window did not appear"; exit 1 }
    $className = New-Object System.Text.StringBuilder 256
    [NemSnap.Native]::GetClassNameW($script:hwnd, $className, 256) | Out-Null
    $script:frameClass = $className.ToString()
    $script:knownFrames = New-Object 'System.Collections.Generic.List[IntPtr]'
    $script:knownFrames.Add($script:hwnd)
    $script:tookForeground = $false
    $script:lastElement = '(start)'
    Test-Foreground

    if (-not $NoWait) {
        if ([NemSnap.Native]::IsIconic($script:hwnd)) { [NemSnap.Native]::ShowWindow($script:hwnd, 4) | Out-Null }   # SW_SHOWNOACTIVATE
        # 起動を終えた印（nem.ready）を待つ（最大 20 秒）。窓が出た時点では JS の読み込み中。
        $ready = $false
        for ($i = 0; $i -lt 200; $i++) {
            if ([NemSnap.Native]::GetPropW($script:hwnd, "nem.ready") -ne [IntPtr]::Zero) { $ready = $true; break }
            Start-Sleep -Milliseconds 100
        }
        if (-not $ready) { Write-Host "[snapshot] WARN: nem.ready not set (older nem.exe?); sending keys anyway" }
        Start-Sleep -Milliseconds 300
    }

    # このスレッドにメッセージキューを作ってから、入力状態を nem のスレッドにつなぐ
    $msg = New-Object NemSnap.Native+MSG
    [NemSnap.Native]::PeekMessage([ref]$msg, [IntPtr]::Zero, 0, 0, 0) | Out-Null
    $targetPid = [uint32]0
    $targetTid = [NemSnap.Native]::GetWindowThreadProcessId($script:hwnd, [ref]$targetPid)
    $me = [NemSnap.Native]::GetCurrentThreadId()
    $attached = [NemSnap.Native]::AttachThreadInput($me, $targetTid, $true)
    if (-not $attached) { Write-Host "[snapshot] FAIL: AttachThreadInput"; exit 1 }
    if ($NoWait) {
        $early = [NemSnap.Native]::GetPropW($script:hwnd, "nem.ready") -eq [IntPtr]::Zero
        Write-Host "[snapshot] NoWait: sending before nem.ready = $early"
    }

    if ($Keys.Count -eq 0) {
        # M-x は ESC x で打つ（ESC は Meta の前置き）
        Send-Key 'ESC'; Send-Key 'x'
        Start-Sleep -Milliseconds 200
        Send-Text $Command
        Start-Sleep -Milliseconds 100
        Send-Key 'RET'
    } else {
        foreach ($item in $Keys) {
            if ($p.HasExited) { Write-Host "[snapshot] nem はここで終了している。残りの要素は送らない: $item"; break }
            Select-CurrentFrame
            Test-Foreground
            $script:lastElement = $item
            if (Invoke-FrameToken $item) { continue }
            if (Invoke-WindowToken $item) { continue }
            if (Invoke-MouseToken $item) { continue }
            if ($item.StartsWith('text:')) { Send-Text $item.Substring(5); continue }
            if ($item.StartsWith('sleep:')) { Start-Sleep -Milliseconds ([int]$item.Substring(6)); continue }
            foreach ($tok in ($item -split ' ' | Where-Object { $_ })) {
                if ($p.HasExited) { break }
                Select-CurrentFrame
                Test-Foreground
                Send-Key $tok
            }
        }
    }
    [NemSnap.Native]::AttachThreadInput($me, $targetTid, $false) | Out-Null
    $attached = $false
    Start-Sleep -Milliseconds $SettleMs
    Test-Foreground

    $p.Refresh()
    if ($p.HasExited) {
        Write-Host "[snapshot] EXITED: nem はキー列の後に終了した（exit=$($p.ExitCode)）。撮影なし"
        exit 0
    }

    Select-CurrentFrame
    Test-Foreground
    if ($script:tookForeground) { Write-Host "[snapshot] WARN: a nem window was in the foreground (it may receive the user's typing)" }
    $visibleFrames = Get-FrameWindows
    if ($visibleFrames.Count -gt 1) {
        $snapMessage = [NemSnap.Native]::RegisterWindowMessageW("nem.snapshot")
        foreach ($w in $visibleFrames) {
            Send-MessageTo $w $snapMessage 0 0
            if (Test-Path -LiteralPath $offscreen) {
                $each = "$Out.f$($script:knownFrames.IndexOf($w) + 1).png"
                Move-Item -LiteralPath $offscreen -Destination $each -Force
                Write-Host "[snapshot] frame: $each ('$(Get-Title $w)'$(if ($w -eq $script:hwnd) { ' current' }))"
            }
        }
    }

    # 窓を撮る（PrintWindow。PW_RENDERFULLCONTENT=2 で Direct2D の面も写す）
    $rc = New-Object NemSnap.Native+RECT
    [NemSnap.Native]::GetWindowRect($script:hwnd, [ref]$rc) | Out-Null
    $w = $rc.Right - $rc.Left; $h = $rc.Bottom - $rc.Top
    if ($w -le 0 -or $h -le 0) { Write-Host "[snapshot] FAIL: window rect empty"; exit 1 }
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    $ok = [NemSnap.Native]::PrintWindow($script:hwnd, $hdc, 2)
    $g.ReleaseHdc($hdc)
    $g.Dispose()
    if (-not $ok) { $bmp.Dispose(); Write-Host "[snapshot] FAIL: PrintWindow"; exit 1 }
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Out) | Out-Null
    # クライアント領域が一色なら窓の面が更新されていない（nem はいつもモードラインを描く）
    $blank = $true
    $first = $bmp.GetPixel([Math]::Min(20, $w - 1), [Math]::Min(60, $h - 1)).ToArgb()
    for ($y = 40; $blank -and $y -lt $h - 12; $y += 5) {
        for ($x = 12; $x -lt $w - 12; $x += 5) {
            if ($bmp.GetPixel($x, $y).ToArgb() -ne $first) { $blank = $false; break }
        }
    }
    if (-not $blank) {
        $bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
        $bmp.Dispose()
        Write-Host "[snapshot] OK: $Out ($w x $h)。画像を Read して確かめる"
    } else {
        $bmp.Dispose()
        $result = [IntPtr]::Zero
        $message = [NemSnap.Native]::RegisterWindowMessageW("nem.snapshot")
        [NemSnap.Native]::SendMessageTimeoutW($script:hwnd, $message, [IntPtr]::Zero, [IntPtr]::Zero, [uint32]0, [uint32]10000, [ref]$result) | Out-Null
        if ($result -eq [IntPtr]::Zero -or -not (Test-Path -LiteralPath $offscreen)) {
            Write-Host "[snapshot] FAIL: 窓の写しが白く、画面外の描画もできない（画面が消えているか古い nem.exe）"
            exit 1
        }
        Move-Item -LiteralPath $offscreen -Destination $Out -Force
        Write-Host "[snapshot] OK(offscreen): $Out。窓の面が更新されていないので同じコマを画面外に描いた（タイトルバーなし）。画像を Read して確かめる"
    }
} finally {
    if ($attached) { [NemSnap.Native]::AttachThreadInput($me, $targetTid, $false) | Out-Null }
    # 起こした nem.exe は必ず終わらせる
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
    $env:NEM_HOME = $previousHome
    $env:NEM_NO_SHELL_REGISTER = $previousNoShell
    $env:NEM_NO_CLIPBOARD = $previousNoClipboard
    $env:NEM_SNAPSHOT_PNG = $previousSnapshotPng
    if ($ownHome) {
        if ($p) { $p.WaitForExit(5000) | Out-Null }
        Remove-Item -LiteralPath $ownHome -Recurse -Force -ErrorAction SilentlyContinue
    }
}
exit 0
