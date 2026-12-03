# docs\spec-audit\ck\run.ps1（仕様の監査の台本の入口）が、失敗を必ず終了コード 1 にする（偽の合格を出さない）ことの変異試験（#124）。
#   pwsh -File tests\ck-run\run.ps1 [-Exe build\nem.exe]
# 隔離した台本の置き場（-Dir）に小さな台本を置いて走らせる:
#   通る台本だけ → 0（全部 PASS）／期待がずれた台本 1 本 → 1 と「FAIL <台本>:<元の行>」・失敗の一覧／.nemt が 0 本 → 1／
#   gen.py が読めない書式の台本 → 1／JavaScript の無い状態で走らせる -nojs の台本が期待とずれる → 1／exe が無い → 1
# 1 本の走りは数秒（隔離した nem を窓なしで起こす）。
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
try { [Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false) } catch {}
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh" } else { "powershell" }
$run = Join-Path $root "docs\spec-audit\ck\run.ps1"
$utf8 = New-Object System.Text.UTF8Encoding($false)
$fail = 0
function Check([string]$Name, [bool]$Ok, [string]$Detail = "") { if ($Ok) { Write-Host "PASS $Name" } else { $script:fail++; Write-Host "FAIL $Name $Detail" } }
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ck-run-test-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
function New-Dir([string]$Name, [hashtable]$Files) {
    $d = Join-Path $tmp $Name
    New-Item -ItemType Directory -Force -Path $d | Out-Null
    foreach ($k in $Files.Keys) { [System.IO.File]::WriteAllText((Join-Path $d $k), $Files[$k], $utf8) }
    $d
}
function Invoke-Ck([string]$Dir, [string]$UseExe = $Exe) {
    $log = Join-Path $tmp ("log-" + [guid]::NewGuid().ToString("N") + ".txt")
    $text = (& $ps -NoProfile -File $run -Dir $Dir -Exe $UseExe -Log $log 2>&1 | Out-String)
    [pscustomobject]@{ Code = $LASTEXITCODE; Text = $text; Log = $log }
}
$good = "call insert {`"text`":`"abc`"} => 3`ntext `"abc`"`n"
$bad = "# 1 行目はコメント`ncall insert {`"text`":`"abc`"} => 3`ntext `"zzz`"`n"
try {
    $r = Invoke-Ck (New-Dir "ok" @{ "a-good.nemt" = $good })
    Check "通る台本だけなら exit 0" ($r.Code -eq 0 -and $r.Text -match "すべて PASS") "code=$($r.Code) $($r.Text)"

    $r = Invoke-Ck (New-Dir "bad" @{ "a-good.nemt" = $good; "b-bad.nemt" = $bad })
    Check "期待のずれた台本が 1 本あれば exit 1" ($r.Code -eq 1) "code=$($r.Code)"
    Check "失敗は元の行（3 行目 = text の行）で示す" ($r.Text -match "FAIL b-bad:3 ") $r.Text
    Check "最後に失敗した台本の一覧を出す" ($r.Text -match "失敗した台本 1 本: b-bad") $r.Text
    Check "全文のログへも書く" ((Test-Path -LiteralPath $r.Log) -and ([System.IO.File]::ReadAllText($r.Log) -match "FAIL b-bad:3 ")) ""

    $r = Invoke-Ck (New-Dir "empty" @{ "readme.txt" = "x" })
    Check ".nemt が 0 本なら exit 1（何も確かめていない）" ($r.Code -eq 1) "code=$($r.Code) $($r.Text)"

    $r = Invoke-Ck (New-Dir "genfail" @{ "a-good.nemt" = $good; "c-unknown-op.nemt" = "unknown-op x`n" })
    Check "台本を作れない（gen.py の失敗）なら exit 1" ($r.Code -eq 1) "code=$($r.Code) $($r.Text)"

    $r = Invoke-Ck (New-Dir "nojs-bad" @{ "a-good.nemt" = $good; "d-nojs.nemt" = "call set-option {`"name`":`"remote-allow-write`",`"value`":true}`nremote {`"id`":1,`"command`":`"eval-expression`",`"args`":{`"code`":`"1+1`"}} => {`"id`":1,`"ok`":true,`"result`":`"2`"}`n" })
    Check "JS の無い状態の台本（-nojs）の期待がずれたら exit 1" ($r.Code -eq 1 -and $r.Text -match "d-nojs") "code=$($r.Code) $($r.Text)"
    $r = Invoke-Ck (New-Dir "nojs-ok" @{ "a-good.nemt" = $good; "d-nojs.nemt" = "call set-option {`"name`":`"remote-allow-write`",`"value`":true}`nremote {`"id`":1,`"command`":`"eval-expression`",`"args`":{`"code`":`"1+1`"}} => {`"id`":1,`"ok`":false,`"error`":`"未実装: eval-expression`"}`n" })
    Check "-nojs の台本は JS が無い状態で走り、通れば exit 0（2 本とも PASS）" ($r.Code -eq 0 -and $r.Text -match "台本 2 本すべて PASS") "code=$($r.Code) $($r.Text)"

    $r = Invoke-Ck (Join-Path $tmp "ok") (Join-Path $tmp "no-such-nem.exe")
    Check "exe が無ければ exit 1（偽の合格にしない）" ($r.Code -eq 1) "code=$($r.Code) $($r.Text)"
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
if ($fail) { Write-Host "ck-run の試験: $fail 件失敗"; exit 1 }
Write-Host "ck-run の試験: すべて通った"
