# 画面の見え方（幅の広い字形・変換中の下線・暗い表示・拡大率）を画面の外の窓で撮り直す。前面もキー入力も取らず、
# IME・クリップボード・利用者の設定（テーマ・拡大率）に触れない。明暗は NEM_SHELL_THEME、拡大率は NEM_TEST_SCALE、
# 変換中の文字は NEM_TEST_COMPOSITION（どれも試験の形の指定）。合否は出さない。出た絵を目で見て確かめる。
#   pwsh -File tests\display-shots\capture.ps1 [-Exe build\nem.exe] [-Out <出力>] [-Only ime-*] [-Scales 100,150] [-Themes light,dark]
param(
    [string]$Exe = "",
    [string]$Out = "",
    [string[]]$Only = @("*"),
    [string[]]$Scales = @("100"),
    [string[]]$Themes = @("light"),
    [int]$Seconds = 8
)
$ErrorActionPreference = "Stop"
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
. (Join-Path $repo "scripts\lib\only-filter.ps1")
$Scales = @(ConvertTo-NemNames $Scales)   # powershell -File は "a,b" を 1 つで渡し、シェルは引用符つきで渡す
$Themes = @(ConvertTo-NemNames $Themes)
if ($Scales.Count -eq 0 -or $Themes.Count -eq 0) { Write-Host "FAIL capture: -Scales・-Themes が空（撮る組が 0 件）"; exit 1 }
Initialize-NemOnly "capture" $Only $args   # -Only a,b・"a","b"・-Only a b を全部読む。0 件・当たらない指定は終わりで失敗
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if (-not $Out) { $Out = Join-Path $repo "build\capture-display" }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path -LiteralPath $Out).Path
$utf8 = New-Object System.Text.UTF8Encoding($false)

$glyphs = @"
# 見出し **太字** *斜体* ``コード``

1234567890123456789012345678901234567890
①②③④⑤ ※注 ㈱ ☎☆★○●◎◇□△▽→←↑↓
① a ② b ③ c ※ d α β γ — – … “引用” ±×÷
あいうえおかきくけこ漢字（全角）ＡＢＣ１２３ ｱｲｳ
─│┌┐└┘├┤┬┴┼ ━┃ ═║╔╗╚╝ ╭╮╯╰
😀👍☀️☀ e` é が(結合) が

| 記号 | 幅 |
|---|--:|
| ① | 1 |
| 漢 | 2 |

長い行: この行は窓の幅より長いので折り返します。This line is long enough to wrap in the window, with ASCII and 日本語 mixed together to see the continuation mark at the right edge of the window.

``````js
function hello(name) {  // コメント
  return "こんにちは " + name;
}
``````
"@
$glyphs = $glyphs.Replace('e`', "e$([char]0x0301)").Replace("が(結合)", "$([char]0x304B)$([char]0x3099)(結合)")

$open = 'nem.findFile("{TMP}/glyphs.md");'
$end = 'nem.keys("M->"); nem.keys("RET");'
$long = "へんかんちゅうのながいもじれつです" * 6
$cases = @(
    @{ name = "text"; init = $open }
    @{ name = "terminal"; init = 'nem.call("terminal");'; terminal = $true }
    @{ name = "ime-terminal"; init = 'nem.call("terminal");'; terminal = $true; composition = "にほんごへんかん"; target = "4,8"; caret = 8 }
    @{ name = "numbers-split"; init = $open + 'nem.keys("M-x"); nem.insert("display-line-numbers-mode"); nem.keys("RET C-x 2 C-x 3 C-n C-n C-n C-SPC C-n C-n C-e");' }
    @{ name = "minibuffer"; init = $open + 'nem.keys("C-s"); nem.insert("長い行");' }
    @{ name = "isearch-cw"; init = $open + 'nem.keys("C-s"); nem.insert("あい"); nem.keys("C-w C-w");' }   # isearch 中の C-w（isearch-yank-word-or-char）。echo の I-search: と一致の強調
    @{ name = "completions"; init = $open + 'nem.keys("M-x"); nem.insert("toggle-"); nem.keys("TAB TAB");' }
    @{ name = "ime-clause"; init = $open + $end; composition = "きょうはいいてんきです"; target = "4,6"; caret = 6 }
    @{ name = "ime-clause-wrap"; init = $open + $end; composition = $long; target = "34,51"; caret = 51 }
    @{ name = "ime-minibuffer"; init = $open + 'nem.keys("C-x b");'; composition = "にほんごへんかん"; target = "4,8"; caret = 8 }
    @{ name = "ime-truncate"; init = $open + 'nem.keys("M-x"); nem.insert("toggle-truncate-lines"); nem.keys("RET"); nem.keys("M-> RET");'; composition = $long; target = "85,102"; caret = 102 }
)

. (Join-Path $repo "scripts\lock.ps1")
Add-Type -AssemblyName System.Drawing
# 端末の場面は偽の端末（NEM_TEST_FAKE_PTY）だけで撮る。指定を知らない古い exe では本物のシェルが起きるので、撮らない
$exeText = [System.Text.Encoding]::Unicode.GetString([System.IO.File]::ReadAllBytes($Exe))
$exeText2 = [System.Text.Encoding]::Unicode.GetString([System.IO.File]::ReadAllBytes($Exe), 1, (Get-Item -LiteralPath $Exe).Length - 1)
$hasFakePty = $exeText.Contains("NEM_TEST_FAKE_PTY") -or $exeText2.Contains("NEM_TEST_FAKE_PTY")
$e = [char]27
$pty = "PS C:\work> demo`r`n" +
    "$e[31mred$e[0m $e[32;1mbold-green$e[0m $e[4munderline$e[0m $e[7minverse$e[0m $e[3mitalic$e[0m $e[9mstrike$e[0m $e[2mdim$e[0m`r`n" +
    ((0..15 | ForEach-Object { "$e[48;5;${_}m  " }) -join "") + "$e[0m`r`n" +
    ((0..35 | ForEach-Object { "$e[48;5;$(16 + $_)m  " }) -join "") + "$e[0m`r`n" +
    ((0..63 | ForEach-Object { "$e[48;2;$($_ * 4);80;$(255 - $_ * 4)m " }) -join "") + "$e[0m`r`n" +
    "$e[44;97m 青地に白 $e[0m $e[33m日本語の全角 ABC ｱｲｳ ①②③$e[0m`r`n" +
    "┌────┬────┐`r`n│漢字│abcd│`r`n└────┴────┘`r`n" +
    "1234567890123456789012345678901234567890`r`n" +
    "$e[10;20H$e[35m<row10 col20>$e[0m$e[11;1H$e[4m      $e[0m|spaces-underline  $e[9m      $e[0m|spaces-strike" +
    # 2 セル以上が 1 つの書記素になる字（国旗・ZWJ の絵文字）の後ろの | が、下の行の目盛りの | とそろうこと
    "$e[14;1H|$([char]::ConvertFromUtf32(0x1F1EF))$([char]::ConvertFromUtf32(0x1F1F5))|$([char]::ConvertFromUtf32(0x1F468))$([char]0x200D)$([char]::ConvertFromUtf32(0x1F469))|end$e[15;1H|1234|5678|end$e[12;1HPS C:\work> "

foreach ($c in @($cases | Where-Object { Test-NemWanted $_.name })) {
    if ($c.terminal -and -not $hasFakePty) { Write-Host "[shot] $($c.name): この exe は偽の端末の指定を持たないので撮らない"; continue }
    foreach ($theme in $Themes) {
        foreach ($scale in $Scales) {
            $name = "{0}-{1}-{2}" -f $c.name, $theme, $scale
            $tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-shot-{0}-{1}" -f $PID, $name)
            New-Item -ItemType Directory -Force -Path (Join-Path $tmp "nemhome"), (Join-Path $tmp "local") | Out-Null
            [System.IO.File]::WriteAllText((Join-Path $tmp "glyphs.md"), $glyphs.Replace("`r`n", "`n"), $utf8)
            [System.IO.File]::WriteAllText((Join-Path $tmp "nemhome\init.js"), $c.init.Replace("{TMP}", $tmp.Replace('\', '/')), $utf8)
            $bmp = Join-Path $tmp "shot.bmp"
            $ptyFile = $null
            if ($c.terminal) {
                $ptyFile = Join-Path $tmp "pty.bin"
                [System.IO.File]::WriteAllText($ptyFile, $pty, $utf8)
            }
            $envs = @{ NEM_HOME = (Join-Path $tmp "nemhome"); USERPROFILE = $tmp; LOCALAPPDATA = (Join-Path $tmp "local"); NEM_NO_SHELL_REGISTER = "1"
                NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1"; NEM_SNAPSHOT = $bmp; NEM_SHELL_THEME = $theme
                NEM_TEST_SCALE = $(if ($scale -eq "100") { "100" } else { $scale })
                NEM_TEST_COMPOSITION = $c.composition; NEM_TEST_COMPOSITION_MS = [string](($Seconds - 3) * 1000)
                NEM_TEST_COMPOSITION_TARGET = $c.target; NEM_TEST_FAKE_PTY = $ptyFile
                NEM_TEST_COMPOSITION_CARET = $(if ($null -ne $c.caret) { [string]$c.caret } else { $null }) }
            $lock = Enter-NemLock
            $saved = @{}
            $p = $null
            try {
                foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
                $p = Start-Process -FilePath $Exe -WorkingDirectory $tmp -PassThru
                $null = $p.Handle
                if ($p.WaitForExit($Seconds * 1000)) { Write-Host "[shot] ${name}: 早く終わった（exit=$($p.ExitCode)）" }
            } finally {
                if ($p -and -not $p.HasExited) { $p.Kill(); $p.WaitForExit(5000) | Out-Null }  # この台本が起こした窓だけ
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
}
if (-not (Complete-NemOnly "場面")) { exit 1 }   # 撮った場面が 0 件・当たらない指定は偽の成功にしない
