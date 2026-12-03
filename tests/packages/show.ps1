# 利用者に見せる窓: 隔離した nem（~/.nem・クリップボード・OS への登録に触れない）を、前面もキー入力も取らずに画面へ出し、
# *Packages*（M-x list-packages）を開いた状態にする。scripts\ に見本のパッケージ（doctor.js の写しを含む）を置いてある。窓を閉じても起こし直さない。
# pwsh 7 で走らせる。PID を出す。
#   pwsh -File tests\packages\show.ps1 [-Exe out\nem\nem.exe] [-Work <隔離の置き場。既定 out\packages-show>]
param(
    [string]$Exe = "",
    [string]$Work = ""
)
$ErrorActionPreference = "Stop"
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
. (Join-Path $repo "scripts\lib\remove-nem-tree.ps1")
if (-not $Exe) { $Exe = Join-Path $repo "out\nem\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if (-not $Work) { $Work = Join-Path $repo "out\packages-show" }
if (Test-Path -LiteralPath $Work) { $null = Remove-NemTree $Work -Throw }
New-Item -ItemType Directory -Force -Path (Join-Path $Work "nemhome"), (Join-Path $Work "local") | Out-Null
$Work = (Resolve-Path -LiteralPath $Work).Path
$utf8 = New-Object System.Text.UTF8Encoding($false)
. (Join-Path $PSScriptRoot "samples.ps1")
New-SampleScripts (Join-Path $Work "nemhome\scripts") $repo
[System.IO.File]::WriteAllText((Join-Path $Work "nemhome\init.js"), 'nem.setTimeout(function(){ nem.call("list-packages"); }, 500);', $utf8)

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class NemShow {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct STARTUPINFO { public int cb; public string lpReserved, lpDesktop, lpTitle; public int dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags; public short wShowWindow, cbReserved2; public IntPtr lpReserved2, hStdInput, hStdOutput, hStdError; }
    [StructLayout(LayoutKind.Sequential)]
    public struct PROCESS_INFORMATION { public IntPtr hProcess, hThread; public int dwProcessId, dwThreadId; }
    [DllImport("kernel32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    public static extern bool CreateProcessW(string app, string cmd, IntPtr pa, IntPtr ta, bool inherit, int flags, IntPtr env, string cwd, ref STARTUPINFO si, out PROCESS_INFORMATION pi);
    [DllImport("kernel32.dll")] public static extern bool CloseHandle(IntPtr h);
    public static int Start(string exe, string cwd) {
        var si = new STARTUPINFO(); si.cb = Marshal.SizeOf(typeof(STARTUPINFO));
        si.dwFlags = 1; si.wShowWindow = 4;   // STARTF_USESHOWWINDOW・SW_SHOWNOACTIVATE（最初の ShowWindow はこれになり、前面を取らない）
        PROCESS_INFORMATION pi;
        if (!CreateProcessW(exe, "\"" + exe + "\"", IntPtr.Zero, IntPtr.Zero, false, 0, IntPtr.Zero, cwd, ref si, out pi)) throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        return pi.dwProcessId;
    }
}
'@

$envs = @{ NEM_HOME = (Join-Path $Work "nemhome"); USERPROFILE = $Work; LOCALAPPDATA = (Join-Path $Work "local"); NEM_NO_SHELL_REGISTER = "1"; NEM_NO_CLIPBOARD = "1" }
$saved = @{}
try {
    foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
    $nemPid = [NemShow]::Start($Exe, $Work)
} finally {
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
}
Write-Host "[show] PID $nemPid（作業場所 $Work）"
