# ~/.nem の状態の確かめ（files-state §1・options-modes §1.6）: 隔離した NEM_HOME に種を置いて nem --drive（窓なし）で起こし、
# 起動の知らせ・読み込み・書き出したファイルの中身を比べる。利用者の ~/.nem には触れない（NEM_HOME・USERPROFILE・LOCALAPPDATA は一時）。
# 外のコマンドを走らせる操作は入れない。
#   powershell -File scripts\state-test.ps1 [-Exe build\nem.exe] [-ShowOutput]
param([string]$Exe = "", [switch]$ShowOutput)
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$Exe = (Resolve-Path $Exe).Path
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-state-" + $PID)
$home_ = Join-Path $tmp "nemhome"
New-Item -ItemType Directory -Force -Path $tmp, $home_ | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
$script:failed = 0
$script:checked = 0
function Check([string]$name, [bool]$ok, [string]$info = "") {
    $script:checked++
    if (-not $ok) { $script:failed++; Write-Host "FAIL $name"; if ($info) { Write-Host "  $info" } }
}
function Put([string]$name, [string]$text) { [System.IO.File]::WriteAllText((Join-Path $home_ $name), $text, $utf8) }
function Get-State([string]$name) {
    $p = Join-Path $home_ $name
    if (Test-Path -LiteralPath $p) { return [System.IO.File]::ReadAllText($p, $utf8) }
    return $null
}
function Run-Nem([string]$steps) {
    $file = Join-Path $tmp "steps.txt"
    $out = Join-Path $tmp "out.txt"
    if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out }
    [System.IO.File]::WriteAllText($file, $steps, $utf8)
    $p = Start-Process -FilePath $Exe -ArgumentList "--drive", ('"' + $file + '"'), ('"' + $out + '"') -WorkingDirectory $tmp -PassThru
    $null = $p.Handle
    if (-not $p.WaitForExit(90000)) { $p.Kill(); throw "timeout" }
    $text = [System.IO.File]::ReadAllText($out, $utf8)
    if ($ShowOutput) { Write-Host $text }
    $dp = @(Get-DriveRawProblems -Out $text -Code $p.ExitCode -NoKeyError)   # key-error は C-xy の場面が意図して確かめる
    if ($dp.Count) { throw "nem --drive が失敗: $($dp -join '; ')" }
    return $text
}
# dump の名前ごとの出力
function Section([string]$text, [string]$name) {
    $i = $text.IndexOf("##### dump $name`n")
    if ($i -lt 0) { return "" }
    $j = $text.IndexOf("##### ", $i + 6)
    if ($j -lt 0) { return $text.Substring($i) }
    return $text.Substring($i, $j - $i)
}
function Echo-Of([string]$section) {
    $m = [regex]::Matches($section, '(?m)^echo: (.*)$')
    if ($m.Count -eq 0) { return "" }
    return $m[$m.Count - 1].Groups[1].Value.TrimEnd("`r")
}
# M-: で JS を評価して、エコーに結果を出す手
function Eval-Step([string]$code, [string]$name) { return "key M-:`ntype $code`nkey RET`ndump $name`n" }

$envs = @{ "NEM_HOME" = $home_; "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_SHELL_OFFSCREEN" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
$savedSnapshot = [Environment]::GetEnvironmentVariable("NEM_SNAPSHOT")
[Environment]::SetEnvironmentVariable("NEM_SNAPSHOT", $null)
. (Join-Path $PSScriptRoot "lock.ps1")
. (Join-Path $PSScriptRoot "lib\drive-judge.ps1")   # drive の終了コード・step-error を失敗にする（#122）
$lock = Enter-NemLock
try {
    # ---- 1) 起動の知らせの順と、読めない物を飛ばして続けること（files-state §1.3・§1.4・§1.5）
    Put "custom.json" '{"tab-width": "wide", "my-later-int": "abc", "my-later-ok": 7, "fill-column": 80, "unknown-keep": [1, "a/b"], "@faces": {"keyword": {"fg": "#c03030", "bold": true}, "bad-face": {"fg": 999}}}'
    Put "macros.json" '{"insert-ab": "notarray", "save-buffer": [{"name": "forward-char"}], "my-mac": [{"name": "insert", "args": {"text": "M!"}}, {"nox": 1}]}'
    Put "compile-commands.json" '{'
    Put "history.json" '{"command": ["old-one", "old-two"], "grep": ["g1"]}'
    Put "init.js" @'
nem.defineOption({name: "my-later-int", type: "integer", default: 1});
nem.defineOption({name: "my-later-ok", type: "integer", default: 1});
var initSaw = nem.getOption("fill-column") + "/" + nem.getOption("c-basic-offset") + "/" + typeof cSyntax;
nem.addHook("find-file-hook", "init", function (b) { nem.insert("[hook " + b + "]"); });
throw new Error("init bad");
'@
    $o = Run-Nem ("sleep 2500`ndump start`n" +
        (Eval-Step "initSaw" "saw") +
        (Eval-Step "[nem.getOption('my-later-int'), nem.getOption('my-later-ok'), nem.getOption('tab-width'), nem.getOption('fill-column')].join()" "values") +
        "key M-x`ntype my-mac`nkey RET`ndump macro`n" +
        "key M-x`ntype save-options`nkey RET`ndump saved`n")
    $echo = Echo-Of (Section $o "start")
    $m = [regex]::Match($echo, '^読めなかったもの: (.*?)／custom\.json: 型の合わない値を飛ばしました: (.*?)／JS の読み込みで誤り: init\.js: Error: init bad／型の合わない設定の値を捨てました: my-later-int（"abc" は integer ではない）$')
    Check "startup report order" $m.Success $echo
    if ($m.Success) {
        $unread = @($m.Groups[1].Value -split ", " | Sort-Object)
        Check "unreadable list" (($unread -join "|") -eq ((@("compile-commands.json", "macros.json: insert-ab", "macros.json: save-buffer（既にあるコマンド）") | Sort-Object) -join "|")) $m.Groups[1].Value
        $skipped = @($m.Groups[2].Value -split ", " | Sort-Object)
        Check "skipped values" (($skipped -join "|") -eq "@faces.bad-face|tab-width") $m.Groups[2].Value
    }
    Check "init.js sees custom values and bundled globals" ((Echo-Of (Section $o "saw")) -eq "80/4/object") (Echo-Of (Section $o "saw"))
    Check "dropped and kept pending values" ((Echo-Of (Section $o "values")) -eq "1,7,8,80") (Echo-Of (Section $o "values"))
    Check "named macro loaded" ((Section $o "macro").Contains("M!")) (Section $o "macro")
    $custom = Get-State "custom.json"
    $c = $custom | ConvertFrom-Json -AsHashtable
    Check "custom.json keeps unknown" ($c.ContainsKey("unknown-keep") -and $c["fill-column"] -eq 80 -and $c["my-later-ok"] -eq 7) $custom
    Check "custom.json drops mistyped pending" (-not $c.ContainsKey("my-later-int")) $custom
    Check "custom.json faces" ($c["@faces"]["keyword"]["fg"] -eq "#c03030" -and $c["@faces"]["keyword"]["bold"] -eq $true) $custom
    Check "custom.json no BOM, no escaped slash" (([System.IO.File]::ReadAllBytes((Join-Path $home_ "custom.json"))[0] -eq 0x7B) -and $custom.Contains('"a/b"')) $custom
    Check "Wrote echo" ((Echo-Of (Section $o "saved")).StartsWith("Wrote ")) (Echo-Of (Section $o "saved"))
    $hist = Get-State "history.json"
    $h = $hist | ConvertFrom-Json -AsHashtable
    Check "history appended, old first" (($h["command"] -join ",") -eq "old-one,old-two,my-mac,save-options") $hist
    Check "history keeps other names" (($h["grep"] -join ",") -eq "g1") $hist

    # ---- 2) 保存する物・しない物（§1.6 の書く規則）。init.js の find-file-hook は開いたバッファに効く（options-modes §2.5）
    Remove-Item -LiteralPath (Join-Path $home_ "macros.json"), (Join-Path $home_ "compile-commands.json"), (Join-Path $home_ "history.json")
    Put "custom.json" '{}'
    Put "init.js" 'nem.addHook("find-file-hook", "init", function (b) { nem.insert("[hook " + b + "]"); }); nem.setFace("comment", {fg: 8, italic: true}); nem.setFace("my-face", {fg: "@accent", underline: true});'
    $o = Run-Nem ("sleep 2500`ndump start`n" +
        (Eval-Step "nem.setOption('tab-width', 8); nem.setOption('font-size', 15); nem.setOption('indent-tabs-mode', true); nem.setOption('fill-column', 33, true); 'ok'" "set") +
        "key C-x`nkey C-f`ntype hooked.txt`nkey RET`ndump hooked`n" +
        "key M-x`ntype save-options`nkey RET`ndump saved`n" +
        "key C-x`nkey (`nkey a`nkey C-x`nkey )`n" +
        "key M-x`ntype name-last-kbd-macro`nkey RET`ntype typed-a`nkey RET`ndump named`n")
    Check "no report when nothing is wrong" ((Echo-Of (Section $o "start")) -eq "") (Echo-Of (Section $o "start"))
    Check "init.js find-file-hook edits the opened buffer" ((Section $o "hooked").Contains("[hook hooked.txt]")) (Section $o "hooked")
    $custom = Get-State "custom.json"
    $c = $custom | ConvertFrom-Json -AsHashtable
    $keys = @($c.Keys | Sort-Object) -join ","
    Check "only non-default globals and changed faces" ($keys -eq "@faces,font-size,indent-tabs-mode") $custom
    $faces = @($c["@faces"].Keys | Sort-Object) -join ","
    Check "faces that differ from builtin" ($faces -eq "my-face") $custom
    $macros = Get-State "macros.json"
    $mj = if ($macros) { $macros | ConvertFrom-Json -AsHashtable } else { @{} }
    Check "macros.json form" ($mj.ContainsKey("typed-a") -and $mj["typed-a"][0]["name"] -eq "self-insert-command" -and $mj["typed-a"][0]["args"]["text"] -eq "a") ([string]$macros)

    # ---- 3) 2 回目の起動で名前のマクロと保存した設定が戻る。savehist-mode nil は履歴を書かない
    Put "init.js" 'nem.setOption("savehist-mode", false);'
    Remove-Item -LiteralPath (Join-Path $home_ "history.json") -ErrorAction SilentlyContinue
    $o = Run-Nem ("sleep 2500`n" + (Eval-Step "nem.getOption('font-size') + '/' + nem.commands().filter(function (c) { return c.name === 'typed-a'; }).length" "back") +
        "key M-x`ntype typed-a`nkey RET`ndump ran`n")
    Check "custom and macros come back" ((Echo-Of (Section $o "back")) -eq "15/1") (Echo-Of (Section $o "back"))
    Check "savehist-mode nil writes no history" ($null -eq (Get-State "history.json")) ([string](Get-State "history.json"))

    # ---- 4) 履歴は 1 つの名前に 100 件・clear-minibuffer-history でファイルが消える。壊れた custom.json
    Remove-Item -LiteralPath (Join-Path $home_ "init.js")
    $many = (1..120 | ForEach-Object { '"c' + $_ + '"' }) -join ","
    Put "history.json" ('{"command": [' + $many + ']}')
    Put "custom.json" '[1, 2]'
    $o = Run-Nem ("sleep 2500`ndump start`nkey M-x`ntype forward-char`nkey RET`ndump one`n")
    $h = (Get-State "history.json") | ConvertFrom-Json -AsHashtable
    Check "history cap 100" ($h["command"].Count -eq 100 -and $h["command"][99] -eq "forward-char" -and $h["command"][0] -eq "c22") (($h["command"] | Select-Object -First 3) -join ",")
    $o = Run-Nem ("sleep 2500`nkey M-x`ntype clear-minibuffer-history`nkey RET`nkey RET`ndump cleared`n")
    Check "clear-minibuffer-history removes the file" ($null -eq (Get-State "history.json")) ([string](Get-State "history.json"))

    # ---- 5) 撮影の起動（NEM_SNAPSHOT）は ~/.nem を読みも書きもしない（§1.1）
    Put "custom.json" '{"font-size": 22}'
    Put "init.js" 'nem.setOption("fill-column", 11);'
    [Environment]::SetEnvironmentVariable("NEM_SNAPSHOT", (Join-Path $tmp "snap.bmp"))
    try {
        $o = Run-Nem ("sleep 2500`n" + (Eval-Step "nem.getOption('font-size') + '/' + nem.getOption('fill-column')" "snap") +
            "key M-x`ntype save-options`nkey RET`ndump saved`n")
    } finally { [Environment]::SetEnvironmentVariable("NEM_SNAPSHOT", $null) }
    Check "snapshot launch skips custom.json (init.js only with NEM_HOME)" ((Echo-Of (Section $o "snap")) -eq "13/11") (Echo-Of (Section $o "snap"))
    Check "snapshot launch writes nothing" ((Get-State "custom.json") -eq '{"font-size": 22}' -and $null -eq (Get-State "history.json")) ([string](Get-State "custom.json"))

    # ---- 6) JS の誤りが 2 つ（同梱は正しいので init.js と、保存に失敗する時の文言は commands の章）
    Put "custom.json" '{"font-size": "big"}'
    Put "init.js" 'var x = 1;
nem.nope();'
    $o = Run-Nem "sleep 2500`ndump start`n"
    $echo = Echo-Of (Section $o "start")
    Check "two kinds joined with fullwidth slash" ($echo.StartsWith("custom.json: 型の合わない値を飛ばしました: font-size／JS の読み込みで誤り: init.js: TypeError: ")) $echo

    # ---- 7) 顔の値の読み方（§1.6）・置き場が無ければ作る（§1.1）・書けない時の文言（§1.2）
    Remove-Item -LiteralPath $home_ -Recurse -Force
    $o = Run-Nem ("sleep 2500`nkey M-x`ntype save-options`nkey RET`ndump saved`n")
    $sids = @((Get-Acl -LiteralPath $home_).Access | ForEach-Object { $_.IdentityReference.Translate([System.Security.Principal.SecurityIdentifier]).Value } | Sort-Object -Unique)
    $allowed = @([System.Security.Principal.WindowsIdentity]::GetCurrent().User.Value, "S-1-5-18", "S-1-5-32-544")
    Check "created state directory is private to the user (0700)" ($sids.Count -gt 0 -and @($sids | Where-Object { $allowed -notcontains $_ }).Count -eq 0) ($sids -join ",")
    Check "save creates the state directory" ($null -ne (Get-State "custom.json") -and (Get-State "custom.json") -eq "{}") ([string](Get-State "custom.json"))
    Put "custom.json" '{"@faces": {"keyword": {"fg": "4", "bg": "@code-bg"}, "string": {"fg": "#ABCDEF"}, "comment": {"fg": "red"}}}'
    $o = Run-Nem ("sleep 2500`ndump start`nkey M-x`ntype save-options`nkey RET`ndump saved`n")
    Check "numeric string and @name faces are read" ((Echo-Of (Section $o "start")) -eq "custom.json: 型の合わない値を飛ばしました: @faces.comment") (Echo-Of (Section $o "start"))
    $c = (Get-State "custom.json") | ConvertFrom-Json -AsHashtable
    Check "faces written in the file form" ($c["@faces"]["keyword"]["fg"] -eq 4 -and $c["@faces"]["keyword"]["bg"] -eq "@code-bg" -and $c["@faces"]["string"]["fg"] -ceq "#abcdef" -and -not $c["@faces"].ContainsKey("comment")) (Get-State "custom.json")
    Remove-Item -LiteralPath (Join-Path $home_ "history.json") -ErrorAction SilentlyContinue
    Put "macros.json" '{}'
    Set-ItemProperty -LiteralPath (Join-Path $home_ "macros.json") -Name IsReadOnly -Value $true
    $o = Run-Nem ("sleep 2500`nkey C-x`nkey (`nkey a`nkey C-x`nkey )`nkey M-x`ntype name-last-kbd-macro`nkey RET`ntype ro-macro`nkey RET`ndump ro`n")
    Set-ItemProperty -LiteralPath (Join-Path $home_ "macros.json") -Name IsReadOnly -Value $false
    Check "write failure is echoed with the file name" ((Section $o "ro").Contains("macros.json に書けません: ")) (Echo-Of (Section $o "ro"))

    # ---- 8) 表示側があるときのプレビューの誤りと、AI の組の指示の誤り（js-api §2.2・§3.4・§3.9。LLM には送らない）
    Remove-Item -LiteralPath (Join-Path $home_ "custom.json"), (Join-Path $home_ "macros.json") -ErrorAction SilentlyContinue
    Put "init.js" @'
nem.defineMajorMode({name: "pv-num-mode", preview: function () { return 3; }});
nem.defineMajorMode({name: "pv-throw-mode", preview: function () { throw new Error("pvx"); }});
nem.defineMajorMode({name: "pv-ok-mode", preview: function (text, directory) { globalThis.pvArgs = text + "|" + (directory.length > 0); return "<p>" + text + "</p>"; }});
nem.defineMajorMode({name: "pv-kid-mode", parent: "pv-ok-mode"});
nem.defineAIPreset({name: "zz-num", tools: ["pwd"], system: function (c) { globalThis.aiCtx = Object.keys(c).sort().join() + "|" + c.buffer + "|" + (c.cwd.length > 0); return 3; }});
nem.defineAIPreset({name: "aa-throw", tools: ["pwd"], system: function () { throw new Error("sys"); }});
'@
    $savedOllama = [Environment]::GetEnvironmentVariable("OLLAMA_HOST")
    [Environment]::SetEnvironmentVariable("OLLAMA_HOST", "http://127.0.0.1:1")   # 万一送っても、どこにも届かない
    try {
        $o = Run-Nem ("preview-windows`nsleep 2500`n" +
            "key M-x`ntype pv-num-mode`nkey RET`nkey M-x`ntype preview-buffer`nkey RET`ndump num`n" +
            "key M-x`ntype pv-throw-mode`nkey RET`nkey M-x`ntype preview-buffer`nkey RET`ndump throw`n" +
            "type abc`nkey M-x`ntype pv-ok-mode`nkey RET`nkey M-x`ntype preview-buffer`nkey RET`n" + (Eval-Step "pvArgs" "ok") +
            "key M-x`ntype pv-kid-mode`nkey RET`nkey M-x`ntype preview-buffer`nkey RET`ndump kid`n" +
            (Eval-Step "nem.setOption('ai-preset', 'zz-num'); try { nem.call('ai', {task: 't', provider: 'ollama'}); 'started' } catch (e) { String(e) }" "ai1") +
            (Eval-Step "aiCtx" "ctx") +
            (Eval-Step "nem.setOption('ai-preset', 'aa-throw'); try { nem.call('ai', {task: 't', provider: 'ollama'}); 'started' } catch (e) { String(e) }" "ai2") +
            (Eval-Step "nem.setOption('ai-preset', 'nope'); try { nem.call('ai', {task: 't', provider: 'ollama'}); 'started' } catch (e) { String(e) }" "ai3"))
    } finally { [Environment]::SetEnvironmentVariable("OLLAMA_HOST", $savedOllama) }
    # 誤りはプレビューの頁に出す（nem.mac の Preview.swift render と同じ）。捕まらなかった例外はエコーにも出る
    Check "preview must return a string" ((Section $o "num").Contains("<pre>pv-num-mode: preview は文字列（HTML）を返す</pre>")) (Section $o "num")
    Check "preview error is shown" ((Section $o "throw").Contains("<pre>JS error: Error: pvx</pre>") -and (Echo-Of (Section $o "throw")) -eq "JS error: Error: pvx") (Section $o "throw")
    Check "preview gets text and directory" ((Echo-Of (Section $o "ok")) -eq "abc|true") (Echo-Of (Section $o "ok"))
    Check "preview is inherited from the parent mode" ((Section $o "kid").Contains("<p>abc</p>") -and (Echo-Of (Section $o "kid")) -notlike "*プレビューがありません*") (Section $o "kid")
    Check "ai system must return a string" ((Echo-Of (Section $o "ai1")) -eq "Error: zz-num: system は文字列を返す") (Echo-Of (Section $o "ai1"))
    Check "ai system gets cwd and buffer" ((Echo-Of (Section $o "ctx")) -eq "buffer,cwd|*scratch*|true") (Echo-Of (Section $o "ctx"))
    Check "ai system error is the command error" ((Echo-Of (Section $o "ai2")) -eq "Error: JS error: Error: sys") (Echo-Of (Section $o "ai2"))
    Check "unknown preset lists the names in order" ((Echo-Of (Section $o "ai3")) -eq "Error: AI の組がありません: nope（aa-throw・default・zz-num）") (Echo-Of (Section $o "ai3"))

    # ---- 9) 見た目の項目の反映・色付け（コードブロックの背景と別名）・markdown のプレビュー（options-modes §1.3・§3.5・js-api §7.4）
    Remove-Item -LiteralPath (Join-Path $home_ "init.js")
    [System.IO.File]::WriteAllText((Join-Path $tmp "hl.md"), "x`n``````javascript`nconst a = 1; // c`n```````n<!--`ny`n", $utf8)
    [System.IO.File]::WriteAllBytes((Join-Path $tmp "bad.bin"), [byte[]](0x81, 0x20, 0xFF, 0x0A))
    [Environment]::SetEnvironmentVariable("NEM_DRIVE_FULL_HTML", "1")
    $o = Run-Nem ("preview-windows`nsleep 2500`n" + (Eval-Step "nem.setOption('font-size', 18); nem.setOption('font-family', 'Consolas'); 'x'" "font") +
        "key C-x`nkey C-f`ntype hl.md`nkey RET`ndump md`n" +
        "key M-x`ntype preview-buffer`nkey RET`ndump preview`n" +
        "key C-x`nkey C-f`ntype bad.bin`nkey RET`ndump bad`n")
    Check "font options reach the screen" ((Section $o "font").Contains("font: Consolas 18pt")) ((Section $o "font").Split("`n")[1])
    $md = Section $o "md"
    Check "code fence has markup with the block background" ($md -match '\|\s```javascript.*\{.*0-13:markup\+code-block') $md
    Check "embedded language by alias keeps the background" ($md -match 'const a = 1; // c.*\{.*0-5:keyword\+code-block.*13-17:comment\+code-block') $md
    Check "block comment continues to following lines" ($md -match '\|\sy\s+\{.*0-1:comment') $md
    [Environment]::SetEnvironmentVariable("NEM_DRIVE_FULL_HTML", $null)
    $pv = Section $o "preview"
    Check "markdown preview CSS uses the Windows fonts of markdown.js" ($pv.Contains('"Segoe UI", "Yu Gothic UI", Meiryo') -and $pv.Contains('Consolas, "Cascadia Mono"') -and -not $pv.Contains("Hiragino")) ($pv.Substring(0, [Math]::Min(300, $pv.Length)))
    Check "markdown preview page highlights code with nem.highlight" ($pv.Contains('<code class="language-javascript"><span class="f-keyword">const</span>')) ($pv.Substring(0, [Math]::Min(600, $pv.Length)))
    Check "undecodable file is an error" ((Echo-Of (Section $o "bad")) -match '^Cannot read .*bad\.bin: 文字コードが読めません（utf-8・cp932 のどれでもない）$') (Echo-Of (Section $o "bad"))

    $o = Run-Nem ("sleep 2500`nkey C-x`nkey C-f`ntype hl.md`nkey RET`ndump md2`nkey M-x`ntype save-options`nkey RET`n" +
        "key M-x`ntype customize-group`nkey RET`ntype faces`nkey RET`n" +
        (Eval-Step "nem.bufferString().split('\n').filter(function (l) { return /^  [^ ]*[+:][^ ]*: /.test(l); }).length + ' internal faces'" "faces"))
    Check "layered code-block faces are not listed or saved" ((Echo-Of (Section $o "faces")) -eq "0 internal faces" -and -not (Get-State "custom.json").Contains("+")) ((Echo-Of (Section $o "faces")) + " " + (Get-State "custom.json"))
    Remove-Item -LiteralPath (Join-Path $home_ "custom.json") -ErrorAction SilentlyContinue

    # 利用者のモードの alignTables は markdown-mode と同じに表の桁を揃えて見せる（本文は変えない。js-api §3.4・display.md §6）
    Put "init.js" 'nem.defineMajorMode({name: "tbl-mode", extensions: ["tbl"], syntax: {alignTables: true}});'
    $table = "| a | bbbb |`n|---|---|`n| cccccc | d |`nz`n"
    foreach ($n in "t.tbl", "t.md", "t.txt") { [System.IO.File]::WriteAllText((Join-Path $tmp $n), $table, $utf8) }
    $o = Run-Nem ("sleep 2500`nkey C-x`nkey C-f`ntype t.tbl`nkey RET`nkey M->`ndump cells tbl`nkey C-x`nkey C-f`ntype t.md`nkey RET`nkey M->`ndump cells md`n" +
        "key C-x`nkey C-f`ntype t.txt`nkey RET`nkey M->`ndump cells txt`n" + (Eval-Step "nem.bufferString().length" "len"))
    function Cells-Of([string]$name) { return ((Section $o "cells $name") -split "`n" | Where-Object { $_ -notmatch '^(#####|=|---|font:|echo:)' } | ForEach-Object { $_ -replace '\{[^}]*\}\s*', '' }) -join "`n" }
    Check "alignTables of a user mode lays out like markdown-mode" ((Cells-Of "tbl") -eq (Cells-Of "md") -and (Cells-Of "tbl") -ne (Cells-Of "txt")) ((Section $o "cells tbl") + (Section $o "cells md") + (Section $o "cells txt"))
    Check "alignTables does not change the text" ((Echo-Of (Section $o "len")) -eq [string]$table.Length) (Echo-Of (Section $o "len"))
    Remove-Item -LiteralPath (Join-Path $home_ "init.js")


    # 色付けの顔は画面の写しに出る: customize の見本と状態の色・ブロックコメントは開きを消すと戻る（§1.7・§3.4）
    $o = Run-Nem ("sleep 2500`nkey M-x`ntype customize-option`nkey RET`ntype tab-width`nkey RET`ndump one`n" +
        "key M-x`ntype customize-group`nkey RET`ntype faces`nkey RET`n" + (Eval-Step "nem.gotoChar(nem.bufferString().indexOf('  keyword: ')); 'x'" "faces") +
        "key C-x`nkey C-f`ntype hl.md`nkey RET`ndump before`n" +
        (Eval-Step "nem.gotoChar(nem.lineStart(4)); nem.call('delete-region', {start: nem.lineStart(4), end: nem.lineStart(4) + 4}); 'x'" "after"))
    $one = Section $o "one"
    Check "customize colors name and state" (($one -match '\|\s+tab-width: 8 .*\[既定\].*\{[^}]*:function-name[^}]*:comment') -and ($one -match '■ editing\s+\{[^}]*:keyword')) $one
    Check "customize sample is drawn with its face" ((Section $o "faces") -match 'keyword: サンプル Sample 123  fg=5 .*\{ 0-11:function-name 11-26:keyword ') (((Section $o "faces") -split "`n" | Where-Object { $_ -like "*keyword: *" }) -join " ")
    Check "removing the comment opener restores the following lines" (((Section $o "before") -match '\|\sy\s+\{[^}]*0-1:comment') -and ((Section $o "after") -match '\|\sy\s*\r?\n')) ((Section $o "after"))

    # ---- 10) NEM_HOME が無ければ %USERPROFILE%\.nem（§1.1）。履歴の名前は nem.mac の綴り（§1.7）
    [Environment]::SetEnvironmentVariable("NEM_HOME", $null)
    try {
        $o = Run-Nem ("sleep 2500`nkey M-x`ntype goto-char`nkey RET`ntype 0`nkey RET`n" +
            "key M-x`ntype describe-option`nkey RET`ntype tab-width`nkey RET`n" +
            "key C-x`nkey b`ntype zz`nkey RET`nkey M-x`ntype save-options`nkey RET`ndump saved`n")
        $dot = Join-Path $tmp ".nem"
        $hpath = Join-Path $dot "history.json"
        $names = if (Test-Path -LiteralPath $hpath) { @(((Get-Content -Raw -Encoding UTF8 -LiteralPath $hpath) | ConvertFrom-Json -AsHashtable).Keys | Sort-Object) -join "," } else { "(なし)" }
        Check "state lives in USERPROFILE\.nem without NEM_HOME" ((Test-Path -LiteralPath (Join-Path $dot "custom.json")) -and (Test-Path -LiteralPath $hpath)) (Echo-Of (Section $o "saved"))
        Check "history names" ($names -eq "buffer,command,minibuffer,option") $names
    } finally { [Environment]::SetEnvironmentVariable("NEM_HOME", $home_) }

    # ---- 11) compile-commands.json を覚えて書く（§1.6）と端末のバッファの C-x C-q（options-modes §2.7）。
    # fake の行がある台本は子が全部偽になる（nem/FakeProcess.h。CreateProcess も ConPTY も起こさない）。本物のコマンドは走らない。
    # 偽が効かなかった時にも何も起きないように、渡すコマンドは存在しない名前にする
    $proj = Join-Path $tmp "cc-proj"
    New-Item -ItemType Directory -Force -Path $proj | Out-Null
    [System.IO.File]::WriteAllText((Join-Path $proj "Makefile"), "all:`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $proj "x.txt"), "x`n", $utf8)
    Put "compile-commands.json" '{"C:/other/dir": "kept"}'
    $o = Run-Nem ("fake 0 ok done`nfake 0 ok done`nsleep 2500`nkey C-x`nkey C-f`ntype cc-proj/x.txt`nkey RET`n" +
        (Eval-Step "nem.call('compile', {command: 'nem-no-such-program build'}); 'x'" "ran") +
        "sleep 500`nkey C-x`nkey b`ntype x.txt`nkey RET`nkey M-x`ntype compile`nkey RET`ndump asked`nkey C-g`n")
    $cc = (Get-State "compile-commands.json")
    $j = if ($cc) { $cc | ConvertFrom-Json -AsHashtable } else { @{} }
    Check "compile remembers the command for the project root and keeps other keys" (($j["C:/other/dir"] -eq "kept") -and (@($j.Keys | Where-Object { $_ -like "*cc-proj*" -and $j[$_] -eq "nem-no-such-program build" }).Count -eq 1)) ([string]$cc)
    Check "the remembered command is the next default" ((Section $o "asked").Contains("nem-no-such-program build")) (Section $o "asked")
    Check "only the fake child was asked to run" (([regex]::Matches($o, '(?m)^##### fake-run command=\[nem-no-such-program build\]')).Count -eq 1) (($o -split "`n" | Where-Object { $_ -like "##### fake*" }) -join " ")
    $o = Run-Nem ("fake 0 hold prompt`nsleep 2500`nkey M-x`ntype shell`nkey RET`nsleep 500`ndump term`nkey C-x`nkey C-q`ndump ro`n")
    Check "C-x C-q in a terminal buffer is refused" ((Echo-Of (Section $o "ro")) -eq "端末のバッファは C-c C-j / C-c C-k で切り替える") ((Section $o "ro"))

    # ---- 12) 同梱の組 default の指示とツール（js-api §7.1）。相手は 127.0.0.1 の聞くだけの口（どこにも送らない・返事もしない）
    Remove-Item -LiteralPath (Join-Path $home_ "init.js") -ErrorAction SilentlyContinue
    $listener = [System.Net.Sockets.TcpListener]::new([System.Net.IPAddress]::Loopback, 0)
    $listener.Start()
    $savedOllama = [Environment]::GetEnvironmentVariable("OLLAMA_HOST")
    [Environment]::SetEnvironmentVariable("OLLAMA_HOST", ("http://127.0.0.1:{0}" -f $listener.LocalEndpoint.Port))
    $body = ""
    # 受ける側は別のスレッドで 1 件だけ読み、500 を返して終わる
    $server = Start-ThreadJob -ArgumentList $listener -ScriptBlock {
        param($l)
        $wait = $l.AcceptTcpClientAsync()
        if (-not $wait.Wait(60000)) { return "" }
        $client = $wait.Result
        $client.ReceiveTimeout = 10000
        $stream = $client.GetStream()
        $mem = New-Object System.IO.MemoryStream
        $buf = New-Object byte[] 65536
        try {
            while (($n = $stream.Read($buf, 0, $buf.Length)) -gt 0) {
                $mem.Write($buf, 0, $n)
                $bytes = $mem.ToArray()
                $head = [System.Text.Encoding]::ASCII.GetString($bytes)
                $at = $head.IndexOf("`r`n`r`n")
                if ($at -ge 0 -and $head -match '(?i)content-length:\s*(\d+)' -and $bytes.Length -ge $at + 4 + [int]$Matches[1]) { break }
            }
            $reply = [System.Text.Encoding]::ASCII.GetBytes("HTTP/1.1 500 stop`r`nContent-Length: 0`r`nConnection: close`r`n`r`n")
            $stream.Write($reply, 0, $reply.Length)
        } catch { }
        $client.Close()
        return [System.Text.Encoding]::UTF8.GetString($mem.ToArray())
    }
    try {
        $o = Run-Nem ("sleep 2500`n" + (Eval-Step "nem.call('ai', {task: 'zz-task', provider: 'ollama'}); 'sent'" "sent") + "sleep 3000`n")
        $body = [string](Receive-Job -Job $server -Wait)
    } finally {
        [Environment]::SetEnvironmentVariable("OLLAMA_HOST", $savedOllama)
        $listener.Stop()
        Remove-Job -Job $server -Force -ErrorAction SilentlyContinue
    }
    $json = $null
    $at = $body.IndexOf("`r`n`r`n{")
    if ($at -ge 0) { try { $json = $body.Substring($at + 4) | ConvertFrom-Json -AsHashtable -Depth 30 } catch { } }
    $system = if ($json) { [string](@($json["messages"] | Where-Object { $_["role"] -eq "system" })[0]["content"]) } else { "" }
    Check "default preset system text is the Windows branch with the directory" ($system.Contains("text editor for Windows") -and $system.Contains("NOT Node.js") -and -not $system.Contains("macOS") -and $system.Contains("nem-state-")) ($system.Substring(0, [Math]::Min(300, $system.Length)) + " | " + $body.Substring(0, [Math]::Min(200, $body.Length)))
    $toolNames = if ($json -and $json["tools"]) { @($json["tools"] | ForEach-Object { $_["function"]["name"] }) } else { @() }
    Check "default preset sends its 24 tools" ($toolNames.Count -eq 24 -and ($toolNames -contains "create-file") -and ($toolNames -contains "current-message")) ($toolNames -join ",")

    # ---- 13) タイマーのコールバックの後は、打鍵が無くても画面が描き直る（js-api §3.8）。写しは打鍵なしで撮る
    Remove-Item -LiteralPath (Join-Path $home_ "init.js") -ErrorAction SilentlyContinue
    $o = Run-Nem ("sleep 2500`n" +
        (Eval-Step "nem.setTimeout(function () { nem.setBufferText(nem.bufferName(), 'redrawn-by-timer'); }, 800); 'armed'" "before") +
        "sleep 1800`ndump after`n")
    Check "the screen is redrawn after a timer callback without any key" (-not (Section $o "before").Contains("| redrawn-by-timer") -and (Section $o "after").Contains("| redrawn-by-timer")) ((Section $o "before") + (Section $o "after"))

    # ---- 14) 入力のキー列は kbd の書式（keys §1.1）: --drive の key 行・nem.keys とも "-1" は "-" "1" の 2 打（C-u -1 C-f ＝ 前置引数 -1）。複数字の語は 1 字ずつ。修飾つきで 1 キーでない語は誤り
    $o = Run-Nem ("sleep 2500`ntype 0123456789abcdefghij`n" +
        "key C-u -1 C-f`n" + (Eval-Step "String(nem.call('point'))" "p-minus1") +
        "key C-u 10 C-b`n" + (Eval-Step "String(nem.call('point'))" "p-ten") +
        (Eval-Step "nem.keys('C-u -1 C-f'); String(nem.call('point'))" "p-nemkeys") +
        "key abc`n" + (Eval-Step "String(nem.call('point')) + ',' + nem.call('buffer-string').length" "p-abc") +
        "key C-xy`nkey C-u -1 C-xy f`n" + (Eval-Step "String(nem.call('point'))" "p-error") +
        (Eval-Step "try { nem.keys('C-xy'); 'no-error' } catch (e) { 'threw' }" "p-nemkeys-error"))
    Check "drive 'key C-u -1 C-f' is C-u - 1 C-f (prefix -1: one char back)" ((Echo-Of (Section $o "p-minus1")) -eq "19") (Echo-Of (Section $o "p-minus1"))
    Check "drive 'key C-u 10 C-b' is C-u 1 0 C-b (ten chars back)" ((Echo-Of (Section $o "p-ten")) -eq "9") (Echo-Of (Section $o "p-ten"))
    Check "nem.keys('C-u -1 C-f') is C-u - 1 C-f" ((Echo-Of (Section $o "p-nemkeys")) -eq "8") (Echo-Of (Section $o "p-nemkeys"))
    Check "drive 'key abc' types a, b, c (3 self-inserts)" ((Echo-Of (Section $o "p-abc")) -eq "11,23") (Echo-Of (Section $o "p-abc"))
    Check "a modifier word that is not one key (C-xy) is an error and types nothing" ($o.Contains("##### key-error") -and $o.Contains("C-xy") -and (Echo-Of (Section $o "p-error")) -eq "11") ((Echo-Of (Section $o "p-error")) + $o)
    Check "nem.keys('C-xy') throws" ((Echo-Of (Section $o "p-nemkeys-error")) -match "threw") (Echo-Of (Section $o "p-nemkeys-error"))
} finally {
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    [Environment]::SetEnvironmentVariable("NEM_SNAPSHOT", $savedSnapshot)
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host ("--- state: {0} / {1} 合格" -f ($script:checked - $script:failed), $script:checked)
if ($script:failed) { exit 1 }
exit 0
