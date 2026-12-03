# 起動の確かめ: 隔離した環境で前面を奪わずに起動し、窓を撮り（PrintWindow）、WM_CHAR などを窓へ PostMessage して、閉じる。
#   powershell -File scripts\launch-check.ps1 -Exe <nem.exe> -Png <出力.png> [-Type "abc"] [-Files path,...]
# SendInput などの実入力の注入は使わない（利用者の窓に漏れない）。起こしたプロセスだけを終わらせる。
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$Png,
    [string]$Type = "",
    [string[]]$Files = @(),
    [int[]]$Keys = @(),
    [switch]$McpCheck,
    [int]$WaitMs = 2500
)
$ErrorActionPreference = "Stop"
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class NemWinProbe {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc p, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll", CharSet=CharSet.Unicode, EntryPoint="PostMessageW")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  public static IntPtr Find(uint pid) {
    IntPtr found = IntPtr.Zero;
    EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p); if (p == pid && IsWindowVisible(h)) { found = h; return false; } return true; }, IntPtr.Zero);
    return found;
  }
}
"@
[NemWinProbe]::SetProcessDPIAware() | Out-Null
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-check-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_NO_ACTIVATE" = "1"; "NEM_SHELL_OFFSCREEN" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
$p = $null
$failures = New-Object System.Collections.Generic.List[string]   # 合否の判定（回帰の段として使う。regress.ps1）
. (Join-Path $PSScriptRoot "lock.ps1")
$lock = Enter-NemLock
try {
    $args2 = @($Files)
    if ($args2.Count -gt 0) { $p = Start-Process -FilePath $Exe -ArgumentList $args2 -WorkingDirectory $tmp -PassThru }
    else { $p = Start-Process -FilePath $Exe -WorkingDirectory $tmp -PassThru }
    $null = $p.Handle
    $h = [IntPtr]::Zero
    for ($i = 0; $i -lt 100 -and $h -eq [IntPtr]::Zero; $i++) { Start-Sleep -Milliseconds 50; if ($p.HasExited) { break }; $h = [NemWinProbe]::Find([uint32]$p.Id) }
    if ($h -eq [IntPtr]::Zero) { Write-Host "[check] FAIL: no window (exited=$($p.HasExited))"; exit 1 }
    Start-Sleep -Milliseconds $WaitMs
    if ($Type) {
        foreach ($c in $Type.ToCharArray()) { [NemWinProbe]::PostMessage($h, 0x0102, [IntPtr][int]$c, [IntPtr]1) | Out-Null; Start-Sleep -Milliseconds 15 }
        Start-Sleep -Milliseconds 700
    }
    if ($Keys.Count -gt 0) {
        foreach ($vk in $Keys) {
            [NemWinProbe]::PostMessage($h, 0x0100, [IntPtr][int]$vk, [IntPtr]1) | Out-Null
            Start-Sleep -Milliseconds 60
            [NemWinProbe]::PostMessage($h, 0x0101, [IntPtr][int]$vk, [IntPtr]0xC0000001) | Out-Null
            Start-Sleep -Milliseconds 60
        }
        Start-Sleep -Milliseconds 700
    }
    if ($McpCheck) {
        # 既定の場所の口（NEM_SOCKET なしで <NEM_HOME>\nem.sock）と nem-mcp の往復
        $sock = Join-Path $envs["NEM_HOME"] "nem.sock"
        $sockOk = Test-Path -LiteralPath $sock
        Write-Host "[check] socket exists=$sockOk ($sock)"
        if (-not $sockOk) { $failures.Add("既定の口（<NEM_HOME>\nem.sock）が無い") }
        $mcp = Join-Path (Split-Path (Resolve-Path $Exe).Path -Parent) "nem-mcp.exe"
        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = $mcp; $psi.UseShellExecute = $false; $psi.RedirectStandardInput = $true; $psi.RedirectStandardOutput = $true; $psi.CreateNoWindow = $true
        $psi.StandardOutputEncoding = [System.Text.Encoding]::UTF8
        $m = [System.Diagnostics.Process]::Start($psi)
        $m.StandardInput.WriteLine('{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"check","version":"1"}}}')
        $m.StandardInput.WriteLine('{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"buffer-info","arguments":{}}}')
        $m.StandardInput.Close()
        $read = $m.StandardOutput.ReadToEndAsync()
        if (-not $m.WaitForExit(20000)) { $m.Kill() }
        $mcpText = $read.Result
        foreach ($line in ($mcpText -split "`n")) { if ($line.Trim()) { Write-Host ("[mcp] " + $line.Substring(0, [Math]::Min(300, $line.Length))) } }
        # 往復の判定: initialize の返事と buffer-info の返事（isError が false で *scratch* の情報）が返ること
        if ($mcpText -notmatch '"id":1,[^\n]*"result"' -and $mcpText -notmatch '"result"[^\n]*"id":1') { $failures.Add("nem-mcp が initialize に返事しない") }
        if ($mcpText -notmatch '"isError":false' -or $mcpText -notmatch 'scratch') { $failures.Add("nem-mcp の buffer-info の往復が成功しない（isError が false で *scratch* の情報が返らない）") }
    }
    $sb = New-Object System.Text.StringBuilder 256
    [NemWinProbe]::GetWindowText($h, $sb, 256) | Out-Null
    $r = New-Object NemWinProbe+RECT
    [NemWinProbe]::GetWindowRect($h, [ref]$r) | Out-Null
    $bmp = New-Object System.Drawing.Bitmap(($r.R - $r.L), ($r.B - $r.T))
    # 画面の外の窓の 1 回目の PrintWindow(PW_RENDERFULLCONTENT) は、メニューの帯が白いまま返ることがある（K-SH-8。同じ窓でも
    # PrintWindow の 0 と 2 回目からは 4 項目が写る）。1 回目は捨てて、2 回目の絵を残す
    foreach ($shot in 1, 2) {
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $dc = $g.GetHdc()
        [NemWinProbe]::PrintWindow($h, $dc, 2) | Out-Null
        $g.ReleaseHdc($dc); $g.Dispose()
        if ($shot -eq 1) { Start-Sleep -Milliseconds 200 }
    }
    $bmp.Save($Png, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
    Write-Host "[check] window title='$($sb.ToString())' saved $Png"
    [NemWinProbe]::PostMessage($h, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    if (-not $p.WaitForExit(5000)) { Write-Host "[check] WARN: did not exit on WM_CLOSE; killing the process this script started"; $failures.Add("WM_CLOSE で 5 秒以内に終わらない（強制終了した）"); $p.Kill(); $p.WaitForExit(3000) | Out-Null }
    else { Write-Host "[check] exit=$($p.ExitCode)"; if ($p.ExitCode -ne 0) { $failures.Add("WM_CLOSE で終わったが終了コードが $($p.ExitCode)") } }
    if (-not (Test-Path -LiteralPath $Png) -or (Get-Item -LiteralPath $Png).Length -lt 1000) { $failures.Add("撮影した絵が無い・小さすぎる: $Png") }
} finally {
    Exit-NemLock $lock
    if ($p -and -not $p.HasExited) { $p.Kill() }
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failures.Count -gt 0) { foreach ($f in $failures) { Write-Host "[check] FAIL: $f" }; exit 1 }
exit 0
