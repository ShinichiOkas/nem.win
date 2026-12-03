# 仕様の監査（概念・コマンド・キー）のうち、画面（モードライン・問い・エコー）と打鍵の道を窓なしの打鍵で確かめる。
#   powershell -File docs\spec-audit\ck\drive.ps1 [-Only 名前*] [-Exe build\nem.exe]
# 外のコマンドと端末は偽の実行（台本の fake の行。子は 1 つも起こさない）。API の鍵の問いは必ず C-g でやめる。
param([string[]]$Only = @(), [string]$Exe = "")
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$repo = Split-Path (Split-Path (Split-Path $here -Parent) -Parent) -Parent
. (Join-Path $repo "scripts\lib\only-filter.ps1")
Initialize-NemOnly "ck-drive" $Only $args   # "a,b"・"a","b"・-Only a b を全部読む。0 件・当たらない指定は終わりで失敗
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ck-drive-" + $PID)
New-Item -ItemType Directory -Force -Path $work | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
$script:failed = 0
$script:total = 0

# $expect: @{ "dump の名前" = @("在るべき文字", "!無いべき文字") }。名前 "*" は出力の全体
function Run-Case([string]$name, [string]$steps, [System.Collections.Specialized.OrderedDictionary]$expect, [string]$dir = "") {
    if (-not (Test-NemWanted $name)) { return }
    $script:total++
    $file = Join-Path $work "$name.txt"
    [System.IO.File]::WriteAllText($file, $steps.Replace("`r`n", "`n"), $utf8)
    [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
    $extra = @{}
    if ($dir) { $extra["WorkDir"] = $dir }
    $out = (& (Join-Path $repo "scripts\drive-check.ps1") -Script $file -Exe $Exe @extra 6>&1 | Out-String).Replace("`r`n", "`n")
    $blocks = @{ "*" = $out }
    foreach ($b in ($out -split "(?m)^##### dump ")) {
        $nl = $b.IndexOf("`n")
        if ($nl -gt 0) { $blocks[$b.Substring(0, $nl).Trim()] = ($b.Substring($nl) -split "(?m)^##### ")[0] }
    }
    $bad = @()
    foreach ($k in $expect.Keys) {
        if (-not $blocks.ContainsKey($k)) { $bad += "dump が無い: $k"; continue }
        foreach ($e in $expect[$k]) {
            if ($e.StartsWith("!")) { if ($blocks[$k].Contains($e.Substring(1))) { $bad += "[$k] 在ってはいけない: $($e.Substring(1))" } }
            elseif (-not $blocks[$k].Contains($e)) { $bad += "[$k] 無い: $e" }
        }
    }
    if ($bad.Count) { $script:failed++; Write-Host "FAIL $name"; $bad | ForEach-Object { Write-Host "  $_" }; Write-Host $out }
    else { Write-Host "PASS $name" }
}

try {
    # concepts §9・§10・§12、commands §9.4、keys §5・§7.2
    Run-Case "minibuffer" @"
sleep 1800
key C-u
key 5
key M-x
dump prefix-mx
key C-g
key M-x
type zzzz
key RET
dump nomatch
type a
dump cleared
key C-g
key M-x
type kill-
key TAB
dump completions
key C-g
dump closed
key C-x
key (
dump def
key C-x
key )
key M-x
key M-p
key M-p
key M-p
key M-p
dump hist-begin
key M-n
key M-n
key M-n
key M-n
key M-n
dump hist-end
key C-g
key C-x
key C-f
dump file-prompt
key C-g
key <f1>
key o
dump option-prompt
key C-g
key <f1>
key k
dump describe
key C-x
dump describe2
key C-g
key M-g
key g
type abc
key RET
dump notnumber
"@ ([ordered]@{
        "prefix-mx" = @("mb: 5 M-x ", "ascii-input")
        "nomatch" = @("mb: M-x zzzz [No match]")
        "cleared" = @("mb: M-x zzzza", "![No match]")
        "completions" = @("6 possible completions:", "*Completions*", "(Completion List)")
        "closed" = @("!*Completions*", "echo: Quit")
        "def" = @("(Fundamental Def)", "echo: Defining kbd macro...")
        "hist-begin" = @("[Beginning of history; no preceding item]")
        "hist-end" = @("[End of history; no default available]")
        "file-prompt" = @("mb: Find file: ~\", "!ascii-input")
        "option-prompt" = @("mb: Describe option: ", "ascii-input")
        "describe" = @("echo: Describe the following key: ", "!ascii-input")
        "describe2" = @("echo: Describe the following key: C-x-")
        "notnumber" = @("echo: 数ではありません: abc")
    })

    # concepts §9.1 伏せ字（確定しない: 資格情報に触れない）・§9.2 *Completions* を出す窓
    Run-Case "secret-completions" @"
sleep 1800
key M-x
type llm-set-api-key
key RET
type anthropic
key RET
type secret123
dump secret
key C-g
key M-x
key M-p
dump history
key C-g
key C-x
key 3
key C-x
key 2
key M-x
type kill-
key TAB
dump borrow
key C-g
dump restored
"@ ([ordered]@{
        "secret" = @("•••••••••", "!secret123")
        "history" = @("mb: M-x llm-set-api-key", "!secret123")
        "borrow" = @("kill-buffer       kill-compilation`n| kill-line         kill-region")
        "restored" = @("!*Completions*")
    })

    # concepts §8 フレーム: 焦点が移る・閉じるボタン
    [System.IO.File]::WriteAllText((Join-Path $work "close.txt.data"), "", $utf8)
    Run-Case "frames" @"
sleep 1800
key C-x
key 5
key 2
dump two
key C-x
key C-f
focus 1
sleep 200
dump focus-quit
key C-x
focus 2
sleep 200
type 2
dump focus-prefix
key C-s
type 2
focus 1
sleep 200
type zz
dump focus-isearch
close 2
sleep 200
dump closed-one
type e
key C-x
key C-w
key C-a
key C-k
type $work\close-me.txt
key RET
type more
close 1
sleep 300
dump close-last
key C-g
"@ ([ordered]@{
        "two" = @("--- frame 2 *")
        "focus-quit" = @("--- frame 1 *", "echo: Quit", "!mb: ")
        "focus-prefix" = @("| 2    <cursor 1>", "!C-x-", "=  U:**  *scratch*")
        "focus-isearch" = @("| zz2", "!I-search")
        "closed-one" = @("--- frame 1 *", "!--- frame 2")
        "close-last" = @("close-me.txt", "(yes or no)", "!ascii-input")
    })

    # commands §12.2 shell-command の前置引数・§7 読み取り専用は走らせる前に拒む（偽の実行）
    Run-Case "shell-prefix" @"
fake 0 ok HELLO\n
fake 0 ok REPLACED\n
fake 0 ok NOPE\n
sleep 1800
key C-u
key M-!
type cmd1
key RET
sleep 500
dump insert
key C-x
key h
key C-u
key M-|
type cmd2
key RET
sleep 500
dump replace
key C-x
key h
key C-x
key C-q
key C-u
key M-|
type cmd3
key RET
sleep 500
dump readonly
"@ ([ordered]@{
        "insert" = @("| HELLO", "(Fundamental)")
        "replace" = @("| REPLACED", "!HELLO")
        "readonly" = @("Buffer is read-only: *scratch*")
        "*" = @("command=[cmd2]", "!command=[cmd3]")
    })

    # concepts §4.4 shell-command-on-region は有効でない領域も使う（偽の実行）
    Run-Case "shell-region-inactive" @"
fake 0 ok out
sleep 1800
type hello world
key M-<
key C-SPC
key M-f
key C-g
key M-|
type cmd
key RET
sleep 500
dump done
"@ ([ordered]@{ "*" = @("command=[cmd]", "stdin=[hello]") })

    # concepts §3.1 出力をエコーに出すか分ける 200 字は書記素で数える（国旗は 1 字が UTF-16 で 4）
    $flag = [char]::ConvertFromUtf32(0x1F1EF) + [char]::ConvertFromUtf32(0x1F1F5)
    Run-Case "grapheme-limit" @"
fake 0 ok $($flag * 150)
fake 0 ok $($flag * 210)
sleep 1800
key M-!
type a
key RET
sleep 500
dump short
key M-!
type b
key RET
sleep 500
dump long
"@ ([ordered]@{
        "short" = @("echo: $flag", "!*Shell Command Output*")
        "long" = @("*Shell Command Output*")
    })

    # keys §6（偽の端末: 子は起こさない。端末へ書くはずのバイト列を見る）
    Run-Case "terminal-keys" @"
fake 0 ok unused
sleep 1800
type ab
key RET
type cd
key M-<
key C-k
key C-k
key C-k
key M-x
type terminal
key RET
sleep 500
dump open
key a
key SPC
key C-a
key ESC
type x
key <up>
key C-g
key <f1>
key C-h
key TAB
key RET
key M-b
key M-<
key <
type 日本
sleep 100
key C-x
key 2
dump cx
key C-x
key 1
key C-c
key C-j
dump copy
type q
dump copy-ro
key C-/
dump copy-undo
key C-c
key C-c
key C-c
key C-k
key C-y
key M-x
type yank
key RET
key C-1
dump bad
key C-x
key C-q
dump cxcq
key C-x
key k
key RET
sleep 300
dump killed
"@ ([ordered]@{
        "open" = @("(Term:char)")
        "cx" = @("(Term:char)")
        "copy" = @("(Term:copy)")
        "copy-ro" = @("Buffer is read-only: *terminal*")
        "copy-undo" = @("Buffer is read-only: *terminal*")
        "bad" = @("端末へ送れないキー: C-1", "(Term:char)")
        "cxcq" = @("端末のバッファは C-c C-j / C-c C-k で切り替える")
        "killed" = @("!*terminal*")
        "*" = @("##### pty-write 61`n##### pty-write 20`n##### pty-write 01`n##### pty-write 1B`n##### pty-write 78`n##### pty-write 1B 5B 41`n##### pty-write 07`n##### pty-write 1B 4F 50`n##### pty-write 08`n##### pty-write 09`n##### pty-write 0D`n##### pty-write 1B 62`n##### pty-write 1B 3C`n##### pty-write 3C`n##### pty-write E6 97 A5`n##### pty-write E6 9C AC`n##### pty-write 03`n##### pty-write 61 62 0D 63 64`n##### pty-write 61 62 0D 63 64")
    })

    # concepts §9.2・§9.3 ミニバッファの後ろの文言（API の鍵の問いは必ず C-g でやめる）
    Run-Case "notices" @"
sleep 1800
key M-x
type kill-b
key TAB
dump sole
key C-g
key M-x
type yank
key TAB
dump notunique
key C-g
key M-x
type kill-
key RET
dump incomplete
key C-g
key M-x
type llm-set-api-key
key RET
type anthropic
key RET
key M-p
dump nohistory
key C-g
"@ ([ordered]@{
        "sole" = @("mb: M-x kill-buffer [Sole completion]"); "notunique" = @("mb: M-x yank [Complete, but not unique]")
        "incomplete" = @("mb: M-x kill- [Incomplete]", "possible completions:"); "nohistory" = @("[No history]")
    })

    # concepts §4.4・§4.3 対話の query-replace は有効な領域の中だけ。始めると領域は無効になる
    Run-Case "query-replace-region" @"
sleep 1800
type z z z z
key M-<
key C-SPC
key C-f
key C-f
key C-f
key M-%
type z
key RET
type y
key RET
dump asking
key !
sleep 200
dump done
"@ ([ordered]@{ "asking" = @("!<region"); "done" = @("| y y z z", "Replaced 2 occurrences") })

    # concepts §10 ビープ: 対話の誤りと C-g は鳴る。ESC ESC ESC・普通の打鍵は鳴らない
    Run-Case "beep" @"
sleep 1800
type a
dump b0
key C-f
dump b1
key C-g
dump b2
key C-x
key z
dump b3
key M-:
type try{nem.call("forward-char",{count:9})}catch(e){}
key RET
sleep 300
dump b4
key C-x
key 2
key ESC
key ESC
key ESC
dump b5
"@ ([ordered]@{
        "b0" = @("beeps: 0"); "b1" = @("beeps: 1", "echo: End of buffer"); "b2" = @("beeps: 2", "echo: Quit")
        "b3" = @("beeps: 3", "C-x z is undefined"); "b4" = @("beeps: 3"); "b5" = @("beeps: 3")
    })

    # concepts §7.3 ミニバッファの間にマウスで選んだ窓が、閉じたときに戻る窓になる
    Run-Case "mouse-return" @"
sleep 1800
key C-x
key 2
key C-x
key o
key C-x
key b
type two
key RET
key C-x
key o
key M-x
mouse down 0 0 1
mouse up 0 0 1
sleep 100
dump away
key C-x
key o
key C-g
key M-:
type nem.call("buffer-name")
key RET
sleep 200
dump back
"@ ([ordered]@{ "away" = @("mb: M-x ") ; "back" = @("echo: two") })

    # concepts §7.2 ポイントが窓から出たら、その行が中央に来るように先頭を動かす
    $lines = (1..100 | ForEach-Object { "L$_" }) -join "\n"
    Run-Case "recenter" @"
sleep 1800
key M-:
type nem.insert("$lines"),nem.call("goto-char",{position:0}),"ok"
key RET
sleep 500
key M-g
key g
type 60
key RET
dump mid
key C-l
dump again
"@ ([ordered]@{ "mid" = @("| L49`n| L50", "| L59`n| L60    <cursor 0>`n| L61", "!| L48`n", "!| L71`n"); "again" = @("| L49`n| L50", "!| L48`n") })

    # concepts §3.1 grep の失敗の文言に添える出力は 300 字（書記素。偽の実行）
    Run-Case "grep-limit" @"
fake 2 ok $($flag * 400)
sleep 1800
key M-:
type (()=>{try{nem.call("grep",{pattern:"x"});return "no error"}catch(e){return "N="+[...new Intl.Segmenter().segment(e.message.split("\uff09: ")[1].split("\u3002M-x")[0])].length}})()
key RET
sleep 800
dump failed
"@ ([ordered]@{ "failed" = @("echo: N=300") })

    # commands §8 拡張言語が無いとき（WebView2 の場所を無い所に向ける。このプロセスの子にだけ効く）
    if (Test-NemWanted "no-js") {
        $savedWv = [Environment]::GetEnvironmentVariable("WEBVIEW2_BROWSER_EXECUTABLE_FOLDER")
        [Environment]::SetEnvironmentVariable("WEBVIEW2_BROWSER_EXECUTABLE_FOLDER", (Join-Path $work "no-webview2"))
        try {
            Run-Case "no-js" @"
sleep 4000
key M-:
type 1+1
key RET
sleep 500
dump eval
key M-x
type load-file
key RET
type x.js
key RET
sleep 500
dump load
"@ ([ordered]@{ "eval" = @("echo: 未実装: eval-expression"); "load" = @("echo: 未実装: load-file（拡張言語が無い）") })
        } finally { [Environment]::SetEnvironmentVariable("WEBVIEW2_BROWSER_EXECUTABLE_FOLDER", $savedWv) }
    }

    # concepts §2.2 特別なバッファの名前（端末・非同期のシェル・customize。偽の子・偽の端末）
    Run-Case "special-names" @"
fake 0 ok async-out
sleep 1800
key M-x
type shell
key RET
sleep 300
dump shell
key C-x
key b
type *scratch*
key RET
key M-:
type nem.call("terminal",{command:"htop"})
key RET
sleep 500
dump command-terminal
key C-x
key b
type *scratch*
key RET
key M-!
type dir &
key RET
sleep 800
dump async
key M-x
type customize-group
key RET
type editing
key RET
sleep 300
dump group
key M-x
type customize-option
key RET
type tab-width
key RET
sleep 300
dump option
key M-:
type nem.call("buffer-list").map(b=>b.name).filter(n=>n.startsWith("*")).join("|")
key RET
sleep 300
dump names
"@ ([ordered]@{
        "shell" = @("title=*shell*"); "command-terminal" = @("title=*htop*")
        "names" = @("*shell*", "*htop*", "*Async Shell Command*", "*Customize Group: editing*", "*Customize Option: tab-width*")
    })

    # commands §11.5 端末の char モードでは C-x・M-x・C-c で始まる列だけが効く（偽の端末）
    Run-Case "whereis-terminal" @"
fake 0 ok unused
sleep 1800
key M-x
type terminal
key RET
key RET
sleep 500
key M-x
type where-is
key RET
type forward-char
key RET
sleep 200
dump no
key M-x
type where-is
key RET
type find-file
key RET
sleep 200
dump yes
"@ ([ordered]@{ "no" = @("echo: forward-char is not on any key"); "yes" = @("echo: find-file is on C-x C-f") })

    # concepts §6.1 端末のバッファの書き換え（画面の写し）は取り消しに記録しない（偽の端末の出力）
    Run-Case "terminal-no-undo" @"
fake 0 ok unused
sleep 1800
type abc
undoable
key M-x
type terminal
key RET
key RET
sleep 500
ptyout first line\r\nsecond line\r\n
sleep 500
ptyout \rrewritten\r\n
sleep 500
dump screen
undoable
"@ ([ordered]@{ "screen" = @("| first line", "| second line", "| rewritten"); "*" = @("undoable: yes", "undoable: no") })

    # concepts §2.8 起動のディレクトリがシステムの場所・ドライブのルートならホーム
    foreach ($d in @($env:SystemRoot, "$env:SystemDrive\")) {
        Run-Case ("startdir-" + ($d -replace '[:\\]', '_')) @"
sleep 1800
key M-:
type nem.call("pwd")===nem.call("cd",{directory:"~"})?"HOME":nem.call("pwd")
key RET
sleep 300
dump pwd
"@ ([ordered]@{ "pwd" = @("echo: HOME") }) $d
    }
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host "--- drive: $($script:total) 本 / 失敗 $($script:failed)"
if (-not (Complete-NemOnly "場面")) { exit 1 }   # 実行した場面が 0 件・当たらない指定は偽の合格にしない
exit ([int]($script:failed -gt 0))
