# 起動の引数の適合台本（cli.md §12.1）の実行器: docs\spec\conformance\cli\*.json の各段で、引数の列を渡して実行ファイルを起こし、
# 終了コード・標準出力・標準エラーを比べる。振る舞いの台本（docs\spec\conformance\*.json）を読む scripts\conformance.ps1 とは別の形で、互いに読まない。
# 比べるのは nem.win と共通仕様の写し docs\spec の二者だけ。差は全部エラー（終了コード 1）。落ちた段は「FAIL <台本> #<段の番号>: …」（番号は 1 から）。
# 台本の鍵: exe（nem・nem-mcp・nem-agent。省略は nem）・argv・exit・stdout・stderr（全文の完全一致。省略は比べない）・stdoutRegex・stderrRegex
#   （全文に一致する正規表現。{specVersion} は docs\spec\VERSION の値に置き換えてから比べる。stdout／stderr とどちらかだけ）。ほかの鍵は定義の誤りで FAIL。
# 状態の置き場を与えない: NEM_HOME・USERPROFILE・LOCALAPPDATA を空の一時フォルダに向け、NEM_SOCKET を消す（子だけ。この実行器の環境は変えない）。
# 窓を出さない引数だけが台本の対象（--help・--version・構文の誤り）。実装が引数を読まずに窓を作ったら、時間切れで止めて（起こした子だけ）FAIL にする。
#   powershell -File scripts\conformance-cli.ps1 [-Exe build\nem.exe] [-ScriptDir docs\spec\conformance\cli] [-Only 01*,03*] [-TimeoutSec 10]
# nem-mcp・nem-agent は -Exe と同じフォルダの <名前>.exe を起こす（-ExeDir で別のフォルダも指せる）。
param(
    [string]$Exe = "",
    [string]$ExeDir = "",
    [string]$ScriptDir = "",
    [string]$SpecVersionFile = "",
    [string[]]$Only = @(),
    [int]$TimeoutSec = 10,
    [switch]$NoLock   # 呼び出し側（試験）が持っている時だけ
)
$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
if (-not $ScriptDir) { $ScriptDir = Join-Path $repo "docs\spec\conformance\cli" }
if (-not $SpecVersionFile) { $SpecVersionFile = Join-Path $repo "docs\spec\VERSION" }
. (Join-Path $PSScriptRoot "lib\only-filter.ps1")
$utf8 = New-Object System.Text.UTF8Encoding($false)

if (-not (Test-Path -LiteralPath $Exe)) { Write-Host "[cli-conformance] FAIL: 実行ファイルが無い: $Exe"; exit 1 }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if (-not $ExeDir) { $ExeDir = Split-Path $Exe -Parent }
if (-not (Test-Path -LiteralPath $SpecVersionFile)) { Write-Host "[cli-conformance] FAIL: 共通仕様の版（VERSION）が無い: $SpecVersionFile"; exit 1 }
$specVersion = ([System.IO.File]::ReadAllText($SpecVersionFile, $utf8)).Trim()
if (-not $specVersion) { Write-Host "[cli-conformance] FAIL: VERSION が空"; exit 1 }
if (-not (Test-Path -LiteralPath $ScriptDir)) { Write-Host "[cli-conformance] FAIL: 台本の置き場が無い: $ScriptDir"; exit 1 }

$scripts = @(Get-ChildItem -LiteralPath $ScriptDir -Filter *.json | Sort-Object Name)   # 先頭階層だけ（cli\ の下に入れ子を作らない）
Initialize-NemOnly "cli-conformance" $Only $args
$scripts = @($scripts | Where-Object { Test-NemWanted $_.BaseName })
if (-not (Complete-NemOnly "台本") -or $scripts.Count -eq 0) { Write-Host "[cli-conformance] FAIL: no scripts"; exit 1 }

# 起こす実行ファイルの名前（台本の exe）→ 道。許すのは共通仕様の 3 つだけ
function Resolve-CliExe([string]$Name) {
    switch ($Name) {
        "nem" { return $Exe }
        { $_ -in @("nem-mcp", "nem-agent") } { return (Join-Path $ExeDir ($Name + ".exe")) }
        default { return $null }
    }
}
# Windows のコマンドラインの 1 語に直す（CommandLineToArgvW の規則。引数の列を 1 バイトも変えずに渡す）
function ConvertTo-CmdArg([string]$s) {
    if ($s.Length -gt 0 -and $s -notmatch '[\s"]') { return $s }
    $sb = New-Object System.Text.StringBuilder
    [void]$sb.Append('"')
    $bs = 0
    foreach ($ch in $s.ToCharArray()) {
        if ($ch -eq '\') { $bs++; continue }
        if ($ch -eq '"') { [void]$sb.Append('\', $bs * 2 + 1); [void]$sb.Append('"'); $bs = 0; continue }
        if ($bs -gt 0) { [void]$sb.Append('\', $bs); $bs = 0 }
        [void]$sb.Append($ch)
    }
    if ($bs -gt 0) { [void]$sb.Append('\', $bs * 2) }
    [void]$sb.Append('"')
    return $sb.ToString()
}
# 表示用: 改行などを見える形にして、長ければ切る
function Show-Text([string]$s, [int]$Max = 400) {
    $t = $s.Replace("\", "\\").Replace("`r", "\r").Replace("`n", "\n").Replace("`t", "\t")
    if ($t.Length -gt $Max) { $t = $t.Substring(0, $Max) + "…（全 $($s.Length) 文字）" }
    return '"' + $t + '"'
}
# 1 つ起こして、終了コードと標準出力・標準エラーのバイト列を取る
function Invoke-CliStep([string]$ExePath, [string[]]$ArgList, [string]$Work, [hashtable]$EnvSet, [string[]]$EnvRemove, [int]$Seconds) {
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $ExePath
    $psi.Arguments = (@($ArgList | ForEach-Object { ConvertTo-CmdArg ([string]$_) }) -join " ")
    $psi.WorkingDirectory = $Work
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.RedirectStandardInput = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    foreach ($k in $EnvSet.Keys) { $psi.EnvironmentVariables[$k] = [string]$EnvSet[$k] }
    foreach ($k in $EnvRemove) { if ($psi.EnvironmentVariables.ContainsKey($k)) { $psi.EnvironmentVariables.Remove($k) } }
    $p = New-Object System.Diagnostics.Process
    $p.StartInfo = $psi
    $null = $p.Start()
    $p.StandardInput.Close()   # 標準入力を待たせない
    $so = New-Object System.IO.MemoryStream
    $se = New-Object System.IO.MemoryStream
    $ta = $p.StandardOutput.BaseStream.CopyToAsync($so)   # バイトのまま取る（改行・BOM を変えない）
    $tb = $p.StandardError.BaseStream.CopyToAsync($se)
    $timedOut = $false
    if (-not $p.WaitForExit($Seconds * 1000)) {
        $timedOut = $true
        & taskkill.exe /T /F /PID $p.Id *> $null   # 起こした子と、その子だけを止める
        $null = $p.WaitForExit(5000)
    } else {
        $null = $p.WaitForExit()   # 出力の取り込みの終わりまで待つ
    }
    try { $null = [System.Threading.Tasks.Task]::WaitAll(@($ta, $tb), 5000) } catch {}
    $code = if ($timedOut) { -1 } else { $p.ExitCode }
    $p.Dispose()
    return [pscustomobject]@{ Code = $code; TimedOut = $timedOut; Stdout = $utf8.GetString($so.ToArray()); Stderr = $utf8.GetString($se.ToArray()) }
}

$lock = $null
if (-not $NoLock) { . (Join-Path $PSScriptRoot "lock.ps1"); $lock = Enter-NemLock }
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-cli-conf-" + $PID)
$fails = 0
$stepCount = 0
$timeouts = 0   # 時間切れが続いたら残りは起こさない（引数を読まずに窓を作る実装で、全段が時間切れまで待つのを避ける）
$maxTimeouts = 3
$knownKeys = @("exe", "argv", "exit", "stdout", "stderr", "stdoutRegex", "stderrRegex", "doc")
try {
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $envSet = @{
        "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local")
        "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_SHELL_OFFSCREEN" = "1"
    }
    foreach ($s in $scripts) {
        $stem = $s.BaseName
        $before = $fails
        try { $doc = ConvertFrom-Json -InputObject ([System.IO.File]::ReadAllText($s.FullName, $utf8)) }
        catch { Write-Host "FAIL ${stem} : JSON が読めません: $($_.Exception.Message)"; $fails++; continue }
        $steps = @($doc.steps)
        if ($null -eq $doc.steps -or $steps.Count -eq 0) { Write-Host "FAIL ${stem} #0: steps が無い・空です（段を 1 つも持たない台本は、何も確かめていないので合格にしない）"; $fails++; continue }
        for ($n = 0; $n -lt $steps.Count; $n++) {
            $step = $steps[$n]
            $idx = $n + 1
            $stepCount++
            $why = New-Object System.Collections.Generic.List[string]
            $keys = @($step.PSObject.Properties.Name)
            foreach ($k in $keys) { if ($k -notin $knownKeys) { $why.Add("台本の鍵が不明です: $k（cli.md §12.1 の表にない鍵。実行器が知らないので比べられない）") } }
            if ($keys -notcontains "argv") { $why.Add("台本に argv がありません") }
            if ($keys -notcontains "exit") { $why.Add("台本に exit がありません") }
            elseif (-not ($step.exit -is [int] -or $step.exit -is [long])) { $why.Add("exit は整数です") }
            foreach ($ch in @("stdout", "stderr")) {
                if ($keys -contains $ch -and $keys -contains ($ch + "Regex")) { $why.Add("$ch と ${ch}Regex は どちらかだけです") }
                foreach ($k in @($ch, ($ch + "Regex"))) { if ($keys -contains $k -and $step.$k -isnot [string]) { $why.Add("$k は文字列です") } }
            }
            $name = if ($keys -contains "exe") { [string]$step.exe } else { "nem" }
            $path = Resolve-CliExe $name
            if (-not $path) { $why.Add("exe が不明です: $name（nem・nem-mcp・nem-agent のどれか）") }
            elseif (-not (Test-Path -LiteralPath $path)) { $why.Add("実行ファイルがありません: $path") }
            if ($why.Count -eq 0 -and $timeouts -ge $maxTimeouts) { $why.Add("起こしていません（時間切れが $maxTimeouts 回続けて起きた。引数を読まずに窓を作る・入力を待つ実装は、残りの段も同じなので省く）") }
            elseif ($why.Count -eq 0) {
                $res = Invoke-CliStep $path @($step.argv) $tmp $envSet @("NEM_SOCKET") $TimeoutSec
                $argShown = (@($step.argv) | ForEach-Object { ConvertTo-CmdArg ([string]$_) }) -join " "
                if ($res.TimedOut) { $timeouts++; $why.Add("時間切れ（${TimeoutSec} 秒。窓を作る・入力を待つなど、終わらなかった。nem $argShown）") }
                else {
                    $timeouts = 0
                    if ($res.Code -ne [int]$step.exit) { $why.Add("終了コードが違う（nem $argShown）: 期待 $($step.exit)・実際 $($res.Code)") }
                    foreach ($ch in @(@("stdout", $res.Stdout), @("stderr", $res.Stderr))) {
                        $label = $ch[0]; $actual = [string]$ch[1]
                        if ($keys -contains $label) {
                            if ($actual -cne [string]$step.$label) { $why.Add("$label が違う（nem $argShown）`n    期待: $(Show-Text ([string]$step.$label))`n    実際: $(Show-Text $actual)") }
                        } elseif ($keys -contains ($label + "Regex")) {
                            $pat = ([string]$step.($label + "Regex")).Replace("{specVersion}", [regex]::Escape($specVersion))
                            $ok = $false
                            try { $ok = [regex]::IsMatch($actual, "\A(?:" + $pat + ")\z") } catch { $why.Add("${label}Regex が正規表現として読めません: $($_.Exception.Message)"); $ok = $true }
                            if (-not $ok) { $why.Add("$label が正規表現に合わない（nem $argShown）`n    正規表現: $(Show-Text ([string]$step.($label + 'Regex')))`n    実際: $(Show-Text $actual)") }
                        }
                    }
                }
            }
            if ($why.Count -gt 0) { $fails++; foreach ($w in $why) { Write-Host "FAIL ${stem} #${idx}: $w" } }
        }
        if ($fails -eq $before) { Write-Host "PASS ${stem} （$($steps.Count) 段）" }
    }
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
    if ($lock) { Exit-NemLock $lock }
}
if ($fails) { Write-Host "[cli-conformance] FAIL: $($scripts.Count) 本・$stepCount 段のうち $fails 件が落ちた"; exit 1 }
Write-Host "[cli-conformance] OK: $($scripts.Count) 本・$stepCount 段"
exit 0
