# AD-1・AD-2 の適合の検査（再発防止。docs\spec-ad1-commands.md §3）。製品の動作は変えない。
#   pwsh -File scripts\ad1-check.ps1 [-Exe build\nem.exe] [-Update] [-Strict] [-Verbose]
# 検出（静的。src と include を読むだけ）:
#   R1 keylit    キー名のリテラルを直接比べている（L"C-x"・L"RET"・L"<f1>" の比較、k/key/rawKey の変数を L"…" と比べる、M-/C- の接頭辞の検査）
#   R2 onkey     KeyReader の onKey を実装している（読み取りの状態がキーを直に処理している）
#   R3 handlekey コマンドや内側の処理が handleKey(L"…") を呼ぶ（コマンドがキーを呼ぶ逆向き）
#   R5 shelledit 窓・OS の層（src\shell）がバッファのポイント・マークなどを直に変える（コマンドを名前で呼ばずに）
#   R6 eventedit 窓・OS の事象を受ける中核の入口（View.cpp のマウス・Core.cpp の事象・OpenRequest.cpp・Startup.cpp）が、コマンドを経ずに
#                ポイント・マーク・窓の選択・フレームを閉じる・ファイルを開く・スクロールを直に行う
# 検出（-Exe を渡したとき。登録簿の整合）:
#   R4 registry  登録簿の keymaps が指すコマンドが全部ある・実装済み・doc がある
# キーマップ・キーの翻訳層（キー名を扱うのが仕事のファイル）と、検査用の打鍵の実行器は対象外（$exempt）。
# 基線 scripts\ad1-baseline.txt: 行は「ファイル|規則|件数|理由」。基線を超える件数（基線に無い違反）があれば失敗。
#   基線は是正が進むたびに減らし、最後に空にする。件数が基線より減っていれば、減らせると知らせる（-Strict なら失敗）。
#   -Update は今の違反から基線を作り直して表示する（理由は残す。新しい行は「未記入」）。
param(
    [string]$Exe = "",
    [switch]$Update,
    [switch]$Strict
)
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$repo = Split-Path $PSScriptRoot -Parent
$baselineFile = Join-Path $PSScriptRoot "ad1-baseline.txt"
$utf8 = New-Object System.Text.UTF8Encoding($false)

# キーの翻訳層・検査の実行器（キー名の比較が仕事）
$exempt = @(
    "src/core/Keymap.cpp", "src/core/KeyName.cpp", "include/nem/core/Keymap.h", "include/nem/core/KeyName.h",
    "src/shell/ShellKeys.cpp", "src/features/terminal/TerminalKeys.cpp",
    "src/app/Conformance.cpp", "src/app/Drive.cpp"
)

$keyShaped = '(?:(?:[CMSsHA]-)+\S+|<[A-Za-z0-9\-]+>|RET|DEL|SPC|TAB|ESC|LFD)'
$keyVars = '(?:k|key|rawKey|keyName|ky)'
$reKeyLitCmp1 = '(?:==|!=)\s*L"' + $keyShaped + '"'                  # x == L"C-x"
$reKeyLitCmp2 = 'L"' + $keyShaped + '"\s*(?:==|!=)'                   # L"C-x" == x
$reKeyVarCmp = '\b' + $keyVars + '\s*(?:==|!=)\s*L"[^"]"'            # k == L"q"（1 字のリテラル）
$reKeyVarCmp2 = 'L"[^"]"\s*(?:==|!=)\s*' + $keyVars + '\b'
$rePrefix = '(?:compare\([^)]*L"(?:C-|M-)"|find\(L"(?:C-|M-)")'
$reOnKey = '\bbool\s+onKey\s*\('
$reHandleKey = '\bhandleKey\s*\(\s*L"'
$eventFiles = @("src/core/View.cpp", "src/core/Core.cpp", "src/features/os/OpenRequest.cpp", "src/core/Startup.cpp")
$reEventEdit = '(?:->|\.)(?:setPoint|setMark|selectWindow|deleteFrame|findFile|scrollRows|scrollColumns)\s*\('
$reShellEdit = '(?:->|\.)(?:setPoint|setMark|setContent|insertText)\s*\('

function Strip-Line([string]$s) {
    # 行コメントを落とす（文字列の中の // は稀なので素朴に）
    $i = $s.IndexOf("//")
    if ($i -ge 0) {
        $before = $s.Substring(0, $i)
        if (([regex]::Matches($before, '(?<!\\)"')).Count % 2 -eq 0) { return $before }
    }
    return $s
}

$files = @()
foreach ($d in @("src", "include")) {
    $p = Join-Path $repo $d
    if (Test-Path $p) { $files += Get-ChildItem -Path $p -Recurse -File -Include *.cpp, *.h, *.hpp, *.cc }
}
$found = @{}   # "file|rule" -> 件数
$samples = @{} # "file|rule" -> 例（最初の 3 行）
function Add-Hit([string]$rel, [string]$rule, [int]$lineNo, [string]$text) {
    $k = "$rel|$rule"
    if (-not $found.ContainsKey($k)) { $found[$k] = 0; $samples[$k] = @() }
    $found[$k]++
    if ($samples[$k].Count -lt 3) { $samples[$k] += ("{0}:{1}: {2}" -f $rel, $lineNo, $text.Trim()) }
}
foreach ($f in $files) {
    $rel = $f.FullName.Substring($repo.Length + 1).Replace('\', '/')
    if ($exempt -contains $rel) { continue }
    $n = 0
    $inBlock = $false
    foreach ($raw in [System.IO.File]::ReadAllLines($f.FullName, $utf8)) {
        $n++
        $line = $raw
        if ($inBlock) { if ($line.Contains("*/")) { $inBlock = $false }; continue }
        if ($line.TrimStart().StartsWith("/*")) { if (-not $line.Contains("*/")) { $inBlock = $true }; continue }
        $line = Strip-Line $line
        if ($line -cmatch $reKeyLitCmp1 -or $line -cmatch $reKeyLitCmp2 -or $line -cmatch $reKeyVarCmp -or $line -cmatch $reKeyVarCmp2 -or $line -cmatch $rePrefix) { Add-Hit $rel "R1" $n $raw }
        if ($line -cmatch $reOnKey) { Add-Hit $rel "R2" $n $raw }
        if ($line -cmatch $reHandleKey) { Add-Hit $rel "R3" $n $raw }
        if ($rel.StartsWith("src/shell/") -and $line -cmatch $reShellEdit) { Add-Hit $rel "R5" $n $raw }
        if ($eventFiles -contains $rel -and $line -cmatch $reEventEdit) { Add-Hit $rel "R6" $n $raw }
    }
}

# ---- 基線
$baseline = @{}      # "file|rule" -> 件数
$reasons = @{}       # "file|rule" -> 理由
if (Test-Path $baselineFile) {
    foreach ($l in [System.IO.File]::ReadAllLines($baselineFile, $utf8)) {
        $t = $l.Trim()
        if (-not $t -or $t.StartsWith("#")) { continue }
        $p = $t.Split("|", 4)
        if ($p.Count -lt 3) { Write-Host "[ad1] 基線の行が読めない: $l"; exit 2 }
        $k = "$($p[0])|$($p[1])"
        $baseline[$k] = [int]$p[2]
        $reasons[$k] = if ($p.Count -ge 4) { $p[3] } else { "" }
    }
}

if ($Update) {
    $out = @("# AD-1 の基線（scripts\ad1-check.ps1）。行: ファイル|規則|件数|理由。是正が進むたびに減らし、最後に空にする。", "# 規則: R1 キー名の直接比較 / R2 KeyReader の onKey / R3 handleKey(L`"…`") の呼び出し / R5 shell が直にバッファを変える / R6 窓・OS の事象の入口が直に操作")
    foreach ($k in ($found.Keys | Sort-Object)) {
        $p = $k.Split("|")
        $why = if ($reasons.ContainsKey($k)) { $reasons[$k] } else { "未記入" }
        $out += ("{0}|{1}|{2}|{3}" -f $p[0], $p[1], $found[$k], $why)
    }
    [System.IO.File]::WriteAllText($baselineFile, (($out -join "`n") + "`n"), $utf8)
    Write-Host ("[ad1] 基線を作り直した: {0} 行（違反 {1} 件）" -f ($out.Count - 2), (($found.Values | Measure-Object -Sum).Sum))
    exit 0
}

$fail = 0
foreach ($k in ($found.Keys | Sort-Object)) {
    $allowed = if ($baseline.ContainsKey($k)) { $baseline[$k] } else { 0 }
    if ($found[$k] -gt $allowed) {
        $fail++
        $p = $k.Split("|")
        Write-Host ("[ad1] 新しい違反 {0} {1}: {2} 件（基線 {3}）" -f $p[1], $p[0], $found[$k], $allowed)
        $samples[$k] | ForEach-Object { Write-Host "    $_" }
    }
}
$shrinkable = 0
foreach ($k in ($baseline.Keys | Sort-Object)) {
    $now = if ($found.ContainsKey($k)) { $found[$k] } else { 0 }
    if ($now -lt $baseline[$k]) {
        $shrinkable++
        Write-Host ("[ad1] 基線を減らせる {0}: {1} → {2}（scripts\ad1-check.ps1 -Update）" -f $k, $baseline[$k], $now)
    }
}
if ($Strict -and $shrinkable) { $fail++ }

# ---- R4 登録簿の整合（実行ファイルがあるとき）
if ($Exe) {
    if (-not (Test-Path $Exe)) { Write-Host "[ad1] FAIL: $Exe が無い"; exit 2 }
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
            $bad = 0
            $unimpl = 0
            foreach ($map in $j.keymaps.PSObject.Properties) {
                foreach ($b in $map.Value) {
                    $c = $cmds[[string]$b.command]
                    $why = $null
                    if (-not $c) { $why = "登録簿にコマンドが無い" }
                    elseif (-not $c.doc) { $why = "doc が空" }
                    elseif (-not $c.implemented) { $unimpl++ }
                    if ($why) { $bad++; Write-Host ("[ad1] R4 keymaps.{0}: {1} -> {2}: {3}" -f $map.Name, $b.key, $b.command, $why) }
                }
            }
            if ($bad) { $fail++ } else { Write-Host ("[ad1] R4 登録簿の整合: keymaps が指すコマンドは全部ある・doc がある（{0} 個のコマンド。未実装で割り当て済み {1} 個は「未実装」と答える作りで許す）" -f $cmds.Count, $unimpl) }
        }
    }
    finally {
        Exit-NemLock $lock
        foreach ($e in $saved.Keys) { [Environment]::SetEnvironmentVariable($e, $saved[$e]) }
        Remove-Item -Recurse -Force -LiteralPath $tmp -ErrorAction SilentlyContinue
    }
}

$total = ($found.Values | Measure-Object -Sum).Sum
$baseTotal = ($baseline.Values | Measure-Object -Sum).Sum
Write-Host ("[ad1] 違反 {0} 件（基線 {1} 件）。{2}" -f $total, $baseTotal, $(if ($fail) { "FAIL" } else { "OK" }))
exit $(if ($fail) { 1 } else { 0 })
