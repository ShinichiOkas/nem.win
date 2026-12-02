# scripts\privacy-check.ps1 と scripts\hooks\pre-commit の試験。隔離した一時の git リポジトリに、偽の名前を環境変数で与えて確かめる。
# 実在のユーザー名・PC 名は使わない（偽の名前はここで組み立てる。この試験自身が全体の検査を通るように、危ない形は分けて書く）。
#   powershell -File tests\privacy-check\run.ps1
$ErrorActionPreference = "Continue"
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$script = Join-Path $repo "scripts\privacy-check.ps1"
$allowReal = Join-Path $repo "scripts\privacy-allow.txt"
$hook = Join-Path $repo "scripts\hooks\pre-commit"
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-privacy-" + $PID)
$work = Join-Path $tmp "work"
$script:fail = 0; $script:n = 0
$env:GIT_CONFIG_GLOBAL = Join-Path $tmp "gitconfig-empty"
$utf8 = New-Object System.Text.UTF8Encoding($false)

# 偽の値（実在しない）。Users の道と @ は 1 語に書かず、実行時に組み立てる
$fakeUser = "zqx" + "fakeuser"
$fakePc = "ZQX" + "-FAKEPC-9"
$us = "Us" + "ers"
$at = "@"
$winPath = "C:" + "\" + $us + "\" + "somebody" + "\" + "work"
$winPathJson = "C:" + "\\" + $us + "\\" + "somebody" + "\\" + "work"
$unixPath = "/" + $us + "/" + "somebody" + "/work"
$gitBashPath = "/c/" + $us + "/" + "somebody" + "/work"
$tempPath = "C:" + "\" + $us + "\" + "SOMEBO~1" + "\AppData\Local\Temp\x"
$mail = "real.person" + $at + "corpmail.net"

function Ok([bool]$cond, [string]$name) {
    $script:n++
    if ($cond) { Write-Host "PASS $name" } else { $script:fail++; Write-Host "FAIL $name" }
}
function G([string[]]$a) {
    $o = & git -C $work @a 2>&1 | Out-String
    $script:gitCode = $LASTEXITCODE
    return $o
}
function Put([string]$rel, [string]$text) {
    $p = Join-Path $work $rel
    New-Item -ItemType Directory -Force -Path (Split-Path $p -Parent) | Out-Null
    [System.IO.File]::WriteAllText($p, $text, $utf8)
}
function Check([string[]]$a) {
    $saveU = $env:USERNAME; $saveC = $env:COMPUTERNAME; $saveP = $env:USERPROFILE
    $env:USERNAME = $fakeUser; $env:COMPUTERNAME = $fakePc; $env:USERPROFILE = "Z:\profiles\" + $fakeUser
    try {
        $o = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $work "scripts\privacy-check.ps1") -Root $work @a 2>&1 | Out-String
        $script:code = $LASTEXITCODE; $script:out = $o
    } finally { $env:USERNAME = $saveU; $env:COMPUTERNAME = $saveC; $env:USERPROFILE = $saveP }
    return $script:code
}
function Reset-Repo {
    if (Test-Path $work) { Remove-Item -Recurse -Force $work }
    New-Item -ItemType Directory -Force -Path (Join-Path $work "scripts") | Out-Null
    Copy-Item -LiteralPath $script, $allowReal -Destination (Join-Path $work "scripts")
    [void](G @("init", "-q")); [void](G @("config", "user.name", "t")); [void](G @("config", "user.email", ("t" + $at + "example.com")))
    Put "README.md" "clean`n"
    [void](G @("add", "-A")); [void](G @("commit", "-q", "-m", "init"))
}

New-Item -ItemType Directory -Force -Path $tmp | Out-Null
try {
    # --- 全体の検査 ---
    Reset-Repo
    Ok ((Check @()) -eq 0) "clean repo passes"

    $cases = @(
        @("runtime username", "owner = $fakeUser`n", "runtime-username"),
        @("runtime username (case differs)", "x $($fakeUser.ToUpper()) y`n", "runtime-username"),
        @("runtime computername", "host: $fakePc`n", "runtime-computername"),
        @("windows user path", "dir = $winPath`n", "users-path"),
        @("windows user path (json-escaped)", "{`"p`": `"$winPathJson`"}`n", "users-path"),
        @("mac/unix user path", "cd $unixPath`n", "users-path"),
        @("git-bash user path", "cd $gitBashPath`n", "users-path"),
        @("temp path with 8.3 name", "$tempPath`n", "users-path"),
        @("personal email", "contact $mail`n", "email")
    )
    foreach ($c in $cases) {
        Reset-Repo
        Put "docs/note.md" $c[1]
        [void](G @("add", "-A")); [void](G @("commit", "-q", "-m", "x"))
        $code = Check @()
        Ok ($code -eq 1 -and $out -match [regex]::Escape($c[2]) -and $out -match "docs/note\.md:1") ("detects: " + $c[0])
        $leak = $out.ToLower().Contains($fakeUser) -or $out.ToLower().Contains("somebody") -or $out.ToLower().Contains("corpmail")
        Ok (-not $leak) ("does not echo the value: " + $c[0])
    }

    # 偽の名前を含むファイル名
    Reset-Repo
    Put ("docs/" + $fakeUser + "-notes.md") "x`n"
    [void](G @("add", "-A")); [void](G @("commit", "-q", "-m", "x"))
    Ok ((Check @()) -eq 1) "detects username in a file name"

    # 誤検出しない
    Reset-Repo
    Put "docs/ok.md" ("ok1 " + "C:" + "\" + $us + "\<user>\work`n" + "ok2 " + "%USERPROFILE%\x`n" + "ok3 " + "C:" + "\" + $us + "\Public\x`n" +
        "ok4 " + "noreply" + $at + "anthropic.com`n" + "ok5 " + "me" + $at + "example.com`n" + "ok6 " + "icon" + $at + "2x.png`n" +
        "ok7 pkg" + $at + "1.2.3 and " + $at + "types/node`n" + "ok8 " + "git" + $at + "github.com:ShinichiOkas/nem.win.git`n" +
        "ok9 ShinichiOkas has " + "12345+ShinichiOkas" + $at + "users.noreply.github.com`n" + "ok10 S:\work\develop\nem.win\build`n" +
        "ok11 zqxfake (a prefix of the fake name) and fakeuser alone`n")
    Put "bin.dat" ($fakeUser + [char]0 + "binary")
    [void](G @("add", "-A")); [void](G @("commit", "-q", "-m", "x"))
    $code = Check @()
    Ok ($code -eq 0) "no false positive on placeholders, public contacts, project path, partial names"
    if ($code -ne 0) { Write-Host $out }

    # サブモジュール（external\）は走査しない
    Reset-Repo
    Put "external/sub/file.txt" "$winPath`n"
    [void](G @("add", "-A")); [void](G @("commit", "-q", "-m", "x"))
    Ok ((Check @()) -eq 0) "external/ is not scanned"

    # 許可の一覧
    Reset-Repo
    Put "docs/note.md" "dir = $winPath`n"
    [void](G @("add", "-A")); [void](G @("commit", "-q", "-m", "x"))
    Ok ((Check @()) -eq 1) "allow: baseline fails"
    $af = Join-Path $work "scripts\privacy-allow.txt"
    Add-Content -Encoding UTF8 -Path $af -Value ("users-path`tdocs/note.md`t(?i)somebody`$`t試験用の架空の名前")
    Ok ((Check @()) -eq 0) "allow: entry (kind, path, regex, reason) passes"
    $c0 = [System.IO.File]::ReadAllText($af)
    [System.IO.File]::WriteAllText($af, ($c0 + "users-path`tdocs/other.md`t(?i)somebody`$`t別の道`n"), $utf8)
    Ok ((Check @()) -eq 0) "allow: entry for another path is harmless"
    # 道が違えば効かない
    Reset-Repo
    Put "docs/other2.md" "dir = $winPath`n"
    Add-Content -Encoding UTF8 -Path (Join-Path $work "scripts\privacy-allow.txt") -Value ("users-path`tdocs/note.md`t(?i)somebody`$`t別の道")
    [void](G @("add", "-A")); [void](G @("commit", "-q", "-m", "x"))
    Ok ((Check @()) -eq 1) "allow: a different path does not exempt"
    # 理由なし・runtime 種類は設定の誤り（2）
    Add-Content -Encoding UTF8 -Path (Join-Path $work "scripts\privacy-allow.txt") -Value ("users-path`t*`t.`t")
    Ok ((Check @()) -eq 2) "allow: an entry without a reason is a config error"
    Reset-Repo
    Add-Content -Encoding UTF8 -Path (Join-Path $work "scripts\privacy-allow.txt") -Value ("runtime-username`t*`t.`t許可できない")
    Ok ((Check @()) -eq 2) "allow: runtime kinds cannot be allowed"

    # --- staged ---
    Reset-Repo
    Put "old.md" "dir = $winPath`n"
    [void](G @("add", "-A")); [void](G @("commit", "-q", "-m", "old"))
    Put "new.md" "fine`n"
    [void](G @("add", "new.md"))
    Ok ((Check @("-Staged")) -eq 0) "staged: old committed leak is not the staged diff's problem"
    Put "new2.md" "line1`nowner $fakeUser`n"
    [void](G @("add", "new2.md"))
    $code = Check @("-Staged")
    Ok ($code -eq 1 -and $out -match "new2\.md:2") "staged: detects an added line with the line number"
    [void](G @("reset", "-q"))
    Put "new2.md" "fine`n"
    [void](G @("add", "new2.md"))
    Ok ((Check @("-Staged")) -eq 0) "staged: fixed content passes"
    Put ("a-" + $fakeUser + ".md") "x`n"
    [void](G @("add", "-A"))
    Ok ((Check @("-Staged")) -eq 1) "staged: detects a file name"

    # --- pre-commit hook ---
    Reset-Repo
    New-Item -ItemType Directory -Force -Path (Join-Path $work "scripts\hooks") | Out-Null
    Copy-Item -LiteralPath $hook -Destination (Join-Path $work "scripts\hooks\pre-commit")
    [void](G @("config", "core.hooksPath", "scripts/hooks"))
    $saveU = $env:USERNAME; $saveC = $env:COMPUTERNAME
    $env:USERNAME = $fakeUser; $env:COMPUTERNAME = $fakePc
    try {
        Put "a.md" "owner $fakeUser`n"
        [void](G @("add", "a.md")); [void](G @("commit", "-q", "-m", "x"))
        Ok ($gitCode -ne 0) "hook: blocks a commit with the runtime username"
        [void](G @("reset", "-q"))
        Put "b.md" ("dir = " + $winPath + "`n")
        [void](G @("add", "b.md")); [void](G @("commit", "-q", "-m", "x"))
        Ok ($gitCode -ne 0) "hook: blocks a commit with a user path"
        [void](G @("reset", "-q"))
        Put "c.md" "harmless`n"
        [void](G @("add", "c.md")); [void](G @("commit", "-q", "-m", "x"))
        Ok ($gitCode -eq 0) "hook: lets an unrelated commit through"
    } finally { $env:USERNAME = $saveU; $env:COMPUTERNAME = $saveC }
}
finally {
    Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue
}
Write-Host "privacy-check tests: $($script:n - $script:fail)/$($script:n) passed"
if ($script:fail -gt 0) { exit 1 }
exit 0
