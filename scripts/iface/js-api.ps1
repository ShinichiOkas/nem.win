# 抽出器: JS API（種類 js-api）。仕様の側 = docs\spec\js-api.md（§3 の見出し・§4 の表・各 API の鍵の表・§3.12 の行の鍵）と ad1-commands.md の予定の API。
# 実機の側 = 台本で nem の中から Object.keys(nem)・Function.length・安全な呼び出しの戻り値の型を書き出させる（-Static のときは js\worker.js の宣言だけ）。
# 鍵の集合（defineMajorMode ほか）は、本体が読む鍵を src\core\NemApi.cpp・js\worker.js から静的に取る。
#   レコード: fn:<名前>（arity・ret）・value:<名前>（type・specVersion は value も）・key:<API>.<鍵>（有無だけ）・pkgrow:<鍵>（pos）
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_lib.ps1")
$fam = "js-api"
$out = New-Object System.Collections.ArrayList
$unex = New-Object System.Collections.ArrayList
function Add-Rec($r) { [void]$out.Add($r) }
function Add-Unex([string]$what) { [void]$out.Add((New-IfaceRec -Family ("_unextracted:" + $fam) -Id $what)) }

# 実機で戻り値の型を取る関数（副作用が隔離環境の中で済む物だけ）。ここに無い関数は ret を比べない（両側とも）
$probed = @("message", "insert", "point", "gotoChar", "bufferString", "bufferName", "lineText", "lineCount", "currentLine", "charCount", "lineStart",
            "setBufferText", "call", "commands", "keys", "bindKey", "getOption", "highlight", "addHook", "removeHook", "setTimeout", "clearTimeout",
            "clearAllTimers", "fileExists", "readFile", "packages", "features", "generate", "cancelGenerate")

function Split-Params([string]$s) {
    $s = $s.Replace("=>", [string][char]0x2192)
    $res = New-Object System.Collections.ArrayList
    $depth = 0; $cur = ""
    foreach ($ch in $s.ToCharArray()) {
        if ($ch -eq "(" -or $ch -eq "{" -or $ch -eq "[" -or $ch -eq "<") { $depth++ }
        elseif ($ch -eq ")" -or $ch -eq "}" -or $ch -eq "]" -or $ch -eq ">") { $depth-- }
        if ($ch -eq "," -and $depth -eq 0) { [void]$res.Add($cur.Trim()); $cur = "" } else { $cur += $ch }
    }
    if ($cur.Trim() -ne "") { [void]$res.Add($cur.Trim()) }
    , @($res)
}
function Norm-Ret([string]$r) {
    $r = ($r -replace "\s", "").Replace([string][char]92 + "|", "|")
    switch -regex ($r) {
        "^(void|–|-)?$" { return "void" }
        "^object\[\]$" { return "array" }
        "^Promise<.*>$" { return "promise" }
        default { return $r }
    }
}
# 表の最初の列の鍵（バッククォート内の語。「・」でつないだ複数も）。見出し $head の次の最初の表だけを読む
function Get-TableKeys([string[]]$lines, [string]$headRegex) {
    $keys = New-Object System.Collections.ArrayList
    $i = 0
    while ($i -lt $lines.Count -and $lines[$i] -notmatch $headRegex) { $i++ }
    if ($i -ge $lines.Count) { return $null }
    while ($i -lt $lines.Count -and $lines[$i] -notmatch "^\|") { $i++; if ($i -lt $lines.Count -and $lines[$i] -match "^#{1,4} " ) { return $null } }
    while ($i -lt $lines.Count -and $lines[$i] -match "^\|") {
        $c0 = ($lines[$i].Trim().Trim("|") -split "\|")[0]
        foreach ($m in [regex]::Matches($c0, "``([A-Za-z][A-Za-z0-9_]*)``")) { [void]$keys.Add($m.Groups[1].Value) }
        $i++
    }
    , @($keys)
}

if ($Party -eq "spec") {
    $text = Read-Utf8 (Join-Path $Ctx.Root "docs\spec\js-api.md")
    $lines = $text -split "\r?\n"
    $fnNames = @{}
    foreach ($l in $lines) {
        if ($l -match '^#### `nem\.(\w+)\((.*)\)(?:: (.+))?`\s*$') {
            $name = $Matches[1]; $params = Split-Params $Matches[2]; $ret = $Matches[3]
            $a = @{ arity = $params.Count }
            if ($probed -contains $name -and -not $Ctx.Static) { $a.ret = Norm-Ret $ret }
            $fnNames[$name] = $true
            Add-Rec (New-IfaceRec -Family $fam -Id ("fn:" + $name) -Attrs $a)
        } elseif ($l -match '^#### `nem\.(\w+): (\w+)`\s*$') {
            $a = @{ type = $Matches[2] }
            if ($Matches[1] -eq "specVersion") {
                $m = [regex]::Match($text, '共通仕様の版（[^。]*）。\*\*いまは `"([0-9.]+)"`')
                if ($m.Success) { $a.value = $m.Groups[1].Value } else { Add-Unex "specVersion の値（§3.12 の「いまは `"x.y`"」）が読めない" }
            }
            Add-Rec (New-IfaceRec -Family $fam -Id ("value:" + $Matches[1]) -Attrs $a)
        }
    }
    # ad1-commands.md の予定の API（実装に無くても欠けと数えない。あれば引数の数を比べる）
    $ad1 = Read-Utf8 (Join-Path $Ctx.Root "docs\spec\ad1-commands.md")
    foreach ($m in [regex]::Matches($ad1, '`nem\.(defineKeymap)\(([^`]*)\)`')) {
        if (-not $fnNames.ContainsKey($m.Groups[1].Value)) { Add-Rec (New-IfaceRec -Family $fam -Id ("fn:" + $m.Groups[1].Value) -Attrs @{ arity = (Split-Params $m.Groups[2].Value).Count } -Planned) }
    }
    # §4 の表と §3 の見出しの整合（仕様の内部の食い違いは仕様の側の取りこぼしとして出す）
    $tbl = New-Object System.Collections.ArrayList
    $inTbl = $false
    foreach ($l in $lines) {
        if ($l -match "^## 4\. ") { $inTbl = $true; continue }
        if ($inTbl -and $l -match "^## ") { break }
        if ($inTbl -and $l -match '^\| `(\w+)(?:\(.*\))?`(?:（値）)? \|') { [void]$tbl.Add($Matches[1]) }
    }
    foreach ($n in $tbl) { if (-not $fnNames.ContainsKey($n) -and $n -ne "platform" -and $n -ne "specVersion") { Add-Unex "§4 の表にあって §3 の見出しに無い: $n" } }
    foreach ($n in $fnNames.psbase.Keys) { if ($tbl -notcontains $n) { Add-Unex "§3 の見出しにあって §4 の表に無い: $n" } }
    $m = [regex]::Match($text, "## 4\. 関数の一覧（(\d+) 個")
    if (-not $m.Success -or [int]$m.Groups[1].Value -ne $fnNames.Count) { Add-Unex ("§4 の見出しの関数の数（{0}）と §3 の見出しの数（{1}）が違う" -f $m.Groups[1].Value, $fnNames.Count) }
    # 各 API の鍵
    $keySpecs = @(
        @{ api = "defineMajorMode"; head = '^#### `nem\.defineMajorMode' }
        @{ api = "defineMinorMode"; head = '^#### `nem\.defineMinorMode' }
        @{ api = "defineOption"; head = '^#### `nem\.defineOption' }
        @{ api = "setFace"; head = '^#### `nem\.setFace' }
        @{ api = "generate"; head = '^#### `nem\.generate' }
    )
    foreach ($ks in $keySpecs) {
        $keys = Get-TableKeys $lines $ks.head
        if ($null -eq $keys -or $keys.Count -eq 0) { Add-Unex "鍵の表が読めない: $($ks.api)"; continue }
        foreach ($k in $keys) { Add-Rec (New-IfaceRec -Family $fam -Id ("key:" + $ks.api + "." + $k)) }
    }
    # setFace の鍵の表は fg・bg と「bold・italic・underline・strike」の行（第 1 列に複数）
    $m = [regex]::Match($text, "(?s)#### ``nem\.packages\(\): object\[\]``.*?行の鍵（この順。\*\*必須\*\*）:(.*?)\r?\n")
    if ($m.Success) {
        $pos = 0
        foreach ($t in [regex]::Matches($m.Groups[1].Value, "``([a-z]+)``")) { Add-Rec (New-IfaceRec -Family $fam -Id ("pkgrow:" + $t.Groups[1].Value) -Attrs @{ pos = $pos }); $pos++ }
    } else { Add-Unex "nem.packages() の行の鍵（§3.12）が読めない" }
    $out.ToArray(); return
}

# ---- win
function Get-Body([string]$src, [string]$startRegex) {
    $m = [regex]::Match($src, $startRegex)
    if (-not $m.Success) { return $null }
    $rest = $src.Substring($m.Index + $m.Length)
    $n = [regex]::Match($rest, "(?m)^  (?:void|Value|std::|bool|Result|js::|[A-Za-z:<>]+ )[^\r\n]*\)[^\r\n]*\{\s*$")
    if ($n.Success) { $rest.Substring(0, $n.Index) } else { $rest }
}
$js = Read-Utf8 (Join-Path $Ctx.Root "js\worker.js")
$api = Read-Utf8 (Join-Path $Ctx.Root "src\core\NemApi.cpp")
$fns = @{}      # 名前 -> arity
$types = @{}    # 名前 -> ret（実機のみ）
$values = @{}
if ($Ctx.Static) {
    $blk = [regex]::Match($js, "(?s)\n  nem = \{(.*?)\n  \};")
    if (-not $blk.Success) { throw "worker.js の nem = {…} が見つからない" }
    foreach ($l in ($blk.Groups[1].Value -split "\r?\n")) {
        if ($l -match "^    (\w+): function \(([^)]*)\)") { $fns[$Matches[1]] = (Split-Params $Matches[2]).Count }
        elseif ($l -match '^    (\w+): voidSS\(') { $fns[$Matches[1]] = 2 }
        elseif ($l -match '^    (\w+): voidS\(') { $fns[$Matches[1]] = 1 }
        elseif ($l -match '^    (\w+): call0\(') { $fns[$Matches[1]] = 0 }
        elseif ($l -match '^    (generate|cancelGenerate): (generate|cancelGenerate),') {
            $m = [regex]::Match($js, "function " + $Matches[1] + "\(([^)]*)\)"); $fns[$Matches[1]] = (Split-Params $m.Groups[1].Value).Count
        }
        elseif ($l -match '^    (packages|features): call0') { $fns[$Matches[1]] = 0 }
    }
    $values["platform"] = @{ type = "string" }
    if ($js -match 'defineProperty\(nem, "specVersion"') {
        # docs\spec\VERSION をビルド時に埋め込んだ NEM_SPEC_VERSION（CMakeLists.txt）。ソース側の確かめは VERSION の値と同じであること
        $values["specVersion"] = @{ type = "string"; value = (Read-Utf8 (Join-Path $Ctx.Root "docs\spec\VERSION")).Trim() }
    }
} else {
    # 実機: 台本で書き出させる
    $dump = Join-Path $Ctx.OutDir "js-api-dump.json"
    if (Test-Path -LiteralPath $dump) { Remove-Item -LiteralPath $dump }
    $dumpJs = @'
(function () {
  var out = {fns: {}, values: {}, ret: {}};
  var names = Object.keys(nem);
  names.forEach(function (k) {
    var v; try { v = nem[k]; } catch (e) { v = undefined; }
    if (typeof v === "function") out.fns[k] = {length: v.length};
    else out.values[k] = {type: typeof v, value: (k === "specVersion" ? v : null)};
  });
  function ty(v) { if (v === null) return "null"; if (v === undefined) return "void"; if (Array.isArray(v)) return "array"; if (typeof Promise !== "undefined" && v instanceof Promise) return "promise"; return typeof v; }
  var probes = {
    message: function () { return nem.message("x"); }, insert: function () { return nem.insert(""); }, point: function () { return nem.point(); },
    gotoChar: function () { return nem.gotoChar(0); }, bufferString: function () { return nem.bufferString(); }, bufferName: function () { return nem.bufferName(); },
    lineText: function () { return nem.lineText(0); }, lineCount: function () { return nem.lineCount(); }, currentLine: function () { return nem.currentLine(); },
    charCount: function () { return nem.charCount("a"); }, lineStart: function () { return nem.lineStart(0); },
    setBufferText: function () { return nem.setBufferText("*probe*", "x"); }, call: function () { return nem.call("pwd"); },
    commands: function () { return nem.commands(); }, keys: function () { return nem.keys(""); }, bindKey: function () { return nem.bindKey("", ""); },
    getOption: function () { return nem.getOption("tab-width"); }, highlight: function () { return nem.highlight("a", "c"); },
    addHook: function () { return nem.addHook("apidiff-probe-hook", "p", function () {}); }, removeHook: function () { return nem.removeHook("apidiff-probe-hook", "p"); },
    setTimeout: function () { var id = nem.setTimeout(function () {}, 100000); out.timerId = id; return id; },
    clearTimeout: function () { return nem.clearTimeout(out.timerId || 0); }, clearAllTimers: function () { return nem.clearAllTimers(); },
    fileExists: function () { return nem.fileExists("/nonexistent-apidiff"); }, readFile: function () { return nem.readFile("/nonexistent-apidiff"); },
    packages: function () { var p = nem.packages(); out.packagesRowKeys = p.length > 0 ? Object.keys(p[0]) : null; return p; },
    features: function () { return nem.features(); },
    generate: function () { var p = nem.generate({}); p.catch(function () {}); return p; }, cancelGenerate: function () { return nem.cancelGenerate("apidiff-probe"); }
  };
  Object.keys(probes).forEach(function (k) { try { out.ret[k] = ty(probes[k]()); } catch (e) { out.ret[k] = "ERR " + String(e); } });
  var json = JSON.stringify(out).replace(/[\u0080-￿]/g, function (c) { return "\\u" + ("0000" + c.charCodeAt(0).toString(16)).slice(-4); });
  nem.setBufferText("*apidump*", json);
  nem.call("switch-to-buffer", {name: "*apidump*"});
  nem.call("write-file", {path: "__DUMP__"});
})();
'@.Replace("__DUMP__", $dump.Replace("\", "/"))
    $gen = Join-Path $Ctx.OutDir "js-api-script"
    New-Item -ItemType Directory -Force -Path $gen | Out-Null
    $script = [ordered]@{ name = "js-api-dump"; setup = @{ files = [ordered]@{ "dump.js" = $dumpJs } }; steps = @(@{ call = "load-file"; args = @{ path = "dump.js" } }, @{ sleep = 100 }) }
    [System.IO.File]::WriteAllText((Join-Path $gen "js-api-dump.json"), ($script | ConvertTo-Json -Depth 8), $script:Utf8)
    $null = & (Join-Path $Ctx.Root "scripts\conformance.ps1") -Exe $Ctx.Exe -ScriptDir $gen -SkipRegistry -Out (Join-Path $Ctx.OutDir "js-api-run") 6>&1 2>&1
    if (-not (Test-Path -LiteralPath $dump)) { throw "実機の列挙が出力されない（$dump）。台本の実行器が失敗した" }
    $d = ConvertFrom-Json (Read-Utf8 $dump)
    foreach ($p in $d.fns.PSObject.Properties) { $fns[$p.Name] = [int]$p.Value.length }
    foreach ($p in $d.values.PSObject.Properties) { $values[$p.Name] = @{ type = $p.Value.type; value = $p.Value.value } }
    foreach ($p in $d.ret.PSObject.Properties) { $types[$p.Name] = [string]$p.Value }
    $script:packagesRowKeys = $d.packagesRowKeys
}
# 戻り値の型: 仕様が any なら何でも any、a|b の和なら実際の型がその 1 つであれば和の表記に寄せる（仕様の型の意味どおりの比べ方）
$specRet = @{}
foreach ($l in ((Read-Utf8 (Join-Path $Ctx.Root "docs\spec\js-api.md")) -split "?
")) {
    if ($l -match '^#### `nem\.(\w+)\((.*)\)(?:: (.+))?`\s*$') { $specRet[$Matches[1]] = Norm-Ret $Matches[3] }
}
foreach ($n in ($fns.psbase.Keys | Sort-Object)) {
    $a = @{ arity = $fns[$n] }
    if ($types.ContainsKey($n)) {
        $t = $types[$n]
        if ($specRet.ContainsKey($n)) {
            $sr = $specRet[$n]
            if ($sr -eq "any" -and $t -notmatch "^ERR") { $t = "any" }
            elseif ($sr.Contains("|") -and ($sr.Split("|") -contains $t)) { $t = $sr }
        }
        $a.ret = $t
    }
    Add-Rec (New-IfaceRec -Family $fam -Id ("fn:" + $n) -Attrs $a)
}
foreach ($n in ($values.psbase.Keys | Sort-Object)) {
    $a = @{ type = $values[$n].type }
    if ($n -eq "specVersion" -and $values[$n].value) { $a.value = $values[$n].value }
    Add-Rec (New-IfaceRec -Family $fam -Id ("value:" + $n) -Attrs $a)
}
# 本体が読む鍵（静的）
function Add-Keys([string]$apiName, [string]$body, [string[]]$extra) {
    if ($null -eq $body) { throw "NemApi.cpp に $apiName の本体が見つからない" }
    $ks = @{}
    foreach ($m in [regex]::Matches($body, '(?:get|flag)\(L"(\w+)"\)')) { $ks[$m.Groups[1].Value] = $true }
    foreach ($e in $extra) { $ks[$e] = $true }
    foreach ($k in ($ks.psbase.Keys | Sort-Object)) { Add-Rec (New-IfaceRec -Family $fam -Id ("key:" + $apiName + "." + $k)) }
}
Add-Keys "defineMajorMode" (Get-Body $api "void defineMajorMode\(const Value& spec\) \{") @()
Add-Keys "defineMinorMode" (Get-Body $api "void defineMinorMode\(const Value& spec\) \{") @()
Add-Keys "defineOption" (Get-Body $api "void defineOption\(const Value& spec\) \{") @()
Add-Keys "setFace" (Get-Body $api "void setFace\(const std::wstring& name, const Value& spec\) \{") @()
$gk = [regex]::Match($js, 'const GEN_KEYS = \[([^\]]*)\]')
if (-not $gk.Success) { throw "worker.js の GEN_KEYS が見つからない" }
foreach ($m in [regex]::Matches($gk.Groups[1].Value, '"(\w+)"')) { Add-Rec (New-IfaceRec -Family $fam -Id ("key:generate." + $m.Groups[1].Value)) }
# nem.packages() の行の鍵（実機のみ。-Static では取れないので spec 側も出さない扱い: 静的は Packages.cpp の packageValue から）
$pv = [regex]::Match($api, '(?s)Value packageValue\(.*?\n\}')
if ($pv.Success) {
    $pos = 0
    $ret = $pv.Value.Substring($pv.Value.IndexOf("return Value::obj("))
    foreach ($m in [regex]::Matches($ret, '\{L"(\w+)", ')) { Add-Rec (New-IfaceRec -Family $fam -Id ("pkgrow:" + $m.Groups[1].Value) -Attrs @{ pos = $pos }); $pos++ }
}
$out.ToArray()
