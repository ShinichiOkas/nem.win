# ファイル・保存・IME・JS の回復の確かめ（追跡表 S-28・S-30・S-37・S-39・S-48・S-62）。regress.ps1 から呼ばれる。単独でも走る:
#   powershell -File scripts\files-state-test.ps1 [-Exe build\nem.exe]
# 1. 台本 tests\files-state（setup.files の改行の判定・保存の確認・write-file の上書きの確認・set-buffer-text の変更の印）と
#    tests\conformance-setup（読めない custom.json は上書きしない）を実行器で通す
# 2. 自動の打鍵（--drive）: y/n・yes/no の問いの間は入力ソースを英字にする・JS の時間切れと C-g の中断の後の回復
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh" } else { "powershell" }
& $ps -NoProfile -File (Join-Path $PSScriptRoot "conformance.ps1") -Exe $Exe -SkipRegistry -ScriptDir (Join-Path $root "tests\files-state")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL conformance tests\files-state"; exit 1 }
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-files-state-" + $PID)
New-Item -ItemType Directory -Force -Path (Join-Path $work "dir") | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
$script:failed = 0
. (Join-Path $PSScriptRoot "lib\drive-judge.ps1")   # drive の失敗（終了コード・[drive] FAIL・step-error）も失敗にする判定（#120）
$script:CaseNames = @{}
function Run-Case([string]$name, [string]$steps, [string[]]$expect, [switch]$NoExpect) {
    Assert-DriveCaseDefinition -Name $name -Expect $expect -NoExpect:$NoExpect -Seen $script:CaseNames
    $file = Join-Path $work "$name.txt"
    [System.IO.File]::WriteAllText($file, $steps.Replace("{W}", $work), $utf8)
    $global:LASTEXITCODE = 0
    $out = (& (Join-Path $PSScriptRoot "drive-check.ps1") -Script $file -Exe $Exe 6>&1 | Out-String)
    $problems = Get-DriveCaseProblems -Out $out -Code $LASTEXITCODE -Expect $expect -Work $work -NoExpect:$NoExpect
    if ($problems.Count) { $script:failed++; Write-Host "FAIL $name"; $problems | ForEach-Object { Write-Host "  $_" }; Write-Host $out }
    else { Write-Host "PASS $name" }
}
try {
    [System.IO.File]::WriteAllText((Join-Path $work "dir\a.txt"), "a`n", $utf8)
    # ---- y/n・yes/no の問いの間は入力ソースを英字にする（S-62）・ファイルの無いバッファの保存先が既存なら上書きを聞く（S-37）
    #   dump に ascii-input が出る（英字だけの問い。keys §7.2）。n は Canceled で名前もファイルも変えない
    Run-Case "ime-ascii-yn" @"
sleep 1500
type x
key C-x
key C-s
key C-a
key C-k
type {W}\dir\a.txt
key RET
dump overwrite-ask
type n
dump overwrite-no
"@ @("overwrite? (y or n) ", "ascii-input", "Canceled")
    # y-or-n-p の中断のキー（ad1-commands §7.2。Emacs の y-or-n-p-map: quit の C-g・C-]）は質問を Quit で終える。ESC は Meta の前置きなので割り当てない（keys §4.3）
    foreach ($qk in @("C-]", "C-g")) {
        Run-Case "overwrite-quit-$qk" @"
sleep 1500
type x
key C-x
key C-s
key C-a
key C-k
type {W}\dir\a.txt
key RET
dump overwrite-ask
key $qk
dump overwrite-quit
"@ @("overwrite? (y or n) ", "Quit")
    }
    Run-Case "ime-ascii-yesno" @"
sleep 1500
key C-x
key C-f
key C-a
key C-k
type {W}\dir\a.txt
key RET
type x
key C-x
key C-c
dump exit-ask
type no
key RET
dump exit-no
"@ @("exit anyway? (yes or no) ", "ascii-input")
    # ---- 外で書き換わったファイルの最初の編集の前の問い（S-37 第 2 段）: 外の書き換え（M-! で a.txt へ書く）の後、最初の変更（Z）で 1 打の問い・
    #   入力ソースは英字・C-h で説明・y で編集が続く（変更の印 U:**）。conformance の台本 tests\files-state\41-win-supersession.json が y・n・r・C-g・中身が同じ・非対話の誤りを持つ
    Run-Case "supersession-ask" @"
sleep 2500
key C-x
key C-f
type {W}\dir\a.txt
key RET
sleep 300
key M-!
type cmd /c echo zz> {W}\dir\a.txt
key RET
sleep 2500
type Z
dump supersession-ask
key C-h
dump supersession-help
key y
dump supersession-yes
"@ @("a.txt changed on disk; really edit the buffer? (y, n, r or C-h) ", "ascii-input", "You want to modify a buffer whose disk file has changed", "| Za", "U:**  a.txt")
    # ---- JS の時間切れ・C-g の中断の後の回復（S-28・#17）: 止まらない JS を打ち切り、JS を読み直して、以後の JS が使える
    $env:NEM_JS_TIMEOUT_MS = "1500"   # 試験用に上限を 1.5 秒へ（既定は 30 秒）
    Run-Case "js-timeout-recover" @"
sleep 2500
key M-:
type for(;;){}
key RET
sleep 4000
dump after-timeout
key M-:
type nem.insert("ALIVE")
key RET
sleep 500
dump js-alive
"@ @("時間切れ", "JS を読み込み直しました", "| ALIVE")
    Remove-Item Env:\NEM_JS_TIMEOUT_MS -ErrorAction SilentlyContinue
    Run-Case "js-interrupt-cg" @"
sleep 2500
key M-:
type for(;;){}
key RET
keynow C-g
sleep 500
dump after-cg
key M-:
type nem.insert("ALIVE")
key RET
sleep 500
dump js-alive
"@ @("C-g", "JS を読み込み直しました", "| ALIVE")
    # ---- find-file のパス入力で ~ を打って TAB 補完: 行頭以外でもパスが置換されて ~/ になる（Emacs の substitute-in-file-name）
    Run-Case "find-file-tilde-tab" @"
sleep 1500
key C-x
key C-f
key C-a
key C-k
type {W}\dir\a.txt
key RET
key C-x
key C-f
type ~
key TAB
dump mid-tilde
key C-g
key C-x
key C-f
key C-a
key C-k
type ~
key TAB
dump head-tilde
key C-g
key C-x
key C-f
type ~/
key TAB
dump mid-tilde-slash
key C-g
key C-x
key C-f
type a~
key TAB
dump non-sep-tilde
key C-g
"@ @("mb: Find file: ~/", "a~ [No match]")
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host "--- 失敗 $script:failed"
exit ([int]($script:failed -gt 0))
