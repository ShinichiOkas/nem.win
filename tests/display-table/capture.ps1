# 表の見え方（display.md §6・§7）を画面の外の窓で撮り直す。前面もキー入力も取らず、IME・クリップボード・利用者の設定に触れない。
#   pwsh -File tests\display-table\capture.ps1 [-Exe build\nem.exe] [-Out <出力のディレクトリ>] [-Only ime-*]
# 出力は <名前>.png。目で見て確かめる（合否は出さない）。変換中の文字は試験の形だけの差し込み口 NEM_TEST_COMPOSITION で出す。
param(
    [string]$Exe = "",
    [string]$Out = "",
    [string[]]$Only = @("*"),
    [int]$Seconds = 9
)
$ErrorActionPreference = "Stop"
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if (-not $Out) { $Out = Join-Path $repo "build\capture-table" }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path -LiteralPath $Out).Path
$sample = Join-Path $repo "external\nem.mac\Tests\ui\markdown-sample.md"

$open = 'nem.findFile("{TMP}/sample.md");'
function Find([string]$s) { return 'nem.keys("C-s"); nem.insert("' + $s + '");' }
$long = "へんかんちゅうのながいもじれつ" * 3
$cases = @(
    @{ name = "light"; init = "" },
    @{ name = "dark-isearch"; theme = "dark"; init = (Find "果物") },
    @{ name = "isearch-cells"; init = (Find "ご | 赤い") },
    @{ name = "ime-left"; init = (Find "りんご") + 'nem.keys("RET");'; composition = "にほんご" },
    @{ name = "ime-right"; init = (Find "120") + 'nem.keys("RET C-b C-b C-b");'; composition = "１２３" },
    @{ name = "ime-separator"; theme = "dark"; init = (Find "|---|:---:") + 'nem.keys("RET");'; composition = "区切り"; caret = 1 },
    @{ name = "ime-wide"; init = (Find "段落を選ぶ") + 'nem.keys("RET C-e");'; composition = $long },
    @{ name = "ime-truncate"; theme = "dark"; init = 'nem.keys("M-x"); nem.insert("toggle-truncate-lines"); nem.keys("RET");' + (Find "段落を選ぶ") + 'nem.keys("RET C-e");'; composition = $long }
)

. (Join-Path $repo "scripts\lock.ps1")
. (Join-Path $repo "scripts\lib\only-filter.ps1")
Initialize-NemOnly "capture-table" $Only $args   # -Only a,b・"a","b"・-Only a b を全部読む。0 件・当たらない指定は終わりで失敗
Add-Type -AssemblyName System.Drawing
foreach ($c in @($cases | Where-Object { Test-NemWanted $_.name })) {
    $tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-capture-{0}-{1}" -f $PID, $c.name)
    New-Item -ItemType Directory -Force -Path (Join-Path $tmp "nemhome"), (Join-Path $tmp "local") | Out-Null
    Copy-Item -LiteralPath $sample -Destination (Join-Path $tmp "sample.md")
    [System.IO.File]::WriteAllText((Join-Path $tmp "nemhome\init.js"), ($open + $c.init).Replace("{TMP}", $tmp.Replace('\', '/')))
    $bmp = Join-Path $tmp "shot.bmp"
    $theme = if ($c.theme) { $c.theme } else { "light" }
    $envs = @{ NEM_HOME = (Join-Path $tmp "nemhome"); USERPROFILE = $tmp; LOCALAPPDATA = (Join-Path $tmp "local"); NEM_NO_SHELL_REGISTER = "1"
        NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1"; NEM_SNAPSHOT = $bmp; NEM_SHELL_THEME = $theme
        NEM_TEST_COMPOSITION = $c.composition; NEM_TEST_COMPOSITION_MS = [string](($Seconds - 3) * 1000)
        NEM_TEST_COMPOSITION_CARET = $(if ($null -ne $c.caret) { [string]$c.caret } else { $null }) }
    $lock = Enter-NemLock
    $saved = @{}
    $p = $null
    try {
        foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
        $p = Start-Process -FilePath $Exe -WorkingDirectory $tmp -PassThru
        $null = $p.Handle
        if ($p.WaitForExit($Seconds * 1000)) { Write-Host "[capture] $($c.name): 早く終わった（exit=$($p.ExitCode)）" }
    } finally {
        if ($p -and -not $p.HasExited) { $p.Kill(); $p.WaitForExit(5000) | Out-Null }  # この台本が起こした窓だけ
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
        Exit-NemLock $lock
    }
    if (Test-Path -LiteralPath $bmp) {
        $png = Join-Path $Out ($c.name + ".png")
        $img = [System.Drawing.Image]::FromFile($bmp)
        $img.Save($png, [System.Drawing.Imaging.ImageFormat]::Png)
        $img.Dispose()
        Write-Host "[capture] $png"
    } else { Write-Host "[capture] $($c.name): 絵が無い" }
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
if (-not (Complete-NemOnly "場面")) { exit 1 }   # 撮った場面が 0 件・当たらない指定は偽の成功にしない
