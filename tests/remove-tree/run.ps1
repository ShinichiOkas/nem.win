# Remove-NemTree（scripts\lib\remove-nem-tree.ps1）の試験: junction を含む木を消しても、リンク先が残る（隔離した一時フォルダだけを使う）。
# Windows PowerShell 5.1（Remove-Item -Recurse が junction をたどってリンク先を消す）と pwsh 7 の両方で同じに動くことを確かめる。regress.ps1 から呼ばれる。
#   powershell -File tests\remove-tree\run.ps1
param([switch]$Inner)
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
. (Join-Path $root "scripts\lib\remove-nem-tree.ps1")

if (-not $Inner) {
    $fail = 0
    $ErrorActionPreference = "Continue"
    foreach ($host_ in @("powershell", "pwsh")) {
        # ホスト（Windows PowerShell 5.1・pwsh 7）が無いのは失敗（前は SKIP を出して続け、1 本も走らせなくても「すべて通った」で exit 0 だった。#120。regress ではどちらも有る前提）
        if (-not (Get-Command $host_ -ErrorAction SilentlyContinue)) { Write-Host "FAIL remove-tree ($host_ が無い。試験を走らせられないのは合格にしない)"; $fail++; continue }
        $o = & $host_ -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath -Inner 2>&1 | ForEach-Object { "$_" }
        $o | ForEach-Object { Write-Host "[$host_] $_" }
        if ($LASTEXITCODE -ne 0) { $fail++ }
    }
    if ($fail) { Write-Host "FAIL remove-tree"; exit 1 }
    Write-Host "remove-tree: すべて通った"
    exit 0
}

$script:bad = 0
function Check([bool]$ok, [string]$what) { if ($ok) { Write-Host "PASS $what" } else { $script:bad++; Write-Host "FAIL $what" } }
function New-Junction([string]$Link, [string]$Target) { $null = & cmd.exe /c mklink /J ('"' + $Link + '"') ('"' + $Target + '"') 2>&1; if (-not (Test-NemReparsePoint $Link)) { throw "junction を作れない: $Link" } }

$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-rmtree-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
try {
    # リンク先（消えてはいけない物）
    $keep = Join-Path $tmp "keep"
    New-Item -ItemType Directory -Force -Path (Join-Path $keep "sub") | Out-Null
    Set-Content -LiteralPath (Join-Path $keep "a.txt") -Value "a"
    Set-Content -LiteralPath (Join-Path $keep "sub\b.txt") -Value "b"
    $keepCount = @(Get-ChildItem -LiteralPath $keep -Recurse -File).Count

    # 1. 木の中（浅い所・深い所・連鎖）に junction がある木を消す
    $t1 = Join-Path $tmp "t1"
    New-Item -ItemType Directory -Force -Path (Join-Path $t1 "x\y\z") | Out-Null
    Set-Content -LiteralPath (Join-Path $t1 "own.txt") -Value "own"
    New-Junction (Join-Path $t1 "link1") $keep
    New-Junction (Join-Path $t1 "x\y\z\deep") $keep
    $other = Join-Path $tmp "other"
    New-Item -ItemType Directory -Force -Path $other | Out-Null
    Set-Content -LiteralPath (Join-Path $other "c.txt") -Value "c"
    New-Junction (Join-Path $keep "chain") $other   # リンク先の中にもリンク（たどれば other も消える）
    $r1 = Remove-NemTree $t1
    Check ($r1 -eq $true) "junction を含む木が消えた（戻り値が真）"
    Check (-not (Test-Path -LiteralPath $t1)) "木そのものが無い"
    Check ((Test-Path -LiteralPath (Join-Path $keep "a.txt")) -and (Test-Path -LiteralPath (Join-Path $keep "sub\b.txt"))) "リンク先（keep）の中身が残っている"
    Check (Test-Path -LiteralPath (Join-Path $other "c.txt")) "リンクの連鎖の先（other）の中身も残っている"
    Check ((Test-Path -LiteralPath (Join-Path $keep "chain")) -and (Test-NemReparsePoint (Join-Path $keep "chain"))) "リンク先の中のリンクはそのまま（たどって消さない）"
    $null = & cmd.exe /c rmdir ('"' + (Join-Path $keep "chain") + '"') 2>&1

    # 2. 木そのものが junction の場合は、リンクだけを外す
    $link = Join-Path $tmp "rootlink"
    New-Junction $link $keep
    $r2 = Remove-NemTree $link
    Check ($r2 -eq $true -and -not (Test-Path -LiteralPath $link)) "木そのものが junction のとき、リンクが外れた"
    Check ((Test-Path -LiteralPath (Join-Path $keep "a.txt")) -and (Test-Path -LiteralPath (Join-Path $keep "sub\b.txt"))) "（木そのものが junction）リンク先の中身が残っている"

    # 3. 普通の木・無い物
    $t3 = Join-Path $tmp "t3"
    New-Item -ItemType Directory -Force -Path (Join-Path $t3 "q") | Out-Null
    Set-Content -LiteralPath (Join-Path $t3 "q\f.txt") -Value "f"
    Check ((Remove-NemTree $t3) -eq $true -and -not (Test-Path -LiteralPath $t3)) "普通の木が消えた"
    Check ((Remove-NemTree (Join-Path $tmp "none")) -eq $true) "無い物は真（何もしない）"

    # 4. ファイルを握られて消えない木: 偽を返し（-Throw なら例外）、例外で止まらない。握りを放すと次で消える
    $t4 = Join-Path $tmp "t4"
    New-Item -ItemType Directory -Force -Path $t4 | Out-Null
    $fs = [System.IO.File]::Open((Join-Path $t4 "held.txt"), [System.IO.FileMode]::Create, [System.IO.FileAccess]::ReadWrite, [System.IO.FileShare]::None)
    try {
        $r4 = Remove-NemTree $t4 -Retry 2 -DelayMs 50
        Check ($r4 -eq $false) "握られた木は偽を返す（例外にしない）"
        $threw = $false
        try { Remove-NemTree $t4 -Throw | Out-Null } catch { $threw = $true }
        Check $threw "-Throw は消えなければ例外"
    } finally { $fs.Dispose() }
    Check ((Remove-NemTree $t4 -Retry 3 -DelayMs 50) -eq $true) "握りを放した後は消える"

    # 5. 全体: keep の中身が最後まで揃っている
    Check (@(Get-ChildItem -LiteralPath $keep -Recurse -File).Count -eq $keepCount) "keep のファイルの数が最初と同じ"
} finally {
    # 後片付けも junction を先に外す（念のため。この試験が作ったリンクだけ）
    foreach ($l in @((Join-Path $tmp "t1\link1"), (Join-Path $tmp "rootlink"), (Join-Path $tmp "keep\chain"))) { if (Test-NemReparsePoint $l) { $null = & cmd.exe /c rmdir ('"' + $l + '"') 2>&1 } }
    $null = Remove-NemTree $tmp -Retry 5 -DelayMs 200
}
if ($script:bad) { Write-Host "FAIL remove-tree ($($script:bad) 件)"; exit 1 }
exit 0
