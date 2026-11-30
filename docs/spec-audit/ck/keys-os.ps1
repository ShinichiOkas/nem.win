# keys_os_check.cpp を一時フォルダで組んで走らせる（打鍵の合成はしない。純粋な関数の確かめ）。
#   powershell -File docs\spec-audit\ck\keys-os.ps1            （-Observer は記録の観測者の確かめ observer_check.cpp）
param([switch]$Observer)
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$repo = Split-Path (Split-Path (Split-Path $here -Parent) -Parent) -Parent
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $devcmd = Join-Path $vs "Common7\Tools\VsDevCmd.bat"
    foreach ($l in (cmd /c "`"$devcmd`" -arch=x64 -host_arch=x64 -no_logo && set")) {
        $i = $l.IndexOf('=')
        if ($i -gt 0) { Set-Item -Path ("env:" + $l.Substring(0, $i)) -Value $l.Substring($i + 1) }
    }
}
$out = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-keys-os-" + $PID)
New-Item -ItemType Directory -Force -Path $out | Out-Null
. (Join-Path $repo "next\lock.ps1")
$lock = Enter-NemLock
$code = 1
try {
    $src = @((Join-Path $here "keys_os_check.cpp"), (Join-Path $repo "next\src\shell\ShellKeys.cpp"),
             (Join-Path $repo "next\src\boundary\ShellRules.cpp"), (Join-Path $repo "next\src\features\terminal\TerminalKeys.cpp"))
    if ($Observer) { $src = @((Join-Path $here "observer_check.cpp"), (Join-Path $repo "next\src\core\Command.cpp"), (Join-Path $repo "next\src\boundary\Value.cpp")) }
    & cl /nologo /std:c++20 /utf-8 /EHsc /W3 /DUNICODE /D_UNICODE "/I$(Join-Path $repo 'next\include')" "/Fo$out\\" "/Fe$out\keys.exe" @src user32.lib
    if ($LASTEXITCODE -eq 0) {
        [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
        & (Join-Path $out "keys.exe")
        $code = $LASTEXITCODE
    }
} finally {
    Exit-NemLock $lock
    Remove-Item -LiteralPath $out -Recurse -Force -ErrorAction SilentlyContinue
}
exit $code
