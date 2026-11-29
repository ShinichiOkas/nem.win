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

    # Alt+x -> コマンド名 -> RET（SendKeys: % が Alt）
    [System.Windows.Forms.SendKeys]::SendWait("%x")
    Start-Sleep -Milliseconds 200
    [System.Windows.Forms.SendKeys]::SendWait($Command)
    Start-Sleep -Milliseconds 200
    [System.Windows.Forms.SendKeys]::SendWait("{ENTER}")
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
    Write-Host "[snapshot] OK: $Out ($w x $h). Expect minibuffer: 未実装: $Command"
} finally {
    # 起こした nem.exe は必ず終わらせる
    if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
}
exit 0
