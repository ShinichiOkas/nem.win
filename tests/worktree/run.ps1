# 作業ツリーの標準の入口 scripts\worktree.ps1 の試験: 作る（junction で共有物を渡す）→ 片付ける（junction を先に外す）で、本体の共有物・リンク先の実体が残ること。
# 隔離した一時フォルダの小さなリポジトリだけを使う（本物の external・作業ツリーに触れない）。regress.ps1 から呼ばれる。
# 素の `git worktree remove --force` が junction の先まで消す事実（2026-12-07 実測。external\webview2-sdk が空になった事故の原因）も、ここで毎回確かめる
# （git が直って消さなくなった場合は INFO を出すだけで失敗にしない）。Windows PowerShell 5.1 と pwsh 7 の両方で走らせる。
#   powershell -File tests\worktree\run.ps1
param([switch]$Inner)
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$wt = Join-Path $root "scripts\worktree.ps1"

if (-not $Inner) {
    $fail = 0
    $ErrorActionPreference = "Continue"
    foreach ($host_ in @("powershell", "pwsh")) {
        if (-not (Get-Command $host_ -ErrorAction SilentlyContinue)) { Write-Host "FAIL worktree ($host_ が無い。試験を走らせられないのは合格にしない)"; $fail++; continue }
        $o = & $host_ -NoProfile -ExecutionPolicy Bypass -File $PSCommandPath -Inner 2>&1 | ForEach-Object { "$_" }
        $o | ForEach-Object { Write-Host "[$host_] $_" }
        if ($LASTEXITCODE -ne 0) { $fail++ }
    }
    if ($fail) { Write-Host "FAIL worktree"; exit 1 }
    Write-Host "worktree: すべて通った"
    exit 0
}

$script:bad = 0
function Check([bool]$ok, [string]$what) { if ($ok) { Write-Host "PASS $what" } else { $script:bad++; Write-Host "FAIL $what" } }
$selfPs = (Get-Process -Id $PID).Path   # 今のホストと同じ物で worktree.ps1 を走らせる（5.1・7 の両方で確かめる）
function Run-Wt([string[]]$A) { $o = & $selfPs -NoProfile -ExecutionPolicy Bypass -File $wt @A 2>&1 | ForEach-Object { "$_" }; $script:wtCode = $LASTEXITCODE; $script:wtOut = ($o -join "`n") }
function New-Junction([string]$Link, [string]$Target) { $null = & cmd.exe /c mklink /J ('"' + $Link + '"') ('"' + $Target + '"') 2>&1; if (-not ([System.IO.File]::GetAttributes($Link) -band [System.IO.FileAttributes]::ReparsePoint)) { throw "junction を作れない: $Link" } }
function Count-Files([string]$d) { if (Test-Path -LiteralPath $d) { @(Get-ChildItem -LiteralPath $d -Recurse -File -ErrorAction SilentlyContinue).Count } else { -1 } }

$env:GIT_AUTHOR_NAME = "t"; $env:GIT_AUTHOR_EMAIL = "t@example.invalid"; $env:GIT_COMMITTER_NAME = "t"; $env:GIT_COMMITTER_EMAIL = "t@example.invalid"
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-wt-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
try {
    # 本体（小さなリポジトリ）。external\webview2-sdk は git の外（.gitignore）で、本体にだけ実体がある
    $main = Join-Path $tmp "main"
    $wts = Join-Path $tmp "wts"
    New-Item -ItemType Directory -Force -Path $main | Out-Null
    & git -C $main init -q 2>&1 | Out-Null
    Set-Content -LiteralPath (Join-Path $main ".gitignore") -Value "external/webview2-sdk/"
    Set-Content -LiteralPath (Join-Path $main "a.txt") -Value "a"
    & git -C $main add -A 2>&1 | Out-Null
    & git -C $main commit -q -m init 2>&1 | Out-Null
    $sdk = Join-Path $main "external\webview2-sdk"
    New-Item -ItemType Directory -Force -Path (Join-Path $sdk "build\native\include") | Out-Null
    Set-Content -LiteralPath (Join-Path $sdk "build\native\include\WebView2.h") -Value "h"
    Set-Content -LiteralPath (Join-Path $sdk "x.txt") -Value "x"
    $sdkCount = Count-Files $sdk
    $other = Join-Path $tmp "other"    # 木の中の深い所に張る別の junction のリンク先
    New-Item -ItemType Directory -Force -Path $other | Out-Null
    Set-Content -LiteralPath (Join-Path $other "o.txt") -Value "o"

    # 1. 作る: 木ができ、junction で本体の共有物が見える
    Run-Wt @("-New", "w1", "-Repo", $main, "-WtRoot", $wts)
    Check ($wtCode -eq 0) "-New が通る ($wtOut)"
    $w1 = Join-Path $wts "w1"
    Check (Test-Path -LiteralPath (Join-Path $w1 "a.txt")) "作業ツリーに追跡の物がある"
    Check ((Test-Path -LiteralPath (Join-Path $w1 "external\webview2-sdk\build\native\include\WebView2.h"))) "junction 越しに本体の共有物が見える"
    Check (([System.IO.File]::GetAttributes((Join-Path $w1 "external\webview2-sdk")) -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) "共有物は junction（コピーでない）"
    Run-Wt @("-New", "w1", "-Repo", $main, "-WtRoot", $wts)
    Check ($wtCode -ne 0) "同じ名前をもう一度作ると失敗する"
    Run-Wt @("-List", "-Repo", $main, "-WtRoot", $wts)
    Check ($wtOut -match "w1" -and $wtOut -match "junction: external\\webview2-sdk") "-List が作業ツリーと junction を出す"

    # 2. 片付ける: 深い所の別の junction（ビルド木の中など）もある木を -Remove する
    New-Item -ItemType Directory -Force -Path (Join-Path $w1 "build\deep") | Out-Null
    New-Junction (Join-Path $w1 "build\deep\other-link") $other
    Run-Wt @("-Remove", "w1", "-Repo", $main, "-WtRoot", $wts, "-DeleteBranch")
    Check ($wtCode -eq 0) "-Remove が通る ($wtOut)"
    Check (-not (Test-Path -LiteralPath $w1)) "作業ツリーの木が消えた"
    Check ((Count-Files $sdk) -eq $sdkCount) "本体の external\webview2-sdk の実体が残る ($(Count-Files $sdk) / $sdkCount)"
    Check ((Count-Files $other) -eq 1) "深い所の junction のリンク先の実体が残る"
    $list = (& git -C $main worktree list --porcelain 2>&1 | ForEach-Object { "$_" }) -join "`n"
    Check ($list -notmatch "w1") "git の登録も消えた"
    $br = (& git -C $main branch --list w1 2>&1 | ForEach-Object { "$_" }) -join ""
    Check ($br.Trim() -eq "") "-DeleteBranch で統合済みの枝が消えた"

    # 3. 守り: 本体・登録の無い木・登録だけ残った木
    Run-Wt @("-Remove", $main, "-Repo", $main, "-WtRoot", $wts)
    Check ($wtCode -ne 0 -and (Test-Path -LiteralPath (Join-Path $main "a.txt"))) "本体の木は消さない"
    $stray = Join-Path $wts "stray"
    New-Item -ItemType Directory -Force -Path $stray | Out-Null
    Run-Wt @("-Remove", "stray", "-Repo", $main, "-WtRoot", $wts)
    Check ($wtCode -ne 0 -and (Test-Path -LiteralPath $stray)) "git に登録の無い木は消さない"
    Run-Wt @("-New", "w2", "-Repo", $main, "-WtRoot", $wts)
    $null = & cmd.exe /c rmdir ('"' + (Join-Path $wts "w2\external\webview2-sdk") + '"') 2>&1
    Check ((Count-Files $sdk) -eq $sdkCount) "（準備）w2 の junction を外しても本体の実体は残る"
    Run-Wt @("-Remove", "w2", "-Repo", $main, "-WtRoot", $wts)
    Check ($wtCode -eq 0 -and -not (Test-Path -LiteralPath (Join-Path $wts "w2"))) "junction の無い木も片付く"

    # 4. 原因の記録: 素の git worktree remove --force は junction の先を消す（git が直っていれば INFO）
    Run-Wt @("-New", "w3", "-Repo", $main, "-WtRoot", $wts)
    $null = & git -C $main worktree remove --force (Join-Path $wts "w3") 2>&1
    $after = Count-Files $sdk
    if ($after -lt $sdkCount) {
        Write-Host "INFO 素の git worktree remove --force は junction の先を消した（$after / $sdkCount）。だから scripts\worktree.ps1 -Remove を使う。以後の準備で本体の物を作り直す"
        Remove-Item -LiteralPath $sdk -Recurse -Force -ErrorAction SilentlyContinue
        New-Item -ItemType Directory -Force -Path $sdk | Out-Null
    } else { Write-Host "INFO 素の git worktree remove --force も junction の先を消さなかった（git が直った）。worktree.ps1 の安全側の手順は変えない" }
} finally {
    for ($i = 0; $i -lt 5 -and (Test-Path -LiteralPath $tmp); $i++) {
        # 後始末も木の中の junction を先に外す（本物の物は指していないが、習慣として）
        Get-ChildItem -LiteralPath $tmp -Recurse -Directory -Force -ErrorAction SilentlyContinue | Where-Object { $_.Attributes -band [System.IO.FileAttributes]::ReparsePoint } | ForEach-Object { $null = & cmd.exe /c rmdir ('"' + $_.FullName + '"') 2>&1 }
        try { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction Stop } catch { Start-Sleep -Milliseconds 400 }
    }
}
if ($script:bad -gt 0) { Write-Host "FAIL worktree ($script:bad 件)"; exit 1 }
Write-Host "PASS worktree"
exit 0
