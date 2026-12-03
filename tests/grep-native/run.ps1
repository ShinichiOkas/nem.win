# nem 自身の grep（src/features/compile/NativeGrep.cpp）の実機の確かめ。隔離した nem を、PATH に grep の無い環境で起こし、
# 外の口から grep（pattern つき）を呼ぶ。仕様の既定の集合（features.md §3: grep -rnHI --exclude-dir=.git）が出ることを見る。
#   pwsh -File tests\grep-native\run.ps1 [-Exe <nem.exe>]
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "out\nem\nem.exe" }
. (Join-Path $repo "scripts\iface\_lib.ps1")
. (Join-Path $repo "scripts\iface\_live.ps1")
$ctx = @{ Root = $repo; Exe = $Exe; Static = $false; OutDir = (Join-Path $repo "build\iface-diff") }
$script:fail = 0; $script:n = 0
function Ok([bool]$cond, [string]$name, [string]$detail = "") { $script:n++; if ($cond) { Write-Host "PASS $name" } else { $script:fail++; Write-Host "FAIL $name  $detail" } }

# PATH から grep.exe の在るディレクトリを外す（標準の grep が無い OS の状態を作る）
$path = (($env:PATH -split ";") | Where-Object { $_ -and -not (Test-Path -LiteralPath (Join-Path $_ "grep.exe")) }) -join ";"
$u8 = New-Object System.Text.UTF8Encoding($false)
$work = @{
    "a.txt" = "日本語のテスト foo`nあいう`n"
    "sub\b.txt" = "foo bar`nFOO`nbaz`n"
    ".git\c.txt" = "foo in git`n"
    "sub\deep\d.js" = "var x = 'foo';`n"
}
$h = Start-IfaceNem $ctx "grepn" "" 120000 $null @{ "custom.json" = '{"remote-allow-write":true}' } $work @{ PATH = $path }
try {
    # 偽でない 2 値: バイナリは NUL を含む
    [System.IO.File]::WriteAllBytes((Join-Path $h.Sb.Work "bin.dat"), [byte[]](0x66, 0x6F, 0x6F, 0, 1, 2))
    $call = { param($pat) (Invoke-IfaceCall $h.Sb.Sock @{ id = 1; command = "grep"; args = @{ pattern = $pat; directory = $h.Sb.Work } } 60000) }
    $r = & $call "foo"
    $text = [string]$r.result
    Ok ($r.ok -eq $true) "grep（pattern）が成功する" ($r | ConvertTo-Json -Compress)
    Ok ($text -match "a\.txt:1:日本語のテスト foo") "UTF-8 の日本語の行を含む本文が出る（file:line:text）" $text
    Ok ($text -match "sub/b\.txt:1:foo bar") "下の階層のファイルも探す（-r）" $text
    Ok ($text -match "sub/deep/d\.js:1:") "さらに下の階層も探す" $text
    Ok ($text -notmatch "\.git") "--exclude-dir=.git で .git の中は探さない" $text
    Ok ($text -notmatch "bin\.dat") "-I でバイナリ（NUL を含む）は飛ばす" $text
    Ok ($text -notmatch ":2:FOO") "大文字小文字は区別する（FOO は当たらない）" $text
    Ok ($text -match "（3 件）") "件数は 3（a・sub/b・sub/deep/d。.git の中とバイナリは除く）" $text
    $r2 = & $call "日本語"
    Ok (([string]$r2.result) -match "a\.txt:1:日本語のテスト") "日本語の語で探せる（findstr が取りこぼした型）" ([string]$r2.result)
    $r3 = & $call "nomatchzzz"
    Ok (([string]$r3.result) -match "見つかりません") "当たらないときは見つかりません" ([string]$r3.result)
    $r4 = & $call "fo+"
    Ok (([string]$r4.result) -notmatch "a\.txt") "基本正規表現では + は文字（fo+ は当たらない）" ([string]$r4.result)
    $r5 = & $call "a\|b"
    Ok (([string]$r5.result) -match "b\.txt|a\.txt") "基本正規表現の \| は選択" ([string]$r5.result)
} finally { Stop-IfaceNem $h }
Write-Host ("[grep-native] {0} 件中 {1} 件失敗" -f $script:n, $script:fail)
exit $(if ($script:fail) { 1 } else { 0 })
