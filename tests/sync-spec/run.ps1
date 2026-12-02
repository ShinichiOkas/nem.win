# scripts\sync-spec.ps1 と scripts\hooks\pre-commit の試験。隔離した一時フォルダに、nem.mac の代わりの小さな git 管理の物と
# 親リポジトリ（gitlink で external/nem.mac を持つ）を作って確かめる。実物の docs\spec・サブモジュール・利用者の設定には触れない。
#   powershell -File tests\sync-spec\run.ps1
$ErrorActionPreference = "Continue"
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$script = Join-Path $repo "scripts\sync-spec.ps1"
$hooks = Join-Path $repo "scripts\hooks"
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-syncspec-" + $PID)
$mac = Join-Path $tmp "mac"
$work = Join-Path $tmp "work"
$script:fail = 0
$script:n = 0
$env:GIT_CONFIG_GLOBAL = Join-Path $tmp "gitconfig-empty"   # 利用者の git の設定（autocrlf など）を読まない

function Ok([bool]$cond, [string]$name) {
    $script:n++
    if ($cond) { Write-Host "PASS $name" } else { $script:fail++; Write-Host "FAIL $name" }
}
function G([string]$dir, [string[]]$a) {
    $o = & git -C $dir @a 2>&1 | Out-String
    $script:gitCode = $LASTEXITCODE
    return $o
}
function Sync([string]$root, [string[]]$a) {
    $o = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $script -Root $root @a 2>&1 | Out-String
    $script:out = $o
    return $LASTEXITCODE
}
function Bytes([string]$p) { , [System.IO.File]::ReadAllBytes($p) }
function Same([string]$a, [string]$b) {
    if (-not (Test-Path -LiteralPath $a) -or -not (Test-Path -LiteralPath $b)) { return $false }
    $x = [System.IO.File]::ReadAllBytes($a); $y = [System.IO.File]::ReadAllBytes($b)
    if ($x.Length -ne $y.Length) { return $false }
    for ($i = 0; $i -lt $x.Length; $i++) { if ($x[$i] -ne $y[$i]) { return $false } }
    return $true
}
function Put([string]$path, [byte[]]$b) {
    New-Item -ItemType Directory -Force -Path (Split-Path $path -Parent) | Out-Null
    [System.IO.File]::WriteAllBytes($path, $b)
}
$u8 = New-Object System.Text.UTF8Encoding($false)

try {
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    [System.IO.File]::WriteAllText($env:GIT_CONFIG_GLOBAL, "", $u8)

    # 代わりの nem.mac: LF・CRLF・BOM・バイナリ・サブフォルダを持つ（改行も BOM もそのまま保存させる）
    New-Item -ItemType Directory -Force -Path $mac | Out-Null
    G $mac @("init", "-q", "-b", "main") | Out-Null
    G $mac @("config", "user.name", "t") | Out-Null; G $mac @("config", "user.email", "t@example.invalid") | Out-Null
    G $mac @("config", "commit.gpgsign", "false") | Out-Null
    [System.IO.File]::WriteAllText((Join-Path $mac ".gitattributes"), "* -text`n", $u8)
    Put (Join-Path $mac "docs\spec\README.md") ($u8.GetBytes("# readme`nline2`n"))
    Put (Join-Path $mac "docs\spec\crlf.md") ($u8.GetBytes("a`r`nb`r`n"))
    Put (Join-Path $mac "docs\spec\bom.md") ([byte[]](0xEF, 0xBB, 0xBF) + $u8.GetBytes("bom`n"))
    Put (Join-Path $mac "docs\spec\bin.dat") ([byte[]](0..255))
    Put (Join-Path $mac "docs\spec\conformance\a.json") ($u8.GetBytes("{`"a`":1}`n"))
    Put (Join-Path $mac "docs\spec\generated\deep\x.json") ($u8.GetBytes("[]`n"))
    Put (Join-Path $mac "docs\other.md") ($u8.GetBytes("not spec`n"))
    G $mac @("add", "-A") | Out-Null; G $mac @("commit", "-q", "-m", "init") | Out-Null

    # 代わりの nem.win（親）: external/nem.mac は clone を gitlink で持つ
    New-Item -ItemType Directory -Force -Path $work | Out-Null
    G $work @("init", "-q", "-b", "main") | Out-Null
    G $work @("config", "user.name", "t") | Out-Null; G $work @("config", "user.email", "t@example.invalid") | Out-Null
    G $work @("config", "commit.gpgsign", "false") | Out-Null
    [System.IO.File]::WriteAllText((Join-Path $work ".gitattributes"), "* text=auto eol=lf`ndocs/spec/** -text`n", $u8)
    G $work @("clone", "-q", $mac, "external/nem.mac") | Out-Null
    $subw = Join-Path $work "external\nem.mac"
    G $subw @("config", "user.name", "t") | Out-Null; G $subw @("config", "user.email", "t@example.invalid") | Out-Null
    G $subw @("config", "commit.gpgsign", "false") | Out-Null
    G $work @("add", ".gitattributes", "external/nem.mac") | Out-Null
    G $work @("commit", "-q", "-m", "init") | Out-Null
    Ok ((G $work @("ls-files", "-s", "external/nem.mac")) -match "^160000 ") "fixture: external/nem.mac is a gitlink"

    $spec = Join-Path $work "docs\spec"
    $files = @("README.md", "crlf.md", "bom.md", "bin.dat", "conformance\a.json", "generated\deep\x.json")

    # 1. 写しが無い → -Check は失敗
    Ok ((Sync $work @("-Check")) -eq 1) "check fails when docs\spec does not exist"
    # 2. 同期 → バイト一致（CRLF・BOM・バイナリ・サブフォルダ）、-Check は 0
    Ok ((Sync $work @()) -eq 0) "sync exits 0"
    $allSame = $true
    foreach ($f in $files) { if (-not (Same (Join-Path $spec $f) (Join-Path $mac "docs\spec\$f"))) { $allSame = $false; Write-Host "  differs: $f" } }
    Ok $allSame "synced files are byte-identical (LF, CRLF, BOM, binary, subfolders)"
    Ok (-not (Test-Path (Join-Path $spec "..\other.md")) -and -not (Test-Path (Join-Path $spec "other.md"))) "files outside docs/spec are not copied"
    Ok (Test-Path (Join-Path $spec "SYNCED-FROM-NEM-MAC.txt")) "marker file is written"
    Ok ((Sync $work @("-Check")) -eq 0) "check passes when identical"
    Ok ((Sync $work @()) -eq 0 -and $script:out -match "差なし") "sync is a no-op when identical"

    # 3. 1 バイト変える → -Check 1 と一覧、同期で戻る
    $p = Join-Path $spec "README.md"
    $b = [System.IO.File]::ReadAllBytes($p); $b[0] = $b[0] -bxor 1; [System.IO.File]::WriteAllBytes($p, $b)
    Ok ((Sync $work @("-Check")) -eq 1 -and $script:out -match "README\.md") "check fails and lists a 1-byte change"
    Ok ((Sync $work @()) -eq 0 -and (Sync $work @("-Check")) -eq 0) "sync repairs the changed file"
    # CRLF を LF に直された（エディタが改行を変えた）ものも検出する
    [System.IO.File]::WriteAllBytes((Join-Path $spec "crlf.md"), $u8.GetBytes("a`nb`n"))
    Ok ((Sync $work @("-Check")) -eq 1) "check fails when a CRLF file was converted to LF"
    Sync $work @() | Out-Null

    # 4. 余計なファイル・フォルダ → -Check 1、同期で消える（ミラー）
    Put (Join-Path $spec "extra.md") ($u8.GetBytes("x"))
    Put (Join-Path $spec "zz\e.md") ($u8.GetBytes("x"))
    Ok ((Sync $work @("-Check")) -eq 1 -and $script:out -match "extra\.md") "check fails on extra files"
    Sync $work @() | Out-Null
    Ok (-not (Test-Path (Join-Path $spec "extra.md")) -and -not (Test-Path (Join-Path $spec "zz"))) "sync deletes extra files and empty folders"

    # 5. 無いファイル
    Remove-Item -LiteralPath (Join-Path $spec "bin.dat") -Force
    Ok ((Sync $work @("-Check")) -eq 1 -and $script:out -match "bin\.dat") "check fails on a missing file"
    Sync $work @() | Out-Null
    Ok (Same (Join-Path $spec "bin.dat") (Join-Path $mac "docs\spec\bin.dat")) "sync restores the missing file"

    # 6. 印のファイル
    Remove-Item -LiteralPath (Join-Path $spec "SYNCED-FROM-NEM-MAC.txt") -Force
    Ok ((Sync $work @("-Check")) -eq 1) "check fails when the marker is missing"
    Sync $work @() | Out-Null
    Ok ((Sync $work @("-Check")) -eq 0) "sync restores the marker"

    # 7. 大文字小文字だけ違う名前
    Rename-Item -LiteralPath (Join-Path $spec "README.md") -NewName "readme.md"
    Ok ((Sync $work @("-Check")) -eq 1) "check fails on a case-only rename"
    Ok ((Sync $work @()) -eq 0 -and (Sync $work @("-Check")) -eq 0) "sync repairs a case-only rename"
    Ok ((Get-ChildItem -LiteralPath $spec -File | ForEach-Object { $_.Name }) -ccontains "README.md") "case-only rename: the name is README.md again"

    # 8. サブモジュールの HEAD が pin より進んでいても、pin の内容で比べる（注意を出す）
    Put (Join-Path $work "external\nem.mac\docs\spec\newer.md") ($u8.GetBytes("newer`n"))
    G (Join-Path $work "external\nem.mac") @("add", "-A") | Out-Null; G (Join-Path $work "external\nem.mac") @("commit", "-q", "-m", "ahead") | Out-Null
    Ok ((Sync $work @("-Check")) -eq 0 -and $script:out -match "注意") "HEAD ahead of the pin: check uses the pin and warns"

    # 9. サブモジュールが空 → 環境の不備（exit 2）。親の docs/spec を見に行かない
    $work2 = Join-Path $tmp "work2"
    Copy-Item -Recurse -Force $work $work2
    cmd /c "rd /s /q `"$(Join-Path $work2 'external\nem.mac')`"" | Out-Null
    New-Item -ItemType Directory -Force -Path (Join-Path $work2 "external\nem.mac") | Out-Null
    Ok ((Sync $work2 @("-Check")) -eq 2) "empty submodule: check exits 2"
    Ok ((Sync $work2 @()) -eq 2 -and $script:out -match "submodule update") "empty submodule: sync exits 2 and says how to fix"

    # 10. pre-commit（本物の git commit で。index 同士を比べる）
    G $work @("config", "core.hooksPath", $hooks.Replace('\', '/')) | Out-Null
    G $work @("add", "docs/spec") | Out-Null
    $o = G $work @("commit", "-m", "spec synced"); $c = $script:gitCode
    if ($c -ne 0) { Write-Host $o }
    Ok ($c -eq 0) "hook allows: docs/spec equals the pin (HEAD ahead of the pin does not matter)"
    # pin を進めて docs/spec を同期せずに commit → 止まる
    G $work @("add", "external/nem.mac") | Out-Null
    G $work @("commit", "-m", "bump pin without syncing spec") | Out-Null
    Ok ($script:gitCode -ne 0) "hook blocks a pin bump without the docs/spec sync"
    # 同期して一緒に commit → 通る
    Ok ((Sync $work @()) -eq 0) "sync after the pin bump (index pin)"
    Ok (Test-Path (Join-Path $spec "newer.md")) "new file from the bumped pin arrived"
    G $work @("add", "docs/spec") | Out-Null
    G $work @("commit", "-m", "bump pin with the sync") | Out-Null
    Ok ($script:gitCode -eq 0) "hook allows a pin bump with the docs/spec sync"
    # docs/spec を手で書き換えて commit → 止まる
    Add-Content -LiteralPath (Join-Path $spec "newer.md") -Value "hand edit" -NoNewline
    G $work @("add", "docs/spec") | Out-Null
    G $work @("commit", "-m", "hand edit") | Out-Null
    Ok ($script:gitCode -ne 0) "hook blocks a hand edit of docs/spec"
    G $work @("reset", "-q", "HEAD", "docs/spec") | Out-Null
    Sync $work @() | Out-Null
    # 関係ない commit は素通り（hook が何も走らせない）
    Put (Join-Path $work "unrelated.txt") ($u8.GetBytes("u"))
    G $work @("add", "unrelated.txt") | Out-Null
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    G $work @("commit", "-m", "unrelated") | Out-Null
    $sw.Stop()
    Ok ($script:gitCode -eq 0) "hook allows an unrelated commit"
    Write-Host ("  unrelated commit took {0:N2}s" -f $sw.Elapsed.TotalSeconds)
}
finally {
    cmd /c "rd /s /q `"$tmp`"" 2>$null | Out-Null
}
Write-Host ("sync-spec tests: {0} checks, {1} failed" -f $script:n, $script:fail)
if ($script:fail -gt 0) { exit 1 }
exit 0
