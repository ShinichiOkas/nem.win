# 共通仕様の振る舞いの台本（conformance.md §2）: 隔離した環境で nem を窓なしで走らせ、docs\spec\conformance\*.json を実行器（nem --conformance）で通す。
# 比べるのは nem.win と共通仕様の写し docs\spec\ の二者だけ（nem.mac のソース・Resources は見ない。Mac が仕様に追いついているかは nem.mac 側の検査と issue が持つ）。
# 差は全部エラー（終了コード 1）。許容の一覧は持たない（OS の性能を活かすための差は docs\osdepend\<章>.md の根拠つき宣言で、scripts\iface-diff.ps1 が見る）。
# 登録簿（generated\registry.json）の突き合わせは scripts\iface-diff.ps1 の registry 系（commands・options・modes・keymaps・faces・hooks・remote）が持つ。
#   powershell -File scripts\conformance.ps1 [-Exe build\nem.exe] [-Out <出力のディレクトリ>] [-Only 01*,07*]
param(
    [string]$Exe = "",
    [string]$Out = "",
    [string[]]$Only = @(),
    [string]$ScriptDir = "",   # 台本の置き場（省けば共通仕様の台本）
    [switch]$SkipRegistry,   # 呼び出し側の互換。登録簿の突き合わせは iface-diff が持つので、ここでは何もしない（付けても付けなくても同じ）
    [switch]$SkipScripts
)
$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
if (-not $Out) { $Out = Join-Path $repo "build\conformance" }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-spec-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_SHELL_OFFSCREEN" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
. (Join-Path $PSScriptRoot "lock.ps1")
$lock = Enter-NemLock
$code = 0
# 偽の提供元が要る台本（共通仕様の既定の走りでは外す。scripts\generate-test.ps1・doctor-test.ps1 が偽の提供元を立てて通す）
$needsFakeProvider = @("25-js-generate", "30-doctor")
try {
    function Invoke-Nem([string[]]$ArgList, [int]$Seconds) {
        $p = Start-Process -FilePath (Resolve-Path $Exe).Path -ArgumentList $ArgList -WorkingDirectory $tmp -PassThru
        $null = $p.Handle
        if (-not $p.WaitForExit($Seconds * 1000)) { $p.Kill(); $p.WaitForExit(5000) | Out-Null; Write-Host "[spec] FAIL: timeout"; return 124 }
        return $p.ExitCode
    }
    if (-not $SkipScripts) {
        $sharedDefault = $false
        if (-not $ScriptDir) { $ScriptDir = Join-Path $repo "docs\spec\conformance"; $sharedDefault = $true }
        $scripts = @(Get-ChildItem -LiteralPath $ScriptDir -Filter *.json | Sort-Object Name)
        # 偽の提供元が要る台本（needsFakeProvider）は、共通仕様の台本の既定の走りでは外す。scripts\generate-test.ps1・doctor-test.ps1 が偽の提供元を立てて通す
        if ($sharedDefault) { $scripts = @($scripts | Where-Object { $needsFakeProvider -notcontains $_.BaseName }) }
        $Only = @($Only | ForEach-Object { $_ -split "," } | Where-Object { $_ })   # powershell -File は "a,b" を 1 つで渡す
        if ($Only.Count -gt 0) { $scripts = @($scripts | Where-Object { $n = $_.Name; @($Only | Where-Object { $n -like $_ }).Count -gt 0 }) }
        if ($scripts.Count -eq 0) { Write-Host "[spec] FAIL: no scripts"; exit 1 }   # 台本が 0 本なら nem を起こさない
        $log = Join-Path $Out "conformance.txt"
        if (Test-Path -LiteralPath $log) { Remove-Item -LiteralPath $log }
        $argList = @("--conformance", ('"' + $log + '"')) + @($scripts | ForEach-Object { '"' + $_.FullName + '"' })
        $code = Invoke-Nem $argList 480
        # 結果の行（実行器の出力: 台本ごとに PASS 名前 か FAIL 名前 #n:）を数える。FAIL が 1 行でもあれば・終了コードが非 0 なら・
        # 走らせた台本の数と PASS の数が合わなければ（途中で落ちた・例外・exe が無い）エラー
        $passN = 0; $failN = 0
        if (Test-Path -LiteralPath $log) {
            foreach ($l in @(Get-Content -Encoding UTF8 -LiteralPath $log)) {
                if ($l -like "PASS *") { $passN++ }
                elseif ($l -like "FAIL *") { $failN++; Write-Host "ERROR $l" }
                else { Write-Host $l }
            }
        } else { Write-Host "[spec] FAIL: 実行器が結果を書かなかった（$log）" }
        $failedScripts = @($scripts).Count - $passN
        if ($code -eq 0 -and ($failN -gt 0 -or $failedScripts -ne 0 -or -not (Test-Path -LiteralPath $log))) {
            Write-Host ("[spec] FAIL: 台本 {0} 本のうち PASS {1}・FAIL の行 {2}（終了コード 0 でも合格とは認めない）" -f @($scripts).Count, $passN, $failN)
            $code = 1
        }
        elseif ($code -ne 0) { Write-Host ("[spec] FAIL: 実行器の終了コード {0}（台本 {1} 本のうち PASS {2}・FAIL の行 {3}）" -f $code, @($scripts).Count, $passN, $failN) }
        else { Write-Host ("--- scripts: {0} 本すべて PASS" -f $passN) }
    }
} finally {
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    # 終わった直後は WebView2 の子が場を掴んでいる。放すまで待って消す（最大 15 秒）
    for ($i = 0; $i -lt 30 -and (Test-Path -LiteralPath $tmp); $i++) {
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path -LiteralPath $tmp) { Start-Sleep -Milliseconds 500 }
    }
}
exit $code
