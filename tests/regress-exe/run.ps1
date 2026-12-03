# exe と作業ツリーの対応の検査（scripts\lib\exe-fresh.ps1）の変異試験と、regress.ps1 が exe を取る入口に必ず -Exe $Exe を渡していることの機械の確かめ（#115）。regress.ps1 から呼ばれる。
#   pwsh -File tests\regress-exe\run.ps1 [-Exe build\nem.exe]
# 1. 隔離した小さな根（version.txt・src・include・CMakeLists.txt・cmake・js・resources）に本物の exe の写しを置き、
#    版が違う・どのコアのソースが exe より新しい・exe が無い、のどれでも失敗になること。新しさが合えば通ること。
# 2. verify.ps1 に -Exe で古い exe を明示しても stale-exe で失敗すること（前は -Exe を渡すと検査が働かなかった。抜け道なし）。
# 3. regress.ps1 の全ての段のうち、exe を取る入口（param に $Exe がある .ps1）を呼ぶ行は、全部 -Exe $Exe を渡している（渡し忘れの変異で検出されること）。
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
# 子の pwsh の出力（日本語）を UTF-8 で受ける（既定のコンソールが cp932 のまま単独で走らせても、出力の文字で判定する変異が化けて失敗にならないように）
try { [Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false) } catch {}
. (Join-Path $root "scripts\lib\exe-fresh.ps1")
$fail = 0
function Check([string]$Name, [bool]$Ok, [string]$Detail = "") { if ($Ok) { Write-Host "PASS $Name" } else { $script:fail++; Write-Host "FAIL $Name $Detail" } }

$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-regress-exe-" + $PID)
$utf8 = New-Object System.Text.UTF8Encoding($false)
try {
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $ver = ((Get-Item -LiteralPath $Exe).VersionInfo.FileVersion -replace '\.0$', '')
    function New-Root([string]$Name) {
        $r = Join-Path $tmp $Name
        foreach ($d in "src", "include", "cmake", "js", "resources", "bin") { New-Item -ItemType Directory -Force -Path (Join-Path $r $d) | Out-Null }
        [System.IO.File]::WriteAllText((Join-Path $r "version.txt"), $ver, $utf8)
        foreach ($f in "src\a.cpp", "include\a.h", "CMakeLists.txt", "cmake\b.cmake", "js\c.js", "resources\d.txt") { [System.IO.File]::WriteAllText((Join-Path $r $f), "x", $utf8) }
        Copy-Item -LiteralPath $Exe -Destination (Join-Path $r "bin\nem.exe")
        $old = [DateTime]::UtcNow.AddMinutes(-30)
        foreach ($f in Get-ChildItem -LiteralPath $r -Recurse -File) { $f.LastWriteTimeUtc = $old }
        (Get-Item (Join-Path $r "bin\nem.exe")).LastWriteTimeUtc = [DateTime]::UtcNow.AddMinutes(-10)
        $r
    }
    $r = New-Root "ok"
    $x = Test-NemExeFresh -Exe (Join-Path $r "bin\nem.exe") -Root $r
    Check "新しい exe は通る（ソースが exe より古い・版が一致）" $x.Ok ($x.Errors -join " / ")

    $r = New-Root "ver"
    [System.IO.File]::WriteAllText((Join-Path $r "version.txt"), "9.9.9", $utf8)
    $x = Test-NemExeFresh -Exe (Join-Path $r "bin\nem.exe") -Root $r
    Check "変異: version.txt の番号が exe の版と違えば失敗" ((-not $x.Ok) -and ($x.Errors -join " ") -match "版が違う") ($x.Errors -join " / ")

    foreach ($f in "src\a.cpp", "include\a.h", "CMakeLists.txt", "cmake\b.cmake", "js\c.js", "resources\d.txt") {
        $r = New-Root ("new-" + ($f -replace '[\\\.]', '-'))
        (Get-Item (Join-Path $r $f)).LastWriteTimeUtc = [DateTime]::UtcNow
        $x = Test-NemExeFresh -Exe (Join-Path $r "bin\nem.exe") -Root $r
        Check "変異: $f が exe より新しければ失敗" ((-not $x.Ok) -and ($x.Errors -join " ") -match "exe より新しいソース") ($x.Errors -join " / ")
    }

    $r = New-Root "noexe"
    $x = Test-NemExeFresh -Exe (Join-Path $r "bin\none.exe") -Root $r
    Check "変異: exe が無ければ失敗" ((-not $x.Ok) -and ($x.Errors -join " ") -match "exe が無い") ($x.Errors -join " / ")

    # ---- 2. verify.ps1 に -Exe で古い exe を明示しても失敗する（抜け道なし）。本物の作業ツリーの src より古い更新時刻の exe の写しを渡す
    $stale = Join-Path $tmp "stale\nem.exe"
    New-Item -ItemType Directory -Force -Path (Split-Path $stale -Parent) | Out-Null
    Copy-Item -LiteralPath $Exe -Destination $stale
    (Get-Item -LiteralPath $stale).LastWriteTimeUtc = [DateTime]::new(2020, 1, 1, 0, 0, 0, [DateTimeKind]::Utc)
    $o = (& pwsh -NoProfile -File (Join-Path $root "tests\display-shots\verify.ps1") -Exe $stale 2>&1 | Out-String)
    Check "変異: verify.ps1 に古い exe を -Exe で渡しても stale-exe で失敗（抜け道なし）" (($LASTEXITCODE -ne 0) -and $o -match "FAIL stale-exe") $o

    # ---- 2b. exe の隣の built-in の JS が pin の blob と同じバイトであること（#121）。build\ と out\nem\ の両方の形の置き場で、1 バイト足す・消す・古い物が残るで失敗する
    $srcScripts = Join-Path (Split-Path $Exe -Parent) "nem-resources\scripts"
    $chk = Join-Path $root "tests\builtin-bytes\check.ps1"
    if (-not (Test-Path -LiteralPath $srcScripts)) { Check "built-in の置き場（exe の隣の nem-resources\scripts）がある" $false $srcScripts }
    else {
        foreach ($layout in "build", "out\nem") {
            $pl = Join-Path $tmp "$($layout -replace '\\','-')\nem-resources\scripts"
            New-Item -ItemType Directory -Force -Path $pl | Out-Null
            Copy-Item -Path (Join-Path $srcScripts "*") -Destination $pl -Recurse -Force
            $null = & pwsh -NoProfile -ExecutionPolicy Bypass -File $chk -Placed $pl 2>&1
            Check "built-in 置き場 ${layout}: pin と同じバイトなら通る" ($LASTEXITCODE -eq 0) "exit $LASTEXITCODE"
            $js = @(Get-ChildItem -LiteralPath $pl -Filter *.js | Sort-Object Name)[0]
            $orig = [System.IO.File]::ReadAllBytes($js.FullName)
            [System.IO.File]::WriteAllBytes($js.FullName, $orig + [System.Text.Encoding]::UTF8.GetBytes("`n// x`n"))
            $o = (& pwsh -NoProfile -ExecutionPolicy Bypass -File $chk -Placed $pl 2>&1 | Out-String)
            Check "変異 ${layout}: built-in の JS（$($js.Name)）に 1 行足すと失敗" (($LASTEXITCODE -ne 0) -and $o -match "FAIL") $o
            [System.IO.File]::WriteAllBytes($js.FullName, $orig)
            Remove-Item -LiteralPath $js.FullName
            $o = (& pwsh -NoProfile -ExecutionPolicy Bypass -File $chk -Placed $pl 2>&1 | Out-String)
            Check "変異 ${layout}: built-in の JS が 1 本無いと失敗" (($LASTEXITCODE -ne 0) -and $o -match "が無い") $o
            [System.IO.File]::WriteAllBytes($js.FullName, $orig)
            [System.IO.File]::WriteAllText((Join-Path $pl "old-gone.js"), "x", $utf8)
            $o = (& pwsh -NoProfile -ExecutionPolicy Bypass -File $chk -Placed $pl 2>&1 | Out-String)
            Check "変異 ${layout}: pin に無い古い JS が残っていると失敗" (($LASTEXITCODE -ne 0) -and $o -match "古い物") $o
        }
    }
    # regress.ps1 が、使う exe の隣の置き場を -Placed で検査する段を持つ（段を消す・-Placed を外すと検出される）
    $rt = [System.IO.File]::ReadAllText((Join-Path $root "scripts\regress.ps1"))
    $placedRe = 'Invoke-Stage "exe-builtin-bytes"[^\n]*builtin-bytes\\check\.ps1"\)\s+-Placed\s+\(Join-Path \(Split-Path \$Exe -Parent\) "nem-resources\\scripts"\)'
    Check "regress.ps1 は使う exe の隣の nem-resources\scripts を check.ps1 -Placed で検査する" ($rt -match $placedRe)
    Check "変異: -Placed を外すと検出される" (($rt -replace '\s+-Placed\s+\(Join-Path \(Split-Path \$Exe -Parent\) "nem-resources\\scripts"\)', '') -notmatch $placedRe)

    # ---- 3. regress.ps1 の呼びに -Exe $Exe が付いている
    function Find-ExeLessCalls([string]$RegressText) {
        $bad = @()
        foreach ($line in ($RegressText -split "\r?\n")) {
            if ($line -match '^\s*#') { continue }
            foreach ($m in [regex]::Matches($line, '"((?:scripts|tests)[\\/][^"]+?\.ps1|[A-Za-z0-9_\-]+\.ps1)"')) {
                $rel = $m.Groups[1].Value
                $cands = @()
                if ($rel -match '[\\/]') { $cands += (Join-Path $root $rel) } else { $cands += (Join-Path $root "scripts\$rel") }
                $target = $cands | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
                if (-not $target) { continue }
                $head = (Get-Content -LiteralPath $target -TotalCount 80 -Encoding UTF8) -join "`n"
                $pm = [regex]::Match($head, '(?s)\bparam\s*\((.*?)\n\)|\bparam\s*\(([^\n]*)\)')
                $paramText = if ($pm.Success) { $pm.Value } else { "" }
                if ($paramText -match '\$Exe\b' -and $line -notmatch '-Exe\s+\$Exe\b') { $bad += "$rel : $($line.Trim().Substring(0, [Math]::Min(120, $line.Trim().Length)))" }
            }
        }
        $bad
    }
    $regressText = [System.IO.File]::ReadAllText((Join-Path $root "scripts\regress.ps1"))
    $bad = @(Find-ExeLessCalls $regressText)
    Check "regress.ps1 の exe を取る入口の呼びは全部 -Exe `$Exe を渡している" ($bad.Count -eq 0) ($bad -join " / ")
    $mut = $regressText -replace '("doctor-test\.ps1"\) )-Exe \$Exe', '$1'
    Check "変異: -Exe `$Exe を 1 つ抜くと検出される（変異が効いている）" ($mut -ne $regressText) "置換が効かなかった"
    $bad2 = @(Find-ExeLessCalls $mut)
    Check "変異: -Exe `$Exe の渡し忘れ（doctor-test）を検出する" (@($bad2 | Where-Object { $_ -match "doctor-test" }).Count -ge 1) ($bad2 -join " / ")

    # ---- 4. 起動するが応答しない exe（何も返さず眠り続ける）を -Exe に渡しても、窓・drive を使う入口が、上限の時間内に失敗になる（時間切れが失敗でなく成功・無限待ちにならない）
    # 偽の exe は Windows PowerShell の Add-Type で作る（OS 同梱だけ）。入口は並行に走らせる（全体で最長の 1 本ぶんの約 2 分）
    $fakeDir = Join-Path $tmp "fake-exe"
    New-Item -ItemType Directory -Force -Path $fakeDir | Out-Null
    $fakeExe = Join-Path $fakeDir "nem.exe"
    & powershell.exe -NoProfile -Command "Add-Type -OutputAssembly '$fakeExe' -OutputType ConsoleApplication -TypeDefinition 'public class P { public static void Main() { System.Threading.Thread.Sleep(-1); } }'" 2>&1 | Out-Null
    if (-not (Test-Path -LiteralPath $fakeExe)) { Check "偽の exe（眠り続ける）を作れる" $false }
    else {
        $hang = @(
            @{ n = "launch-check"; limit = 40;  a = @("scripts\launch-check.ps1", "-Exe", $fakeExe, "-Png", (Join-Path $fakeDir "x.png")) },
            @{ n = "drive-check";  limit = 130; a = @("scripts\drive-check.ps1", "-Script", "tests\run-case\run.ps1", "-Exe", $fakeExe) },
            @{ n = "state-test";   limit = 130; a = @("scripts\state-test.ps1", "-Exe", $fakeExe) },
            @{ n = "packages-test"; limit = 130; a = @("scripts\packages-test.ps1", "-Exe", $fakeExe) },
            @{ n = "width-sites";  limit = 160; a = @("tests\width-sites\run.ps1", "-Exe", $fakeExe) },
            @{ n = "socket-check"; limit = 200; a = @("tests\remote\socket-check.ps1", "-Exe", $fakeExe) }
        )
        $jobs = foreach ($h in $hang) {
            Start-Job -Name $h.n -ScriptBlock { param($root, $a) Set-Location $root; $env:NEM_NO_WEBVIEW_TEMPLATE = "1"; $t0 = Get-Date; & pwsh -NoProfile -File @a 2>&1 | Out-Null; [pscustomobject]@{ Code = $LASTEXITCODE; Seconds = ((Get-Date) - $t0).TotalSeconds } } -ArgumentList $root, (, $h.a)
        }
        $null = Wait-Job $jobs -Timeout 300
        foreach ($h in $hang) {
            $j = $jobs | Where-Object { $_.Name -eq $h.n }
            if ($j.State -ne "Completed") { Check "変異: 応答しない exe で $($h.n) が上限（$($h.limit) 秒）内に終わる" $false "300 秒待っても終わらない（$($j.State)）"; continue }
            $r = @(Receive-Job $j)[-1]
            Check "変異: 応答しない exe で $($h.n) は失敗（exit 0 にならない）し、$($h.limit) 秒以内に終わる" (($r.Code -ne 0) -and ($r.Seconds -le $h.limit)) ("exit $($r.Code)・$([int]$r.Seconds) 秒")
        }
        $jobs | Stop-Job -ErrorAction SilentlyContinue; $jobs | Remove-Job -Force -ErrorAction SilentlyContinue
        # 偽の exe（この試験が作った物だけ。パスで特定）が残っていれば終わらせる
        foreach ($left in @(Get-Process nem -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $fakeExe })) { Stop-Process -Id $left.Id -Force -ErrorAction SilentlyContinue }
    }
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
if ($fail) { Write-Host "FAIL regress-exe: $fail 件"; exit 1 }
Write-Host "regress-exe: すべて通った"
exit 0
