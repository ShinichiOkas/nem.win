# Unsaved content must survive a Windows shutdown/sign-out query and repeated close buttons. (ASCII only.)
#   powershell -File next\quit-check.ps1 [-Exe next\build\nem-next.exe]
# Starts nem-next off screen (isolated NEM_HOME), sends window messages to that window only. Nothing is shut down:
# WM_QUERYENDSESSION only asks the window, and WM_ENDSESSION is sent with wParam=0 (cancelled).
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
if (-not $Exe) { $Exe = Join-Path $PSScriptRoot "build\nem-next.exe" }
Add-Type @"
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class NemQuitProbe {
  public delegate bool EnumProc(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc p, IntPtr l);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll", EntryPoint="PostMessageW")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll", EntryPoint="SendMessageTimeoutW")] public static extern IntPtr SendMessageTimeout(IntPtr h, uint m, IntPtr w, IntPtr l, uint flags, uint ms, out IntPtr result);
  public static IntPtr Find(uint pid) {
    IntPtr found = IntPtr.Zero;
    EnumWindows((h, l) => { uint p; GetWindowThreadProcessId(h, out p); if (p == pid && IsWindowVisible(h)) { found = h; return false; } return true; }, IntPtr.Zero);
    return found;
  }
  public static long Ask(IntPtr h, uint m, IntPtr w) {
    IntPtr r;
    if (SendMessageTimeout(h, m, w, IntPtr.Zero, 2, 5000, out r) == IntPtr.Zero) return -1;
    return r.ToInt64();
  }
  public static string Title(IntPtr h) { var s = new StringBuilder(256); GetWindowText(h, s, 256); return s.ToString(); }
}
"@
$script:failed = 0
function Check([string]$name, [bool]$ok, [string]$detail = "") {
    if ($ok) { Write-Host "PASS $name" } else { $script:failed++; Write-Host "FAIL $name $detail" }
}
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-next-quit-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$file = Join-Path $tmp "quit.txt"
[System.IO.File]::WriteAllText($file, "orig`n")
$envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_NO_ACTIVATE" = "1"; "NEM_SHELL_OFFSCREEN" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
. (Join-Path $PSScriptRoot "lock.ps1")
$lock = Enter-NemLock
$p = $null
try {
    $p = Start-Process -FilePath (Resolve-Path $Exe).Path -ArgumentList ('"' + $file + '"') -WorkingDirectory $tmp -PassThru
    $null = $p.Handle
    $h = [IntPtr]::Zero
    for ($i = 0; $i -lt 100 -and $h -eq [IntPtr]::Zero; $i++) { Start-Sleep -Milliseconds 50; if ($p.HasExited) { break }; $h = [NemQuitProbe]::Find([uint32]$p.Id) }
    if ($h -eq [IntPtr]::Zero) { Check "quit-window" $false "no window"; exit 1 }
    for ($i = 0; $i -lt 200 -and [NemQuitProbe]::Title($h) -notlike "*quit.txt*"; $i++) { Start-Sleep -Milliseconds 50 }
    Start-Sleep -Milliseconds 500
    $r = [NemQuitProbe]::Ask($h, 0x0011, [IntPtr]::Zero)
    Check "shutdown-query-allows-when-saved" ($r -eq 1) "result=$r"
    [void][NemQuitProbe]::PostMessage($h, 0x0102, [IntPtr][int][char]'x', [IntPtr]1)
    for ($i = 0; $i -lt 100 -and -not [NemQuitProbe]::Title($h).StartsWith([string][char]0x25CF); $i++) { Start-Sleep -Milliseconds 50 }
    Start-Sleep -Milliseconds 300
    $r = [NemQuitProbe]::Ask($h, 0x0011, [IntPtr]::Zero)
    Check "shutdown-query-blocks-when-unsaved" ($r -eq 0) "result=$r title=$([NemQuitProbe]::Title($h))"
    [void][NemQuitProbe]::Ask($h, 0x0016, [IntPtr]::Zero)
    # close button three times while the file is unsaved: must keep running (the question stays unanswered)
    foreach ($n in 1..3) { [void][NemQuitProbe]::PostMessage($h, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero); Start-Sleep -Milliseconds 400 }
    Start-Sleep -Milliseconds 1000
    Check "close-button-repeated-keeps-running" (-not $p.HasExited)
    Check "file-not-touched" ([System.IO.File]::ReadAllText($file) -eq "orig`n")
} finally {
    Exit-NemLock $lock
    if ($p -and -not $p.HasExited) { $p.Kill(); $p.WaitForExit(3000) | Out-Null }
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
exit ([int]($script:failed -gt 0))
