# M-x list-packages と M-x describe-package の見た目を、画面の外の窓で撮る（明るい表示・暗い表示）。隔離した NEM_HOME の scripts\ に見本のパッケージを置く。
# 前面もキー入力も取らない。合否は出さず、出た絵を目で見て確かめる。pwsh 7 で走らせる。
#   pwsh -File tests\packages\capture.ps1 [-Exe build\nem.exe] [-Out <出力>] [-Themes light,dark]
param(
    [string]$Exe = "",
    [string]$Out = "",
    [string[]]$Themes = @("light", "dark"),
    [int]$Seconds = 7
)
$ErrorActionPreference = "Stop"
$Themes = @($Themes | ForEach-Object { $_ -split "," } | Where-Object { $_ })
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if (-not $Out) { $Out = Join-Path $repo "build\capture-packages" }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path -LiteralPath $Out).Path
$utf8 = New-Object System.Text.UTF8Encoding($false)
. (Join-Path $repo "scripts\lock.ps1")
Add-Type -AssemblyName System.Drawing
. (Join-Path $PSScriptRoot "samples.ps1")

$cases = @(
    @{ name = "list"; init = 'nem.setTimeout(function(){nem.call("list-packages");},300);' }
    @{ name = "describe-ok"; init = 'nem.setTimeout(function(){nem.call("describe-package",{name:"hello"});},300);' }
    @{ name = "describe-skipped"; init = 'nem.setTimeout(function(){nem.call("describe-package",{name:"future"});},300);' }
    @{ name = "describe-both"; init = 'nem.setTimeout(function(){nem.call("describe-package",{name:"doctor"});},300);' }
)
foreach ($c in $cases) {
    foreach ($theme in $Themes) {
        $name = "{0}-{1}" -f $c.name, $theme
        $tmp = Join-Path $repo ("out\pkg-shot-{0}-{1}" -f $PID, $name)
        New-Item -ItemType Directory -Force -Path (Join-Path $tmp "nemhome"), (Join-Path $tmp "local") | Out-Null
        New-SampleScripts (Join-Path $tmp "nemhome\scripts") $repo
        [System.IO.File]::WriteAllText((Join-Path $tmp "nemhome\init.js"), $c.init, $utf8)
        $bmp = Join-Path $tmp "shot.bmp"
        $envs = @{ NEM_HOME = (Join-Path $tmp "nemhome"); USERPROFILE = $tmp; LOCALAPPDATA = (Join-Path $tmp "local"); NEM_NO_SHELL_REGISTER = "1"
            NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1"; NEM_SNAPSHOT = $bmp; NEM_SHELL_THEME = $theme; NEM_TEST_SCALE = "100" }
        $lock = Enter-NemLock
        $saved = @{}
        $p = $null
        try {
            foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
            $p = Start-Process -FilePath $Exe -WorkingDirectory $tmp -PassThru
            $null = $p.Handle
            if ($p.WaitForExit($Seconds * 1000)) { Write-Host "[shot] ${name}: 早く終わった（exit=$($p.ExitCode)）" }
        } finally {
            if ($p -and -not $p.HasExited) { $p.Kill(); $p.WaitForExit(5000) | Out-Null }
            foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
            Exit-NemLock $lock
        }
        if (Test-Path -LiteralPath $bmp) {
            $png = Join-Path $Out ($name + ".png")
            $img = [System.Drawing.Image]::FromFile($bmp)
            $img.Save($png, [System.Drawing.Imaging.ImageFormat]::Png)
            Write-Host ("[shot] {0} {1}x{2}" -f $png, $img.Width, $img.Height)
            $img.Dispose()
        } else { Write-Host "[shot] ${name}: 絵が無い" }
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
    }
}
