# 仕様の監査（概念・コマンド・キー）の台本（ck\*.nemt）を走らせる。失敗した段は元の *.nemt の行で示す。regress の段（ck-run）。
#   powershell -File docs\spec-audit\ck\run.ps1 [-Only c-buffers*] [-Exe build\nem.exe] [-Log out\ck-run.log]
# 終了コード（#124）: 台本が 1 本でも失敗・0 本しか走らなかった・台本の生成や実行器の失敗なら 1。全部通ったときだけ 0。
# 全文は -Log（既定 out\ck-run.log）にも書き、最後に失敗した台本の一覧を出す。
# 名前が -nojs で終わる台本は、JavaScript が無い状態（WebView2 ランタイムの場所を無い所に向ける。子の nem にだけ効く）で、ほかと別に走らせる。
param([string[]]$Only = @(), [string]$Exe = "", [string]$Log = "", [string]$Dir = "")   # -Dir: 台本の置き場（試験 tests\ck-run 用。既定はこの場所）
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$repo = Split-Path (Split-Path (Split-Path $here -Parent) -Parent) -Parent
$srcDir = if ($Dir) { $Dir } else { $here }
. (Join-Path $repo "scripts\lib\only-filter.ps1")
Initialize-NemOnly "ck-run" $Only $args   # "a,b"・"a","b"・-Only a b を全部読む。0 件・当たらない指定は失敗
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
if (-not $Log) { $Log = Join-Path $repo "out\ck-run.log" }
New-Item -ItemType Directory -Force -Path (Split-Path $Log -Parent) | Out-Null
$gen = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ck-gen-" + $PID)
$utf8 = New-Object System.Text.UTF8Encoding($false)
$logWriter = New-Object System.IO.StreamWriter($Log, $false, $utf8)
function Say([string]$s) { Write-Host $s; $logWriter.WriteLine($s) }
$failedScripts = New-Object System.Collections.Generic.List[string]
$code = 1
try {
    $srcs = @(Get-ChildItem -LiteralPath $srcDir -Filter *.nemt | Sort-Object Name)
    $srcs = @($srcs | Where-Object { Test-NemWanted $_.BaseName })
    if (-not (Complete-NemOnly "台本")) { Say "ck-run FAIL: 絞り込みが台本に当たらない"; exit 1 }
    if ($srcs.Count -eq 0) { Say "ck-run FAIL: 台本が 0 本（何も確かめていないので合格にしない）"; exit 1 }
    $env:PYTHONIOENCODING = "utf-8"
    [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
    $groups = @(
        @{ Name = "normal"; Srcs = @($srcs | Where-Object { $_.BaseName -notlike "*-nojs" }); NoJs = $false },
        @{ Name = "nojs"; Srcs = @($srcs | Where-Object { $_.BaseName -like "*-nojs" }); NoJs = $true })
    $passed = 0
    $confExit = 0
    foreach ($g in $groups) {
        if ($g.Srcs.Count -eq 0) { continue }
        $gdir = Join-Path $gen $g.Name
        $null = & python -I (Join-Path $here "gen.py") $gdir @($g.Srcs | ForEach-Object { $_.FullName })
        if ($LASTEXITCODE -ne 0) { Say "ck-run FAIL: gen.py が失敗した（終了コード $LASTEXITCODE）"; exit 1 }
        $global:LASTEXITCODE = 0
        $savedWv = [Environment]::GetEnvironmentVariable("WEBVIEW2_BROWSER_EXECUTABLE_FOLDER")
        if ($g.NoJs) { [Environment]::SetEnvironmentVariable("WEBVIEW2_BROWSER_EXECUTABLE_FOLDER", (Join-Path $gen "no-webview2")) }
        try { $lines = & (Join-Path $repo "scripts\conformance.ps1") -Exe $Exe -Out (Join-Path $gdir "out") -SkipRegistry -ScriptDir $gdir 6>&1 }
        finally { [Environment]::SetEnvironmentVariable("WEBVIEW2_BROWSER_EXECUTABLE_FOLDER", $savedWv) }
        if ([int]$LASTEXITCODE -ne 0) { $confExit = [int]$LASTEXITCODE }
        foreach ($l in $lines) {
            $s = [string]$l
            if ($s -match '^(?:ERROR )?FAIL (\S+) #(\d+): (.*)$') {
                $name = $Matches[1]; $step = [int]$Matches[2]; $rest = $Matches[3]
                if (-not $failedScripts.Contains($name)) { $failedScripts.Add($name) }
                $mapFile = Join-Path $gdir "$name.map"
                $no = "?"
                if (Test-Path -LiteralPath $mapFile) {
                    $row = @(Get-Content -LiteralPath $mapFile -Encoding UTF8) | Where-Object { $_.StartsWith("$step`t") } | Select-Object -First 1
                    if ($row) { $no = $row.Split("`t")[1] }
                }
                Say "FAIL ${name}:$no  $rest"
            } else {
                if ($s -match '^--- scripts: (\d+) 本すべて PASS') { $passed += [int]$Matches[1] }
                Say $s
            }
        }
    }
    # 一覧（rows.txt）から作る concepts-commands-keys.md が最新か（絞り込み無しのときだけ。mkdoc.py の出力と 1 バイトも違わないこと）
    $docBad = $false
    if ($Only.Count -eq 0 -and $args.Count -eq 0 -and -not $Dir) {
        $docOut = Join-Path $gen "concepts-commands-keys.md"
        New-Item -ItemType Directory -Force -Path $gen | Out-Null
        $null = & python -I -X utf8 (Join-Path $here "mkdoc.py") (Join-Path $here "rows.txt") $docOut
        $committed = Join-Path $repo "docs\spec-audit\concepts-commands-keys.md"
        if ($LASTEXITCODE -ne 0) { Say "ck-run FAIL: mkdoc.py が失敗した（終了コード $LASTEXITCODE）"; $docBad = $true }
        elseif (-not (Test-Path -LiteralPath $docOut) -or -not (Test-Path -LiteralPath $committed) -or ([System.IO.File]::ReadAllText($docOut) -ne [System.IO.File]::ReadAllText($committed))) {
            Say "ck-run FAIL: docs\spec-audit\concepts-commands-keys.md が ck\rows.txt から作った物と違う（python -I -X utf8 docs\spec-audit\ck\mkdoc.py docs\spec-audit\ck\rows.txt docs\spec-audit\concepts-commands-keys.md で作り直す）"
            $docBad = $true
        }
    }
    if ($confExit -ne 0) { Say "ck-run FAIL: 実行器（scripts\conformance.ps1）の終了コード $confExit" }
    if ($failedScripts.Count -gt 0) { Say ("ck-run FAIL: 失敗した台本 {0} 本: {1}" -f $failedScripts.Count, ($failedScripts -join ", ")) }
    if ($confExit -eq 0 -and $failedScripts.Count -eq 0 -and -not $docBad) {
        if ($passed -eq $srcs.Count) { Say ("ck-run: 台本 {0} 本すべて PASS" -f $passed); $code = 0 }
        else { Say ("ck-run FAIL: 台本 {0} 本のうち PASS は {1} 本（走らなかった台本がある）" -f $srcs.Count, $passed) }
    }
    Say "全文: $Log"
} finally {
    $logWriter.Dispose()
    Remove-Item -LiteralPath $gen -Recurse -Force -ErrorAction SilentlyContinue
}
exit $code
