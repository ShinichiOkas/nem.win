# ~/.nem の状態の確かめ（files-state §1・options-modes §1.6）: 隔離した NEM_HOME に種を置いて nem-next --drive（窓なし）で起こし、
# 起動の知らせ・読み込み・書き出したファイルの中身を比べる。利用者の ~/.nem には触れない（NEM_HOME・USERPROFILE・LOCALAPPDATA は一時）。
# 外のコマンドを走らせる操作は入れない。
#   powershell -File next\state-test.ps1 [-Exe next\build\nem-next.exe] [-ShowOutput]
param([string]$Exe = "", [switch]$ShowOutput)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root "build\nem-next.exe" }
$Exe = (Resolve-Path $Exe).Path
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-next-state-" + $PID)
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
. (Join-Path $root "lock.ps1")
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
} finally {
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    [Environment]::SetEnvironmentVariable("NEM_SNAPSHOT", $savedSnapshot)
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host ("--- state: {0} / {1} 合格" -f ($script:checked - $script:failed), $script:checked)
if ($script:failed) { exit 1 }
exit 0
