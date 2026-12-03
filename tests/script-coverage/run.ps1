# script-coverage の試験: 「確かめた」でなく「走った」だけを数える偽の合格を作らない。
#   powershell -File tests\script-coverage\run.ps1 [-Exe build\nem.exe]
#   1〜4  script-coverage.ps1 の判定（一覧: <名前>TAB<1|0>）: 欠けた一覧・確かめが無い一覧・全部確かめた一覧
#   5〜   実行器（nem --conformance）の書く一覧: expect の無い呼び出し・setup の中の実行・落ちた台本・keys の段の check・check の項目の規則
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh" } else { "powershell" }
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-scov-test-" + $PID)
New-Item -ItemType Directory -Force -Path $work | Out-Null
$failed = 0
function Check([string]$name, [bool]$ok, [string]$detail = "") { if ($ok) { Write-Host "ok   $name" } else { Write-Host "FAIL $name $detail"; $script:failed++ } }
$utf8 = New-Object System.Text.UTF8Encoding($false)
function Invoke-Coverage([string[]]$Lists) {
    return (& $ps -NoProfile -File (Join-Path $root "scripts\script-coverage.ps1") -Exe $Exe -Files $Lists 2>&1 | Out-String)
}
# 実行器に台本 1 本を走らせ、<名前> -> 1|0 の表と、実行器の出力と、終了コードを返す
function Invoke-Script([string]$name, [string]$json) {
    $dir = Join-Path $work $name
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    [System.IO.File]::WriteAllText((Join-Path $dir "$name.json"), $json, $utf8)
    $cov = Join-Path $work "$name.cov"
    $o = & $ps -NoProfile -File (Join-Path $root "scripts\conformance.ps1") -Exe $Exe -SkipRegistry -ScriptDir $dir -Out (Join-Path $work "out-$name") -CoverageOut $cov 2>&1 | Out-String
    $code = $LASTEXITCODE
    $t = @{}
    if (Test-Path -LiteralPath $cov) {
        foreach ($l in @(Get-Content -Encoding UTF8 -LiteralPath $cov)) { if ($l.Trim()) { $p = $l.Split("`t"); $t[$p[0]] = $p[1] } }
    }
    return [pscustomobject]@{ Table = $t; Output = $o; Code = $code }
}
try {
    # 1. ほとんど空の一覧（forward-char だけ・確かめた）: 失敗・段に入らない行が出る・確かめた 1 件は出ない
    $f1 = Join-Path $work "few.txt"
    [IO.File]::WriteAllText($f1, "forward-char`t1`n")
    $o = Invoke-Coverage @($f1)
    Check "1 few names: exit non-zero" ($LASTEXITCODE -ne 0) $o
    Check "1 few names: never-entered lines are listed" ($o -match "台本の段に入らない: kill-line" -and $o -match "台本の段に入らない: help-quit")
    Check "1 few names: the verified one is not listed" ($o -notmatch "(入らない|確かめが無い[^:]*): forward-char\b")
    # 2. 一覧のファイルが無ければ失敗
    $o = Invoke-Coverage @((Join-Path $work "none.txt"))
    Check "2 missing list file: exit non-zero" ($LASTEXITCODE -ne 0) $o
    # 3. 偽陽性: 登録簿の全コマンドが「本体に入った（0）」だけの一覧は、確かめていないので失敗（走ったことを確かめたことにしない）
    $reg = Join-Path $work "registry.json"
    $envsSaved = @{}
    foreach ($e in @("NEM_HOME", "USERPROFILE", "LOCALAPPDATA", "NEM_NO_SHELL_REGISTER", "NEM_NO_CLIPBOARD", "NEM_SHELL_OFFSCREEN")) { $envsSaved[$e] = [Environment]::GetEnvironmentVariable($e) }
    . (Join-Path $root "scripts\lock.ps1")
    $iso = Join-Path $work "iso"; New-Item -ItemType Directory -Force -Path $iso | Out-Null
    [Environment]::SetEnvironmentVariable("NEM_HOME", (Join-Path $iso "nemhome")); [Environment]::SetEnvironmentVariable("USERPROFILE", $iso)
    [Environment]::SetEnvironmentVariable("LOCALAPPDATA", (Join-Path $iso "local")); [Environment]::SetEnvironmentVariable("NEM_NO_SHELL_REGISTER", "1")
    [Environment]::SetEnvironmentVariable("NEM_NO_CLIPBOARD", "1"); [Environment]::SetEnvironmentVariable("NEM_SHELL_OFFSCREEN", "1")
    $lock = Enter-NemLock
    try {
        $p = Start-Process -FilePath (Resolve-Path $Exe).Path -ArgumentList @("--dump-registry", ('"' + $reg + '"')) -WorkingDirectory $iso -PassThru
        $null = $p.Handle
        if (-not $p.WaitForExit(90000)) { $p.Kill(); $p.WaitForExit(5000) | Out-Null }
    } finally {
        Exit-NemLock $lock
        foreach ($k in $envsSaved.Keys) { [Environment]::SetEnvironmentVariable($k, $envsSaved[$k]) }
    }
    $names = @((Get-Content -Raw -Encoding UTF8 -LiteralPath $reg | ConvertFrom-Json).commands | Where-Object { $_.implemented -ne $false } | ForEach-Object { [string]$_.name })
    Check "3 registry dumped" ($names.Count -gt 300) "($($names.Count))"
    $ranOnly = Join-Path $work "ran-only.txt"
    [IO.File]::WriteAllText($ranOnly, (($names | ForEach-Object { "$_`t0" }) -join "`n") + "`n")
    $o = Invoke-Coverage @($ranOnly)
    Check "3 ran-only list: exit non-zero (running is not verifying)" ($LASTEXITCODE -ne 0) $o
    Check "3 ran-only list: unverified lines are listed" ($o -match "確かめが無い[^:]*: forward-char" -and $o -match "確かめた 0 件")
    # 4. 全コマンドが確かめた（1）の一覧は合格。旗の無い行（名前だけ）は確かめた扱いにしない
    $allVer = Join-Path $work "all-ver.txt"
    [IO.File]::WriteAllText($allVer, (($names | ForEach-Object { "$_`t1" }) -join "`n") + "`n")
    $o = Invoke-Coverage @($allVer)
    Check "4 all verified: exit zero" ($LASTEXITCODE -eq 0) $o
    $legacy = Join-Path $work "legacy.txt"
    [IO.File]::WriteAllText($legacy, (($names | ForEach-Object { "$_" }) -join "`n") + "`n")
    $o = Invoke-Coverage @($legacy)
    Check "4 names without a flag are not verified: exit non-zero" ($LASTEXITCODE -ne 0) $o

    # 5. 実行器: expect の無い call は「走った」だけ（0）。expect を持つ call は確かめた（1）。setup（始まりの状態）の cd・switch-to-buffer は数えない
    $r = Invoke-Script "t5-expect" '{"name":"t5-expect","steps":[{"call":"insert","args":{"text":"abc"}},{"call":"beginning-of-buffer"},{"call":"forward-char"},{"call":"forward-char","expect":null},{"call":"point","expect":2}]}'
    Check "5 run: exit zero" ($r.Code -eq 0) $r.Output
    Check "5 call without expect is ran only (0)" ($r.Table["insert"] -eq "0" -and $r.Table["beginning-of-buffer"] -eq "0")
    Check "5 expect null on a command that returns nothing compares nothing: ran only (0)" ($r.Table["forward-char"] -eq "0")
    Check "5 call with a real expect is verified (1)" ($r.Table["point"] -eq "1")
    Check "5 setup commands are not counted" (-not $r.Table.ContainsKey("cd") -and -not $r.Table.ContainsKey("switch-to-buffer") -and -not $r.Table.ContainsKey("set-buffer-text"))
    # 6. keys の段は check が無ければ 0・check があれば 1。check の項目のコマンド（point）も 1
    $r = Invoke-Script "t6-keys" '{"name":"t6-keys","steps":[{"type":"ab"},{"keys":"C-a"},{"keys":"C-e","check":[{"call":"point","expect":2}]}]}'
    Check "6 run: exit zero" ($r.Code -eq 0) $r.Output
    Check "6 keys without check is ran only (0)" ($r.Table["move-beginning-of-line"] -eq "0" -and $r.Table["self-insert-command"] -eq "0")
    Check "6 keys with check is verified (1)" ($r.Table["move-end-of-line"] -eq "1" -and $r.Table["point"] -eq "1")
    # 6b. 次の段の expect は数えない（段の効果は同じ段の check で比べる）: keys の次の段が point を比べても、keys は走っただけ
    $r = Invoke-Script "t6b-next-step" '{"name":"t6b-next-step","steps":[{"type":"ab"},{"keys":"C-a"},{"call":"point","expect":0}]}'
    Check "6b the next step's expect does not verify the keys step" ($r.Code -eq 0 -and $r.Table["move-beginning-of-line"] -eq "0" -and $r.Table["point"] -eq "1")
    # 7. 外れた段・外れた台本: その台本のコマンドは確かめていない（0）。終了コードは非 0
    $r = Invoke-Script "t7-fail" '{"name":"t7-fail","steps":[{"call":"buffer-string","expect":""},{"call":"point","expect":99}]}'
    Check "7 failing script: exit non-zero" ($r.Code -ne 0) $r.Output
    Check "7 failing script: commands are not verified (0), even the step that passed" ($r.Table["buffer-string"] -eq "0" -and $r.Table["point"] -eq "0")
    # 8. check の外れ（期待と実際が違う）は段の FAIL
    $r = Invoke-Script "t8-checkfail" '{"name":"t8-checkfail","steps":[{"type":"x","check":[{"call":"point","expect":5}]}]}'
    Check "8 check mismatch: fails" ($r.Code -ne 0 -and $r.Output -match "check\[1\]") $r.Output
    # 9. check の項目に expect も error も無ければ FAIL（比べない項目で確かめた気にならない）
    $r = Invoke-Script "t9-checkbare" '{"name":"t9-checkbare","steps":[{"type":"x","check":[{"call":"point"}]}]}'
    Check "9 check item without expect/error: fails" ($r.Code -ne 0 -and $r.Output -match "expect か error が要る") $r.Output
    # 10. keys・type の段に expect を書くのは FAIL（実行器が黙って無視して、確かめた気になるのを防ぐ）
    $r = Invoke-Script "t10-keysexpect" '{"name":"t10-keysexpect","steps":[{"keys":"C-a","expect":null}]}'
    Check "10 expect on a keys step: fails" ($r.Code -ne 0 -and $r.Output -match "expect は書かない") $r.Output
    $r = Invoke-Script "t10b-typeerror" '{"name":"t10b-typeerror","steps":[{"type":"a","error":true}]}'
    Check "10b error on a type step: fails" ($r.Code -ne 0 -and $r.Output -match "error は書かない") $r.Output
    # 10c. keys の error（キー列が読めない。keys.md 1.1）は合格し、確かめた旗を持つ
    $r = Invoke-Script "t10c-keyserror" '{"name":"t10c-keyserror","steps":[{"keys":"C-xy","error":true}]}'
    Check "10c error on a keys step (unreadable key sequence) passes" ($r.Code -eq 0) $r.Output
    # 11. 誤りになる call（error）は、本体に入れば確かめた（1）。引数の検査で落ちて本体に入らないものは数えない
    $r = Invoke-Script "t11-error" '{"name":"t11-error","steps":[{"call":"goto-char","args":{"position":"x"},"error":true},{"call":"yank-pop","error":true}]}'
    Check "11 error steps pass" ($r.Code -eq 0) $r.Output
    Check "11 rejected by the argument check: not entered, not counted" (-not $r.Table.ContainsKey("goto-char"))
    Check "11 entered the body and failed: counted as verified" ($r.Table["yank-pop"] -eq "1")
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
if ($failed) { Write-Host "FAIL script-coverage test: $failed"; exit 1 }
Write-Host "OK script-coverage test"
exit 0
