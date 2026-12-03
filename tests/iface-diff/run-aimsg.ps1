# scripts\iface\_aimsg.ps1（ai 抽出器の「実機が実際に出す文言」の照合と、偽の提供元の記録の読み方）の確かめ。nem は起こさない（純粋な関数と一時ファイルだけ。数秒）。
#   実機の場面そのもの（nem --drive・nem-agent）は scripts\iface-diff.ps1 -Family ai の実機つきの回が走らせる。
#   ここで確かめること: ① 雛形の穴（<…>・…）が任意の文字列に当たり、固定の語は 1 字違えば当たらない（出力の文言が変わったら赤になる側）
#                      ② 固定の語が無い雛形（穴だけ）は当たりとして数えない ③ 偽の提供元の記録からは会話の発言だけを拾い、ツールの定義の説明文は拾わない
#                      ④ 全場面の定義が走らせる形（steps・replies・endpoint）を持つ
#   powershell -File tests\iface-diff\run-aimsg.ps1
$ErrorActionPreference = "Stop"
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
. (Join-Path $repo "scripts\iface\_aimsg.ps1")
$script:fail = 0; $script:n = 0
function Ok([bool]$cond, [string]$name) { $script:n++; if ($cond) { Write-Host "PASS $name" } else { $script:fail++; Write-Host "FAIL $name" } }

$lines = @("AI: ollama:fake-model で始めました（C-g で止める）", "ERROR: zzz-none はツールにありません（call-command で名前を指定して呼べます）", "**止まりました**: HTTP 500: boom",
    "anthropic: API キーが未設定です（M-x llm-set-api-key、または環境変数 ANTHROPIC_API_KEY）", "# AI（ollama:fake-model・組 default・ツール 24 個）15:35:42")
# ① 穴は任意の文字列・固定の語は一字違いで外れる
Ok (Test-AiMsgRealized "AI: <提供元>:<モデル> で始めました（C-g で止める）" $lines) "穴 <…> は任意の文字列に当たる"
Ok (-not (Test-AiMsgRealized "AI: <提供元>:<モデル> で始めた（C-g で止める）" $lines)) "固定の語が違えば当たらない（文言が変わると赤）"
Ok (Test-AiMsgRealized "ERROR: <名前> はツールにありません（call-command で名前を指定して呼べます）" $lines) "文の途中の穴"
Ok (-not (Test-AiMsgRealized "ERROR: <名前> はツールにありません（call-command で指定して呼べます）" $lines)) "括弧の中の固定の語の違いも外れる"
Ok (Test-AiMsgRealized "**止まりました**: <理由>" $lines) "他の文の一部として出る雛形（行頭に固定しない）"
Ok (Test-AiMsgRealized "<表示名>: API キーが未設定です（…）" $lines) "… は任意の文字列に当たる"
Ok (Test-AiMsgRealized "# AI（<提供元>:<モデル>・組 <組の名前>・ツール <数> 個）<HH:mm:ss>" $lines) "見出しの雛形（末尾が穴）"
Ok (-not (Test-AiMsgRealized "HTTP <状態>: <文>" @("HTTP-500: boom"))) "区切りの違い（HTTP-500）は外れる"
# ② 穴だけの雛形は当たりにしない
Ok (-not (Test-AiMsgRealized "<提供元>" $lines)) "固定の語が無い雛形は当たりにしない"
Ok (-not (Test-AiMsgRealized "…" $lines)) "… だけの雛形は当たりにしない"
# ③ 偽の提供元の記録: 会話の発言の文字列だけ（ツールの定義の説明文は拾わない）
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-aimsg-test-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
try {
    $log = Join-Path $tmp "requests.jsonl"
    $req = '{"path":"/localhost/api/chat","method":"POST","headers":[],"body":{"model":"m","messages":[{"role":"user","content":"go"},{"role":"tool","content":"ERROR: x はツールにありません"}],"tools":[{"function":{"description":"説明文だけにある語 ZZ-DESC"}}]}}'
    [System.IO.File]::WriteAllText($log, $req + "`n", (New-Object System.Text.UTF8Encoding($false)))
    $got = @(Read-AiFakeStrings @{ log = $log })
    Ok ($got -contains "ERROR: x はツールにありません" -and $got -contains "go") "記録から会話の発言を拾う"
    Ok (-not ($got -contains "説明文だけにある語 ZZ-DESC")) "ツールの定義の説明文は拾わない"
    Ok (@(Read-AiFakeStrings @{ log = (Join-Path $tmp "none.jsonl") }).Count -eq 0) "記録が無ければ空"
} finally { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue }
# ④ 場面の定義
$scenes = @(Get-AiMsgScenes)
Ok ($scenes.Count -ge 6) "場面が 6 つ以上ある（$($scenes.Count)）"
$bad = @($scenes | Where-Object { -not $_.name -or @($_.steps).Count -eq 0 -or @("fake", "closed", "none") -notcontains $_.endpoint })
Ok ($bad.Count -eq 0) "どの場面も名前・台本・提供元の種類を持つ"
Ok (@($scenes | Where-Object { $_.endpoint -eq "none" }).Count -eq 1 -and (@($scenes | Where-Object { $_.endpoint -eq "none" })[0].name -eq "vault")) "偽の提供元を差さない場面は保管庫の 1 つだけ"
Write-Host "--- $($script:n - $script:fail) / $($script:n) 合格"
exit ([int]($script:fail -gt 0))
