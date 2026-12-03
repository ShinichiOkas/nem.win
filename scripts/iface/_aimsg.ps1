# ai 抽出器の「実機が実際に出す文言」の取り方（dot-source して使う。-Static では使わない）。
#   仕様（ai.md・generate.md）の文言の雛形が、実機の出力のどこかに実際に現れるかを見る。ソースの断片の存在では見ない。
#   実機の出力 = nem --drive（隔離環境・偽の提供元 127.0.0.1 だけ・クラウドの LLM は呼ばない）が出した
#     *Messages*（エコーの全履歴）・*AI*・*Generate*・*LLM Models*・JS の誤り／拒否（nem.call・nem.generate の結果）・ミニバッファの問い（mb:）・
#     偽の提供元が受けた要求の中の文字列（ツールの結果に入る ERROR: …・…（N 文字のうち 8000 文字））・nem-agent の標準出力・llm.json の鍵。
#   場面は run 単位（鍵あり・鍵なし・つながらない・保管庫・nem-agent）に分け、run ごとに偽の提供元の返事の列を持つ（列の順に消費するので run を小さく保つ）。
#   照合: 雛形の <…>・… を任意の文字列にした正規表現が、出力の 1 行のどこかに当たること（雛形が他の文の一部として出る文言もあるので行頭・行末には固定しない）。
. (Join-Path $PSScriptRoot "_drive.ps1")
$ErrorActionPreference = "Stop"

# ---------------------------------------------------------------- 照合
function ConvertTo-AiMsgRegex([string]$Template) {
    $t = $Template.Trim()
    $parts = [regex]::Split($t, '<[^<>]*>|…')
    ($parts | ForEach-Object { [regex]::Escape($_) }) -join '.*?'
}
function Test-AiMsgRealized([string]$Template, [string[]]$Lines) {
    $rx = ConvertTo-AiMsgRegex $Template
    if ($rx -eq "" -or $rx -eq '.*?') { return $false }
    foreach ($l in $Lines) { if ([regex]::IsMatch($l, $rx)) { return $true } }
    $false
}

# ---------------------------------------------------------------- 偽の提供元
function Start-AiFake([hashtable]$Ctx, [string]$Dir, $Replies) {
    $log = Join-Path $Dir "requests.jsonl"; $portFile = Join-Path $Dir "port.txt"; $repliesFile = Join-Path $Dir "replies.json"
    foreach ($f in $log, $portFile) { if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f } }
    [System.IO.File]::WriteAllText($repliesFile, ($Replies | ConvertTo-Json -Depth 12), (New-Object System.Text.UTF8Encoding($false)))
    $py = Join-Path $Ctx.Root "tests\generate\fake\fake_provider.py"
    $proc = Start-Process -FilePath "python" -ArgumentList "-I", "`"$py`"", "`"$repliesFile`"", "`"$log`"", "`"$portFile`"" -PassThru -WindowStyle Hidden
    $until = (Get-Date).AddSeconds(20); $port = ""
    while ((Get-Date) -lt $until) {
        try { $port = [System.IO.File]::ReadAllText($portFile).Trim() } catch { $port = "" }
        if ($port -match '^\d+$') {
            $tcp = New-Object System.Net.Sockets.TcpClient
            try { $tcp.Connect("127.0.0.1", [int]$port); break } catch { $port = "" } finally { $tcp.Close() }
        }
        Start-Sleep -Milliseconds 100
    }
    if (-not $port) { try { $proc.Kill() } catch {}; throw "偽の提供元が立ち上がらない（ポートのファイルか接続）" }
    @{ proc = $proc; port = $port; log = $log }
}
function Stop-AiFake($F) { if ($F -and $F.proc -and -not $F.proc.HasExited) { try { $F.proc.Kill(); [void]$F.proc.WaitForExit(5000) } catch {} } }
# 偽の提供元が受けた要求の JSON の文字列の葉（行に割る）
function Get-AiJsonStrings($Node, [System.Collections.ArrayList]$Into) {
    if ($null -eq $Node) { return }
    if ($Node -is [string]) { [void]$Into.Add($Node); return }
    if ($Node -is [System.Collections.IEnumerable]) { foreach ($x in $Node) { Get-AiJsonStrings $x $Into }; return }
    if ($Node -is [pscustomobject]) { foreach ($p in $Node.PSObject.Properties) { Get-AiJsonStrings $p.Value $Into } }
}
function Read-AiFakeStrings($F) {
    $res = New-Object System.Collections.ArrayList
    if (-not $F -or -not (Test-Path -LiteralPath $F.log)) { return @() }
    $fs = $null
    for ($t = 0; $t -lt 50 -and -not $fs; $t++) {
        try { $fs = New-Object System.IO.FileStream($F.log, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, ([System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete)) } catch { Start-Sleep -Milliseconds 100 }
    }
    if (-not $fs) { throw "偽の提供元の記録が開けない: $($F.log)" }
    $sr = New-Object System.IO.StreamReader($fs, (New-Object System.Text.UTF8Encoding($false)))
    try { $text = $sr.ReadToEnd() } finally { $sr.Dispose() }
    foreach ($l in ($text -split "`n")) { if ($l.Trim()) { $o = ConvertFrom-Json $l; if ($o.body -and $o.body.messages) { Get-AiJsonStrings $o.body.messages $res } } }   # ツールの定義（説明文）は拾わず、会話の発言（ツールの結果を含む）だけ
    @($res)
}

# ---------------------------------------------------------------- JS の台本
# 台本の JS は 1 行（M-: に打つ）。T = 同期の呼び出し（戻り値・誤りの文・その時のエコー）、TP = nem.generate の Promise（解決・拒否の文）。D = 最後に全部を集める
$script:AiPrelude = 'globalThis.CAP=[];globalThis.P=function(i,k,t){CAP.push([i,k,String(t)])};' +
    'globalThis.T=function(i,f){try{var r=f();P(i,"ret",typeof r==="string"?r:JSON.stringify(r))}catch(e){P(i,"err",e&&e.message)};try{P(i,"echo",nem.call("current-message"))}catch(e){}};' +
    'globalThis.TP=function(i,f){try{f().then(function(r){P(i,"ok",JSON.stringify(r))},function(e){P(i,"rej",e&&e.message)})}catch(e){P(i,"err",e&&e.message)}};' +
    'globalThis.D=function(){var o={cap:CAP,buf:{},list:""};try{o.list=JSON.stringify(nem.call("buffer-list"))}catch(e){};' +
    '["*Messages*","*AI*","*LLM Models*","*Generate*"].forEach(function(n){try{nem.call("switch-to-buffer",{name:n});o.buf[n]=nem.bufferString()}catch(e){o.buf[n]=null}});return o};1'

$script:AiKeyEnvs = @("ANTHROPIC_API_KEY", "OPENAI_API_KEY", "GEMINI_API_KEY", "GOOGLE_API_KEY", "XAI_API_KEY", "GROK_API_KEY")

# 1 つの場面を走らせて、出力の行の集合を返す。$Steps: JS の文字列、または @{ js; sleep }・@{ lines = @("key …", …) }（台本の行をそのまま）
#   $Endpoint: fake（偽の提供元）・closed（つながらないポート）・none（NEM_TEST_AI_ENDPOINT なし＝保管庫を本物にする場面専用）
function Invoke-AiRun([hashtable]$Ctx, [string]$Name, [object[]]$Steps, $Replies = $null, [string]$Endpoint = "fake", [bool]$Keys = $true) {
    $dir = New-IfaceHome $Ctx ("aimsg-" + $Name)
    $res = Join-Path $dir "res.json"; $slash = $res.Replace([string][char]92, "/")
    if (Test-Path -LiteralPath $res) { Remove-Item -LiteralPath $res -Force }
    $fake = $null
    $saved = @{}
    try {
        if ($Endpoint -eq "fake") { $fake = Start-AiFake $Ctx $dir $(if ($Replies) { $Replies } else { @{} }) }
        $envs = @{}
        if ($Endpoint -eq "fake") { $envs["NEM_TEST_AI_ENDPOINT"] = "http://127.0.0.1:" + $fake.port }
        elseif ($Endpoint -eq "closed") { $envs["NEM_TEST_AI_ENDPOINT"] = "http://127.0.0.1:1" }
        else { $envs["NEM_TEST_AI_ENDPOINT"] = $null }
        foreach ($k in $script:AiKeyEnvs) { $envs[$k] = $(if ($Keys) { "k" } else { $null }) }
        foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
        $lines = New-Object System.Collections.ArrayList
        [void]$lines.Add("dump")
        $js = { param([string]$s, [int]$ms) [void]$lines.Add("key M-:"); [void]$lines.Add("type " + $s); [void]$lines.Add("key RET"); [void]$lines.Add("sleep $ms") }
        & $js $script:AiPrelude 500
        foreach ($s in $Steps) {
            if ($s -is [string]) { & $js $s 700 }
            elseif ($s.ContainsKey("lines")) { foreach ($x in $s.lines) { [void]$lines.Add($x) } }
            else { & $js $s.js $(if ($s.sleep) { [int]$s.sleep } else { 700 }) }
        }
        & $js ("var o=D();nem.call(" + '"switch-to-buffer"' + ",{name:" + '"*scratch*"' + "});nem.setBufferText(" + '"*scratch*"' + ",JSON.stringify(o));nem.call(" + '"write-file"' + ",{path:" + '"' + $slash + '"' + "});1") 800
        [void]$lines.Add("dump")
        $text = Invoke-IfaceDrive $Ctx $dir @($lines)
        if (-not (Test-Path -LiteralPath $res)) { throw "場面 $Name の結果が書かれない（台本が途中で止まった）" }
        $o = ConvertFrom-Json (Read-Utf8 $res)
        $all = New-Object System.Collections.ArrayList
        foreach ($c in @($o.cap)) { [void]$all.Add([string]$c[2]) }
        foreach ($p in $o.buf.PSObject.Properties) { if ($null -ne $p.Value) { [void]$all.Add([string]$p.Value) } }
        foreach ($m in [regex]::Matches($text, '(?m)^(?:mb|echo): (.*)$')) { [void]$all.Add($m.Groups[1].Value) }
        foreach ($s in (Read-AiFakeStrings $fake)) { [void]$all.Add($s) }
        $keysOut = @()
        foreach ($f in @(Get-ChildItem -LiteralPath $dir -Recurse -Filter llm.json -File -ErrorAction SilentlyContinue)) {
            try { $j = ConvertFrom-Json (Read-Utf8 $f.FullName); foreach ($p in $j.PSObject.Properties) { $keysOut += $p.Name; [void]$all.Add($p.Name) } } catch {}
        }
        $lns = New-Object System.Collections.ArrayList
        foreach ($s in $all) { foreach ($l in ($s -split "\r?\n")) { $t = $l.Trim(); if ($t) { [void]$lns.Add($t) } } }
        $bufNames = @(); foreach ($p in $o.buf.PSObject.Properties) { if ($null -ne $p.Value -and [string]$o.list -like ('*"' + $p.Name + '"*')) { $bufNames += $p.Name } }
        @{ lines = @($lns); buffers = $bufNames; dir = $dir }
    } finally {
        Stop-AiFake $fake
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    }
}

# nem-agent を隔離環境で走らせ、標準出力を返す（偽の提供元。クラウドは呼ばない）
function Invoke-AiAgentRun([hashtable]$Ctx, [string]$Name, [string[]]$ArgList, $Replies) {
    $dir = New-IfaceHome $Ctx ("aimsg-" + $Name)
    $agent = Join-Path (Split-Path $Ctx.Exe -Parent) "nem-agent.exe"
    if (-not (Test-Path -LiteralPath $agent)) { throw "nem-agent.exe が無い: $agent" }
    $fake = $null; $saved = @{}
    $outFile = Join-Path $dir "agent-stdout.txt"
    if (Test-Path -LiteralPath $outFile) { Remove-Item -LiteralPath $outFile -Force }
    try {
        $fake = Start-AiFake $Ctx $dir $Replies
        $envs = @{ NEM_HOME = (Join-Path $dir "home"); USERPROFILE = $dir; LOCALAPPDATA = (Join-Path $dir "local"); NEM_NO_SHELL_REGISTER = "1"; NEM_NO_CLIPBOARD = "1"
            NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1"; NEM_TEST_AI_ENDPOINT = ("http://127.0.0.1:" + $fake.port) }
        foreach ($k in $script:AiKeyEnvs) { $envs[$k] = "k" }
        . (Join-Path (Split-Path $PSScriptRoot -Parent) "lock.ps1")
        $lock = Enter-NemLock
        try {
            foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
            $a = @(('"' + $dir + '"')) + $ArgList
            $p = Start-Process -FilePath $agent -ArgumentList $a -WorkingDirectory $dir -PassThru -WindowStyle Hidden -RedirectStandardOutput $outFile
            $null = $p.Handle
            if (-not $p.WaitForExit(180000)) { $p.Kill(); $p.WaitForExit(5000) | Out-Null; throw "nem-agent が 180 秒で終わらない" }
        } finally {
            Exit-NemLock $lock
        }
        $bytes = [System.IO.File]::ReadAllBytes($outFile)
        $text = (New-Object System.Text.UTF8Encoding($false)).GetString($bytes)
        $lns = @(); foreach ($l in ($text -split "\r?\n")) { $t = $l.Trim(); if ($t) { $lns += $t } }
        @{ lines = $lns }
    } finally {
        Stop-AiFake $fake
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    }
}

# ---------------------------------------------------------------- 場面（偽の提供元の返事の列は場面ごと。先頭から順に消費される）
function New-OllamaChat([string]$Content) { @{ body = @{ message = @{ role = "assistant"; content = $Content }; done = $true } } }
function New-OllamaTools($Calls) {
    @{ body = @{ message = @{ role = "assistant"; content = ""; tool_calls = @($Calls | ForEach-Object { @{ function = @{ name = $_.name; arguments = $_.args } } }) }; done = $true } }
}
function Get-AiMsgScenes() {
    $scenes = @()
    # 1. M-x ai（鍵あり）: ツールの結果の 5 通り・失敗・拒否・走っている最中・誤り・組
    $scenes += @{ name = "agent"; endpoint = "fake"; keys = $true
        replies = [ordered]@{
            "/localhost/api/chat" = @(
                (New-OllamaTools @(@{ name = "buffer-lines"; args = @{ start = 1; count = 5 } }, @{ name = "zzz-none"; args = @{} }, @{ name = "llm-set-api-key"; args = @{} },
                    @{ name = "buffer-lines"; args = @{ start = 1.5 } }, @{ name = "replace-text"; args = @{ old = "qqqq"; new = "x" } })),
                (New-OllamaChat "ok"),
                @{ status = 500; body = @{ error = @{ message = "boom" } } },
                @{ hold = $true; body = @{} })
            "/api.anthropic.com/v1/messages" = @(@{ body = @{ content = @(); stop_reason = "refusal" } })
        }
        steps = @(
            'T("big",function(){nem.setBufferText("*scratch*","x".repeat(9000));nem.call("switch-to-buffer",{name:"*scratch*"});return 1})',
            @{ js = 'T("ai1",function(){return nem.call("ai",{task:"go",provider:"ollama",model:"fake-model"})})'; sleep = 7000 },
            @{ js = 'T("ai2",function(){return nem.call("ai",{task:"go",provider:"ollama",model:"fake-model"})})'; sleep = 3000 },
            @{ js = 'T("ai3",function(){return nem.call("ai",{task:"r",provider:"anthropic",model:"m"})})'; sleep = 3000 },
            @{ js = 'T("hold",function(){return nem.call("ai",{task:"hold",provider:"ollama",model:"fake-model"})})'; sleep = 1200 },
            'T("again",function(){return nem.call("ai",{task:"again",provider:"ollama",model:"fake-model"})})',
            'T("stop",function(){return nem.call("ai-stop")})',
            'T("stop2",function(){return nem.call("ai-stop")})',
            'T("e1",function(){return nem.call("ai",{task:" ",provider:"ollama",model:"m"})})',
            'T("e2",function(){return nem.call("ai",{task:"x",provider:"zzz",model:"m"})})',
            'T("e3",function(){return nem.call("ai",{task:"x",provider:"gemini",model:"m"})})',
            'T("e4",function(){return nem.call("ai",{task:"x",provider:"apple",model:"m"})})',
            'T("e5",function(){return nem.call("ai",{task:"x",provider:"ollama",model:"m",preset:"nope"})})',
            'T("p1",function(){return nem.defineAIPreset({name:"a"})})',
            'T("p2",function(){return nem.defineAIPreset({name:"a",tools:[],system:1})})',
            'T("p3",function(){nem.defineAIPreset({name:"badsys",tools:[],system:function(){return 1}});return nem.call("ai",{task:"x",provider:"ollama",model:"m",preset:"badsys"})})',
            'T("redo",function(){return nem.call("redo")})'
        ) }
    # 2. M-x llm・llm-select-provider・llm-list-models・llm-set-model・llm-set-api-key（鍵あり）
    $mark = 'nem.setBufferText("*scratch*","hello");nem.call("switch-to-buffer",{name:"*scratch*"});nem.call("mark-whole-buffer");'
    $scenes += @{ name = "llm"; endpoint = "fake"; keys = $true
        replies = [ordered]@{
            "/localhost/api/chat" = @((New-OllamaChat "HELLO"), @{ status = 500; body = @{ error = @{ message = "boom" } } })
            "/localhost/api/tags" = @(@{ body = @{ models = @(@{ name = "fake-model" }) } }, @{ body = @{ models = @(@{ name = "fake-model" }) } })
        }
        steps = @(
            @{ js = ('T("l1",function(){' + $mark + 'return nem.call("llm",{provider:"ollama"})})'); sleep = 2500 },
            @{ js = ('T("l2",function(){' + $mark + 'return nem.call("llm",{provider:"ollama"})})'); sleep = 2500 },
            ('T("l3",function(){' + $mark + 'return nem.call("llm",{provider:"zzz"})})'),
            'T("sp1",function(){return nem.call("llm-select-provider",{provider:"zzz"})})',
            'T("sp2",function(){return nem.call("llm-select-provider",{provider:"ollama",model:"fake-model"})})',
            @{ js = 'T("lm",function(){return nem.call("llm-list-models")})'; sleep = 2500 },
            'T("sp3",function(){return nem.call("llm-select-provider",{provider:"anthropic"})})',
            'T("sp4",function(){return nem.call("llm-select-provider",{provider:"ollama"})})',
            @{ lines = @("key M-x", "type llm-set-api-key", "key RET", "dump rt1", "type ollama", "key RET", "dump rt2",
                "key M-x", "type llm-set-api-key", "key RET", "type anthropic", "key RET", "dump rt3", "type secret", "key RET", "dump rt4",
                "key M-x", "type llm-set-api-key", "key RET", "type anthropic", "key RET", "key RET", "dump rt5",
                "key M-x", "type llm-select-provider", "key RET", "dump rt6", "key C-g",
                "key M-x", "type llm-set-model", "key RET", "sleep 2500", "dump rt7", "key C-g") }
        ) }
    # 3. nem.generate（鍵あり）: 入口の検査・設定・提供元・上限・取り消し・モデル未決定
    $um = '[{role:"user",content:"x"}]'
    $scenes += @{ name = "generate"; endpoint = "fake"; keys = $true
        replies = [ordered]@{
            "/localhost/api/chat" = @((New-OllamaChat "ok"), @{ hold = $true; body = @{} }, @{ hold = $true; body = @{} }, @{ hold = $true; body = @{} }, @{ hold = $true; body = @{} }, @{ hold = $true; body = @{} })
            "/localhost/api/tags" = @(@{ body = @{ models = @() } })
        }
        steps = @(
            'TP("g1",function(){return nem.generate(5)})',
            'TP("g2",function(){return nem.generate({zz:1})})',
            ('TP("g3",function(){return nem.generate({messages:' + $um + ',maxTokens:"a"})})'),
            ('TP("g4",function(){return nem.generate({messages:' + $um + ',tools:[1]})})'),
            'TP("g5",function(){return nem.generate({provider:"ollama"})})',
            'TP("g6",function(){return nem.generate({messages:[]})})',
            'TP("g7",function(){return nem.generate({messages:[5]})})',
            'TP("g8",function(){return nem.generate({messages:[{role:"assistant",content:"x"}]})})',
            'TP("g9",function(){return nem.generate({messages:[{role:"user",content:"a"},{role:"assistant",content:"",toolCalls:[{id:"1",name:"n",arguments:{x:function(){}}}]},{role:"tool",content:"r",toolCallId:"1",name:"n"}]})})',
            'T("jg0",function(){return nem.setOption("js-generate",false)})',
            ('TP("g10",function(){return nem.generate({provider:"ollama",model:"fake-model",messages:' + $um + '})})'),
            'T("jg1",function(){return nem.setOption("js-generate",true)})',
            ('TP("g11",function(){return nem.generate({provider:"zzz",messages:' + $um + '})})'),
            'TP("g12",function(){return nem.generate({provider:"apple",messages:[{role:"user",content:"a"},{role:"assistant",content:"b"},{role:"user",content:"c"}]})})',
            ('TP("g13",function(){return nem.generate({provider:"apple",messages:' + $um + '})})'),
            ('TP("g14",function(){return nem.generate({provider:"gemini",tools:["x"],messages:' + $um + '})})'),
            @{ js = ('TP("g15",function(){return nem.generate({provider:"ollama",model:"fake-model",messages:' + $um + '})})'); sleep = 2000 },
            @{ js = ('TP("g16",function(){return nem.generate({tag:"c1",provider:"ollama",model:"fake-model",messages:' + $um + '})})'); sleep = 1000 },
            @{ js = 'T("c1",function(){return nem.cancelGenerate("c1")})'; sleep = 1000 },
            @{ js = ('["h1","h2","h3","h4"].forEach(function(t){TP("gh"+t,function(){return nem.generate({tag:t,provider:"ollama",model:"fake-model",messages:' + $um + '})})});1'); sleep = 1500 },
            ('TP("gh5",function(){return nem.generate({tag:"h5",provider:"ollama",model:"fake-model",messages:' + $um + '})})'),
            @{ js = 'T("cx",function(){return ["h1","h2","h3","h4"].map(function(t){return nem.cancelGenerate(t)})})'; sleep = 1000 },
            'T("dm",function(){try{nem.setOption("llm-default-models",{})}catch(e){nem.call("set-option",{name:"llm-default-models",value:{}})};return 1})',
            ('TP("g17",function(){return nem.generate({provider:"openai",messages:' + $um + '})})'),
            'T("ai-nomodel",function(){return nem.call("ai",{task:"x",provider:"openai"})})',
            @{ js = ('T("l4",function(){' + $mark + 'return nem.call("llm",{provider:"ollama"})})'); sleep = 2500 }
        ) }
    # 4. 鍵なし（環境変数・保管庫の鍵が無い）
    $scenes += @{ name = "nokey"; endpoint = "fake"; keys = $false; replies = @{}
        steps = @(
            'T("sp",function(){return nem.call("llm-select-provider",{provider:"anthropic"})})',
            'T("lm",function(){return nem.call("llm-list-models")})',
            'T("ai",function(){return nem.call("ai",{task:"x",provider:"anthropic",model:"m"})})',
            ('TP("g",function(){return nem.generate({provider:"anthropic",model:"m",messages:' + $um + '})})'),
            @{ js = ('T("l",function(){' + $mark + 'return nem.call("llm",{provider:"anthropic"})})'); sleep = 2000 },
            @{ lines = @("key M-x", "type llm-set-model", "key RET", "sleep 1500", "dump nk1", "key C-g") }
        ) }
    # 5. つながらない（偽の提供元の道を閉じたポート）
    $scenes += @{ name = "closed"; endpoint = "closed"; keys = $true; replies = @{}
        steps = @(
            @{ js = ('T("l",function(){' + $mark + 'return nem.call("llm",{provider:"ollama"})})'); sleep = 3500 },
            @{ js = 'T("ai",function(){return nem.call("ai",{task:"x",provider:"ollama",model:"fake-model"})})'; sleep = 3500 },
            @{ js = 'T("sp",function(){return nem.call("llm-select-provider",{provider:"ollama"})})'; sleep = 700 },
            @{ js = 'T("lm",function(){return nem.call("llm-list-models")})'; sleep = 3500 }
        ) }
    # 6. 保管庫に書けない（鍵の長さが資格情報の上限 2560 バイトを超える。書き込みは失敗し、保管庫には何も残らない。偽の提供元の差し込みなし）
    $scenes += @{ name = "vault"; endpoint = "none"; keys = $false; replies = @{}
        steps = @(
            @{ lines = @("key M-x", "type llm-set-api-key", "key RET", "type anthropic", "key RET", ("type " + ("a" * 3000)), "key RET", "sleep 800", "dump v1") }
        ) }
    $scenes
}

# 全場面を走らせ、出力の行の集合・存在したバッファ名を返す。場面は小さく独立なので、失敗した場面だけ 1 回やり直す
function Get-AiRealizedOutput([hashtable]$Ctx) {
    $cacheDir = Join-Path $Ctx.OutDir "aimsg"
    New-Item -ItemType Directory -Force -Path $cacheDir | Out-Null
    $lines = New-Object System.Collections.ArrayList
    $buffers = New-Object System.Collections.Generic.HashSet[string]
    foreach ($sc in (Get-AiMsgScenes)) {
        $r = $null
        for ($try = 1; $try -le 2 -and -not $r; $try++) {
            try { $r = Invoke-AiRun $Ctx $sc.name $sc.steps $sc.replies $sc.endpoint $sc.keys } catch { if ($try -eq 2) { throw } }
        }
        foreach ($l in $r.lines) { [void]$lines.Add($l) }
        foreach ($b in $r.buffers) { [void]$buffers.Add($b) }
    }
    $ar = Invoke-AiAgentRun $Ctx "agent-ok" @("`"go`"", "ollama", "fake-model") @{ "/localhost/api/chat" = @((New-OllamaChat "ok")) }
    foreach ($l in $ar.lines) { [void]$lines.Add($l) }
    $ae = Invoke-AiAgentRun $Ctx "agent-err" @("`"go`"", "zzz") @{}
    foreach ($l in $ae.lines) { [void]$lines.Add($l) }
    $uniq = @($lines | Select-Object -Unique)
    [System.IO.File]::WriteAllText((Join-Path $cacheDir "realized-lines.txt"), ($uniq -join "`n"), (New-Object System.Text.UTF8Encoding($false)))
    @{ lines = $uniq; buffers = @($buffers) }
}
