# M-x version の確かめ（W-34）: 隔離した一時フォルダの写しを窓なしで走らせ、走っている間に起動した場所の実行ファイルを入れ替えて、
# 出る文面を見る。起動した場所に置くのは写しと壊した物で、起こすのは最初の写しだけ（版の情報を書き換えた物・壊した物は起こさない）。
#   powershell -File scripts\version-test.ps1 [-Exe build\nem.exe] [-NewBuildDir <別のビルドの置き場>]
# -NewBuildDir があれば、1 回目の入れ替えは本物の置き方（scripts\deploy.ps1。起動中の exe の名前を変えて退け、登録簿も書かせる）で、
# 別のビルドの commit と日時が出ることを見る。無ければ、版の情報の日時だけを先の時刻に書き換えた写しを置く。
param(
    [string]$Exe = "",
    [string]$NewBuildDir = ""
)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$Exe = (Resolve-Path $Exe).Path
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-version-" + $PID)
$app = Join-Path $tmp "app"
$work = Join-Path $tmp "work"
New-Item -ItemType Directory -Force -Path $app, $work | Out-Null
$script:failed = 0
function Check([string]$name, [bool]$ok, [string]$detail = "") {
    if ($ok) { Write-Host "PASS $name" }
    else { $script:failed++; Write-Host "FAIL $name"; if ($detail) { Write-Host "  $detail" } }
}
function Get-Stamp([string]$path) {
    $v = [string](Get-Item -LiteralPath $path).VersionInfo.ProductVersion
    if ($v -notmatch '^(\S+) \(spec (\S+), (\S+), (\d{4}-\d\d-\d\d \d\d:\d\d)\)$') { throw "$path の版の情報が読めない: $v" }
    $stamp = @{ version = $Matches[1]; spec = $Matches[2]; commit = $Matches[3]; time = $Matches[4]; full = $null }
    # 秒まで入った日時（NemBuildTime）は .NET の版の情報には出ないので、リソースのバイトから取る
    $text = [System.Text.Encoding]::Unicode.GetString([System.IO.File]::ReadAllBytes($path))
    $m = [regex]::Match($text, [regex]::Escape($stamp.time) + ':\d\d')
    if (-not $m.Success) { $text = [System.Text.Encoding]::Unicode.GetString([System.IO.File]::ReadAllBytes($path), 1, (Get-Item -LiteralPath $path).Length - 1); $m = [regex]::Match($text, [regex]::Escape($stamp.time) + ':\d\d') }
    if (-not $m.Success) { throw "$path の NemBuildTime が読めない" }
    $stamp.full = $m.Value
    return $stamp
}
function Get-Shown([string]$commit) {
    if ($commit -eq "unknown") { return "commit 不明" }
    return $commit -replace '-dirty$', '（未コミットの変更あり）'
}
# 版の情報（UTF-16）の日時だけを書き換えた写し。起こさない
function Write-Restamped([string]$from, [string]$to, [string]$oldTime, [string]$newTime) {
    $latin = [System.Text.Encoding]::GetEncoding(28591)   # バイト列のまま置き換える
    $text = $latin.GetString([System.IO.File]::ReadAllBytes($from))
    $a = $latin.GetString([System.Text.Encoding]::Unicode.GetBytes($oldTime))
    $b = $latin.GetString([System.Text.Encoding]::Unicode.GetBytes($newTime))
    [System.IO.File]::WriteAllBytes($to, $latin.GetBytes($text.Replace($a, $b)))
}

$exeCopy = Join-Path $app "nem.exe"
Copy-Item -LiteralPath $Exe -Destination $exeCopy
Copy-Item -LiteralPath (Join-Path (Split-Path $Exe -Parent) "nem-resources") -Destination (Join-Path $app "nem-resources") -Recurse
$mine = Get-Stamp $exeCopy
function Get-Label($stamp) { return $stamp.version + " (spec " + $stamp.spec + ", " + (Get-Shown $stamp.commit) + ", " + $stamp.time + ")" }
$own = "nem " + (Get-Label $mine)
# 版の番号は根の version.txt と同じ
$expectedNumber = ([System.IO.File]::ReadAllText((Join-Path $root "version.txt"))).Trim()
# 仕様の版は docs\spec\VERSION と同じ（nem.specVersion・版の表記の括弧内）
$expectedSpec = ([System.IO.File]::ReadAllText((Join-Path $root "docs\spec\VERSION"))).Trim()
Check "spec-version" ($mine.spec -eq $expectedSpec) "$($mine.spec) / $expectedSpec"
Check "number" ($mine.version -eq $expectedNumber -and (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion -eq "$expectedNumber.0") "$($mine.version) / $expectedNumber"

$ask = "key M-x`ntype version`nkey RET"
$names = @("same", "newer", "missing", "broken", "noinfo", "older", "restored")
$lines = @("sleep 1500")
for ($i = 0; $i -lt $names.Count; $i++) {
    if ($i -gt 0) { $lines += "touch $work\s$i", "waitfile $work\g$i" }
    $lines += $ask, ("dump " + $names[$i])
}
$lines += "key M-:", 'type "js="+nem.call("version")', "key RET", "sleep 500", "dump js"
$steps = Join-Path $work "steps.txt"
$out = Join-Path $work "out.txt"
[System.IO.File]::WriteAllText($steps, (($lines -join "`n") + "`n"), (New-Object System.Text.UTF8Encoding($false)))

$envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_SHELL_OFFSCREEN" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
. (Join-Path $PSScriptRoot "lock.ps1")
. (Join-Path $PSScriptRoot "lib\drive-judge.ps1")   # drive の終了コード・step-error を失敗にする（#122）
$lock = Enter-NemLock
$p = $null
$placed = $null
$aside = 0
function Set-Aside { $script:aside++; [System.IO.File]::Move($exeCopy, "$exeCopy.$script:aside.deleteme") }
try {
    $p = Start-Process -FilePath $exeCopy -ArgumentList "--drive", ('"' + $steps + '"'), ('"' + $out + '"') -WorkingDirectory $work -PassThru
    $null = $p.Handle
    for ($i = 1; $i -lt $names.Count; $i++) {
        $until = (Get-Date).AddSeconds(90)
        while (-not (Test-Path -LiteralPath "$work\s$i") -and -not $p.HasExited -and (Get-Date) -lt $until) { Start-Sleep -Milliseconds 50 }
        if (-not (Test-Path -LiteralPath "$work\s$i")) { throw "段 $i の合図が来ない（exited=$($p.HasExited)）" }
        switch ($names[$i]) {
            "newer" {
                if ($NewBuildDir) {
                    # 本物の置き方。環境の切り替えと順番待ちは scripts\deploy.ps1 が自分で行う
                    & (Join-Path $PSScriptRoot "deploy.ps1") -Dest $app -BuildDir (Resolve-Path $NewBuildDir).Path | Out-Host
                    if (-not $?) { throw "deploy.ps1 が失敗" }
                    $placed = Get-Stamp $exeCopy
                } else {
                    Set-Aside
                    $placed = @{ version = $mine.version; spec = $mine.spec; commit = $mine.commit; time = ("2999" + $mine.time.Substring(4)) }
                    Write-Restamped $Exe $exeCopy $mine.full ("2999" + $mine.full.Substring(4))
                }
            }
            "missing" { Set-Aside }
            "broken" { [System.IO.File]::WriteAllText($exeCopy, "not an exe") }
            "noinfo" { Copy-Item -LiteralPath (Join-Path (Split-Path $Exe -Parent) "nem-mcp.exe") -Destination $exeCopy -Force }   # 版の情報の無い exe
            "older" { Write-Restamped $Exe $exeCopy $mine.full ("1999" + $mine.full.Substring(4)) }
            "restored" { Copy-Item -LiteralPath $Exe -Destination $exeCopy -Force }
        }
        [System.IO.File]::WriteAllText("$work\g$i", "")
    }
    if (-not $p.WaitForExit(90000)) { throw "終わらない" }
    $text = Get-Content -Raw -Encoding UTF8 -LiteralPath $out
    $dp = @(Get-DriveRawProblems -Out $text -Code $p.ExitCode)
    if ($dp.Count) { throw "nem --drive が失敗: $($dp -join '; ')" }
    $echo = @{}
    foreach ($part in ($text -split "##### ")) {
        $head = ($part -split "`r?`n")[0].Trim()
        $m = [regex]::Match($part, '(?m)^echo: (.*?)\r?$')
        if ($head -like "dump *" -and $m.Success) { $echo[$head.Substring(5)] = $m.Groups[1].Value }
    }
    foreach ($n in @($names) + "js") { Write-Host ("  [{0}] {1}" -f $n, $echo[$n]) }
    Check "same" ($echo["same"].StartsWith($own + " 置かれた版と同じ ") -and $echo["same"].EndsWith("nem.exe"))
    Check "newer" ($echo["newer"].StartsWith("この起動より新しい版が置かれています（" + (Get-Label $placed) + "）。閉じて起動し直してください ") -and $echo["newer"].Contains("起動中: " + (Get-Label $mine)))
    Check "missing" ($echo["missing"].StartsWith($own + "・置かれている版は読めません（起動した場所に実行ファイルがありません）"))
    Check "broken" ($echo["broken"].StartsWith($own + "・置かれている版は読めません（版の情報を読めません）"))
    Check "noinfo" ($echo["noinfo"].StartsWith($own + "・置かれている版は読めません（"))
    Check "older" ($echo["older"].StartsWith("この起動と違う版（起動中より前のビルド）が置かれています（") -and $echo["older"].Contains("1999"))
    Check "restored" ($echo["restored"].StartsWith($own + " 置かれた版と同じ "))
    Check "js" ($echo["js"].Contains("js=" + $own + " 置かれた版と同じ "))
} catch {
    $script:failed++
    Write-Host "FAIL $($_.Exception.Message)"
    if (Test-Path -LiteralPath $out) { Get-Content -Encoding UTF8 -LiteralPath $out }
} finally {
    # 起こしたのは自分の写しだけ。残っていれば終わらせる
    if ($p -and -not $p.HasExited) { $p.Kill(); $null = $p.WaitForExit(5000) }
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    for ($i = 0; $i -lt 30 -and (Test-Path -LiteralPath $tmp); $i++) {
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $tmp) { Start-Sleep -Milliseconds 500 }
    }
}
Write-Host "--- 失敗 $script:failed"
exit ([int]($script:failed -gt 0))
