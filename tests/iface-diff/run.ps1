# scripts\iface-diff.ps1 の変異試験: 差の見逃し・古い宣言・根拠なし・基線の悪用・抽出器の不在を、検査が必ず失敗にすることを確かめる。
# 一時フォルダに js-api 種類に要る最小のファイルだけを写して -Root で向ける（実物の docs・利用者の設定には触れない。nem は起こさない＝-Static）。
#   powershell -File tests\iface-diff\run.ps1
$ErrorActionPreference = "Continue"
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$script = Join-Path $repo "scripts\iface-diff.ps1"
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ifacediff-" + $PID)
$script:fail = 0; $script:n = 0
$u8 = New-Object System.Text.UTF8Encoding($false)
function Ok([bool]$cond, [string]$name) { $script:n++; if ($cond) { Write-Host "PASS $name" } else { $script:fail++; Write-Host "FAIL $name"; if ($script:out) { ($script:out -split "?
" | Where-Object { $_ -match "ERROR|FAIL" } | Select-Object -First 3) | ForEach-Object { Write-Host "     $_" } } } }
function Run([string]$root, [string[]]$a) {
    $o = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $script -Root $root -Static -Today 2026-12-03 @a 2>&1 | Out-String
    $script:out = $o; return $LASTEXITCODE
}
function Fresh([string]$name) {
    $r = Join-Path $tmp $name
    foreach ($f in "docs\spec\js-api.md", "docs\spec\ad1-commands.md", "docs\spec\platform.md", "docs\spec\VERSION", "js\worker.js", "src\core\NemApi.cpp", "version.txt") {
        $dst = Join-Path $r $f
        New-Item -ItemType Directory -Force -Path (Split-Path $dst -Parent) | Out-Null
        Copy-Item -LiteralPath (Join-Path $repo $f) -Destination $dst
    }
    # 仕様の js-api.md は defineMajorMode の revert・setFace の dim・inverse を持つ（nem.win と差が無い）。試験は「差が 3 件ある」状態を作るために、写しの仕様からその 3 つの鍵を消す
    $spec = Join-Path $r "docs\spec\js-api.md"
    $t = [System.IO.File]::ReadAllText($spec, $u8)
    $t = [regex]::Replace($t, '(?m)^\| `revert` \|[^\r\n]*(\r?\n)', "")
    $t = $t.Replace('・`dim`・`inverse`', "")
    [System.IO.File]::WriteAllText($spec, $t, $u8)
    New-Item -ItemType Directory -Force -Path (Join-Path $r "docs\osdepend"), (Join-Path $r "docs\spec-audit") | Out-Null
    return $r
}
function Decls([string]$r, [string[]]$rows) {
    $t = "# js-api`n<!-- iface-diff:begin -->`n| ID | IF 名 | 差の内容 | OS の性能を生かす根拠 | 出典 |`n|---|---|---|---|---|`n" + ($rows -join "`n") + "`n<!-- iface-diff:end -->`n"
    [System.IO.File]::WriteAllText((Join-Path $r "docs\osdepend\js-api.md"), $t, $u8)
}
function Edit([string]$path, [string]$old, [string]$new) {
    $t = [System.IO.File]::ReadAllText($path, $u8)
    if (-not $t.Contains($old)) { throw "変異の対象が無い: $old" }
    [System.IO.File]::WriteAllText($path, $t.Replace($old, $new), $u8)
}
$ids = @("win:js-api.extra.key:defineMajorMode.revert", "win:js-api.extra.key:setFace.dim", "win:js-api.extra.key:setFace.inverse")
function Row([string]$id, [string]$why = "ネイティブの高速な経路を使うため（測定 3 倍）", [string]$src = "W-1") { "| ``$id`` | x | 差 | $why | $src |" }
try {
    # 0. 実物と同じ状態: 3 件の差があり宣言が無いので失敗
    $r = Fresh "base"
    Ok ((Run $r @("-Family", "js-api")) -eq 1) "宣言の無い差は失敗（exit 1）"
    Ok ($out -match "宣言なし＝バグ）: win:js-api.extra.key:setFace.dim") "宣言の無い差の ID を出す"
    # 1. 全部を根拠つきで宣言すると合格
    Decls $r ($ids | ForEach-Object { Row $_ })
    Ok ((Run $r @("-Family", "js-api")) -eq 0) "根拠つきの宣言があれば合格（exit 0）"
    # 2. 宣言を 1 つ欠かすと失敗
    Decls $r @((Row $ids[0]), (Row $ids[1]))
    Ok ((Run $r @("-Family", "js-api")) -eq 1 -and $out -match "宣言なし＝バグ）: win:js-api.extra.key:setFace.inverse") "宣言の欠落を検出する"
    # 3. 古い宣言（差が実在しない）
    Decls $r (@($ids | ForEach-Object { Row $_ }) + (Row "win:js-api.extra.key:setFace.nonexistent"))
    Ok ((Run $r @("-Family", "js-api")) -eq 1 -and $out -match "古い宣言") "古い宣言（差が無い）を検出する"
    # 4. 根拠が空・未記入・TODO・出典なし
    foreach ($bad in @("", "未記入", "TODO")) {
        Decls $r (@($ids | ForEach-Object { Row $_ }) | ForEach-Object { $_ }) ; Decls $r @((Row $ids[0] $bad), (Row $ids[1]), (Row $ids[2]))
        Ok ((Run $r @("-Family", "js-api")) -eq 1 -and $out -match "根拠が空・未記入") "根拠「$bad」を検出する"
    }
    Decls $r @((Row $ids[0] "根拠あり" ""), (Row $ids[1]), (Row $ids[2]))
    Ok ((Run $r @("-Family", "js-api")) -eq 1 -and $out -match "出典がない") "出典なしを検出する"
    # 5. 前方一致の宣言（*）は書けない（将来増える名前を黙って受けない。今ある名前を 1 件ずつ宣言する）
    Decls $r @((Row "win:js-api.extra.key:*"))
    Ok ((Run $r @("-Family", "js-api")) -eq 1 -and $out -match "前方一致") "前方一致（ID の *）の宣言は失敗にする"
    # 6. 基線（負債）は既定ではエラー。-AcceptDebt のときだけ許容。期限切れ・issue なしは失敗
    Decls $r @((Row $ids[0]), (Row $ids[1]))
    [System.IO.File]::WriteAllText((Join-Path $r "docs\spec-audit\iface-diff-baseline.txt"), "$($ids[2])`t#99`t2026-12-31`t一時`n", $u8)
    Ok ((Run $r @("-Family", "js-api")) -eq 1 -and $out -match "負債") "基線の項は既定ではエラー（exit 1）"
    Ok ((Run $r @("-Family", "js-api", "-AcceptDebt")) -eq 0) "-AcceptDebt のときだけ基線を許容する"
    [System.IO.File]::WriteAllText((Join-Path $r "docs\spec-audit\iface-diff-baseline.txt"), "$($ids[2])`t#99`t2026-12-01`t一時`n", $u8)
    Ok ((Run $r @("-Family", "js-api", "-AcceptDebt")) -eq 1 -and $out -match "期限切れ") "基線の期限切れは -AcceptDebt でも失敗"
    [System.IO.File]::WriteAllText((Join-Path $r "docs\spec-audit\iface-diff-baseline.txt"), "$($ids[2])`t理由だけ`t2026-12-31`t一時`n", $u8)
    Ok ((Run $r @("-Family", "js-api", "-AcceptDebt")) -eq 1 -and $out -match "の行の形が違う") "基線に issue 番号が無いと失敗"
    [System.IO.File]::WriteAllText((Join-Path $r "docs\spec-audit\iface-diff-baseline.txt"), "$($ids[2])`t#99`t2026-12-31`t一時`nwin:js-api.extra.key:nothing`t#99`t2026-12-31`t古い`n", $u8)
    Ok ((Run $r @("-Family", "js-api", "-AcceptDebt")) -eq 1 -and $out -match "古い基線") "古い基線（差が無い）は失敗"
    # 7. 仕様が古い物の一覧（nem.mac の issue 番号つき）は nem.win を失敗にしない
    Remove-Item (Join-Path $r "docs\spec-audit\iface-diff-baseline.txt")
    Decls $r @()
    [System.IO.File]::WriteAllText((Join-Path $r "docs\spec-audit\iface-spec-stale.txt"), (($ids | ForEach-Object { "$_`t#3`t仕様が古い" }) -join "`n") + "`n", $u8)
    Ok ((Run $r @("-Family", "js-api")) -eq 0) "仕様が古い物の一覧は nem.win を失敗にしない"
    # 8. 変異: 実装に引数を足す・仕様の見出しを消す・実装の鍵を足す → 差として検出
    $r2 = Fresh "mut1"
    Decls $r2 ($ids | ForEach-Object { Row $_ })
    Edit (Join-Path $r2 "js\worker.js") "gotoChar: function (n) {" "gotoChar: function (n, extra) {"
    Ok ((Run $r2 @("-Family", "js-api")) -eq 1 -and $out -match "win:js-api.attr.fn:gotoChar.arity") "実装の引数の数の違いを検出する"
    $r3 = Fresh "mut2"
    Decls $r3 ($ids | ForEach-Object { Row $_ })
    Edit (Join-Path $r3 "docs\spec\js-api.md") '#### `nem.charCount(text: string): number`' '#### `nem.charCountX(text: string): number`'
    Ok ((Run $r3 @("-Family", "js-api")) -eq 1 -and $out -match "win:js-api.missing.fn:charCountX" -and $out -match "win:js-api.extra.fn:charCount") "仕様の関数名の違いを検出する"
    $r4 = Fresh "mut3"
    Decls $r4 ($ids | ForEach-Object { Row $_ })
    Edit (Join-Path $r4 "src\core\NemApi.cpp") 'x.electric = strOf(spec.get(L"electric"));' 'x.electric = strOf(spec.get(L"electric")); (void)spec.get(L"newkey");'
    Ok ((Run $r4 @("-Family", "js-api")) -eq 1 -and $out -match "key:defineMajorMode.newkey") "実装が読む鍵の追加を検出する"
    $r5 = Fresh "mut4"
    Decls $r5 ($ids | ForEach-Object { Row $_ })
    Edit (Join-Path $r5 "docs\spec\js-api.md") '| `electric` | string |' '| `electricX` | string |'
    Ok ((Run $r5 @("-Family", "js-api")) -eq 1 -and $out -match "missing.key:defineMajorMode.electricX") "仕様の鍵の表の違いを検出する"
    # 9. 抽出器の不在・知らない種類は失敗（黙って合格にしない）
    # 抽出器の無い scripts（iface-diff.ps1 と _lib.ps1 だけ）を根にして、どの種類も「抽出器なし」で失敗する（全種類に抽出器ができたので、無い状態を作る）
    $rx = Fresh "noext"
    New-Item -ItemType Directory -Force -Path (Join-Path $rx "scripts\iface") | Out-Null
    Copy-Item -LiteralPath $script -Destination (Join-Path $rx "scripts")
    Copy-Item -LiteralPath (Join-Path $repo "scripts\iface\_lib.ps1") -Destination (Join-Path $rx "scripts\iface")
    New-Item -ItemType Directory -Force -Path (Join-Path $rx "scripts\lib") | Out-Null   # _lib.ps1 が読む部品（Remove-NemTree など。丸ごと写す）
    Copy-Item -Force (Join-Path $repo "scripts\lib\*.ps1") (Join-Path $rx "scripts\lib")
    $ox = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $rx "scripts\iface-diff.ps1") -Root $rx -Static -Today 2026-12-03 -Family cli 2>&1 | Out-String
    Ok ($LASTEXITCODE -eq 1 -and $ox -match "抽出器なし") "抽出器の不在は失敗"
    Ok ((Run $r @("-Family", "nosuch")) -eq 1) "知らない種類は失敗"
    # 10. 仕様の取りこぼし（§4 の表と §3 の見出しの不一致）は「未抽出」として失敗
    $r6 = Fresh "mut5"
    Decls $r6 ($ids | ForEach-Object { Row $_ })
    Edit (Join-Path $r6 "docs\spec\js-api.md") '| `message(text)` | – | なし | 3.1 |' ''
    Ok ((Run $r6 @("-Family", "js-api")) -eq 1 -and $out -match "未抽出") "仕様の表の取りこぼしを未抽出として失敗にする"
    # 11. -Json も同じ判定を含む
    $o = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $script -Root $r -Static -Family js-api -Json -Today 2026-12-03 2>&1 | Out-String
    $j = $o | ConvertFrom-Json
    Ok ($j.ok -eq $true -and $j.winDiffs.Count -eq 3) "-Json の ok と差の一覧が判定と一致する"
    # 12. 仕様が実装固有と定めた領域（iface-diff-spec-delegated）: 機械の対応表（scripts\iface\_delegation-rules.ps1）が ID ごとに「仕様のどの行の範囲か」を持ち、
    #     宣言の根拠（章・節・「部品」「原文の一部」）が (1) 対応表に在る (2) 章・節が同じで実在する (3) 引いた行が実在し見出し行でない (4) その行が ID の範囲を言っている、を確かめる。
    #     試験は js-api の差 3 件に、試験用の規則（写しの対応表の末尾）を当てる
    function Deleg([string]$dir, [string[]]$rows) {
        $t = "# x`n<!-- iface-diff-spec-delegated:begin -->`n| ID | IF 名 | 仕様の委任の根拠（章・節・原文） |`n|---|---|---|`n" + ($rows -join "`n") + "`n<!-- iface-diff-spec-delegated:end -->`n"
        [System.IO.File]::WriteAllText((Join-Path $dir "docs\osdepend\js-api.md"), $t, $u8)
    }
    function Rules([string]$dir, [string[]]$extra) {
        $d = Join-Path $dir "scripts\iface"
        New-Item -ItemType Directory -Force -Path $d | Out-Null
        $t = [System.IO.File]::ReadAllText((Join-Path $repo "scripts\iface\_delegation-rules.ps1"), $u8).TrimStart([char]0xFEFF)
        [System.IO.File]::WriteAllText((Join-Path $d "_delegation-rules.ps1"), ($t + "`n" + ($extra -join "`n") + "`n"), (New-Object System.Text.UTF8Encoding($true)))   # .ps1 は BOM つき（5.1 が日本語を読む）
    }
    $good = "platform.md §1「自己検査」「実装が持つ検査と撮影の道具」"
    function DRow([string]$id, [string]$basis) { "| ``$id`` | x | $basis |" }
    function Rule([string]$idRe, [string]$chap, [string]$sec, [string]$part, [string]$snippet) { "`$script:DelegationRules += @{ id = '$idRe'; chapter = '$chap'; section = '$sec'; part = '$part'; snippet = '$snippet' }" }
    $anyRule = Rule '^win:js-api\.extra\.key:' 'platform' '1' '自己検査' '検査と撮影の道具'
    $r7 = Fresh "deleg"
    Rules $r7 @($anyRule)
    Deleg $r7 ($ids | ForEach-Object { DRow $_ $good })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 0) "仕様の委任の宣言（対応表に在り・行が実在し・ID の範囲を言う）は合格"
    Ok ($out -match "仕様が実装固有と定めた領域 3") "委任の宣言は別の件数で数える"
    # 12a. 別の行の引用（宣言の ID と引いた行の対応）
    Deleg $r7 ($ids | ForEach-Object { DRow $_ "platform.md §1「描画」「文字の描き方・描画の部品」" })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "この ID の範囲は表の行「自己検査」") "別の部品の行を引いた委任（見出しの語で通っていた型）を失敗にする"
    Deleg $r7 ($ids | ForEach-Object { DRow $_ "platform.md §1「言語・UI」「実装の言語と UI の土台」" })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "この ID の範囲は表の行「自己検査」") "§1 の表の別の行（言語・UI）を引いた委任を失敗にする"
    Deleg $r7 ($ids | ForEach-Object { DRow $_ "platform.md §1「自己検査」「実装の言語と UI の土台」" })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "第 2 列に無い") "部品は合っても、原文が別の行の物なら失敗にする"
    Deleg $r7 ($ids | ForEach-Object { DRow $_ "platform.md §1「自己検査」「実装が持つ検査と撮影の道具は存在しない文」" })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "第 2 列に無い") "仕様に無い原文の委任を失敗にする"
    Deleg $r7 ($ids | ForEach-Object { DRow $_ "platform.md §1「実装が持つ検査と撮影の道具」" })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "2 つの引用") "部品の無い（原文だけの）引用を失敗にする"
    # 12b. 見出し行・範囲を言わない行・節・章
    Rules $r7 @((Rule '^win:js-api\.extra\.key:setFace\.dim$' 'platform' '1' '部品' '実装が決めること'), $anyRule)
    Deleg $r7 @((DRow $ids[0] $good), (DRow $ids[1] "platform.md §1「部品」「実装が決めること」"), (DRow $ids[2] $good))
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "表の見出し行は引けない") "表の見出し行（部品｜実装が決めること）を引いた委任を失敗にする"
    Rules $r7 @((Rule '^win:js-api\.extra\.key:setFace\.dim$' 'platform' '1' '描画' '検査と撮影の道具'), $anyRule)
    Deleg $r7 @((DRow $ids[0] $good), (DRow $ids[1] "platform.md §1「描画」「文字の描き方」"), (DRow $ids[2] $good))
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "と言っていない（この ID の範囲に入らない）") "行が ID の範囲の語を言っていない委任を失敗にする"
    Rules $r7 @((Rule '^win:js-api\.extra\.key:' 'platform' '9' '自己検査' '検査と撮影の道具'))
    Deleg $r7 ($ids | ForEach-Object { DRow $_ "platform.md §9「自己検査」「実装が持つ検査と撮影の道具」" })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "仕様の節が無い") "仕様に無い節の委任を失敗にする"
    Rules $r7 @((Rule '^win:js-api\.extra\.key:' 'nosuch' '1' '自己検査' '検査と撮影の道具'))
    Deleg $r7 ($ids | ForEach-Object { DRow $_ "nosuch.md §1「自己検査」「実装が持つ検査と撮影の道具」" })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "仕様の章が無い") "仕様に無い章の委任を失敗にする"
    Rules $r7 @($anyRule)
    Deleg $r7 ($ids | ForEach-Object { DRow $_ "platform.md §2「自己検査」「実装が持つ検査と撮影の道具」" })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "この ID の委任は platform.md §1 の範囲") "規則と違う節を引いた委任を失敗にする"
    Deleg $r7 ($ids | ForEach-Object { DRow $_ "OS の都合で違える" })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "根拠の形が違う") "根拠の形（章・節・引用）が無い委任を失敗にする"
    # 12c. 対応表に無い ID・前方一致
    Rules $r7 @((Rule '^win:js-api\.extra\.key:defineMajorMode\.' 'platform' '1' '自己検査' '検査と撮影の道具'))
    Deleg $r7 ($ids | ForEach-Object { DRow $_ $good })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "対応表に無い委任の宣言" -and $out -match "setFace.dim") "対応表（scripts\iface\_delegation-rules.ps1）に規則の無い委任を失敗にする"
    Rules $r7 @($anyRule)
    Deleg $r7 @((DRow $ids[0] $good), (DRow $ids[1] $good), (DRow "win:js-api.extra.key:setFace.*" $good))
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "前方一致") "前方一致（ID の *）の宣言を失敗にする（今ある名前を 1 件ずつ宣言する）"
    Deleg $r7 @((DRow $ids[0] $good), (DRow $ids[1] $good))
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "宣言なし＝バグ）: win:js-api.extra.key:setFace.inverse") "宣言に無い名前が増えたら赤（列挙に無い名前は宣言なしの差）"
    # 12d. 仕様の文を引く規則（表の行でなく文。terminal.md §2.7 の型）
    $ts = [System.IO.File]::ReadAllText((Join-Path $repo "docs\spec\terminal.md"), $u8)
    [System.IO.File]::WriteAllText((Join-Path $r7 "docs\spec\terminal.md"), $ts, $u8)
    $sent = "シグナルの仕組みが無い OS では、この行は出ない"
    Rules $r7 @((Rule '^win:js-api\.extra\.key:' 'terminal' '2.7' '' $sent))
    Deleg $r7 ($ids | ForEach-Object { DRow $_ "terminal.md §2.7「$sent」" })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 0) "仕様の文を引く委任（章・節・原文が実在し規則の語を含む）は合格"
    Deleg $r7 ($ids | ForEach-Object { DRow $_ "terminal.md §2.7「$sent（作り話）」" })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "原文が仕様の節に無い") "文の引用が仕様に無ければ失敗にする"
    Deleg $r7 ($ids | ForEach-Object { DRow $_ "terminal.md §2.7「子が番号つきのシグナルで終わらされたとき」" })
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "を含まない（この ID の範囲に入らない）") "規則の語を含まない文の引用を失敗にする"
    # 12e. 古い宣言・宣言の欠落
    Rules $r7 @($anyRule)
    Deleg $r7 (@($ids | ForEach-Object { DRow $_ $good }) + (DRow "win:js-api.extra.key:setFace.nonexistent" $good))
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "古い宣言") "差が無い委任の宣言（古い宣言）を失敗にする"
    Deleg $r7 @((DRow $ids[0] $good), (DRow $ids[1] $good))
    Ok ((Run $r7 @("-Family", "js-api")) -eq 1 -and $out -match "宣言なし＝バグ）: win:js-api.extra.key:setFace.inverse") "仕様に委任があっても、宣言していない差は失敗"
    # 13. 大文字小文字を区別する（既定）。区別しないのは、抽出器が ci の印を付けた属性だけ
    $r8 = Fresh "case"
    Rules $r8 @($anyRule)
    Deleg $r8 ($ids | ForEach-Object { DRow $_ $good })
    Edit (Join-Path $r8 "docs\spec\js-api.md") '#### `nem.point(): number`' '#### `nem.Point(): number`'
    Ok ((Run $r8 @("-Family", "js-api")) -eq 1 -and $out -match "win:js-api.missing.fn:Point" -and $out -match "win:js-api.extra.fn:point") "大文字小文字だけの違う名前（Point と point）を別物として差にする"
    . (Join-Path $repo "scripts\iface\_lib.ps1")
    Ok (-not (Test-AttrSame "k" "C-x e" "C-x E")) "属性値の比較は既定で大文字小文字を区別する（C-x e と C-x E）"
    Ok (Test-AttrSame "header" "Content-Type" "content-type" @("header")) "ci の印がある属性だけ大文字小文字を区別しない"
    Ok (-not (Test-AttrSame "other" "Content-Type" "content-type" @("header"))) "ci の印は属性ごと（ほかの属性は区別する）"
    # 14. 抽出の空振り（#117）: 抽出器が仕様側・実装側とも 0 件を返しても合格にしない。抽出器・入口の写しを置いた根で、js-api.ps1 の中身を空にして走らせる
    $rz = Fresh "empty-extractor"
    foreach ($d in "scripts\iface", "scripts\lib") { Copy-Item -LiteralPath (Join-Path $repo $d) -Destination (Join-Path $rz $d) -Recurse -Force }
    foreach ($f in "scripts\iface-diff.ps1", "scripts\lock.ps1", "scripts\webview-profile.ps1") { Copy-Item -LiteralPath (Join-Path $repo $f) -Destination (Join-Path $rz $f) -Force }
    $zr = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $rz "scripts\iface-diff.ps1") -Static -Today 2026-12-03 -Family js-api 2>&1 | Out-String
    Ok ($LASTEXITCODE -eq 1 -and $zr -notmatch "下限未満") "（対照）抽出器が普通に動けば、失敗の理由は件数の下限ではない"
    [System.IO.File]::WriteAllText((Join-Path $rz "scripts\iface\js-api.ps1"), "param([string]`$Party, [hashtable]`$Ctx)`nreturn @()`n", $u8)
    $zr = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $rz "scripts\iface-diff.ps1") -Static -Today 2026-12-03 -Family js-api 2>&1 | Out-String
    Ok ($LASTEXITCODE -eq 1 -and $zr -match "仕様の側の件数が下限未満" -and $zr -match "win の側の件数が下限未満" -and $zr -notmatch "iface-diff\] PASS") "抽出器が空を返せば、仕様側・実装側とも 0 件で『下限未満』の失敗（前は PASS だった）"
    # 実機つき（-Static なし）の下限は表の min: 抽出器が下限より少なく返したら失敗。js-api の実機版は 97 件に対し min 48（表を変えずに少ない件数を作れないので、min の値そのものを読む）
    $minLine = Select-String -LiteralPath $script -Pattern 'name = "js-api";.*min = (\d+)' | Select-Object -First 1
    Ok ($minLine -and [int]$minLine.Matches[0].Groups[1].Value -ge 20) "表の min が入っている（js-api）"
    Ok ((@(Select-String -LiteralPath $script -Pattern 'min = \d+' ).Count) -eq 21) "全 21 種類に min がある"
    Ok ((& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $script -Fresh -Static -Family js-api 2>&1 | Out-String) -match "両立しない") "-Fresh と -Static は両立しない"
    $rec = New-IfaceRec -Family f -Id i -Attrs @{ a = "1" } -CaseInsensitive @("a")
    Ok ($rec.ci -contains "a" -and $rec.attrs.Contains("a") -and -not $rec.attrs.Contains("A")) "レコードの属性名は大文字小文字を区別して持つ"
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host ("[iface-diff 変異試験] {0} 件中 {1} 件失敗" -f $script:n, $script:fail)
exit $(if ($script:fail) { 1 } else { 0 })
