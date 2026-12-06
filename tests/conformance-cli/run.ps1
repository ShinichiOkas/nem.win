# 起動の引数の適合台本の実行器（scripts\conformance-cli.ps1）の試験。regress.ps1 から呼ばれる。
#   pwsh -File tests\conformance-cli\run.ps1
# 台本どおりに出力する偽の実行ファイル（tests\conformance-cli\fake-cli.cpp。試験の道具）を MSVC で組み、共通仕様の台本（docs\spec\conformance\cli）から
# 表を作って、⑴ 通る ⑵ 出力・終了コード・正規表現・実行ファイルの欠け・時間切れ・台本の定義の誤りを 1 つずつ変えると、落ちた段を名指しして失敗する ことを確かめる。
# 本物の nem は起こさない（実機の確かめは scripts\conformance-cli.ps1 を regress が走らせる）。ユーザーの nem・~/.nem には触れない。
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh" } else { "powershell" }
$utf8 = New-Object System.Text.UTF8Encoding($false)
$runner = Join-Path $root "scripts\conformance-cli.ps1"
$specDir = Join-Path $root "docs\spec\conformance\cli"
$specVersion = ([System.IO.File]::ReadAllText((Join-Path $root "docs\spec\VERSION"), $utf8)).Trim()
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-cli-conf-test-" + $PID)
$fail = 0
function Check([string]$Name, [bool]$Ok, [string]$Detail = "") { if ($Ok) { Write-Host "PASS $Name" } else { $script:fail++; Write-Host "FAIL $Name`n$Detail" } }

# ---- 偽の実行ファイルを組む（build.ps1 と同じ VsDevCmd の読み方）
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { Write-Host "FAIL conformance-cli: Visual Studio Build Tools not found"; exit 1 }
    $env:PATH = (Split-Path $vswhere -Parent) + ";" + $env:PATH
    $lines = cmd /c "`"$(Join-Path $vs 'Common7\Tools\VsDevCmd.bat')`" -arch=x64 -host_arch=x64 -no_logo && set"
    foreach ($l in $lines) { $i = $l.IndexOf('='); if ($i -gt 0) { Set-Item -Path ("env:" + $l.Substring(0, $i)) -Value $l.Substring($i + 1) } }
}
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$fakeDir = Join-Path $tmp "fake"
New-Item -ItemType Directory -Force -Path $fakeDir | Out-Null
$obj = Join-Path $tmp "obj"
New-Item -ItemType Directory -Force -Path $obj | Out-Null
$built = Join-Path $obj "fake.exe"
& cl.exe /nologo /O1 /EHsc /utf-8 /std:c++20 /Fo"$obj\" /Fe"$built" (Join-Path $PSScriptRoot "fake-cli.cpp") /link shell32.lib | Write-Host
if (-not (Test-Path $built)) { Write-Host "FAIL conformance-cli: 偽の実行ファイルが組めない"; exit 1 }
foreach ($n in "nem", "nem-mcp", "nem-agent") { Copy-Item $built (Join-Path $fakeDir "$n.exe") }

function ToHex([string]$s) { ($utf8.GetBytes($s) | ForEach-Object { $_.ToString("x2") }) -join "" }
# 台本の段から、偽の実行ファイルの表の項目を作る（出力は台本の期待そのまま。正規表現の段は、候補のうち合う物）
function New-Entries([string]$Dir) {
    $out = @()
    foreach ($f in (Get-ChildItem -LiteralPath $Dir -Filter *.json | Sort-Object Name)) {
        $d = [System.IO.File]::ReadAllText($f.FullName, $utf8) | ConvertFrom-Json
        foreach ($st in @($d.steps)) {
            $keys = @($st.PSObject.Properties.Name)
            $exe = if ($keys -contains "exe") { [string]$st.exe } else { "nem" }
            $o = @{}
            foreach ($ch in "stdout", "stderr") {
                if ($keys -contains $ch) { $o[$ch] = [string]$st.$ch }
                elseif ($keys -contains ($ch + "Regex")) {
                    $pat = "\A(?:" + ([string]$st.($ch + "Regex")).Replace("{specVersion}", [regex]::Escape($specVersion)) + ")\z"
                    $cands = @("$exe 0.1.1 (spec $specVersion, abc1234, 2026-12-07 10:00)`n", "$exe 0.1.1+spec.$specVersion`n")
                    $hit = $cands | Where-Object { [regex]::IsMatch($_, $pat) } | Select-Object -First 1
                    if ($null -eq $hit) { throw "正規表現に合う例を作れない: $pat" }
                    $o[$ch] = $hit
                } else { $o[$ch] = "" }
            }
            $out += [pscustomobject]@{ Exe = $exe; Argv = @($st.argv | ForEach-Object { [string]$_ }); Exit = [string]$st.exit; Stdout = $o["stdout"]; Stderr = $o["stderr"] }
        }
    }
    return $out
}
function Write-Table([string]$Dir, $Entries) {
    $lines = foreach ($e in $Entries) {
        $k = if ($e.Argv.Count -eq 0) { "-" } else { ($e.Argv | ForEach-Object { ToHex $_ }) -join "," }
        "$($e.Exe)`t$k`t$($e.Exit)`t$(ToHex $e.Stdout)`t$(ToHex $e.Stderr)"
    }
    [System.IO.File]::WriteAllText((Join-Path $Dir "fake-table.txt"), (($lines -join "`n") + "`n"), $utf8)
}
function Run-Runner([string]$ScriptDir, [string[]]$Extra = @()) {
    $o = (& $ps -NoProfile -File $runner -Exe (Join-Path $fakeDir "nem.exe") -ScriptDir $ScriptDir -TimeoutSec 3 -NoLock @Extra 2>&1 | Out-String)
    [pscustomobject]@{ Code = $LASTEXITCODE; Out = $o }
}
function New-ScriptDir([string]$Name, [hashtable]$Files) {
    $d = Join-Path $tmp $Name
    New-Item -ItemType Directory -Force -Path $d | Out-Null
    foreach ($k in $Files.Keys) { [System.IO.File]::WriteAllText((Join-Path $d $k), $Files[$k], $utf8) }
    return $d
}
try {
    $entries = New-Entries $specDir
    Write-Table $fakeDir $entries
    # ⑴ 共通仕様の台本の全部が、台本どおりに出力する偽の実行ファイルで通る
    $r = Run-Runner $specDir
    Check "（対照）共通仕様の台本 4 本が通る（exit 0・OK の行）" ($r.Code -eq 0 -and $r.Out -match "\[cli-conformance\] OK: 4 本" -and $r.Out -notmatch "FAIL") $r.Out
    Check "全台本が PASS（01〜04）" ((@("01-help", "02-version", "03-errors", "04-attached") | Where-Object { $r.Out -notmatch "PASS $_ " }).Count -eq 0) $r.Out

    # ⑵ 出力を 1 つずつ変える → 落ちた段を名指しして exit 1
    function Mutate([string]$Label, [scriptblock]$Edit, [string]$Expect) {
        $copy = $entries | ForEach-Object { $_.PSObject.Copy() }
        & $Edit $copy
        Write-Table $fakeDir $copy
        $r = Run-Runner $specDir
        Check "変えると落ちる: $Label" ($r.Code -eq 1 -and $r.Out -match $Expect) $r.Out
        Write-Table $fakeDir $entries
    }
    Mutate "stdout が 1 文字違う（01-help #2）" { param($e) ($e | Where-Object { $_.Exe -eq "nem" -and ($_.Argv -join " ") -eq "-h" }).Stdout += " " } "FAIL 01-help #2: stdout が違う"
    Mutate "stdout が空（01-help #1。引数が未実装の版の姿）" { param($e) ($e | Where-Object { $_.Exe -eq "nem" -and ($_.Argv -join " ") -eq "--help" }).Stdout = "" } "FAIL 01-help #1: stdout が違う"
    Mutate "終了コードが違う（03-errors #1）" { param($e) ($e | Where-Object { $_.Exe -eq "nem" -and ($_.Argv -join " ") -eq "--bogus" }).Exit = "1" } "FAIL 03-errors #1: 終了コードが違う.*期待 2・実際 1"
    Mutate "stderr が違う（03-errors #9）" { param($e) ($e | Where-Object { $_.Exe -eq "nem" -and ($_.Argv -join " ") -eq "--load" }).Stderr = "nem: x`n" } "FAIL 03-errors #9: stderr が違う"
    Mutate "stderr が出た（01-help #1 は stderr 空）" { param($e) ($e | Where-Object { $_.Exe -eq "nem" -and ($_.Argv -join " ") -eq "--help" }).Stderr = "warn`n" } "FAIL 01-help #1: stderr が違う"
    Mutate "版の表記が合わない（02-version #1）" { param($e) ($e | Where-Object { $_.Exe -eq "nem" -and ($_.Argv -join " ") -eq "--version" }).Stdout = "nem 0.1.1 (spec 9.9.9, abc, 2026-12-07 10:00)`n" } "FAIL 02-version #1: stdout が正規表現に合わない"
    Mutate "版の表記の改行が無い（全文一致）" { param($e) $x = ($e | Where-Object { $_.Exe -eq "nem-mcp" -and ($_.Argv -join " ") -eq "-V" }); $x.Stdout = $x.Stdout.TrimEnd("`n") } "FAIL 04-attached #4: stdout が正規表現に合わない"
    Mutate "nem-mcp の出力が違う（04-attached #5）" { param($e) ($e | Where-Object { $_.Exe -eq "nem-mcp" -and ($_.Argv -join " ") -eq "--bogus" }).Stderr = "nem: 不明なオプション: --bogus（nem --help で一覧）`n" } "FAIL 04-attached #5: stderr が違う"
    Mutate "CRLF が混ざる（改行を変えない）" { param($e) $x = ($e | Where-Object { $_.Exe -eq "nem" -and ($_.Argv -join " ") -eq "-x" }); $x.Stderr = $x.Stderr.Replace("`n", "`r`n") } "FAIL 03-errors #2: stderr が違う"

    # 実行ファイルが無い（nem-agent を消す）
    Remove-Item (Join-Path $fakeDir "nem-agent.exe")
    $r = Run-Runner $specDir
    Check "実行ファイルが無いと落ちる（04-attached #6）" ($r.Code -eq 1 -and $r.Out -match "FAIL 04-attached #6: 実行ファイルがありません") $r.Out
    Copy-Item $built (Join-Path $fakeDir "nem-agent.exe")

    # 時間切れ（終わらない子は止めて FAIL）
    $hang = $entries | ForEach-Object { $_.PSObject.Copy() }
    ($hang | Where-Object { $_.Exe -eq "nem" -and ($_.Argv -join " ") -eq "-V" }).Exit = "hang"
    Write-Table $fakeDir $hang
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $r = Run-Runner $specDir
    Check "終わらない子は時間切れで止めて FAIL（02-version #2）" ($r.Code -eq 1 -and $r.Out -match "FAIL 02-version #2: 時間切れ" -and $sw.Elapsed.TotalSeconds -lt 60) $r.Out
    Write-Table $fakeDir $entries
    $left = @(Get-Process -Name nem, nem-mcp, nem-agent -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($fakeDir) })
    Check "時間切れの子が残っていない" ($left.Count -eq 0) ($left | Out-String)

    # 時間切れが 3 回続けて起きたら、残りの段は起こさず FAIL にする（引数を読まずに窓を作る実装で、全段が時間切れまで待たない）
    $hang = $entries | ForEach-Object { $_.PSObject.Copy() }
    $hang | Where-Object { $_.Exe -eq "nem" } | ForEach-Object { $_.Exit = "hang" }
    Write-Table $fakeDir $hang
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $r = Run-Runner $specDir @("-Only", "03-errors")
    Check "全段が終わらない実装でも、時間切れ 3 回で打ち切る（4 段目以降は起こしていません）" ($r.Code -eq 1 -and ([regex]::Matches($r.Out, "時間切れ（")).Count -eq 3 -and $r.Out -match "FAIL 03-errors #4: 起こしていません" -and $r.Out -match "FAIL 03-errors #15: 起こしていません" -and $sw.Elapsed.TotalSeconds -lt 40) $r.Out
    Write-Table $fakeDir $entries
    # ⑶ 台本の定義の誤りは失敗（偽の合格にしない）
    $argsOk = '"argv":["--help"],"exit":0'
    $defs = [ordered]@{
        "unknown-key"   = '{"name":"a","steps":[{"argv":["-V"],"exit":0,"stdoutt":""}]}'
        "both"          = '{"name":"a","steps":[{"argv":["-V"],"exit":0,"stdout":"","stdoutRegex":"x"}]}'
        "no-exit"       = '{"name":"a","steps":[{"argv":["-V"]}]}'
        "no-argv"       = '{"name":"a","steps":[{"exit":0}]}'
        "empty-steps"   = '{"name":"a","steps":[]}'
        "no-steps"      = '{"name":"a"}'
        "bad-exe"       = '{"name":"a","steps":[{"exe":"notepad","argv":[],"exit":0}]}'
        "bad-json"      = '{"name":'
        "bad-regex"     = '{"name":"a","steps":[{"argv":["-V"],"exit":0,"stdoutRegex":"(["}]}'
    }
    foreach ($k in $defs.Keys) {
        $d = New-ScriptDir "def-$k" @{ "01-$k.json" = $defs[$k] }
        $r = Run-Runner $d
        Check "台本の誤りは失敗: $k" ($r.Code -eq 1 -and $r.Out -match "FAIL 01-$k") $r.Out
    }
    $r = Run-Runner $specDir @("-Only", "no-such-script")
    Check "当たらない -Only は失敗" ($r.Code -eq 1 -and $r.Out -match "FAIL") $r.Out

    # ⑷ 引数をそのまま渡す（空白・引用符・末尾の円記号・空の引数）と、{specVersion}・空の stdout・stdoutRegex の全文一致
    $weird = @("a b", 'c"d', "", 'e\', "日本語")
    Write-Table $fakeDir ($entries + [pscustomobject]@{ Exe = "nem"; Argv = $weird; Exit = "0"; Stdout = "ok`n"; Stderr = "" })
    $json = ConvertTo-Json -InputObject @{ name = "w"; steps = @(@{ argv = $weird; exit = 0; stdout = "ok`n"; stderr = "" }, @{ argv = $weird; exit = 0; stdoutRegex = "o.`n"; stderrRegex = "" }, @{ argv = $weird; exit = 0; stdoutRegex = "o" }) } -Depth 5
    $d = New-ScriptDir "weird" @{ "01-weird.json" = $json }
    $r = Run-Runner $d
    Check "引数（空白・引用符・空・末尾の円記号・日本語）がそのまま届く。正規表現は全文一致（部分一致の o は落ちる）" ($r.Code -eq 1 -and $r.Out -match "PASS" -eq $false -and $r.Out -match "FAIL 01-weird #3: stdout が正規表現に合わない" -and $r.Out -notmatch "FAIL 01-weird #1" -and $r.Out -notmatch "FAIL 01-weird #2") $r.Out
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
if ($fail) { Write-Host "FAIL conformance-cli: $fail 件"; exit 1 }
Write-Host "conformance-cli: すべて通った"
exit 0
