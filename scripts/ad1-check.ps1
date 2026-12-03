# AD-1・AD-2 の適合の検査（再発防止。docs\spec\ad1-commands.md §3）。製品の動作は変えない。
#   pwsh -File scripts\ad1-check.ps1 [-Exe build\nem.exe] [-Root <木の根>] [-Update [-Reason "理由"]]
# 静的な検出（src と include の全部。コメントを落とし、ファイル全体を 1 つの文字列として見る。2 行にまたがる式も数える）:
#   R1 keylit    キー名・1 字のリテラルを直接比べる／キー名の表・定数を持つ
#                  - キー列（空白を含む "C-x C-z"）・キー名（RET・DEL・SPC・TAB・ESC・LFD・<f1>・S-<insert>）のリテラルと ==・!=・compare・find・rfind・starts_with・ends_with・contains・count・wcscmp 系で比べる
#                  - 接頭辞（"C-"・"M-"・"S-"）の検査
#                  - キー名らしい変数（k・key・rawKey・keyName・seq・k[0] ほか）と 1 字のリテラルを比べる（変数名に依らず、キーを扱うファイルでは 1 字の比較・case 'x' も数える）
#                  - キー名の表（std::map・set・static const の初期化子）・キー名の定数
#   R2 onkey     キーを受ける入口を実装する（KeyReader の派生・onKey・onText・CellSource の key・text）
#                  - 対象外: 1 打を値として読む入力待ち（read-char・read-key-sequence。共通仕様 §2.1・段 3）。基底は KeyValueReader（KeyReader の派生ではない別の名前。入口は take）。
#                    キーの意味を決めない読み取りだけを置く。キー名の比較・キー名の表は R1 が、キーを扱うファイルとして（KeyValueReader も語に含める）同じに数える
#   R3 handlekey コマンドや内側の処理が handleKey を呼ぶ（許す呼び元 Core.cpp・NemApi.cpp・Conformance.cpp・Drive.cpp は、リテラルを渡す呼び出しだけ数える）
#      と handleEvent（位置つきの事象。許す呼び元は Core.cpp・Conformance.cpp・Drive.cpp だけ）
#   R5 shelledit 窓・OS の層（src\shell・src\app・src\jshost・src\boundary）がバッファのポイント・マーク・本文などを直に変える
#   R6 eventedit 窓・OS の事象を受ける中核の入口（View.cpp・Core.cpp・OpenRequest.cpp・Startup.cpp）が、コマンドを経ずに窓の選択・スクロール・フレームの閉じる・ファイルを開く・ポイント・マークを直に行う（接頭辞なしの呼び出しも数える）
#   R7 keytable  コアのソースに、キー名とコマンド名の組の表（{L"C-x C-s", L"save-buffer"}・bind(L"C-c C-c", L"cmd")）を置く（AD-5: キーの割り当ては JS の宣言。保留 D の解除）
# 登録簿の検査（-Exe を渡したとき）:
#   R4 registry  登録簿の全コマンドが remote・rec・int・引数（名前・型・doc）・戻り値の型と説明・doc を持つ。keymaps が指すコマンドが全部あり、doc があり、実装済みか「未実装」と答える
# キーの翻訳層（キー名を扱うのが仕事）は R1 の対象外（$exemptR1）。検査用の打鍵の実行器は R1 と、非リテラルの handleKey だけ免除（ほかは数える）。
# 基線 scripts\ad1-baseline.txt（TAB 区切り）: ファイル / 行（目安） / 規則 / 行の内容の要約 / 理由
#   照合は「ファイル・規則・行の内容の要約」（行がずれても追える。同じ内容の行は数で数える）。
#   基線に無い違反 → 失敗。基線にあるのに無くなった行（直した）→ 失敗（基線を減らす: -Update）。理由が空・「未記入」→ 失敗。
#   理由が「恒久」で始まる行 → 失敗（恒久の例外という種類は無い。根拠が「過去にそう整理された」だけの例外は置かない。直すか、根拠が書けるなら共通仕様 §2.1 の対象外の表に置く。2026-12-03）。
#   -Update は今の違反から基線を作り直す。新しい違反の行は -Reason の理由を付ける（理由が無ければ拒否して何も書かない）。
# 走査する物: src・include の**全テキストファイル**（NUL を含まない物。.cpp・.h だけでなく .inc・.def・.tbl・.rc ほかの新しい種類も。バイナリの拡張子だけ除く）。
# 検出の限界（静的に見えない物。見落としが見つかったら規則と変異試験を足す）:
#   - キー名・コマンド名を実行時に組み立てる（連結・書式化・外のファイルから読む）比較や表
#   - 別のファイルの定数・マクロ経由で、定義側が上の形に当たらない物
#   - R2 の別名は「using X = KeyReader」「typedef … KeyReader X」の形だけ。テンプレートの引数・継承の連鎖の先は見ない
#   - R5 の insert・erase・replace は std の容器と紛れるので、Editor・Buffer らしい受け手（ed・editor・b・buf・buffer・cur）に限る
#   - 文字列の中の JSON・独自書式の表（"{\"C-x\": \"cmd\"}" のような）。raw 文字列の 1 行ずつの表は見る
#   - R3 の `.*`・`->*`（メンバ関数ポインタの呼び出し）は字面だけで見る（乗算の `a.*b` は書かれない前提）
#   - 受け手・初期化の形: `Editor& e`・別名の変数・`ed.buffer()` の戻り値・`kq(L"C-g")`・`isKey(k, L"C-x")` のような関数の包みは見ない（GitHub issue にまとめた）
#   - 偽陽性: R7 は 色の表・`join(L"/", L"abc")`・文字列リテラルの中の語に当たりうる（基線に理由つきで置く）
#   - NUL を含むファイル（UTF-16 のソースなど）は読まない。除外したファイル名は出力に出す
#   - JS・資源のスクリプトは走査しない（割り当ての宣言は JS が持つ）
param(
    [string]$Exe = "",
    [string]$Root = "",
    [switch]$Update,
    [string]$Reason = "",
    [switch]$Strict   # 互換のために受け付ける（今は常に厳格）
)
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$repo = if ($Root) { (Resolve-Path -LiteralPath $Root).Path } else { Split-Path $PSScriptRoot -Parent }
$baselineFile = Join-Path $repo "scripts\ad1-baseline.txt"
$utf8 = New-Object System.Text.UTF8Encoding($false)

# ---- 対象外
# キーの翻訳層: キー名の比較が仕事（R1 だけ免除）
$exemptR1 = @(
    "src/core/Keymap.cpp", "src/core/KeyName.cpp", "include/nem/core/Keymap.h", "include/nem/core/KeyName.h",
    "src/shell/ShellKeys.cpp", "src/features/terminal/TerminalKeys.cpp",
    "src/app/Conformance.cpp", "src/app/Drive.cpp"   # 検査用の打鍵の実行器（台本の語を比べる）
)
# R2 の名前つきの免除（ファイル → 関数名）。OS のキー事象をキー名へ翻訳する層の入口（共通仕様 §2.1「OS のキー事象からキー名への翻訳」）。キー名を決めて中核へ流すだけで操作は行わない
$exemptR2Names = @{ "src/shell/Shell.cpp" = @("onKeyDown") }
# handleKey を非リテラルで呼んでよい呼び元（窓の事象・JS の keys・検査用の実行器）
$handleKeyCallers = @("src/core/Core.cpp", "src/core/NemApi.cpp", "src/app/Conformance.cpp", "src/app/Drive.cpp")
# handleEvent（位置つきの事象。ad1-commands §8.1）を呼んでよい呼び元（窓の事象を中核へ渡す層・検査用の実行器）。ほかの呼び出しは数える
$handleEventCallers = @("src/core/Core.cpp", "src/app/Conformance.cpp", "src/app/Drive.cpp")
# 走査する物: src・include の全ファイルのうちテキスト（NUL を含まない）。バイナリの拡張子だけ除く（.inc・.def・.tbl・.rc ほかの新しい種類も走査する）
$binaryExt = @(".png", ".ico", ".bmp", ".jpg", ".jpeg", ".gif", ".cur", ".dll", ".exe", ".lib", ".obj", ".res", ".bin", ".pdb", ".ttf", ".otf", ".woff", ".woff2", ".zip", ".gz", ".7z")

# ---- 正規表現の部品
$atomMod = '(?:[CMSsHA]-)+(?:<[A-Za-z0-9\-]+>|RET|DEL|SPC|TAB|ESC|LFD|[^\s"\\])'
$atomBare = '<[A-Za-z0-9\-]+>|RET|DEL|SPC|TAB|ESC|LFD'
$atom = '(?:' + $atomMod + '|' + $atomBare + ')'
$keySeq = $atom + '(?: ' + $atom + ')*'
$strp = '(?<!\w)(?:L|u8|u|U)?'                                     # 文字列リテラルの接頭辞（狭い文字列・UTF-8・UTF-16 も）
$lit = $strp + '"' + $keySeq + '"(?:sv|s)?'                          # キー列のリテラル（L"C-x C-z"s も）
$prefixLit = $strp + '"(?:[CMSsHA]-)+"(?:sv|s)?'                      # 接頭辞だけ（L"C-"・L"M-"・L"S-"）
$one = $strp + '"(?:\\.|[^"\\])"(?:sv|s)?'                            # 1 字の文字列
$chr = '(?:L|u8|u|U)?''(?:\\.|[^''\\])'''                                  # 1 字の文字
$wrapL = '(?:std::w?string(?:_view)?\s*[({]\s*|\(\s*std::w?string(?:_view)?\s*\)\s*|\(\s*)?'
$cmpOps = '(?:==|!=)'
$keyVar = '\b(?:k|ky|key|keys|seq|sequence|chord|\w*[Kk]ey\w*)(?:\s*\[[^\]]*\]|\.(?:front|back)\(\))?'
$methods = '\b(?:compare|find|rfind|starts_with|ends_with|contains|count|find_first_of|wcscmp|wcsncmp|_wcsicmp|_wcsnicmp|lstrcmpW|lstrcmpiW)\s*\([^;{}]*?'
$opt = [System.Text.RegularExpressions.RegexOptions]::CultureInvariant
function Rx([string]$p) { return [regex]::new($p, $opt) }
$reKeyCmpR = Rx ($cmpOps + '\s*' + $wrapL + $lit)
$reKeyCmpL = Rx ($lit + '[)}]?\s*' + $cmpOps)
$reKeyMeth = Rx ($methods + '(?:' + $lit + '|' + $prefixLit + ')')
$keyVarStr = '\b(?:k|ky|key|keys|seq|sequence|chord|\w*[Kk]ey\w*)(?:\s*\[[^\]]*\]|\.(?:front|back)\(\))?'
$keyVarStrong = '\b\w*[Kk]ey\w*(?:\s*\[[^\]]*\]|\.(?:front|back)\(\))?'
$keyVarWeak = '\b(?:k|ky|keys|seq|sequence|chord)(?:\s*\[[^\]]*\]|\.(?:front|back)\(\))?'
$reVarOne = Rx ($keyVarStr + '\s*' + $cmpOps + '\s*' + $one + '|' + $one + '\s*' + $cmpOps + '\s*' + $keyVarStr)
$reVarChrStrong = Rx ($keyVarStrong + '\s*' + $cmpOps + '\s*' + $chr + '|' + $chr + '\s*' + $cmpOps + '\s*' + $keyVarStrong)
$reVarChrWeak = Rx ($keyVarWeak + '\s*' + $cmpOps + '\s*' + $chr + '|' + $chr + '\s*' + $cmpOps + '\s*' + $keyVarWeak)
$reCtxOne = Rx ('(?<=[\w\]]\s*)' + $cmpOps + '\s*' + $wrapL + $one + '|' + $one + '\s*' + $cmpOps + '\s*[A-Za-z_]')
$reCtxCase = Rx 'case\s+(?:L|u8|u|U)?''(?:\\.|[^''\\])''\s*:'
$reKeyTable = Rx ('std::(?:unordered_)?(?:multi)?(?:map|set)\s*<[^;{}]*>\s*\w+\s*(?:=\s*)?\{[^;]*?(?:' + $lit + ')[^;]*?\}\s*;|\b(?:static|const|constexpr)\b[^;(){}]*?\w+\s*(?:\[\s*\w*\s*\])?\s*=\s*\{[^;]*?(?:' + $lit + ')[^;]*?\}\s*;')
$reKeyConst = Rx ('(?:\b(?:static|const|constexpr)\b[^;(){}=]*?|\b(?:std::w?string(?:_view)?|auto|wchar_t\s*\*|char\s*\*)\s+)\w+\s*=\s*' + $lit + '\s*;')
$reKeyDefine = Rx ('^[ \t]*#\s*define\s+\w+\s+(?:' + $lit + ')')   # #define QUITKEY L"C-g"（マクロ経由の比較）
$reKeyCtx = Rx '\b(?:KeyReader|KeyValueReader|onKey|onText|handleKey|handleText|rawKey|keyName|KeyDispatcher|KeyEvent|Keymap|keymap)\b|\bkey::'
$reR2Alias = Rx '\busing\s+(\w+)\s*=[^;]*?\bKeyReader\b|\btypedef\b[^;]*?\bKeyReader\b[^;]*?(\w+)\s*;'   # KeyReader の別名（using KR = KeyReader）
$reR2Entry = Rx '(?<![\w.>])(?!return\b|else\b|case\b|co_return\b|new\b)[\w:<>,*&]+\s+(?:\w+::)*on(?:Key|Text|Char)\w*\s*\(|\bstd::function\s*<[^;{}]*>\s*(?:\w+::)*on(?:Key|Text|Char)\w*\b'
$reR2Cells = Rx '(?<![\w.>])(?!return\b|else\b|case\b)[\w:<>,*&]+\s+(?:\w+::)?(?:key|text|mouse|keyDown|keyPress|keyUp|char)\s*\(\s*(?:\w+::)*Editor\s*&'
$reHandleKey = Rx '(?<!\bvoid\s)(?<![\w:~])handleKey\s*\('
$reHandleKeyLit = Rx ('(?<!\bvoid\s)(?<![\w:~])handleKey\s*\(\s*(?:std::w?string(?:_view)?\s*[({]\s*)?' + $strp + '"')
$reHandleEvent = Rx '(?<!\bvoid\s)(?<![\w:~])handleEvent\s*\('
$reHandleKeyPtr = Rx '&\s*(?:\w+::)*handleKey\b'
$reMemberPtrCall = Rx '->\*|\.\*'   # メンバ関数ポインタの呼び出し（(ed.*fn)(k)）。文字列の中身は空白にした版に掛け、キーを扱うファイルだけで見る
$reStrBody = Rx '"(?:\\.|[^"\\\r\n])*"'   # メンバ関数ポインタ経由（&Editor::handleKey）
$kLit = '(?:' + $strp + '"(?:' + $keySeq + '|[^"\s\\])")'      # キー（キー列か 1 字。狭い文字列も）
$cLit = '(?:' + $strp + '"[a-z][a-z0-9+\-]{2,}")'              # コマンド名らしい文字列
$kSeqLit = '(?:' + $strp + '"' + $keySeq + '")'                                       # キー列（1 字を含まない。逆順の形の偽陽性を避ける）
$reKeyCmpPair = '\{\s*' + $kLit + '\s*,\s*' + $cLit + '\s*(?:,[^{}]*)?\}|\{\s*' + $cLit + '\s*,\s*' + $kSeqLit + '\s*(?:,[^{}]*)?\}'                                                          # {"C-x C-s", "save-buffer"}
$reKeyCmpCall = '[\w>\]]\s*\(\s*\{?\s*' + $kLit + '\s*,\s*' + $cLit + '|\bbind\w*\s*\(\s*' + $kLit + '\s*,\s*' + $cLit + '|[\w>\]]\s*\(\s*\{?\s*' + $cLit + '\s*,\s*' + $kSeqLit + '|\bbind\w*\s*\(\s*' + $cLit + '\s*,\s*' + $kSeqLit  # f(key, cmd)・bind(…)・addBinding(…)・emplace_back(…)
$reKeyCmpIdx = '\[\s*' + $kLit + '\s*\]\s*=\s*' + $cLit + '|' + '(?:' + $strp + '"' + $keySeq + '")' + '\s*:\s*' + $cLit                              # m["C-x"] = "cmd"・"C-x": "cmd"
$reKeyCmdPair = Rx ($reKeyCmpPair + '|' + $reKeyCmpCall + '|' + $reKeyCmpIdx)
$reRawString = Rx '(?:L|u8|u|U)?R"(?<d>[^()\\\s"]{0,16})\((?<body>(?s:.*?))\)\k<d>"'
$reRawRow = Rx ('(?m)^[ \t]*"?(?:' + $keySeq.Replace('(?<!\w)', '') + ')"?[ \t]*[:=,\t ][ \t]*"?[a-z][a-z0-9+\-]{2,}"?[ \t]*,?[ \t]*$')   # raw 文字列の表の 1 行
$words5 = 'setPoint|setMark|clearMark|setContent|setTextKeepingUndo|insertText|insertAtPoint|deleteRegion|killNew|killAppend|setReadOnly|setMajorMode|killBuffer|appendOutput|setModified|selectWindow|deleteWindow|deleteOtherWindows|deleteFrame|findFile|scrollRows|scrollColumns|setWindowPoint|leaveMinibuffer|selectMinibuffer|setMinibufferInput|switchToBuffer|splitWindow|otherWindow'
$reShellEdit = Rx ('(?<![\w:~])(?:' + $words5 + ')\s*\(|\b(?:ed|ed_|editor|b|buf|buffer|cur|buf_|buffer_)\s*(?:->|\.)\s*(?:insert|erase|replace)\s*\(')   # insert・erase・replace は std の容器と紛れるので、Editor・Buffer らしい受け手に限る
$words6 = 'setPoint|setMark|clearMark|selectWindow|deleteWindow|deleteOtherWindows|deleteFrame|findFile|scrollRows|scrollColumns|setWindowPoint|leaveMinibuffer|selectMinibuffer|setMinibufferInput|killBuffer|insertText|setContent|killNew|killAppend|switchToBuffer|splitWindow|otherWindow'
$words6Open = 'selectWindow|deleteWindow|deleteOtherWindows|deleteFrame|findFile|scrollRows|scrollColumns|setWindowPoint|leaveMinibuffer|selectMinibuffer|killBuffer|switchToBuffer|splitWindow|otherWindow'   # 起動（コマンドラインのファイル）: *scratch* の初期化（setPoint）は対象外
$eventFiles = @{
    "src/core/View.cpp" = $words6; "src/core/Core.cpp" = $words6; "src/features/os/OpenRequest.cpp" = $words6; "src/core/Startup.cpp" = $words6Open
}
$shellDirs = @("src/shell/", "src/app/", "src/jshost/", "src/boundary/")

# ---- コメントを落とす（文字列・文字は残す。改行と桁は保つ）
$reStrip = Rx '(?:L|u8|u|U)?R"(?<d>[^()\\\s"]{0,16})\((?s:.*?)\)\k<d>"|"(?:\\.|[^"\\\r\n])*"|''(?:\\.|[^''\\\r\n])*''|//[^\r\n]*|/\*(?s:.*?)\*/'
$evalStrip = [System.Text.RegularExpressions.MatchEvaluator] {
    param($m)
    $v = $m.Value
    if ($v.StartsWith("//") -or $v.StartsWith("/*")) { return [regex]::Replace($v, '[^\r\n]', ' ') }
    return $v
}
$reWs = [regex]::new('\s+')

$found = New-Object System.Collections.Generic.List[object]   # file, line, rule, snippet
function Add-Hits([string]$rel, [string]$rule, [string]$text, [string[]]$rawLines, [int[]]$lineStarts, [System.Collections.IEnumerable]$ms) {
    $seen = @{}
    foreach ($m in $ms) {
        $idx = [Array]::BinarySearch($lineStarts, $m.Index)
        if ($idx -lt 0) { $idx = (-$idx) - 2 }
        $lineNo = $idx + 1
        if ($seen.ContainsKey($lineNo)) { continue }   # 1 行に 1 件（その行の内容が変われば照合に外れる）
        $seen[$lineNo] = $true
        $snip = $reWs.Replace($rawLines[$idx].Trim(), " ")
        $found.Add([pscustomobject]@{ File = $rel; Line = $lineNo; Rule = $rule; Snip = $snip })
    }
}

$files = @()
foreach ($d in @("src", "include")) {
    $p = Join-Path $repo $d
    if (Test-Path -LiteralPath $p) { $files += Get-ChildItem -LiteralPath $p -Recurse -File | Where-Object { $binaryExt -notcontains $_.Extension.ToLowerInvariant() } }
}
# 1 パス目: 読み込み（NUL を含む＝バイナリは除く）と、KeyReader の別名の収集（別のファイルの派生も数えるため）
$docs = New-Object System.Collections.Generic.List[object]
$krNames = New-Object System.Collections.Generic.List[string]
$krNames.Add("KeyReader")
foreach ($f in $files) {
    $bytes = [System.IO.File]::ReadAllBytes($f.FullName)
    if ([Array]::IndexOf($bytes, [byte]0) -ge 0) { Write-Host ("[ad1] 走査から除外（NUL を含む）: " + $f.FullName.Substring($repo.Length + 1)); continue }
    $raw = $utf8.GetString($bytes)
    $stripped = $reStrip.Replace($raw, $evalStrip)
    foreach ($m in $reR2Alias.Matches($stripped)) { foreach ($gi in 1, 2) { if ($m.Groups[$gi].Success) { $krNames.Add($m.Groups[$gi].Value) } } }
    $docs.Add([pscustomobject]@{ Rel = $f.FullName.Substring($repo.Length + 1).Replace('\', '/'); Raw = $raw; Stripped = $stripped })
}
$reR2Derived = Rx ('\b(?:class|struct)\s+\w+[^;{]*:\s*[^;{]*\b(?:' + (($krNames | Select-Object -Unique) -join '|') + ')\b')
foreach ($doc in $docs) {
    $rel = $doc.Rel
    $raw = $doc.Raw
    $stripped = $doc.Stripped
    $rawLines = $raw -split "\r?\n"
    # 行の頭の位置（\r\n・\n どちらでも。$stripped は桁を保つので $raw と同じ位置）
    $starts = New-Object System.Collections.Generic.List[int]
    $starts.Add(0)
    for ($i = 0; $i -lt $raw.Length; $i++) { if ($raw[$i] -eq "`n") { $starts.Add($i + 1) } }
    $ls = $starts.ToArray()
    $keyCtx = $reKeyCtx.IsMatch($stripped)

    if ($exemptR1 -notcontains $rel) {
        $hits = @()
        $hits += $reKeyCmpR.Matches($stripped)
        $hits += $reKeyCmpL.Matches($stripped)
        $hits += $reKeyMeth.Matches($stripped)
        $hits += $reVarOne.Matches($stripped)
        $hits += $reVarChrStrong.Matches($stripped)
        $hits += $reKeyTable.Matches($stripped)
        $hits += $reKeyConst.Matches($stripped)
        $hits += $reKeyDefine.Matches($stripped)
        if ($keyCtx) { $hits += $reVarChrWeak.Matches($stripped); $hits += $reCtxOne.Matches($stripped); $hits += $reCtxCase.Matches($stripped) }
        Add-Hits $rel "R1" $stripped $rawLines $ls $hits
    }
    $r7 = @($reKeyCmdPair.Matches($stripped))
    foreach ($rs in $reRawString.Matches($stripped)) {
        $body = $rs.Groups["body"]
        foreach ($rr in $reRawRow.Matches($body.Value)) { $r7 += [pscustomobject]@{ Index = $body.Index + $rr.Index } }
    }
    Add-Hits $rel "R7" $stripped $rawLines $ls $r7
    $r2 = @()
    $r2 += $reR2Derived.Matches($stripped)
    $r2 += $reR2Entry.Matches($stripped)
    $r2 += $reR2Alias.Matches($stripped)
    $r2 += $reR2Cells.Matches($stripped)
    if ($exemptR2Names.ContainsKey($rel)) { $nm = $exemptR2Names[$rel]; $r2 = @($r2 | Where-Object { $v = $_.Value; -not ($nm | Where-Object { $v -match [regex]::Escape($_) }) }) }
    if ($r2.Count) { Add-Hits $rel "R2" $stripped $rawLines $ls $r2 }

    if ($handleKeyCallers -contains $rel) { $r3 = $reHandleKeyLit.Matches($stripped) } else { $r3 = $reHandleKey.Matches($stripped) }
    $r3 = @($r3) + @($reHandleKeyPtr.Matches($stripped))
    if ($handleEventCallers -notcontains $rel) { $r3 = @($r3) + @($reHandleEvent.Matches($stripped)) }
    if ($keyCtx) { $codeOnly = $reStrBody.Replace($stripped, [System.Text.RegularExpressions.MatchEvaluator] { param($m) '"' + (' ' * ($m.Length - 2)) + '"' }); $r3 = @($r3) + @($reMemberPtrCall.Matches($codeOnly)) }
    if ($r3.Count) { Add-Hits $rel "R3" $stripped $rawLines $ls $r3 }

    foreach ($sd in $shellDirs) {
        if ($rel.StartsWith($sd)) { Add-Hits $rel "R5" $stripped $rawLines $ls $reShellEdit.Matches($stripped); break }
    }
    if ($eventFiles.ContainsKey($rel)) {
        $re6 = Rx ('(?<![\w:~])(?:' + $eventFiles[$rel] + ')\s*\(')
        Add-Hits $rel "R6" $stripped $rawLines $ls $re6.Matches($stripped)
    }
}

# ---- 基線
$baseline = New-Object System.Collections.Generic.List[object]   # File, Line, Rule, Snip, Reason
if (Test-Path -LiteralPath $baselineFile) {
    $n = 0
    foreach ($l in [System.IO.File]::ReadAllLines($baselineFile, $utf8)) {
        $n++
        if (-not $l.Trim() -or $l.TrimStart().StartsWith("#")) { continue }
        $p = $l.Split("`t")
        if ($p.Count -lt 4) { Write-Host "[ad1] 基線の $n 行目が読めない（TAB 区切り: ファイル 行 規則 要約 理由）: $l"; exit 2 }
        $baseline.Add([pscustomobject]@{ File = $p[0]; Line = $p[1]; Rule = $p[2]; Snip = $p[3]; Reason = $(if ($p.Count -ge 5) { ($p[4..($p.Count - 1)] -join "`t") } else { "" }) })
    }
}
function Key-Of($e) { return $e.File + "`t" + $e.Rule + "`t" + $e.Snip }

# 照合（同じ内容の行は数で）。found のうち基線に無い物 = 新しい違反、基線のうち found に無い物 = 古い基線
$pool = @{}
foreach ($b in $baseline) { $k = Key-Of $b; if (-not $pool.ContainsKey($k)) { $pool[$k] = New-Object System.Collections.Generic.List[object] }; $pool[$k].Add($b) }
$matched = New-Object System.Collections.Generic.List[object]   # found + Reason
$added = New-Object System.Collections.Generic.List[object]
foreach ($e in $found) {
    $k = Key-Of $e
    if ($pool.ContainsKey($k) -and $pool[$k].Count -gt 0) {
        $b = $pool[$k][0]; $pool[$k].RemoveAt(0)
        $matched.Add([pscustomobject]@{ File = $e.File; Line = $e.Line; Rule = $e.Rule; Snip = $e.Snip; Reason = $b.Reason })
    } else { $added.Add($e) }
}
$stale = New-Object System.Collections.Generic.List[object]
foreach ($k in $pool.Keys) { foreach ($b in $pool[$k]) { $stale.Add($b) } }

function Is-Blank-Reason([string]$r) { return (-not $r) -or ($r.Trim() -eq "") -or ($r.Trim() -eq "未記入") }
# 「恒久」で始まる理由は置かない（AD-1 に照らした根拠が無い例外を、恒久の名で残さない）
function Is-Permanent-Reason([string]$r) { return [bool]$r -and $r.TrimStart().StartsWith("恒久") }

if ($Update) {
    if ($added.Count -gt 0 -and (Is-Permanent-Reason $Reason)) {
        Write-Host "[ad1] -Update を拒否: 理由を「恒久」で始めない（恒久の例外という種類は無い。誰がどう直すか・どの段かを書く）。基線は書き換えていない。"
        exit 1
    }
    if ($added.Count -gt 0 -and (Is-Blank-Reason $Reason)) {
        Write-Host ("[ad1] -Update を拒否: 新しい違反 {0} 件に理由が要る（-Reason `"誰がどう直すか・どの段か`"）。基線は書き換えていない。" -f $added.Count)
        foreach ($e in $added) { Write-Host ("    {0}:{1} {2}: {3}" -f $e.File, $e.Line, $e.Rule, $e.Snip) }
        exit 1
    }
    $rows = @()
    foreach ($m in $matched) { $rows += $m }
    foreach ($e in $added) { $rows += [pscustomobject]@{ File = $e.File; Line = $e.Line; Rule = $e.Rule; Snip = $e.Snip; Reason = $Reason.Trim() } }
    $rows = $rows | Sort-Object File, Rule, @{ Expression = { [int]$_.Line } }
    $out = @("# AD-1 の基線（scripts\ad1-check.ps1）。TAB 区切り: ファイル / 行（目安） / 規則 / 行の内容の要約 / 理由。照合は ファイル・規則・要約。",
        "# 規則: R1 キー名・1 字の直接比較／表 / R2 キーの入口の実装 / R3 handleKey の呼び出し / R5 窓・OS の層がバッファを直に変える / R6 窓・OS の事象の入口が直に操作 / R7 キー名とコマンド名の組の表がコアにある",
        "# 是正が進むたびに行を消し（-Update）、最後に空にする。理由は「誰がどう直すか・どの段か」。")
    foreach ($r in $rows) { $out += ($r.File + "`t" + $r.Line + "`t" + $r.Rule + "`t" + $r.Snip + "`t" + $r.Reason) }
    [System.IO.File]::WriteAllText($baselineFile, (($out -join "`n") + "`n"), $utf8)
    Write-Host ("[ad1] 基線を作り直した: {0} 件（新規 {1}・消えた {2}）" -f $rows.Count, $added.Count, $stale.Count)
    exit 0
}

$fail = 0
if ($added.Count) {
    $fail++
    Write-Host ("[ad1] 新しい違反 {0} 件（基線に無い。直すか、直せない理由を -Update -Reason で基線へ）:" -f $added.Count)
    foreach ($e in $added) { Write-Host ("    {0}:{1} {2}: {3}" -f $e.File, $e.Line, $e.Rule, $e.Snip) }
}
if ($stale.Count) {
    $fail++
    Write-Host ("[ad1] 基線に古い行 {0} 件（直した、または行の内容が変わった。基線を更新する: scripts\ad1-check.ps1 -Update。変わった行は違反として上に出る）:" -f $stale.Count)
    foreach ($b in $stale) { Write-Host ("    {0}:{1} {2}: {3}" -f $b.File, $b.Line, $b.Rule, $b.Snip) }
}
$permanent = @($baseline | Where-Object { Is-Permanent-Reason $_.Reason })
if ($permanent.Count) {
    $fail++
    Write-Host ("[ad1] 基線に「恒久」の理由の行 {0} 件（恒久の例外という種類は無い。直すか、根拠が書けるなら共通仕様 §2.1 の対象外へ）:" -f $permanent.Count)
    foreach ($b in $permanent) { Write-Host ("    {0}:{1} {2}: {3}" -f $b.File, $b.Line, $b.Rule, $b.Snip) }
}
$noReason = @($baseline | Where-Object { Is-Blank-Reason $_.Reason })
if ($noReason.Count) {
    $fail++
    Write-Host ("[ad1] 基線に理由が無い行 {0} 件（誰がどう直すか・どの段かを書く）:" -f $noReason.Count)
    foreach ($b in $noReason) { Write-Host ("    {0}:{1} {2}: {3}" -f $b.File, $b.Line, $b.Rule, $b.Snip) }
}

# ---- R4 登録簿の整合（実行ファイルがあるとき）
if ($Exe) {
    if (-not (Test-Path -LiteralPath $Exe)) { Write-Host "[ad1] FAIL: $Exe が無い"; exit 2 }
    . (Join-Path $PSScriptRoot "lock.ps1")
    $tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ad1-" + $PID)
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_SHELL_OFFSCREEN" = "1" }
    $saved = @{}
    foreach ($e in $envs.Keys) { $saved[$e] = [Environment]::GetEnvironmentVariable($e); [Environment]::SetEnvironmentVariable($e, $envs[$e]) }
    $lock = Enter-NemLock
    try {
        $reg = Join-Path $tmp "registry.json"
        $p = Start-Process -FilePath (Resolve-Path $Exe).Path -ArgumentList @("--dump-registry", ('"' + $reg + '"')) -WorkingDirectory $tmp -PassThru
        $null = $p.Handle
        if (-not $p.WaitForExit(90000)) { $p.Kill(); $p.WaitForExit(5000) | Out-Null; Write-Host "[ad1] FAIL: --dump-registry が終わらない"; $fail++ }
        elseif (-not (Test-Path $reg)) { Write-Host "[ad1] FAIL: registry.json が出ない"; $fail++ }
        else {
            $j = Get-Content -Raw -Encoding UTF8 -LiteralPath $reg | ConvertFrom-Json
            $cmds = @{}
            foreach ($c in $j.commands) { $cmds[$c.name] = $c }
            # A5: 全コマンドに remote・rec（recordable）・int（interactive）・引数・戻り値・doc が揃う
            $badSchema = 0
            foreach ($c in $j.commands) {
                $why = @()
                if (-not $c.doc) { $why += "doc が空" }
                if (@("read", "write", "never") -notcontains [string]$c.remote) { $why += "remote が read・write・never のどれでもない（$($c.remote)）" }
                if ($c.recordable -isnot [bool]) { $why += "rec（recordable）が真偽でない" }
                if ($c.interactive -isnot [bool]) { $why += "int（interactive）が真偽でない" }
                if ($null -eq $c.params) { $why += "引数（params）が無い" }
                else { foreach ($pa in $c.params) { if (-not $pa.name -or -not $pa.type -or -not $pa.doc) { $why += "引数 $($pa.name) の name・type・doc が揃わない" } } }
                if (-not $c.returnType) { $why += "戻り値の型（returnType）が無い" }
                elseif ([string]$c.returnType -ne "null" -and -not $c.returns) { $why += "戻り値（$($c.returnType)）の説明（returns）が無い" }
                if ($why.Count) { $badSchema++; Write-Host ("[ad1] R4 {0}: {1}" -f $c.name, ($why -join "／")) }
            }
            if ($badSchema) { $fail++ }
            # keymaps が指すコマンド
            $bad = 0
            $unimpl = 0
            foreach ($map in $j.keymaps.PSObject.Properties) {
                foreach ($b in $map.Value) {
                    if ($null -eq $b.command) { continue }  # null は「下位のキーマップへ譲る」印（端末の terminal-char。ad1-commands 段 4）
                    $c = $cmds[[string]$b.command]
                    $why = $null
                    if (-not $c) { $why = "登録簿にコマンドが無い" }
                    elseif (-not $c.doc) { $why = "doc が空" }
                    elseif (-not $c.implemented) { $unimpl++ }
                    if ($why) { $bad++; Write-Host ("[ad1] R4 keymaps.{0}: {1} -> {2}: {3}" -f $map.Name, $b.key, $b.command, $why) }
                }
            }
            if ($bad) { $fail++ }
            if (-not $bad -and -not $badSchema) { Write-Host ("[ad1] R4 登録簿の整合: {0} 個のコマンドが remote・rec・int・引数・戻り値・doc を持つ。keymaps が指すコマンドは全部ある（未実装で割り当て済み {1} 個は「未実装」と答える作りで許す）" -f $cmds.Count, $unimpl) }
        }
    }
    finally {
        Exit-NemLock $lock
        foreach ($e in $saved.Keys) { [Environment]::SetEnvironmentVariable($e, $saved[$e]) }
        Remove-Item -Recurse -Force -LiteralPath $tmp -ErrorAction SilentlyContinue
    }
}

Write-Host ("[ad1] 違反 {0} 件（基線 {1} 件・新しい {2}・古い {3}）。{4}" -f $found.Count, $baseline.Count, $added.Count, $stale.Count, $(if ($fail) { "FAIL" } else { "OK" }))
exit $(if ($fail) { 1 } else { 0 })
