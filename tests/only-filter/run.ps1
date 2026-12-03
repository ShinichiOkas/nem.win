# 絞り込み（-Only・-Family・-Select）の入口が偽の合格を出さないことの試験。regress.ps1 から呼ばれる。
#   pwsh -NoProfile -File tests\only-filter\run.ps1 [-Exe build\nem.exe]
# ⑴ 部品 scripts\lib\only-filter.ps1 の単体: "a,b"・引用符つき "a","b"（シェルが 1 語で渡す形）・空白区切り・余りの語・0 件・当たらない指定
# ⑵ 各入口に存在しない名前（引用符つきの 2 語を含む）を渡すと、窓を起こさずに失敗（終了コード 1・「該当する…が無い」または「知らない…」）になる
# 場面を実際に走らせる確かめはしない（速い）。存在しない名前だけを使うので、nem を起こす入口でも起こす前に止まる。
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh" } else { "powershell" }
. (Join-Path $repo "scripts\lib\only-filter.ps1")
$script:fail = 0
function Check([string]$Label, [bool]$Ok, [string]$Detail = "") {
    if ($Ok) { Write-Host "PASS $Label" } else { $script:fail++; Write-Host "FAIL $Label $Detail" }
}

# ---- ⑴ 部品の単体
$n = @(ConvertTo-NemNames @('"a","b"'))
Check "names: 引用符つきの 1 語 `"a`",`"b`" を 2 つに分ける" ($n.Count -eq 2 -and $n[0] -eq "a" -and $n[1] -eq "b") ($n -join "|")
$n = @(ConvertTo-NemNames @("a,b", "c d", "'e';f"))
Check "names: カンマ・空白・セミコロン・一重引用符で分ける" ($n -join "|" -eq "a|b|c|d|e|f") ($n -join "|")

Initialize-NemOnly "unit" @('"x-*","y-1"') @()
Check "wanted: 引用符つきの 2 指定が当たる" ((Test-NemWanted "x-light") -and (Test-NemWanted "y-1") -and -not (Test-NemWanted "z")) ""
Check "complete: 全部の指定が当たって走らせた物があれば合格" (Complete-NemOnly) ""

Initialize-NemOnly "unit" @("x-*", "typo") @()
$null = Test-NemWanted "x-1"
$o = (Complete-NemOnly "場面" 6>&1 | Out-String)
Check "complete: 当たらない指定が 1 つでもあれば失敗" (-not (Complete-NemOnly "場面" 6>$null) -and $o -match "typo") $o

Initialize-NemOnly "unit" @("nope") @()
$null = Test-NemWanted "x-1"
Check "complete: 走らせた物が 0 件なら失敗" (-not (Complete-NemOnly "場面" 6>$null)) ""

Initialize-NemOnly "unit" @("a") @("b", "-Onyl")
Check "extra: -Only a b の 2 語目も指定に入り、- で始まる語は知らない引数として失敗" ((Test-NemWanted "b") -and -not (Complete-NemOnly "場面" 6>$null)) ""

Initialize-NemOnly "unit" @("*") @()
$null = Test-NemWanted "anything"
Check "default: 既定の `"*`" は全部が対象で、走らせた物があれば合格" (Complete-NemOnly) ""
Initialize-NemOnly "unit" @("*") @()
Check "default: 既定でも走らせた物が 0 件なら失敗" (-not (Complete-NemOnly "場面" 6>$null)) ""

# ---- ⑶ 撮影の一時フォルダの掃除（scripts\lib\clear-stale-shots.ps1）: 古く・中のプロセスが無い物だけ消し、junction のリンク先は残す
. (Join-Path $repo "scripts\lib\clear-stale-shots.ps1")
$root = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-onlytest-clean-" + $PID)
$null = New-Item -ItemType Directory -Force -Path $root
$target = Join-Path $root "link-target"
$null = New-Item -ItemType Directory -Force -Path $target
Set-Content -LiteralPath (Join-Path $target "keep.txt") "keep"
function New-OldShot([string]$name, [double]$ageHours) {
    $d = Join-Path $root $name
    $null = New-Item -ItemType Directory -Force -Path (Join-Path $d "local")
    Set-Content -LiteralPath (Join-Path $d "shot.bmp") "x"
    $t = (Get-Date).AddHours(-$ageHours)
    foreach ($x in @(Get-ChildItem -LiteralPath $d -Force) + @(Get-Item -LiteralPath $d)) { $x.LastWriteTime = $t }
    (Get-Item -LiteralPath $d).LastWriteTime = $t
    return $d
}
$dOld = New-OldShot "nemshot-1-old" 5
$dFresh = New-OldShot "nemshot-2-fresh" 0.1
$dLink = New-OldShot "nemshot-3-link" 5
$null = & cmd.exe /c mklink /J ('"' + (Join-Path $dLink "local\jn") + '"') ('"' + $target + '"')
(Get-Item -LiteralPath $dLink).LastWriteTime = (Get-Date).AddHours(-5)
$dBusy = New-OldShot "nemshot-4-busy" 5
$busy = Start-Process -FilePath $ps -ArgumentList @("-NoProfile", "-Command", "Start-Sleep -Seconds 120 # nemshot-4-busy") -PassThru -WindowStyle Hidden
try {
    Start-Sleep -Milliseconds 800
    $n = Clear-NemStaleShots -MinAgeHours 2 -Root $root
    Check "clean: 古くて動いているプロセスの無い物（junction を含む物も）を消す（2 個）" ($n -eq 2 -and -not (Test-Path -LiteralPath $dOld) -and -not (Test-Path -LiteralPath $dLink)) "（消した $n 個）"
    Check "clean: junction のリンク先の中身は残る" (Test-Path -LiteralPath (Join-Path $target "keep.txt")) ""
    Check "clean: 更新から 2 時間たたない物は残す" (Test-Path -LiteralPath $dFresh) ""
    Check "clean: 名前をコマンドラインに持つプロセスが動いている物は残す" (Test-Path -LiteralPath $dBusy) ""
} finally {
    if ($busy -and -not $busy.HasExited) { $busy.Kill() }
    $null = Remove-NemTree $root -Retry 5 -DelayMs 300
}

# ---- ⑵ 各入口に存在しない名前を渡す
$bogus = "no-such-scene-zz"
$quoted = '"no-such-a-zz","no-such-b-zz"'   # シェルが引用符つきの 1 語で渡す形（偽の合格の元だった）
$entries = @(
    @{ n = "tests\display-shots\verify.ps1";   a = @("-Exe", $Exe, "-Only") }
    @{ n = "tests\display-shots\capture.ps1";  a = @("-Exe", $Exe, "-Only") }
    @{ n = "tests\display-table\capture.ps1";  a = @("-Exe", $Exe, "-Only") }
    @{ n = "scripts\conformance.ps1";          a = @("-Exe", $Exe, "-Only") }
    @{ n = "scripts\spec-test.ps1";            a = @("-Exe", $Exe, "-Only") }
    @{ n = "scripts\audit-features.ps1";       a = @("-Exe", $Exe, "-Only") }
    @{ n = "scripts\packages-test.ps1";        a = @("-Exe", $Exe, "-Only") }
    @{ n = "scripts\doctor-test.ps1";          a = @("-Exe", $Exe, "-Only") }
    @{ n = "scripts\generate-test.ps1";        a = @("-Exe", $Exe, "-Only") }
    @{ n = "scripts\iface-diff.ps1";           a = @("-Static", "-Out", (Join-Path ([System.IO.Path]::GetTempPath()) ("nem-onlytest-" + $PID)), "-Family") }
    @{ n = "tests\iface-diff\run-D.ps1";       a = @("-Only") }
    @{ n = "docs\spec-audit\ck\run.ps1";       a = @("-Exe", $Exe, "-Only") }
    @{ n = "docs\spec-audit\ck\drive.ps1";     a = @("-Exe", $Exe, "-Only") }
    @{ n = "scripts\perf.ps1";                 a = @("-Exe", $Exe, "-Select") }
)
foreach ($e in $entries) {
    $file = Join-Path $repo $e.n
    if (-not (Test-Path -LiteralPath $file)) { Check "$($e.n): 入口がある" $false "（無い）"; continue }
    # 引用符つきの 2 語（偽の合格の元だった形）は全入口。ふつうの 1 語は、場面を選ぶ主な 3 入口だけ（実時間を減らす）
    $variants = if ($e.n -match "verify|conformance|iface-diff\.ps1") { @($bogus, $quoted) } else { @($quoted) }
    foreach ($v in $variants) {
        $argList = @("-NoProfile", "-File", $file) + @($e.a) + @($v)
        $text = (& $ps @argList 2>&1 | Out-String)
        $rc = $LASTEXITCODE
        Check "$($e.n) ${v}: 該当なしで失敗する（終了コード 1・偽の合格にしない）" ($rc -eq 1 -and $text -match "該当する|知らない|no scripts|no tests") "（終了コード $rc）$($text.Substring(0, [Math]::Min(300, $text.Length)))"
        Check "$($e.n) ${v}: 合格・成功の文言を出さない" ($text -notmatch "すべて通った|すべて PASS") ""
    }
}
$tmpOut = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-onlytest-" + $PID)
if (Test-Path -LiteralPath $tmpOut) { Remove-Item -LiteralPath $tmpOut -Recurse -Force -ErrorAction SilentlyContinue }

if ($script:fail) { Write-Host "only-filter: $($script:fail) 件失敗"; exit 1 }
Write-Host "only-filter: すべて通った"
exit 0
