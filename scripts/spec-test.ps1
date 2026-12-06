# 手元の振る舞いの確かめ: scripts\spec-tests\*.js を nem の中の JS として窓なしで走らせる（scripts\conformance.ps1 の隔離の下）。
# 期待する値は Mac のソース（external\nem.mac\Sources と nem-selftest）と仕様の章から取る。
#   powershell -File scripts\spec-test.ps1 [-Only options*] [-Exe build\nem.exe]
# 台本の形: 先頭から順に走る。行 "//@sleep <ミリ秒>" で区切り、区切りの間はタイマーが走る。
#   1 つ目の区切りは load-file（classic script）、後ろの区切りは eval-expression で評価する（タイマーを止めない）。
#   行 "//@step {…}" は共通の台本の段（call・keys・type）をそのまま差し込む（一番外の入口から呼ぶ確かめに使う）。
#   確かめは TT.eq(名前, 実際, 期待)。外のコマンドを走らせる操作（shell・compile・grep・端末）は書かない。
param(
    [string[]]$Only = @(),
    [string]$Exe = ""
)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "lib\only-filter.ps1")
$root = Split-Path $PSScriptRoot -Parent
$dir = Join-Path $PSScriptRoot "spec-tests"
$gen = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-spectest-" + $PID)
New-Item -ItemType Directory -Force -Path $gen | Out-Null
$harness = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $dir "_harness.js")
$builtinSource = (Join-Path $root "external\nem.mac\Resources\scripts").Replace("\", "/")
$examples = (Join-Path $root "external\nem.mac\docs\examples").Replace("\", "/")
try {
    $tests = @(Get-ChildItem -LiteralPath $dir -Filter *.js | Where-Object { $_.Name -ne "_harness.js" } | Sort-Object Name)
    Initialize-NemOnly "spec-test" $Only $args   # "a,b"・"a","b"・-Only a b を全部読む
    $tests = @($tests | Where-Object { Test-NemWanted $_.BaseName })
    if (-not (Complete-NemOnly "試験") -or $tests.Count -eq 0) { Write-Host "[spec-test] FAIL: no tests"; exit 1 }
    foreach ($t in $tests) {
        $text = (Get-Content -Raw -Encoding UTF8 -LiteralPath $t.FullName).Replace("{builtin}", $builtinSource).Replace("{examples}", $examples)
        $parts = [regex]::Split($text, '(?m)^//@(sleep|step)[ 	]+(.*?)[ 	]*?$')
        $steps = New-Object System.Collections.ArrayList
        $files = [ordered]@{ "harness.js" = $harness; "test.js" = $parts[0] }
        [void]$steps.Add(@{ call = "load-file"; args = @{ path = "harness.js" } })
        [void]$steps.Add(@{ call = "load-file"; args = @{ path = "test.js" } })
        for ($i = 1; $i -lt $parts.Count; $i += 3) {
            if ($parts[$i] -eq "sleep") { [void]$steps.Add(@{ sleep = [int]$parts[$i + 1] }) }
            else { [void]$steps.Add(($parts[$i + 1] | ConvertFrom-Json -AsHashtable)) }
            if ($parts[$i + 2].Trim()) {
                $code = $parts[$i + 2] + "`n;'phase-ok'"
                [void]$steps.Add(@{ call = "eval-expression"; args = @{ code = $code }; expect = "phase-ok" })
            }
        }
        [void]$steps.Add(@{ sleep = 50 })
        for ($i = 0; $i -lt 30; $i++) {
            [void]$steps.Add(@{ call = "eval-expression"; args = @{ code = "TT.report($i)" }; expect = "ok" })
        }
        $script = [ordered]@{ name = $t.BaseName; setup = @{ files = $files }; steps = $steps }
        $json = $script | ConvertTo-Json -Depth 8
        [System.IO.File]::WriteAllText((Join-Path $gen ($t.BaseName + ".json")), $json, (New-Object System.Text.UTF8Encoding($false)))
    }
    $argsList = @{ ScriptDir = $gen; SkipRegistry = $true; Out = (Join-Path $root "build\spec-test") }
    if ($Exe) { $argsList.Exe = $Exe }
    & (Join-Path $PSScriptRoot "conformance.ps1") @argsList
    $code = $LASTEXITCODE
} finally {
    Remove-Item -LiteralPath $gen -Recurse -Force -ErrorAction SilentlyContinue
}
exit $code
