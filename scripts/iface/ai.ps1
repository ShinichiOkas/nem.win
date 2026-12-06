# 抽出器: ai（docs\spec\ai.md。LLM の提供元・鍵の保管・設定・M-x ai・AI の組）
#   種類: ai
#   spec 側 = docs\spec\ai.md だけ（表・インライン・コード・番号つきの規則を規則で取る。取れなかった表は _unextracted:ai）
#   win 側  = ソースの静的な読み（LLM.cpp・AiCommands.cpp・同梱の ai-presets.js）。
#             要求の形（パス・ヘッダ名・本体の鍵）は偽の提供元で実機から取る（-Static では両側とも出さない。ai-probe.ps1）
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_lib.ps1")
. (Join-Path $PSScriptRoot "_spec.ps1")
. (Join-Path $PSScriptRoot "_aiprobe.ps1")
. (Join-Path $PSScriptRoot "_aimsg.ps1")
$fam = "ai"
$out = New-Object System.Collections.ArrayList
function Add([object]$r) { [void]$out.Add($r) }
function Unex([string]$what) { Add (New-IfaceRec -Family "_unextracted:ai" -Id $what) }

$lines = Get-SpecLines $Ctx "ai.md"
$tables = Get-SpecTables $lines
$providers = @("apple", "ollama", "anthropic", "openai", "gemini", "grok")

# ---------------------------------------------------------------- 仕様の側
$prov = @{}        # 名前 → @{ aiSupport }
$cells11 = @{}      # 名前 → 生成の端点・認証・一覧の端点の欄
$envNames = @{}    # 名前 → "A,B"
$settings = New-Object System.Collections.ArrayList
$msgs = New-Object System.Collections.Generic.HashSet[string]
$prompts = New-Object System.Collections.Generic.HashSet[string]
$buffers = New-Object System.Collections.Generic.HashSet[string]
$presetCtx = New-Object System.Collections.ArrayList
$statusKeys = New-Object System.Collections.ArrayList
$defaultTools = New-Object System.Collections.ArrayList
$fallbackTools = New-Object System.Collections.ArrayList
$consts = @{}

foreach ($t in $tables) {
    switch ($t.no) {
        "1.1" {
            foreach ($r in $t.rows) {
                $n = Remove-Md $r[0]
                if ($providers -notcontains $n) { Unex ("§1.1 の提供元が 6 つの名前にない: " + $n); continue }
                $prov[$n] = @{ aiSupport = [string]((Remove-Md $r[6]) -eq "対応") }
                $cells11[$n] = @{ gen = (Remove-Md $r[1]); auth = $r[2]; list = (Remove-Md $r[4]) }
            }
        }
        "1.2" { }   # 応答から本文を取る規則の表: 取り方は実装の中（振る舞い）。誤りの文言は msg で引く
        "2.1" {
            foreach ($r in $t.rows) {
                $names = (Remove-Md $r[0]) -split '・'
                $vars = Get-InlineCode $r[1]
                foreach ($n in $names) { $envNames[$n.Trim()] = ($vars -join ",") }
            }
        }
        "3" {
            foreach ($r in $t.rows) { [void]$settings.Add((Remove-Md $r[0])) }
        }
        "5.1" { }   # コマンドの表は登録簿（commands の種類）
        "5.3" { }   # 応答の読み方・結果の形: 実機の要求・応答の往復で見る（ai-probe）
        default { Unex ("表 §" + $t.no + "（" + $t.heading + "）: " + ($t.header -join " | ")) }
    }
}

# 文言（インライン・コードのうち日本語を含む物。コードの柵の中は除く）と、バッファ名・状態の鍵・組の ctx・ツールの一覧
$fence = $false; $sec = ""
for ($i = 0; $i -lt $lines.Count; $i++) {
    $l = $lines[$i]
    if ($l.TrimStart() -match '^(```|~~~)') { $fence = -not $fence; continue }
    if ($fence) { continue }
    if ($l -match '^#{1,6}\s+(\d+(?:\.\d+)*)') { $sec = $Matches[1] }
    if ($l.Contains('\`')) { continue }   # 見出しの中のバッククォートの書き換え（\`）がある行は文の見本でない
    foreach ($c in (Get-InlineCode $l)) {
        if ($c -match '^\*[A-Za-z ]+\*$') { [void]$buffers.Add($c); continue }
        if ($c -notmatch '[\u3040-\u30ff\u4e00-\u9fff]' -and $c -notmatch '^(API key for|LLM provider|Model for)') { continue }
        if ($c.Length -lt 4 -or $c -match '[{}]' -or $c -match '^(M-x|C-|cd )' -or $c -match '^[→（）、。・]' -or $c.Contains(' = ') -or $c.Contains('.js')) { continue }
        $t = $c.Trim()
        if ($t -match '^未実装: [a-z\-]+$') { $t = '未実装: ' }   # 名前は実行時に足す
        if ($t -match '^(API key for|LLM provider|Model for)' -or $t -match '^…(削除|保存)|API キーを<保管庫の名前>に保存しました') { [void]$prompts.Add($t); continue }   # ミニバッファの問い（実機の確かめで引く）
        if ((Get-MessageFragments $t).Count -eq 0) { continue }   # 確かめる語が無い（<提供元>: <理由> など）
        [void]$msgs.Add($t)
    }
    if ($sec -eq "5.1" -and $l -match '`ai-status`.*`\{"running": false\}`') {
        foreach ($m in [regex]::Matches($l, '"(\w+)":')) { if ($statusKeys -notcontains $m.Groups[1].Value) { [void]$statusKeys.Add($m.Groups[1].Value) } }
    }
    if ($sec -eq "6.1" -and $l -match '^\s*-\s*`(cwd|buffer)`:') { [void]$presetCtx.Add($Matches[1]) }
    if ($l -match '^-\s*ツール: `([a-z\- ]+)`\s*$' -and $sec -eq "6.3") { foreach ($x in ($Matches[1] -split '\s+')) { [void]$fallbackTools.Add($x) } }
    if ($l -match '16000' -and $l -match 'max_tokens') { $consts["max_tokens"] = "16000" }
    if ($l -match '^- 要求の待ち時間: (\d+) 秒') { $consts["request-timeout-sec"] = $Matches[1] }
}
# generate.md（nem.generate）: 失敗の文言（§2.5 の表・検査の順の文）を実装が持つか。ほかの表は下のとおり引き受け先がある
$gl = Get-SpecLines $Ctx "generate.md"
foreach ($t in (Get-SpecTables $gl)) {
    switch -Wildcard ($t.no) {
        "2.2" { }          # 提供元ごとの発言の変換の表: 実機の要求の形は scripts\generate-test.ps1（tests\generate\fake\check_requests.py。regress が通す）
        "request*" { }     # request の鍵: js-api の種類（key:generate.*）
        "2.4" { }          # response の鍵: js-api の種類（key:generate.*）
        "2.5" { }          # 文言は下の文の走査で取る
        "1" { }            # 設計の議論の表（インタフェースでない）
        "3" { }
        "5.2" { }
        "5.3" { }
        "8.1" { }
        default { Unex ("表 generate.md §" + $t.no + "（" + $t.heading + "）: " + ($t.header -join " | ")) }
    }
}
$gfence = $false
foreach ($l in $gl) {
    if ($l.TrimStart() -match '^(```|~~~)') { $gfence = -not $gfence; continue }
    if ($gfence -or $l.Contains('\`')) { continue }
    foreach ($c in (Get-InlineCode $l)) {
        if ($c -match '^(generate: |<名前>: |<表示名>: )' -and $c -match '[\u3040-\u30ff\u4e00-\u9fff]' -and $c -notmatch '[{}]') {
            $t = $c.Trim()
            if ($t -notmatch 'foo|messages\[0\]|"x"' -and (Get-MessageFragments ($t -replace '^generate: ', '')).Count -gt 0) { [void]$msgs.Add($t) }   # 例の値（foo・messages[0]・"x"）を含む文は雛形の見本
        }
    }
}
# §6.2 の default のツール（コードの柵の中。「ツール（24 個）:」の次の柵）
for ($i = 0; $i -lt $lines.Count; $i++) {
    if ($lines[$i] -match '^ツール（(\d+) 個）:') {
        $consts["default-tool-count"] = $Matches[1]
        $j = $i + 1
        while ($j -lt $lines.Count -and $lines[$j].TrimStart() -notmatch '^```') { $j++ }
        $j++
        while ($j -lt $lines.Count -and $lines[$j].TrimStart() -notmatch '^```') { foreach ($x in ($lines[$j] -split '\s+')) { if ($x) { [void]$defaultTools.Add($x) } }; $j++ }
        break
    }
}
foreach ($n in "max_tokens", "request-timeout-sec", "default-tool-count") { if (-not $consts.ContainsKey($n)) { Unex ("文から定数を取れない: $n") } }
if ($defaultTools.Count -eq 0) { Unex "§6.2 の default のツールの一覧を取れない" }
if ($fallbackTools.Count -eq 0) { Unex "§6.3 の fallback のツールの一覧を取れない" }
if ($statusKeys.Count -eq 0) { Unex "§5.1 の ai-status の鍵を取れない" }

if ($Party -eq "spec") {
    foreach ($n in ($prov.Keys | Sort-Object)) { Add (New-IfaceRec -Family $fam -Id ("provider:" + $n) -Attrs $prov[$n]) }
    foreach ($n in ($envNames.Keys | Sort-Object)) { Add (New-IfaceRec -Family $fam -Id ("env:" + $n) -Attrs @{ names = $envNames[$n] }) }
    foreach ($s in $settings) { Add (New-IfaceRec -Family $fam -Id ("setting:" + $s)) }
    # 既定の提供元: nem-agent の既定（§7 の文）と、アプリの llm.provider の既定（§3 の表。実機の回だけ）
    $dpa = ($lines | Select-String -Pattern '`provider` の既定は \*\*`([a-z]+)`\*\*' | Select-Object -First 1)
    if ($dpa) { Add (New-IfaceRec -Family $fam -Id "default-provider:agent" -Attrs @{ value = $dpa.Matches[0].Groups[1].Value }) } else { Unex "ai.md §7 の「provider の既定は ollama」の文を取れない" }
    if (-not $Ctx.Static) {
        $dpp = ($lines | Select-String -Pattern '^\| `llm\.provider` \| [^|]+ \| `([a-z]+)`' | Select-Object -First 1)
        if ($dpp) { Add (New-IfaceRec -Family $fam -Id "default-provider:app" -Attrs @{ value = $dpp.Matches[0].Groups[1].Value }) } else { Unex "ai.md §3 の llm.provider の既定を取れない" }
    }
    foreach ($m in ($msgs | Sort-Object)) { Add (New-IfaceRec -Family $fam -Id ("msg:" + $m) -Attrs @{ inImpl = "True" }) }
    foreach ($b in ($buffers | Sort-Object)) { Add (New-IfaceRec -Family $fam -Id ("buffer:" + $b) -Attrs @{ inImpl = "True" }) }
    foreach ($c in $presetCtx) { Add (New-IfaceRec -Family $fam -Id ("presetctx:" + $c)) }
    foreach ($k in $statusKeys) { Add (New-IfaceRec -Family $fam -Id ("statuskey:" + $k)) }
    foreach ($x in $defaultTools) { Add (New-IfaceRec -Family $fam -Id ("preset-tool:default/" + $x)) }
    foreach ($x in $fallbackTools) { Add (New-IfaceRec -Family $fam -Id ("preset-tool:fallback/" + $x)) }
    foreach ($k in ($consts.Keys | Sort-Object)) { Add (New-IfaceRec -Family $fam -Id ("const:" + $k) -Attrs @{ value = $consts[$k] }) }
    if (-not $Ctx.Static) {
        foreach ($m in ($prompts | Sort-Object)) { Add (New-IfaceRec -Family $fam -Id ("rtmsg:" + $m) -Attrs @{ inImpl = "True" }) }
        $one = Get-BodyKeysByProvider (Get-SpecFence $lines "1.2" 0)
        $agt = Get-BodyKeysByProvider (Get-SpecFence $lines "5.3" 0)
        $hasCt = $false
        foreach ($l in $lines) { if ($l -match '^- すべての要求に `Content-Type:') { $hasCt = $true } }
        if (-not $hasCt) { Unex "§1.1 の「すべての要求に Content-Type」の文を取れない" }
        foreach ($n in $providers) {
            if (-not $cells11.ContainsKey($n) -or $cells11[$n].gen -notmatch '^(POST|GET)\s') { continue }
            $auth = [string[]](Get-HeaderNamesFromText ($cells11[$n].auth)); $auth = $auth + "content-type"
            $gen = Get-SpecEndpoint $cells11[$n].gen
            $lst = Get-SpecEndpoint $cells11[$n].list
            $beta = @(); if ($one.hdrs[$n] -and $one.hdrs[$n] -match 'anthropic-beta') { $beta = @("anthropic-beta") }
            Add (New-IfaceRec -Family $fam -Id ("req:oneshot:" + $n) -Attrs @{ method = $gen.method; path = $gen.path; headers = ((@($auth) + $beta | Sort-Object -Unique) -join ","); bodyKeys = ($one[$n] -join ",") })
            if ($prov[$n].aiSupport -eq "True") { Add (New-IfaceRec -Family $fam -Id ("req:agent:" + $n) -Attrs @{ method = $gen.method; path = $gen.path; headers = ((@($auth) | Sort-Object -Unique) -join ","); bodyKeys = ($agt[$n] -join ",") }) }
            Add (New-IfaceRec -Family $fam -Id ("req:list:" + $n) -Attrs @{ method = $lst.method; path = $lst.path; headers = ((@($auth) | Sort-Object -Unique) -join ","); bodyKeys = "" })
        }
    }
    return $out.ToArray()
}

# ---------------------------------------------------------------- win の側（ソースの静的な読み）
$llm = Read-Utf8 (Join-Path $Ctx.Root "src\features\ai\LLM.cpp")
$aiCmd = Read-Utf8 (Join-Path $Ctx.Root "src\features\ai\AiCommands.cpp")
$corpus = Get-ImplCorpus $Ctx @("src", "include", "js", "resources")

# 提供元（providerNames の並びと supportsToolCalls）
$pn = [regex]::Match($llm, 'providerNames\(\)\s*\{\s*static const std::vector<std::wstring> n = \{([^}]*)\}')
$implProv = @([regex]::Matches($pn.Groups[1].Value, 'L"([a-z]+)"') | ForEach-Object { $_.Groups[1].Value })
$tc = Get-CppFunctionBody $llm "supportsToolCalls"
$tcProv = @([regex]::Matches($tc, 'p == Provider::(\w+)') | ForEach-Object { $_.Groups[1].Value.ToLower() })
$tcProv = @($tcProv | ForEach-Object { if ($_ -eq "openai") { "openai" } else { $_ } })
foreach ($n in $implProv) { Add (New-IfaceRec -Family $fam -Id ("provider:" + $n) -Attrs @{ aiSupport = [string]($tcProv -contains $n) }) }

# 環境変数（envKeyNames の case）
$ek = Get-CppFunctionBody $llm "envKeyNames"
$envImpl = @{}
foreach ($n in $implProv) { $envImpl[$n] = "" }
foreach ($m in [regex]::Matches($ek, 'case Provider::(\w+): return \{([^}]*)\}')) {
    $pname = $m.Groups[1].Value.ToLower()
    $envImpl[$pname] = (@([regex]::Matches($m.Groups[2].Value, 'L"([^"]+)"') | ForEach-Object { $_.Groups[1].Value }) -join ",")
}
foreach ($n in ($envImpl.Keys | Sort-Object)) { Add (New-IfaceRec -Family $fam -Id ("env:" + $n) -Attrs @{ names = $envImpl[$n] }) }

# nem-agent の既定の提供元（引数が無いときの値。使う式そのものを読む）
$agentMain = Read-Utf8 (Join-Path $Ctx.Root "src\nem-agent\main.cpp")
$am = [regex]::Match($agentMain, 'L"provider", nem::Value::string\(pos\.size\(\) > 2 \? pos\[2\] : L"([A-Za-z]+)"')   # 3 つ目の位置の引数（cli.md §8 で位置の引数は line.positional に集まる）
Add (New-IfaceRec -Family $fam -Id "default-provider:agent" -Attrs @{ value = $(if ($am.Success) { $am.Groups[1].Value.ToLower() } else { "<読めない>" }) })

# 設定のキー（ソースの文字列。<…> を含むキーは前置きで探す）。実装にあるものだけ出す
foreach ($s in $settings) {
    $probe = ($s -replace '<[^<>]*>.*$', '')
    if ($corpus.Contains('L"' + $probe)) { Add (New-IfaceRec -Family $fam -Id ("setting:" + $s)) }
}
# 実装だけにある設定のキー（仕様の一覧を回しているだけでは見えない）: 実装の全体にある L"llm.…" を全部拾い、仕様のどのキー（<…> の前置き）にも当たらなければ extra として出す（ファイル名 llm.json は設定でない）
foreach ($m in [regex]::Matches($corpus, 'L"(llm\.[A-Za-z0-9_.<>-]*)')) {
    $lit = $m.Groups[1].Value
    if ($lit -match '\.json$') { continue }
    $known = $false
    foreach ($s in $settings) { if ($lit.StartsWith(($s -replace '<[^<>]*>.*$', ''), [System.StringComparison]::Ordinal)) { $known = $true; break } }
    if (-not $known) { Add (New-IfaceRec -Family $fam -Id ("setting:" + $lit)) }
}
# 文言・バッファ名。実機つきの回（-Static でない）は、実機が実際に出した出力（_aimsg.ps1 の場面）に雛形が現れるかで見る。
#   -Static は実機を起こさないので、仕様の文言の断片が実装のソースのどこかに全部あるかだけを見る（弱い確かめ。完全な回で実機の出力に置き換わる）
$real = $null
if (-not $Ctx.Static) {
    $real = Get-AiRealizedOutput $Ctx
    # 負荷で場面の待ちが足りず出なかった文言があれば、全場面を 1 回だけやり直して出力を足す（本当に出ない文言は 2 回とも出ないので差のまま残る）
    $staleTxt = ""; $stalePath = Join-Path $Ctx.Root "docs\spec-audit\iface-spec-stale.txt"
    if (Test-Path -LiteralPath $stalePath) { $staleTxt = Read-Utf8 $stalePath }   # 仕様の雛形が実機に出ようがないと分かっている文言は、やり直しの理由にしない
    $notSeen = @(@($msgs) + @($prompts) | Where-Object { $_ -notlike "nem LLM API key (*" -and -not $staleTxt.Contains("win:ai.attr.msg:" + $_ + ".inImpl") -and -not (Test-AiMsgRealized $_ $real.lines) })
    if ($notSeen.Count -gt 0) {
        Write-Host ("[ai] 実機の出力に現れない文言が " + $notSeen.Count + " 件。場面をやり直す")
        $again = Get-AiRealizedOutput $Ctx
        $real = @{ lines = @(@($real.lines) + @($again.lines) | Select-Object -Unique); buffers = @(@($real.buffers) + @($again.buffers) | Select-Object -Unique) }
    }
}
foreach ($m in ($msgs | Sort-Object)) {
    if ($null -ne $real) {
        $hit = $false
        if ($m -like "nem LLM API key (*") {
            # 資格情報マネージャーの項目の名札: 実際に書くと利用者の保管庫に残るので実機では出せない。書き込みの関数の本文にあることだけ見る（唯一の静的な確かめ）
            $sec = Read-Utf8 (Join-Path $Ctx.Root "src\features\ai\Secrets.cpp")
            $hit = (Get-CppFunctionBody $sec "Secrets::write").Contains('L"nem LLM API key ("')
        } else { $hit = Test-AiMsgRealized $m $real.lines }
        Add (New-IfaceRec -Family $fam -Id ("msg:" + $m) -Attrs @{ inImpl = [string]$hit })
        continue
    }
    $frags = New-Object System.Collections.ArrayList
    foreach ($f0 in (Get-MessageFragments ($m -replace '^generate: ', ''))) { $f1 = $f0 -replace '^[:：]\s*', ''; if ($f1.Length -ge 3) { [void]$frags.Add($f1) } }   # 実行時に足す前置き（generate: ）と区切りの : は外して探す
    $ok = $frags.Count -gt 0
    foreach ($f in $frags) { if (-not $corpus.Contains($f) -and -not $corpus.Contains(($f -replace '^[\]\.\w\[]+\s', ''))) { $ok = $false; break } }   # 道筋（messages[0].toolCalls[].arguments など）を実行時に組み立てる文は、道筋の後ろの語で確かめる
    Add (New-IfaceRec -Family $fam -Id ("msg:" + $m) -Attrs @{ inImpl = [string]$ok })
}
foreach ($b in ($buffers | Sort-Object)) {
    $hasBuf = if ($null -ne $real) { $real.buffers -contains $b } else { $corpus.Contains('L"' + $b + '"') }
    Add (New-IfaceRec -Family $fam -Id ("buffer:" + $b) -Attrs @{ inImpl = [string]$hasBuf })
}

# 組の ctx・状態の鍵
foreach ($c in $presetCtx) { if ($aiCmd -match ('\{L"' + $c + '",\s*Value::string')) { Add (New-IfaceRec -Family $fam -Id ("presetctx:" + $c)) } }
$st = Get-CppFunctionBody $aiCmd "status"
foreach ($m in [regex]::Matches($st, 'L"(\w+)"')) { Add (New-IfaceRec -Family $fam -Id ("statuskey:" + $m.Groups[1].Value)) }

# 同梱の組 default のツール（実機が持つ ai-presets.js）と JS が無いときの組（AiCommands.cpp）
$presetFile = $null
foreach ($c in @((Join-Path (Split-Path $Ctx.Exe -Parent) "nem-resources\scripts\ai-presets.js"), (Join-Path $Ctx.Root "out\nem\nem-resources\scripts\ai-presets.js"), (Join-Path $Ctx.Root "resources\scripts\ai-presets.js"), (Join-Path $Ctx.Root "external\nem.mac\Resources\scripts\ai-presets.js"))) {
    if (Test-Path -LiteralPath $c) { $presetFile = $c; break }
}
if (-not $presetFile) { throw "同梱の ai-presets.js が見つからない（nem-resources\scripts か external\nem.mac\Resources\scripts）" }
$pj = Read-Utf8 $presetFile
$dm = [regex]::Match($pj, '(?s)name:\s*"default".*?tools:\s*\[(.*?)\]')
if (-not $dm.Success) { throw "ai-presets.js に default の tools が無い" }
$jsTools = @([regex]::Matches($dm.Groups[1].Value, '"([^"]+)"') | ForEach-Object { $_.Groups[1].Value })
foreach ($x in $jsTools) { Add (New-IfaceRec -Family $fam -Id ("preset-tool:default/" + $x)) }
$fb = [regex]::Match($aiCmd, '(?s)name == L"default"\)\s*\{[^}]*?p\.tools = \{(.*?)\};')
if (-not $fb.Success) { throw "AiCommands.cpp に JS が無いときの組の tools が無い" }
foreach ($m in [regex]::Matches($fb.Groups[1].Value, 'L"([^"]+)"')) { Add (New-IfaceRec -Family $fam -Id ("preset-tool:fallback/" + $m.Groups[1].Value)) }

# 定数
$mt = [regex]::Match($llm, 'Json::integer\((\d+)\)\)') ; if ($mt.Success -and $llm -match '"max_tokens", Json::integer\((\d+)\)') { Add (New-IfaceRec -Family $fam -Id "const:max_tokens" -Attrs @{ value = $Matches[1] }) }
$http = Read-Utf8 (Join-Path $Ctx.Root "src\features\ai\Http.h")
$to = [regex]::Match($http, 'timeoutSeconds\s*=\s*(\d+)')
if ($to.Success) { Add (New-IfaceRec -Family $fam -Id "const:request-timeout-sec" -Attrs @{ value = $to.Groups[1].Value }) }
Add (New-IfaceRec -Family $fam -Id "const:default-tool-count" -Attrs @{ value = [string]$jsTools.Count })

# ---------------------------------------------------------------- win の実機（偽の提供元。-Static では取らない）
if (-not $Ctx.Static) {
    # 偽の提供元への要求は、台本の固定の待ちだけでは負荷（ほかの nem・ビルド）で揺れる（#80: 前の提供元の AI がまだ走っていて ai が断られる・要求が届く前に台本が進む）。
    # 条件で待つ: 期待する要求（提供元ごとの oneshot・list・agent）が記録に揃うまで、揃わなかった提供元だけを別の台本で最大 3 回やり直す（待ちは回ごとに伸ばす）。
    $hostProv = @{ "localhost" = "ollama"; "api.anthropic.com" = "anthropic"; "api.openai.com" = "openai"; "api.x.ai" = "grok"; "generativelanguage.googleapis.com" = "gemini" }
    $interesting = New-Object System.Collections.Generic.HashSet[string]
    foreach ($n in $cells11.Keys) { foreach ($h in (Get-HeaderNamesFromText $cells11[$n].auth)) { [void]$interesting.Add($h) } }
    [void]$interesting.Add("content-type"); [void]$interesting.Add("anthropic-beta")
    # アプリの既定の提供元（llm.provider が無いときの提供元）: 提供元を省略して llm-list-models を呼び、一覧のバッファの見出し「# <提供元> のモデル」を読む
    $dpr = Invoke-AiFakeProbe $Ctx ("sleep 1500`n" + (Get-DriveEval 'nem.call("llm-list-models");1' 1500) + "sleep 800`ndump dp`n")
    $dpm = [regex]::Match($dpr.drive, '(?m)^\| # ([a-z]+) のモデル')
    Add (New-IfaceRec -Family $fam -Id "default-provider:app" -Attrs @{ value = $(if ($dpm.Success) { $dpm.Groups[1].Value } else { "<見出しが読めない>" }) })
    $seen = @{}
    $pending = @("ollama", "anthropic", "openai", "gemini", "grok")
    for ($attempt = 1; $attempt -le 4 -and $pending.Count -gt 0; $attempt++) {
        $scale = [Math]::Min($attempt, 3)
        $js = New-Object System.Text.StringBuilder
        [void]$js.Append("sleep $(1500 * $scale)`n")
        foreach ($n in $pending) {
            [void]$js.Append((Get-DriveEval ('nem.call("switch-to-buffer",{name:"*o-' + $n + '*"});nem.insert("hi");nem.call("mark-whole-buffer");nem.call("llm",{provider:"' + $n + '"});1') (900 * $scale)))
            if ($n -ne "gemini") { [void]$js.Append((Get-DriveEval ('nem.call("ai",{task:"x",provider:"' + $n + '"});1') (1500 * $scale))) }
            [void]$js.Append((Get-DriveEval ('nem.call("llm-select-provider",{provider:"' + $n + '"});nem.call("llm-list-models");1') (900 * $scale)))
        }
        [void]$js.Append("sleep $(1500 * $scale)`n")
        $pr = Invoke-AiFakeProbe $Ctx $js.ToString()
        # 受けた要求 → 提供元・流れ
        foreach ($r in $pr.requests) {
            $m = [regex]::Match([string]$r.path, '^/([^/]+)(/.*)$')
            if (-not $m.Success -or -not $hostProv.ContainsKey($m.Groups[1].Value)) { continue }
            $prv = $hostProv[$m.Groups[1].Value]
            $path = $m.Groups[2].Value -replace '/models/[^/:]+:', '/models/<model>:'
            $keys = @(); $isAgent = $false
            if ($null -ne $r.body) { $keys = @($r.body.PSObject.Properties.Name | Sort-Object); $isAgent = $keys -contains "tools" }
            $flow = if ($r.method -eq "GET") { "list" } elseif ($isAgent) { "agent" } else { "oneshot" }
            $id = "req:" + $flow + ":" + $prv
            if ($seen.ContainsKey($id)) { continue }
            $seen[$id] = $true
            $hs = @($r.headers | Where-Object { $interesting.Contains($_) } | Sort-Object -Unique)
            Add (New-IfaceRec -Family $fam -Id $id -Attrs @{ method = $r.method; path = $path; headers = ($hs -join ","); bodyKeys = ($keys -join ",") })
        }
        $pending = @($pending | Where-Object {
            $n = $_
            -not ($seen.ContainsKey("req:oneshot:$n") -and $seen.ContainsKey("req:list:$n") -and ($n -eq "gemini" -or $seen.ContainsKey("req:agent:$n")))
        })
        if ($pending.Count -gt 0 -and $attempt -lt 4) { Write-Host ("[ai] 要求が揃わない提供元をやり直す（" + ($pending -join ",") + "。" + $attempt + " 回目）") }
    }
    # 実行時に組み立てる文言（ミニバッファの問い・結果）: 実機の出力（_aimsg.ps1 の場面。mb: の行・エコーの履歴）に雛形が現れるか
    foreach ($m in ($prompts | Sort-Object)) {
        Add (New-IfaceRec -Family $fam -Id ("rtmsg:" + $m) -Attrs @{ inImpl = [string](Test-AiMsgRealized $m $real.lines) })
    }
}
$out.ToArray()
