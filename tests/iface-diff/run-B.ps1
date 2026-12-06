# scripts\iface-diff.ps1 の ai・terminal 種類の変異試験: 実装・仕様・宣言を 1 つずつ壊して、差・古い宣言を必ずエラーにすることを確かめる。
# 一時フォルダへ要るファイルだけを写して -Root で向ける（実物の docs・利用者の設定には触れない。nem は起こさない＝-Static）。
#   powershell -File tests\iface-diff\run-B.ps1
$ErrorActionPreference = "Continue"
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$script = Join-Path $repo "scripts\iface-diff.ps1"
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ifacediff-B-" + $PID)
$script:fail = 0; $script:n = 0
$u8 = New-Object System.Text.UTF8Encoding($false)
function Ok([bool]$cond, [string]$name) { $script:n++; if ($cond) { Write-Host "PASS $name" } else { $script:fail++; Write-Host "FAIL $name"; if ($script:out) { ($script:out -split "`n" | Where-Object { $_ -match "ERROR|FAIL" } | Select-Object -First 3) | ForEach-Object { Write-Host "     $_" } } } }
function Run([string]$root, [string[]]$fam) {
    $o = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $script -Root $root -Static -Today 2026-12-03 -Family ($fam -join ",") 2>&1 | Out-String
    $script:out = $o; return $LASTEXITCODE
}
function Fresh([string]$name) {
    $r = Join-Path $tmp $name
    $files = @("docs\spec\ai.md", "docs\spec\generate.md", "docs\spec\terminal.md", "docs\osdepend\terminal.md", "scripts\iface\_delegation-rules.ps1", "src\features\ai\LLM.cpp", "src\features\ai\AiCommands.cpp", "src\features\ai\Http.h",
        "src\features\terminal\TerminalEmulator.cpp", "src\features\terminal\TerminalEmulator.h", "src\features\terminal\ConPtyProcess.cpp", "src\features\terminal\Terminal.cpp",
        "src\shell\ShellKeys.cpp", "src\boundary\ShellRules.cpp", "src\nem-agent\main.cpp")
    foreach ($f in $files) {
        $dst = Join-Path $r $f
        New-Item -ItemType Directory -Force -Path (Split-Path $dst -Parent) | Out-Null
        Copy-Item -LiteralPath (Join-Path $repo $f) -Destination $dst
    }
    # 文言の確かめは実装の全体（src・include・js）を読むので、ソースの木ごと写す
    foreach ($d in "src", "include", "js") { if (Test-Path -LiteralPath (Join-Path $repo $d)) { Copy-Item -LiteralPath (Join-Path $repo $d) -Destination (Join-Path $r $d) -Recurse -Force } }
    # 同梱の ai-presets.js（実機の置き場のどれか）
    foreach ($c in @("out\nem\nem-resources\scripts\ai-presets.js", "resources\scripts\ai-presets.js", "external\nem.mac\Resources\scripts\ai-presets.js")) {
        $src = Join-Path $repo $c
        if (Test-Path -LiteralPath $src) { $dst = Join-Path $r "resources\scripts\ai-presets.js"; New-Item -ItemType Directory -Force -Path (Split-Path $dst -Parent) | Out-Null; Copy-Item -LiteralPath $src -Destination $dst; break }
    }
    New-Item -ItemType Directory -Force -Path (Join-Path $r "docs\spec-audit") | Out-Null
    return $r
}
function Edit([string]$root, [string]$rel, [string]$old, [string]$new) {
    $path = Join-Path $root $rel
    $t = [System.IO.File]::ReadAllText($path, $u8)
    if (-not $t.Contains($old)) { throw "変異の対象が無い: $rel : $old" }
    [System.IO.File]::WriteAllText($path, $t.Replace($old, $new), $u8)
}
# 文言は実装のどこかにあればよい（ソースの全体を見る）ので、変異は木の全体の同じ文字列に当てる
function EditAll([string]$root, [string]$old, [string]$new) {
    $n = 0
    foreach ($f in @(Get-ChildItem -LiteralPath (Join-Path $root "src") -Recurse -File)) {
        $t = [System.IO.File]::ReadAllText($f.FullName, $u8)
        if ($t.Contains($old)) { [System.IO.File]::WriteAllText($f.FullName, $t.Replace($old, $new), $u8); $n++ }
    }
    if ($n -eq 0) { throw "変異の対象が無い: $old" }
}
try {
    $fam = @("ai", "terminal")
    # 0. 実物と同じ状態は合格（宣言 1 件つき）
    $r = Fresh "base"
    Ok ((Run $r $fam) -eq 0) "実物の写しは合格（exit 0）"
    # 1. terminal: 制御列の分岐を消す・足す
    $r = Fresh "t-csi"; Edit $r "src\features\terminal\TerminalEmulator.cpp" "    case 'K': eraseLine(p0(0)); break;" ""
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "win:terminal.attr.csi:K.handled") "CSI の分岐が無い（EL）を検出する"
    $r = Fresh "t-dec"; Edit $r "src\features\terminal\TerminalEmulator.cpp" "        case 2004: modes_.bracketedPaste = on; break;" "        case 2004: modes_.bracketedPaste = on; break;`n        case 1004: break;"
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "win:terminal.extra.decset:1004") "仕様が未対応と書いた DEC モードを足すと検出する"
    $r = Fresh "t-sgr"; Edit $r "src\features\terminal\TerminalEmulator.cpp" "else if (v == 9) cur_.attrs |= TermStrike;" ""
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "win:terminal.attr.sgr:9.handled") "SGR の分岐が無い（打ち消し線）を検出する"
    $r = Fresh "t-osc"; Edit $r "src\features\terminal\TerminalEmulator.cpp" "    } else if (n == 7) {" "    } else if (n == 8) {"
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "win:terminal.attr.osc:7.handled") "OSC の番号の違い（7 が無い）を検出する"
    # 2. terminal: 仕様の側を変える（表に行を足す）
    $r = Fresh "t-spec"; Edit $r "docs\spec\terminal.md" "| 0x0D | CR | 桁 0 へ |" "| 0x0D | CR | 桁 0 へ |`n| 0x0E | SO | 文字集合を切り替える |"
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "win:terminal.attr.c0:0x0E.handled") "仕様の表に足した行（C0）を検出する"
    $r = Fresh "t-unex"; Edit $r "docs\spec\terminal.md" "## 13. 未実装・保留の一覧" "## 12.5 新しい表`n`n| 名前 | 値 |`n|---|---|`n| a | b |`n`n## 13. 未実装・保留の一覧"
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "未抽出（仕様・terminal）") "抽出器が読まない新しい表は未抽出エラー"
    # 3. terminal: 環境変数・定数・色・物理キー・文言
    $r = Fresh "t-env"; Edit $r "src\features\terminal\ConPtyProcess.cpp" 'set(L"TERM", L"xterm-256color");' 'set(L"TERM", L"xterm");'
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "win:terminal.attr.env:TERM.value") "環境変数の値の違いを検出する"
    $r = Fresh "t-const"; Edit $r "src\features\terminal\TerminalEmulator.h" "kMaxScrollback = 5000" "kMaxScrollback = 4000"
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "win:terminal.attr.const:scrollback.value") "履歴の上限の違いを検出する"
    $r = Fresh "t-color"; Edit $r "src\boundary\ShellRules.cpp" "0xCC3030" "0xFF3030"
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "win:terminal.attr.color16:1.rgb") "16 色の値の違いを検出する"
    $r = Fresh "t-phys"; Edit $r "src\shell\ShellKeys.cpp" '    case VK_F3: return L"<f3>";' ""
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "win:terminal.missing.physkey:<f3>") "物理キーの表記の欠けを検出する"
    $r = Fresh "t-msg"; EditAll $r "プロセスが終了しました" "終了しました"
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "win:terminal.attr.msg:") "文言の違いを検出する"
    # 4. terminal: 宣言（シグナルの行・仕様の委任の表）を消す・古くする・根拠を変える
    $r = Fresh "t-decl-del"
    $t = [System.IO.File]::ReadAllText((Join-Path $r "docs\osdepend\terminal.md"), $u8)
    [System.IO.File]::WriteAllText((Join-Path $r "docs\osdepend\terminal.md"), ($t -replace '(?m)^\| `win:terminal.attr.msg:\[Process killed by signal <番号>\]\.inImpl`.*$', ''), $u8)
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "宣言なし＝バグ）: win:terminal.attr.msg:\[Process killed by signal") "宣言を消すと差がエラーになる"
    $r = Fresh "t-decl-old"
    $t = [System.IO.File]::ReadAllText((Join-Path $r "docs\osdepend\terminal.md"), $u8)
    [System.IO.File]::WriteAllText((Join-Path $r "docs\osdepend\terminal.md"), ($t -replace '<!-- iface-diff-spec-delegated:end -->', ('| `win:terminal.attr.csi:K.handled` | EL | terminal.md §2.7「シグナルの仕組みが無い OS では、この行は出ない」 |' + "`n" + '<!-- iface-diff-spec-delegated:end -->')), $u8)
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "対応表に無い委任の宣言") "対応表に無い宣言を検出する"
    $r = Fresh "t-decl-basis"
    $t = [System.IO.File]::ReadAllText((Join-Path $r "docs\osdepend\terminal.md"), $u8)
    [System.IO.File]::WriteAllText((Join-Path $r "docs\osdepend\terminal.md"), $t.Replace('terminal.md §2.7「シグナルの仕組みが無い OS では、この行は出ない」', 'terminal.md §2.7「子が番号つきのシグナルで終わらされたとき」'), $u8)
    Ok ((Run $r @("terminal")) -eq 1 -and $out -match "仕様の委任の根拠が検証できない") "シグナルの委任の根拠を、範囲を言わない文に変えると失敗にする"
    # 5. ai: 実装の環境変数・組のツール・文言・設定のキー・定数
    $r = Fresh "a-env"; Edit $r "src\features\ai\LLM.cpp" 'L"XAI_API_KEY"' 'L"GROK_API_KEY"'
    Ok ((Run $r @("ai")) -eq 1 -and $out -match "win:ai.attr.env:grok.names") "鍵の環境変数名の違いを検出する"
    $r = Fresh "a-tools"; Edit $r "resources\scripts\ai-presets.js" '"buffer-lines", "search-lines", "grep",' '"buffer-lines", "search-lines",'
    Ok ((Run $r @("ai")) -eq 1 -and $out -match "win:ai.missing.preset-tool:default/grep") "組 default のツールの欠けを検出する"
    $r = Fresh "a-fallback"; Edit $r "src\features\ai\AiCommands.cpp" 'L"load-file",    L"call-command"};' 'L"load-file"};'
    Ok ((Run $r @("ai")) -eq 1 -and $out -match "win:ai.missing.preset-tool:fallback/call-command") "JS が無いときの組のツールの欠けを検出する"
    $r = Fresh "a-msg"; EditAll $r 'AI が走っています（M-x ai-stop で止める）' 'AI は走っています'
    Ok ((Run $r @("ai")) -eq 1 -and $out -match "win:ai.attr.msg:AI が走っています") "文言の違いを検出する"
    $r = Fresh "a-timeout"; Edit $r "src\features\ai\Http.h" "timeoutSeconds = 600" "timeoutSeconds = 60"
    Ok ((Run $r @("ai")) -eq 1 -and $out -match "win:ai.attr.const:request-timeout-sec.value") "要求の待ち時間の違いを検出する"
    $r = Fresh "a-support"; Edit $r "src\features\ai\LLM.cpp" "p == Provider::OpenAI || p == Provider::Grok;" "p == Provider::OpenAI;"
    Ok ((Run $r @("ai")) -eq 1 -and $out -match "win:ai.attr.provider:grok.aiSupport") "M-x ai の対応の提供元の違いを検出する"
    $r = Fresh "a-spec"; Edit $r "docs\spec\ai.md" '| gemini | `GEMINI_API_KEY`, `GOOGLE_API_KEY` |' '| gemini | `GEMINI_API_KEY` |'
    Ok ((Run $r @("ai")) -eq 1 -and $out -match "win:ai.attr.env:gemini.names") "仕様の表の変更（鍵の環境変数）を検出する"
    $r = Fresh "a-unex"; Edit $r "docs\spec\ai.md" "## 4. コマンド" "## 3.9 新しい表`n`n| 名前 | 値 |`n|---|---|`n| a | b |`n`n## 4. コマンド"
    Ok ((Run $r @("ai")) -eq 1 -and $out -match "未抽出（仕様・ai）") "抽出器が読まない新しい表は未抽出エラー"
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host ("[iface-diff B 変異試験] {0} 件中 {1} 件失敗" -f $script:n, $script:fail)
exit $(if ($script:fail -eq 0) { 0 } else { 1 })
