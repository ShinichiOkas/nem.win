# nem.exe を起こし、Alt+x -> find-file -> RET を送って窓を PNG に撮る（out/snapshot.png）。
# 人の目視に回さない: 撮った画像をエージェントが Read して「未実装: find-file」を確かめる。
#   使い方: powershell -NoProfile -ExecutionPolicy Bypass -File scripts\snapshot.ps1 [-Exe <nem.exe のパス>] [-Out <png>]
param(
    [string]$Exe = "",
    [string]$Out = "",
    [string]$Command = "find-file",
    [int]$SettleMs = 1500
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrEmpty($Out)) { $Out = Join-Path $root "out\snapshot.png" }

# exe の探し方: 引数 > build/Release > build > 置き先（AGENT_INSTALL_DIR > ~/.local/bin）
if ([string]::IsNullOrEmpty($Exe)) {
    $cands = @(
        (Join-Path $root "build\Release\nem.exe"),
        (Join-Path $root "build\nem.exe")
    )
    if ($env:AGENT_INSTALL_DIR) { $cands += (Join-Path $env:AGENT_INSTALL_DIR "nem.exe") }
    $cands += (Join-Path $env:USERPROFILE ".local\bin\nem.exe")
    foreach ($c in $cands) { if (Test-Path -LiteralPath $c) { $Exe = $c; break } }
}
if ([string]::IsNullOrEmpty($Exe) -or -not (Test-Path -LiteralPath $Exe)) {
    Write-Host "[snapshot] FAIL: nem.exe not found (build first: install.bat)"
    exit 1
}

Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing
Add-Type -Namespace NemSnap -Name Native -MemberDefinition @"
[DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
[DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);
[DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint nFlags);
[DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr hWnd, int nCmdShow);
[DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hWnd, uint msg, IntPtr wParam, IntPtr lParam);
[DllImport("user32.dll")] public static extern void keybd_event(byte bVk, byte bScan, uint dwFlags, UIntPtr dwExtraInfo);
[DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr hWnd, out uint pid);
[DllImport("user32.dll")] public static extern bool AttachThreadInput(uint idAttach, uint idAttachTo, bool fAttach);
[DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
public struct RECT { public int Left, Top, Right, Bottom; }
"@

Write-Host "[snapshot] start $Exe"
$p = Start-Process -FilePath $Exe -PassThru
try {
    # 窓が出るまで待つ（最大 10 秒）
    $hwnd = [IntPtr]::Zero
    for ($i = 0; $i -lt 100; $i++) {
        Start-Sleep -Milliseconds 100
        $p.Refresh()
        if ($p.MainWindowHandle -ne [IntPtr]::Zero) { $hwnd = $p.MainWindowHandle; break }
    }
    if ($hwnd -eq [IntPtr]::Zero) { Write-Host "[snapshot] FAIL: window did not appear"; exit 1 }

    [NemSnap.Native]::ShowWindow($hwnd, 9) | Out-Null   # SW_RESTORE
    [NemSnap.Native]::SetForegroundWindow($hwnd) | Out-Null
    Start-Sleep -Milliseconds 500

    # Alt+x -> コマンド名 -> RET。SendKeys はフォーカスが取れないと届かないので、窓へ直接メッセージを送る
    #   Alt+x: WM_SYSKEYDOWN(0x104) vk=X(0x58)、lParam = 繰り返し 1 | スキャンコード 0x2D<<16 | 文脈コード(Alt) 0x20000000
    #   文字: WM_CHAR(0x102)、RET は 13
    # PostMessage の Alt は GetKeyState に反映されず Meta として届かないので、Alt+x だけ実入力（keybd_event）で送る。
    # 実入力は前面の窓へ届くため、入力スレッドをつないで確実に前面へ出す。
    $fg = [NemSnap.Native]::GetForegroundWindow()
    $fgPid = [uint32]0
    $fgTid = [NemSnap.Native]::GetWindowThreadProcessId($fg, [ref]$fgPid)
    $me = [NemSnap.Native]::GetCurrentThreadId()
    [NemSnap.Native]::AttachThreadInput($me, $fgTid, $true) | Out-Null
    [NemSnap.Native]::SetForegroundWindow($hwnd) | Out-Null
    [NemSnap.Native]::AttachThreadInput($me, $fgTid, $false) | Out-Null
    Start-Sleep -Milliseconds 300
    $nowFg = [NemSnap.Native]::GetForegroundWindow()
    Write-Host ("[snapshot] foreground is nem: {0} (fg=0x{1:X} nem=0x{2:X})" -f ($nowFg -eq $hwnd), [int64]$nowFg, [int64]$hwnd)
    # 実入力（keybd_event）は前面の別の窓へ漏れるので使わない。ESC x は M-x と同じ（ESC は Meta の前置き）。窓へ直接送るのでフォーカスは要らない。
    [NemSnap.Native]::PostMessage($hwnd, [uint32]0x100, [IntPtr]0x1B, [IntPtr]0x00010001) | Out-Null   # WM_KEYDOWN ESC
    [NemSnap.Native]::PostMessage($hwnd, [uint32]0x101, [IntPtr]0x1B, [IntPtr]0xC0010001) | Out-Null   # WM_KEYUP ESC
    Start-Sleep -Milliseconds 100
    [NemSnap.Native]::PostMessage($hwnd, [uint32]0x100, [IntPtr]0x58, [IntPtr]0x002D0001) | Out-Null   # WM_KEYDOWN x
    [NemSnap.Native]::PostMessage($hwnd, [uint32]0x101, [IntPtr]0x58, [IntPtr]0xC02D0001) | Out-Null   # WM_KEYUP x
    Start-Sleep -Milliseconds 300
    foreach ($ch in $Command.ToCharArray()) {
        [NemSnap.Native]::PostMessage($hwnd, [uint32]0x102, [IntPtr][int]$ch, [IntPtr]1) | Out-Null
        Start-Sleep -Milliseconds 20
    }
    Start-Sleep -Milliseconds 200
    [NemSnap.Native]::PostMessage($hwnd, [uint32]0x102, [IntPtr]13, [IntPtr]1) | Out-Null
    Start-Sleep -Milliseconds $SettleMs

    # 窓を撮る（PrintWindow。PW_RENDERFULLCONTENT=2 で Direct2D の面も写す）
    $rc = New-Object NemSnap.Native+RECT
    [NemSnap.Native]::GetWindowRect($hwnd, [ref]$rc) | Out-Null
    $w = $rc.Right - $rc.Left; $h = $rc.Bottom - $rc.Top
    if ($w -le 0 -or $h -le 0) { Write-Host "[snapshot] FAIL: window rect empty"; exit 1 }
    $bmp = New-Object System.Drawing.Bitmap $w, $h
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $hdc = $g.GetHdc()
    $ok = [NemSnap.Native]::PrintWindow($hwnd, $hdc, 2)
    $g.ReleaseHdc($hdc)
    if (-not $ok) {
        # PrintWindow が効かなければ画面から写す
        $g.CopyFromScreen($rc.Left, $rc.Top, 0, 0, (New-Object System.Drawing.Size $w, $h))
    }
    $g.Dispose()
    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Out) | Out-Null
    $bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
    $bmp.Dispose()
    Write-Host "[snapshot] OK: $Out ($w x $h). -Command $Command を送って撮影した。画像を Read してミニバッファの表示を確かめる"
} finally {
    # 起こした nem.exe は必ず終わらせる
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
}
exit 0
