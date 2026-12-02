# display・minibuffer・macros-registers の「#73 で足した比べ」（罫線の表 11.1・表の桁揃えの判定の例 6.5・マクロの記録の例 9.3.1・一覧を読むコマンド 9.2.1・*Completions* の窓 9.2.2）の変異試験。
#   nem は起こさない（-Static。実機の記録は tests\iface-diff\fixtures-D\ の写し）。仕様・実機の記録・ソースの 1 か所を壊すと、その比べが失敗することと、
#   壊さなければ合格することを確かめる。run-D.ps1（別の役が直している）には触れない。
#   powershell -File tests\iface-diff\run-D2.ps1
$ErrorActionPreference = "Continue"
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$script = Join-Path $repo "scripts\iface-diff.ps1"
$fix = Join-Path $PSScriptRoot "fixtures-D"
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ifacediffD2-" + $PID)
$script:fail = 0; $script:n = 0
$u8 = New-Object System.Text.UTF8Encoding($false)
function Ok([bool]$cond, [string]$name) { $script:n++; if ($cond) { Write-Host "PASS $name" } else { $script:fail++; Write-Host "FAIL $name" } }
function Run([string]$root, [string[]]$a) {
    $o = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $script -Root $root -Static -Today 2026-12-03 @a 2>&1 | Out-String
    $script:out = $o; return $LASTEXITCODE
}
function Fresh([string]$name) {
    $r = Join-Path $tmp $name
    New-Item -ItemType Directory -Force -Path (Join-Path $r "docs\spec\generated"), (Join-Path $r "docs\osdepend"), (Join-Path $r "docs\spec-audit"), (Join-Path $r "out\nem"), (Join-Path $r "build\iface-diff") | Out-Null
    foreach ($f in "display.md", "concepts.md", "features.md", "commands.md", "generated\registry.json") { Copy-Item -LiteralPath (Join-Path $repo "docs\spec\$f") -Destination (Join-Path $r "docs\spec\$f") }
    Copy-Item -LiteralPath (Join-Path $fix "registry.json") -Destination (Join-Path $r "out\nem\registry.json")
    $dummy = Join-Path $r "out\nem\nem.exe"; [System.IO.File]::WriteAllBytes($dummy, [byte[]]@()); (Get-Item -LiteralPath $dummy).LastWriteTime = (Get-Date).AddMinutes(-10)
    (Get-Item -LiteralPath (Join-Path $r "out\nem\registry.json")).LastWriteTime = Get-Date
    foreach ($d in Get-ChildItem -LiteralPath $fix -Filter "drive-*") { Copy-Item -LiteralPath $d.FullName -Destination (Join-Path $r "build\iface-diff\$($d.Name)"); (Get-Item -LiteralPath (Join-Path $r "build\iface-diff\$($d.Name)")).LastWriteTime = Get-Date }
    Copy-Item -LiteralPath (Join-Path $repo "src") -Destination (Join-Path $r "src") -Recurse
    Copy-Item -LiteralPath (Join-Path $repo "version.txt") -Destination (Join-Path $r "version.txt") -ErrorAction SilentlyContinue
    return $r
}
function Edit([string]$path, [string]$old, [string]$new) {
    $t = [System.IO.File]::ReadAllText($path, $u8)
    if (-not $t.Contains($old)) { throw "変異の対象が無い: $old ($path)" }
    [System.IO.File]::WriteAllText($path, $t.Replace($old, $new), $u8)
}
# 変異の表: 名前・種類・壊す場所（spec = docs\spec\<章>、drive = build\iface-diff\drive-<名前>.out、src = src\ の下）・壊す前・壊した後・出力に出るはずの語
$cases = @(
    @{ n = "罫線 11.1 の表の 1 行（U+250C の上を 無→細）"; fam = "display"; kind = "spec"; file = "display.md"; old = "| U+250C | ┌ | 無 |"; new = "| U+250C | ┌ | 細 |"; expect = "box:U+250C" }
    @{ n = "罫線の実装の表（kTable の先頭の 0101 を 0102）"; fam = "display"; kind = "src"; file = "boundary\BoxDrawing.cpp"; old = '"0101", "0202", "1010"'; new = '"0102", "0202", "1010"'; expect = "box:U+2500" }
    @{ n = "罫線の倍率（二重線の離れ 1.5 倍を 2.5 倍）"; fam = "display"; kind = "src"; file = "boundary\BoxDrawing.cpp"; old = "light * 1.5f"; new = "light * 2.5f"; expect = "box:rule:double-offset" }
    @{ n = "罫線 11.1 の表の見出しを壊す（未抽出）"; fam = "display"; kind = "spec"; file = "display.md"; old = "| 符号位置 | 字 | 上 |"; new = "| 位置 | 字 | 上 |"; expect = "未抽出" }
    @{ n = "表の桁揃え 6.5 の期待の画面（t2 の区切りの行の長さ）"; fam = "display"; kind = "spec"; file = "display.md"; old = "|-----|---|"; new = "|----|---|"; expect = "tablecase:t2" }
    @{ n = "表の桁揃え 6.5 の実機の画面（t3 の右寄せの空け方が変わる）"; fam = "display"; kind = "drive"; file = "drive-display-tablecases.out"; old = "<x 0 1 2 3 4 7 8 9 10 11>"; new = "<x 0 1 2 3 4 5 6 7 8 11>"; expect = "tablecase:t3" }
    @{ n = "表の桁揃え 6.5 の例が 1 つ欠ける（未抽出ではなく実機に無い＝差）"; fam = "display"; kind = "drive"; file = "drive-display-tablecases.out"; old = "##### dump cells tc5"; new = "##### dump cells zz5"; expect = "tablecase:t5" }
    @{ n = "マクロの記録 9.3.1 の期待（i1 の記録）"; fam = "macros-registers"; kind = "spec"; file = "commands.md"; old = '| `C-s` `"two"` `RET` | `[{"name":"search-forward","args":{"string":"two"}}]` |'; new = '| `C-s` `"two"` `RET` | `[{"name":"search-backward","args":{"string":"two"}}]` |'; expect = "record:i1" }
    @{ n = "マクロの記録の実機（q1 の応答の列が変わる）"; fam = "macros-registers"; kind = "drive"; file = "drive-macros-record.out"; old = '"answers":"!"'; new = '"answers":"y"'; expect = "record:q1" }
    @{ n = "一覧を読むコマンド 9.2.1（customize-group の一致を要る する→しない）"; fam = "minibuffer"; kind = "spec"; file = "concepts.md"; old = '| `customize-group` | 群の名前（全項目の群と `faces`） | しない | する |'; new = '| `customize-group` | 群の名前（全項目の群と `faces`） | しない | しない |'; expect = "list:customize-group:require" }
    @{ n = "一覧を読むコマンド 9.2.1（llm-select-provider の履歴の名前が変わる）"; fam = "minibuffer"; kind = "spec"; file = "concepts.md"; old = '| `llm-provider` |'; new = '| `llm-provid` |'; expect = "list:llm-select-provider:history" }
    @{ n = "*Completions* の窓 9.2.2（w2 の一覧を出した後の窓）"; fam = "minibuffer"; kind = "spec"; file = "concepts.md"; old = '| w2 | 2 | 1 | `*scratch*` `*Completions*` |'; new = '| w2 | 2 | 1 | `*Completions*` `*scratch*` |'; expect = "completions-window:w2" }
    @{ n = "*Completions* の窓の実機（w3 の閉じた後の選択が変わる）"; fam = "minibuffer"; kind = "drive"; file = "drive-minibuffer-windows.out"; old = '{"index":1,"buffer":"*scratch*","point":0,"selected":true}'; new = '{"index":0,"buffer":"*scratch*","point":0,"selected":true}'; expect = "completions-window:w3" }
    @{ n = "罫線 11.2 の格子（╬ の中央の行を壊す）"; fam = "display"; kind = "spec"; file = "display.md"; old = '`01010/11011/00000/11011/01010`'; new = '`01010/11111/00000/11011/01010`'; expect = "box:raster:U+256C" }
    @{ n = "罫線の線の位置の実機（╬ の中央が塗られる）"; fam = "display"; kind = "drive"; file = "drive-box-geometry.out"; old = "U+256C reach=1111 raster=01010/11011/00000/"; new = "U+256C reach=1111 raster=01010/11011/00100/"; expect = "box:raster:U+256C" }
    @{ n = "罫線の腕の届き方の実機（│ が左の縁にも届く）"; fam = "display"; kind = "drive"; file = "drive-box-geometry.out"; old = "U+2502 reach=1010"; new = "U+2502 reach=1011"; expect = "box:reach:U+2502" }
)
try {
    foreach ($fam in "display", "macros-registers", "minibuffer") {
        $r = Fresh ("base-" + $fam)
        $rc = Run $r @("-Family", $fam)
        Ok ($rc -eq 0) "${fam}: 壊さなければ合格する（exit $rc）"
        if ($rc -ne 0) { Write-Host ($script:out -split "`n" | Select-Object -First 6 | ForEach-Object { if ($_.Length -gt 200) { $_.Substring(0, 200) } else { $_ } } | Out-String) }
    }
    $i = 0
    foreach ($c in $cases) {
        $i++
        $r = Fresh ("mut$i")
        $path = switch ($c.kind) { "spec" { Join-Path $r "docs\spec\$($c.file)" } "drive" { Join-Path $r "build\iface-diff\$($c.file)" } "src" { Join-Path $r "src\$($c.file)" } }
        $bs = [string][char]92
        $old = $c.old.Replace("[BS]", $bs); $new = $c.new.Replace("[BS]", $bs)
        try { Edit $path $old $new } catch { Ok $false "$($c.n): 変異を入れられた（$($_.Exception.Message)）"; continue }
        $rc = Run $r @("-Family", $c.fam)
        Ok ($rc -eq 1 -and $script:out.Contains($c.expect)) "$($c.n) を検出する（exit $rc・出力に $($c.expect)）"
    }
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host "--- $($script:n - $script:fail) / $($script:n) 合格"
exit ([int]($script:fail -gt 0))
