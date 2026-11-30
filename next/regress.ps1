# 中核の回帰（窓なしの自動の打鍵と、保存のバイト一致）。隔離した環境で next\drive-check.ps1 を使う。
#   powershell -File next\regress.ps1 [-Exe next\build\nem-next.exe]
# 外のコマンドを走らせる操作（shell・compile・grep・M-!）は入れない。
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root "build\nem-next.exe" }
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-next-regress-" + $PID)
New-Item -ItemType Directory -Force -Path $work, (Join-Path $work "dir\sub") | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
$script:failed = 0
function Run-Case([string]$name, [string]$steps, [string[]]$expect) {
    $file = Join-Path $work "$name.txt"
    [System.IO.File]::WriteAllText($file, $steps.Replace("{W}", $work), $utf8)
    $out = (& (Join-Path $root "drive-check.ps1") -Script $file -Exe $Exe 6>&1 | Out-String)
    $missing = @($expect | Where-Object { -not $out.Contains($_.Replace("{W}", $work)) })
    if ($missing.Count) { $script:failed++; Write-Host "FAIL $name"; $missing | ForEach-Object { Write-Host "  無い: $_" }; Write-Host $out }
    else { Write-Host "PASS $name" }
}
try {
    [System.IO.File]::WriteAllText((Join-Path $work "dir\a.txt"), "a`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $work "t.c"), "int main()`n", $utf8)

    Run-Case "edit-files" @"
sleep 1500
key C-x
key C-f
key C-a
key C-k
type {W}\w.txt
key RET
type abc
key RET
type 日本語の行
key C-p
key C-e
type !
key C-x
key C-s
dump saved
key C-/
dump undo
key M-x
type split-win
key TAB
dump complete
type b
key TAB
key RET
key C-x
key o
key C-x
key C-b
dump buffers
key C-x
key 1
key C-u
key 4
type x
key C-SPC
key C-b
key C-b
key C-w
key C-y
key C-y
dump killyank
key C-x
key C-c
dump exitask
type yes
key RET
"@ @("Wrote {W}\w.txt", "| abc    <cursor 3>", "M-x split-window-", "*Buffer List*", "| abcxxxxxx    <cursor 9>", "exit anyway? (yes or no) ", "##### [exit]")

    Run-Case "search" @"
sleep 1500
type one two two two end
key M-<
key C-x
key (
key C-s
type two
key C-s
key C-s
key RET
key C-x
key )
key M-x
type eval-expression
key RET
type JSON.stringify(nem.call("kbd-macro-contents"))+" "+nem.point()
key RET
dump rec1
key M-<
key M-%
type two
key RET
type 2
key RET
type y
type n
type !
dump qr
key C-/
dump qrundo
"@ @('[{"name":"search-forward","args":{"string":"two","count":3}}] 15', "Replaced 2 occurrences", "| one two two two end")

    Run-Case "js-modes" @"
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\t.c
key RET
key C-e
key C-c
key C-b
dump cblock
"@ @("| int main(){", "0-3:type 4-8:function-name", "(C)")

    Run-Case "dired" @"
sleep 1500
key C-x
key d
key C-a
key C-k
type {W}\dir
key RET
dump dired
"@ @("(Dired)", "a.txt", "sub/")

    # ディスクに無いファイルのバッファの読み直しは誤りで、本文を残す（空にしない）
    Run-Case "revert-missing" @"
sleep 1500
key C-x
key C-f
key C-a
key C-k
type {W}\nofile.txt
key RET
type keepme
key M-x
type revert-buffer
key RET
dump r1
key M-x
type revert-buffer-with-coding-system
key RET
type cp932
key RET
dump r2
"@ @("| keepme    <cursor 6>")

    # ---- 内容を失わない（役 S）
    # setBufferText の後も打った分を取り消しで戻せる・自分を呼ぶ JS のコマンドで落ちない・JS からの終了も未保存を確かめる
    [System.IO.File]::WriteAllText((Join-Path $work "js.txt"), "original`n", $utf8)
    Run-Case "keep-content" @"
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\js.txt
key RET
type typed 
key M-:
type nem.setBufferText("js.txt", "GONE")
key RET
sleep 500
key C-/
dump undo-set
key M-:
type nem.defineCommand("rec",function(){nem.call("rec")})
key RET
sleep 300
key M-x
type rec
key RET
sleep 1000
key C-g
type Q
dump alive
key M-:
type nem.call("save-buffers-kill-terminal")
key RET
sleep 800
dump quit-asks
"@ @("| typed original", "Q", "Modified buffers exist (js.txt); exit anyway? (yes or no) ")

    # 240 字の名前のファイルを開いて保存できる
    $long = ("n" * 240) + ".txt"
    [System.IO.File]::WriteAllText("\\?\" +(Join-Path $work $long), "keep`n", $utf8)
    Run-Case "long-path" @"
sleep 1500
key C-x
key C-f
key C-a
key C-k
type {W}\$long
key RET
type Z
key C-x
key C-s
dump long
"@ @("| Zkeep", "echo: Wrote {W}\$long")

    # ---- 保存のバイト一致（利用者のファイルを壊さない）
    $enc932 = $null
    try { [System.Text.Encoding]::RegisterProvider([System.Text.CodePagesEncodingProvider]::Instance) } catch { }
    $enc932 = [System.Text.Encoding]::GetEncoding(932)
    $cases = [ordered]@{
        "crlf-bom.txt" = [byte[]](@(0xEF, 0xBB, 0xBF) + $utf8.GetBytes("あい`r`nうえ`r`n"))
        "cp932.txt"    = $enc932.GetBytes("日本語`r`n二行目`r`n")
        "lf.txt"       = $utf8.GetBytes("a`nb`n")
        "noeol.txt"    = $utf8.GetBytes("a`nb")
        "bin.dat"      = [byte[]](0xFF, 0xFE, 0x00, 0x81, 0x00, 0xFF, 0xFF, 0x80)
        "empty.txt"    = [byte[]]@()
    }
    $steps = @("sleep 1500")
    foreach ($n in $cases.Keys) {
        [System.IO.File]::WriteAllBytes((Join-Path $work $n), [byte[]]$cases[$n])
        $steps += "key C-x", "key C-f", "key C-a", "key C-k", "type {W}\$n", "key RET", "dump open $n"
        $steps += "type x", "key DEL", "key C-x", "key C-s", "key C-x", "key k", "key RET"
    }
    Run-Case "save-open" ($steps -join "`n") @("文字コードが読めません")
    foreach ($n in $cases.Keys) {
        $after = [System.IO.File]::ReadAllBytes((Join-Path $work $n))
        if ([Convert]::ToBase64String($after) -ne [Convert]::ToBase64String([byte[]]$cases[$n])) { $script:failed++; Write-Host "FAIL save-bytes $n" }
        else { Write-Host "PASS save-bytes $n" }
    }
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host "--- 失敗 $script:failed"
exit ([int]($script:failed -gt 0))
