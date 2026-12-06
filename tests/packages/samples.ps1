# 見本のパッケージを scripts\ に置く（capture.ps1・show.ps1 が読み込んで使う。$utf8 は呼び手が持つ）。
function New-SampleScripts([string]$scripts, [string]$repo) {
    New-Item -ItemType Directory -Force -Path $scripts | Out-Null
    $w = { param($n, $t) [System.IO.File]::WriteAllText((Join-Path $scripts $n), $t, $utf8) }
    & $w "hello.js" "// hello --- あいさつを出す見本（正しいヘッダ）`n// Author: sample`n// Version: 1.2`n// Package-Requires: nem 0.1, generate 1`n// Keywords: sample`nnem.defineCommand('hello', function () { nem.message('こんにちは'); return null; }, 'あいさつ');`n"
    & $w "plain.js" "nem.defineCommand('plain-hello', function () { nem.message('ヘッダ無し'); return null; }, 'ヘッダ無しの JS も有効');`n"
    & $w "future.js" "// future --- 存在しない機能を要求する（読まれない）`n// Version: 0.3`n// Package-Requires: nosuch 1, nem 9`nnem.message('読まれないはず');`n"
    & $w "newer.js" "// newer --- generate の小版が足りない（読まれない）`n// Package-Requires: generate 1.9`nnem.message('読まれないはず');`n"
    & $w "brokenreq.js" "// brokenreq --- 壊れた Package-Requires（読まれない）`n// Package-Requires: (emacs `"27`")`n"
    & $w "brokenver.js" "// brokenver --- 壊れた Version（版は不明として読む）`n// Version: 1.x`n"
    & $w "syntax.js" "this is a syntax error (`n"
    Copy-Item -LiteralPath (Join-Path $repo "external\nem.mac\Resources\scripts\doctor.js") -Destination (Join-Path $scripts "doctor.js")
}
