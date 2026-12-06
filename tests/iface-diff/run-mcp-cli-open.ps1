# scripts\iface-diff.ps1 の mcp・cli・external-open の変異試験: 仕様の文・表の違い、実機の観測の違い、宣言の欠落・古い宣言、
# 仕様が古い物の一覧、仕様の取りこぼし（未抽出）を、検査が必ず失敗にすることを確かめる。
# 一時フォルダに docs（spec・osdepend・spec-audit）と実機の観測の残し（build\iface-diff\live-*.json）を写して -Root で向ける。nem は起こさない。
# 残しが無い・古いときは、先に実物の scripts\iface-diff.ps1 -Static -Family mcp,cli,external-open を走らせて作る（nem を起こす）。
#   pwsh -File tests\iface-diff\run-mcp-cli-open.ps1
param([string]$Exe = "")
$ErrorActionPreference = "Continue"
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$script = Join-Path $repo "scripts\iface-diff.ps1"
# regress と同じ実行ファイル（build\nem.exe）。観測の残しはこの exe で作られる（out\nem\nem.exe は作業ツリーによって無い）
$exe = if ($Exe) { $Exe } else { Join-Path $repo "build\nem.exe" }
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ifacediff-mco-" + $PID)
$script:fail = 0; $script:n = 0
$u8 = New-Object System.Text.UTF8Encoding($false)
$fams = "mcp", "cli", "external-open"
function Ok([bool]$cond, [string]$name) { $script:n++; if ($cond) { Write-Host "PASS $name" } else { $script:fail++; Write-Host "FAIL $name"; if ($script:out) { ($script:out -split "?
" | Where-Object { $_ -match "ERROR|FAIL" } | Select-Object -First 3) | ForEach-Object { Write-Host "     $_" } } } }
function Run([string]$root, [string[]]$a = @()) {
    $o = & pwsh -NoProfile -File $script -Root $root -Exe $exe -Static -Today 2026-12-03 -Family ($fams -join ",") @a 2>&1 | Out-String
    $script:out = $o; return $LASTEXITCODE
}
# 残しが新しくなければ作る（実物で 1 回走らせる）
$live = Join-Path $repo "build\iface-diff"
$need = $false
foreach ($f in $fams) { $p = Join-Path $live "live-$f.json"; if (-not (Test-Path -LiteralPath $p) -or (Get-Item -LiteralPath $p).LastWriteTimeUtc -lt (Get-Item -LiteralPath $exe).LastWriteTimeUtc) { $need = $true } }
if ($need) { Write-Host "[変異試験] 実機の観測の残しを作る（nem を起こす）"; & pwsh -NoProfile -File $script -Static -Exe $exe -Family ($fams -join ",") | Out-Null }
function Fresh([string]$name) {
    $r = Join-Path $tmp $name
    New-Item -ItemType Directory -Force -Path (Join-Path $r "build\iface-diff"), (Join-Path $r "docs") | Out-Null
    Copy-Item -LiteralPath (Join-Path $repo "docs\spec") -Destination (Join-Path $r "docs\spec") -Recurse
    Copy-Item -LiteralPath (Join-Path $repo "docs\osdepend") -Destination (Join-Path $r "docs\osdepend") -Recurse
    Copy-Item -LiteralPath (Join-Path $repo "docs\spec-audit") -Destination (Join-Path $r "docs\spec-audit") -Recurse
    New-Item -ItemType Directory -Force -Path (Join-Path $r "scripts\iface") | Out-Null
    Copy-Item -LiteralPath (Join-Path $repo "scripts\iface\_delegation-rules.ps1") -Destination (Join-Path $r "scripts\iface")   # 委任の対応表（宣言の照合に要る）
    foreach ($f in $fams) {
        $d = Join-Path $r "build\iface-diff\live-$f.json"
        Copy-Item -LiteralPath (Join-Path $live "live-$f.json") -Destination $d
        (Get-Item -LiteralPath $d).LastWriteTimeUtc = [DateTime]::UtcNow   # 残しは新しい（exe・抽出器より）
    }
    return $r
}
function Edit([string]$path, [string]$old, [string]$new) {
    $t = [System.IO.File]::ReadAllText($path, $u8)
    if (-not $t.Contains($old)) { throw "変異の対象が無い: $old（$path）" }
    [System.IO.File]::WriteAllText($path, $t.Replace($old, $new), $u8)
}
function Edit-Live([string]$root, [string]$fam, [string]$id, [string]$attr, [string]$value) {
    $p = Join-Path $root "build\iface-diff\live-$fam.json"
    $j = [System.IO.File]::ReadAllText($p, $u8) | ConvertFrom-Json -AsHashtable
    $hit = @($j.recs | Where-Object { $_.id -eq $id })
    if ($hit.Count -ne 1) { throw "観測の残しに無い: $id" }
    $hit[0].attrs[$attr] = $value
    [System.IO.File]::WriteAllText($p, ($j | ConvertTo-Json -Depth 12), $u8)
    (Get-Item -LiteralPath $p).LastWriteTimeUtc = [DateTime]::UtcNow
}
try {
    # 0. 実物の写しは合格（宣言・仕様が古い物の一覧つき。残しが新しいので nem は起こさない）
    $r = Fresh "base"
    Ok ((Run $r) -eq 0) "実物の写し（宣言・仕様が古い物つき）は合格（exit 0）"
    Ok ($out -match "mcp +仕様 \d+ / win \d+" -and $out -match "cli +仕様 \d+ / win \d+" -and $out -match "external-open +仕様 \d+ / win \d+") "3 種類とも抽出して件数を出す"

    # 1. mcp: 仕様の文・表・JSON の例の違い
    $r1 = Fresh "m1"; Edit (Join-Path $r1 "docs\spec\remote-mcp.md") '"serverInfo":{"name":"nem"' '"serverInfo":{"name":"nemx"'
    Ok ((Run $r1) -eq 1 -and $out -match "win:mcp.attr.initialize.serverInfo.name.value") "mcp: 仕様の serverInfo.name の違いを検出する"
    $r2 = Fresh "m2"; Edit (Join-Path $r2 "docs\spec\remote-mcp.md") "completing-read-candidates describe-coding-system sleep-for buffer-string" "completing-read-candidates describe-coding-system sleep-for buffer-string bogus-cmd"
    Ok ((Run $r2) -eq 1 -and $out -match "win:mcp.missing.sock.tools.read/bogus-cmd" -and $out -match "readCommands の件数") "mcp: 仕様の readCommands の違い・件数の不一致を検出する"
    $r3 = Fresh "m3"; Edit (Join-Path $r3 "docs\spec\remote-mcp.md") '| 行が JSON オブジェクトでない | `JSON が読めません`' '| 行が JSON オブジェクトでない | `JSON が壊れています`'
    Ok ((Run $r3) -eq 1 -and $out -match "win:mcp.attr.sock.error/not-json.error") "mcp: 誤りの文の表の違いを検出する"
    $r4 = Fresh "m4"; Edit-Live $r4 "mcp" "toolname/chk.dot" "mcp" "chk-dot"
    Ok ((Run $r4) -eq 1 -and $out -match "win:mcp.attr.toolname/chk.dot.mcp") "mcp: 実機のツール名の変換の違いを検出する"
    $r5 = Fresh "m5"; Edit (Join-Path $r5 "docs\spec\remote-mcp.md") '| `ok: false` | `error` の文（無ければ `失敗しました`） | true |' ''
    Ok ((Run $r5) -eq 1 -and $out -match "未抽出.*fail") "mcp: 本文の表の行の取りこぼしを未抽出として失敗にする"
    $r6 = Fresh "m6"; Edit-Live $r6 "mcp" "sock.never/ui-key-event" "listedWithWrite" "true"
    Ok ((Run $r6) -eq 1 -and $out -match "win:mcp.attr.sock.never/ui-key-event.listedWithWrite") "mcp: never のコマンドが一覧に出ることを検出する"

    # 2. cli: 仕様の違い・実機の違い・宣言の欠落・古い宣言・仕様が古い物
    $r7 = Fresh "c1"; Edit (Join-Path $r7 "docs\spec\files-state.md") '・6 の `init.js` を読まない' '・6 の `init.js` と 7 の `history.json` を読まない'
    Ok ((Run $r7) -eq 1 -and $out -match "win:cli.attr.flag/-q.skips") "cli: -q の読まないものの違いを検出する"
    $r8 = Fresh "c2"; Edit-Live $r8 "cli" "flag/-q" "skips" "custom.json"
    Ok ((Run $r8) -eq 1 -and $out -match "win:cli.attr.flag/-q.skips") "cli: 実機の -q の効きの違いを検出する"
    $r9 = Fresh "c3"; Edit (Join-Path $r9 "docs\osdepend\platform.md") '| `win:cli.extra.env/NEM_TEST_FAKE_PTY` |' '| `win:cli.extra.env/NEM_TEST_X_FAKE` |'
    Ok ((Run $r9) -eq 1 -and $out -match "宣言なし＝バグ）: win:cli.extra.env/NEM_TEST_FAKE_PTY" -and $out -match "古い宣言.*NEM_TEST_X_FAKE") "cli: 宣言の欠落と古い宣言を検出する"
    $r10 = Fresh "c4"; Edit (Join-Path $r10 "docs\spec\files-state.md") 'install [-InstallDir <dir>]' 'install [-InstallDir <dir>] [-Bogus <dir>]'
    Ok ((Run $r10) -eq 1 -and $out -match "宣言なし＝バグ）: win:cli.missing.install.param/-Bogus") "cli: 仕様にあって win に無い引数は宣言なしの差として失敗する（-Bogus）"
    $r10b = Fresh "c4b"; Edit (Join-Path $r10b "docs\spec\files-state.md") 'install [-InstallDir <dir>]' 'install [-InstallDir <dir>] [-Bogus <dir>]'
    [System.IO.File]::AppendAllText((Join-Path $r10b "docs\spec-audit\iface-spec-stale.txt"), "win:cli.missing.install.param/-Bogus`t#6`t試験用（仕様が古い物の一覧）`n", $u8)
    Ok ((Run $r10b) -eq 0 -and $out -match "仕様が古い 1") "cli: 仕様が古い物の一覧に載せると仕様が古い物として数え、合否に入れない（-Bogus）"
    $r11 = Fresh "c5"; Edit (Join-Path $r11 "docs\osdepend\platform.md") '| `win:cli.extra.flag/--drive` | `nem.exe --drive <台本> <出力>` | platform.md §1「自己検査」「実装が持つ検査と撮影の道具」 |' '| `win:cli.extra.flag/--drive` | `nem.exe --drive <台本> <出力>` | 未記入 |'
    Ok ((Run $r11) -eq 1 -and $out -match "仕様の委任の根拠が検証できない: win:cli.extra.flag/--drive") "cli: 委任の根拠の未記入（検証できない根拠）を検出する"

    # 2b. cli.md（起動の引数の章）の抽出: オプションの表・--help の文・--version の形・誤りの文・実機の出力
    $c6 = Fresh "c6"; Edit (Join-Path $c6 "docs\spec\cli.md") '| `-l FILE` | `--load FILE` | パス |' '| `-l FILE` | `--load FILE` | なし |'
    Ok ((Run $c6) -eq 1 -and $out -match "win:cli.attr.opt/--load.value") "cli: cli.md §2 のオプションの値の違いを検出する"
    $c7 = Fresh "c7"; Edit (Join-Path $c7 "docs\spec\cli.md") '終了コード: 0 正常・1 実行できなかった・2 使い方の誤り' '終了コード: 0 正常・1 実行できなかった・3 使い方の誤り'
    Ok ((Run $c7) -eq 1 -and $out -match "win:cli.attr.output/nem--help.stdout") "cli: cli.md §4 の --help の文の違いを検出する"
    $c8 = Fresh "c8"; Edit-Live $c8 "cli" "output/error/missing-value" "exit" "1"
    Ok ((Run $c8) -eq 1 -and $out -match "win:cli.attr.output/error/missing-value.exit") "cli: 実機の誤りの終了コードの違いを検出する"
    $c9 = Fresh "c9"; Edit (Join-Path $c9 "docs\spec\cli.md") '`nem: 不明なオプション: <引数>（nem --help で一覧）`' '`nem: 未知のオプション: <引数>（nem --help で一覧）`'
    Ok ((Run $c9) -eq 1 -and $out -match "win:cli.attr.output/error/unknown-option.stderr") "cli: cli.md §6.2 の誤りの文の違いを検出する"
    $c10 = Fresh "c10"; Edit-Live $c10 "cli" "output/nem--version" "form" "<形が違う>"
    Ok ((Run $c10) -eq 1 -and $out -match "win:cli.attr.output/nem--version.form") "cli: 実機の --version の形の違いを検出する"

    # 3. external-open: 仕様の表・文・コードブロックの違い、実機の観測の違い
    $r12 = Fresh "e1"; Edit (Join-Path $r12 "docs\spec\files-state.md") '| ホスト | `open` だけ' '| ホスト | `run` だけ'
    Ok ((Run $r12) -eq 1 -and $out -match "表: ホスト|url.host") "external-open: 仕様の URL のホストの違いを検出する"
    $r13 = Fresh "e2"; Edit-Live $r13 "external-open" "url.file-scheme" "accepted" "false"
    Ok ((Run $r13) -eq 1 -and $out -match "win:external-open.attr.url.file-scheme.accepted") "external-open: 実機の file:// の扱いの違いを検出する"
    $r14 = Fresh "e3"; Edit (Join-Path $r14 "docs\spec\external-tools.md") '| `remote` | 外部操作の口' '| `remote2` | 外部操作の口'
    Ok ((Run $r14) -eq 1 -and $out -match "win:external-open.missing.et.row/remote2" -and $out -match "win:external-open.extra.et.row/remote") "external-open: 外部ツールの行の id の違いを検出する"
    $r15 = Fresh "e4"; Edit (Join-Path $r15 "docs\spec\external-tools.md") 'Customize  外部ツールの状態  g 調べ直す・n/p 次・前・RET 設定の行の項目を開く・q 閉じる' 'Customize  外部ツールの状態'
    Ok ((Run $r15) -eq 1 -and $out -match "win:external-open.attr.et.format.header.text") "external-open: 画面の見出しの違いを検出する"
    $r17 = Fresh "e6"; Edit (Join-Path $r17 "docs\spec\files-state.md") '| スキーム | `nemac`（大小を区別しない） |' '| スキーム | `nemac` |'
    Ok ((Run $r17) -eq 1 -and $out -match "未抽出.*表: スキーム") "external-open: URL の表の行の取りこぼしを未抽出として失敗にする"
    # 4. 種類を指定しない既知の名前の確認（抽出器が在る）
    Ok ((& pwsh -NoProfile -File $script -List | Out-String) -match "mcp +抽出器 scripts\\iface\\mcp.ps1 \(有\)" ) "-List に mcp の抽出器が（有）で出る"
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host ("[iface-diff 変異試験 mcp・cli・external-open] {0} 件中 {1} 件失敗" -f $script:n, $script:fail)
exit $(if ($script:fail) { 1 } else { 0 })
