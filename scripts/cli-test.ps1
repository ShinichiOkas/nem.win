# 起動の引数の確かめ（docs\spec\cli.md §4〜§6・§8・§12.1）。プロセスを起こして、標準出力・標準エラーのバイト列と終了コードを見る。
#   powershell -File scripts\cli-test.ps1 [-Exe build\nem.exe]
# 1. docs\spec\conformance\cli\*.json（共通仕様の台本）を全段、この実行ファイル（nem・隣の nem-mcp・nem-agent）で通す。
#    台本の実行器 #136 とは別に、手元で通すための物（実行器の本体はここに置かない・同じ判定の仕方で独立に確かめる）
# 2. 台本に無い確かめ: 出力は UTF-8・BOM なし・CRLF なし／--chdir の無いディレクトリは 1／-l・-f・--eval の取り次ぎ（#135）
# 状態の置き場は空の一時ディレクトリに向け、NEM_SOCKET を消す（起動中の別の nem へ取り次がない。窓を出す引数は使わない）。
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$bin = Split-Path $Exe -Parent
$specVersion = (Get-Content -LiteralPath (Join-Path $root "docs\spec\VERSION") -Raw).Trim()
$home_ = Join-Path ([IO.Path]::GetTempPath()) ("nem-cli-test-" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
New-Item -ItemType Directory -Force -Path $home_ | Out-Null
$env:NEM_HOME = $home_
Remove-Item Env:\NEM_SOCKET -ErrorAction SilentlyContinue
$script:Fail = 0
$script:Count = 0

function Join-Arguments([string[]]$a) {
    # CommandLineToArgvW の規則で 1 本の文字列にする（Windows PowerShell 5.1 の ProcessStartInfo に ArgumentList が無いため）
    ($a | ForEach-Object {
        $s = [string]$_
        if ($s -eq "") { '""' }
        elseif ($s -notmatch '[\s"]') { $s }
        else { '"' + (($s -replace '(\*)"', '$1$1\"') -replace '(\+)$', '$1$1') + '"' }
    }) -join " "
}

function Invoke-Cli([string]$path, [string[]]$arguments) {
    $psi = New-Object Diagnostics.ProcessStartInfo
    $psi.FileName = $path
    $psi.Arguments = Join-Arguments $arguments
    $psi.UseShellExecute = $false
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.CreateNoWindow = $true
    $p = [Diagnostics.Process]::Start($psi)
    $out = New-Object IO.MemoryStream; $err = New-Object IO.MemoryStream
    $t1 = $p.StandardOutput.BaseStream.CopyToAsync($out); $t2 = $p.StandardError.BaseStream.CopyToAsync($err)
    if (-not $p.WaitForExit(30000)) { $p.Kill(); return @{ Exit = -1; Out = [byte[]]@(); Err = [byte[]]@(); Timeout = $true } }
    $t1.Wait(); $t2.Wait()
    @{ Exit = $p.ExitCode; Out = $out.ToArray(); Err = $err.ToArray(); Timeout = $false }
}

$utf8 = New-Object Text.UTF8Encoding($false, $true)
function Get-Text([byte[]]$b) { try { $utf8.GetString($b) } catch { "<UTF-8 でないバイト列>" } }

function Check([string]$what, [bool]$ok, [string]$detail = "") {
    $script:Count++
    if (-not $ok) { $script:Fail++; Write-Host "FAIL $what $detail" }
}

# ---- 1. 共通仕様の台本
foreach ($file in (Get-ChildItem -LiteralPath (Join-Path $root "docs\spec\conformance\cli") -Filter "*.json" | Sort-Object Name)) {
    $script = Get-Content -LiteralPath $file.FullName -Raw -Encoding UTF8 | ConvertFrom-Json
    $n = 0
    foreach ($step in $script.steps) {
        $n++
        $exeName = if ($step.exe) { [string]$step.exe } else { "nem" }
        $path = Join-Path $bin ($exeName + ".exe")
        $r = Invoke-Cli $path @($step.argv | ForEach-Object { [string]$_ })
        $label = "$($script.name) #$n [$exeName $(($step.argv) -join ' ')]"
        $stdout = Get-Text $r.Out; $stderr = Get-Text $r.Err
        Check "$label exit" ($r.Exit -eq [int]$step.exit) "got $($r.Exit) want $($step.exit)"
        foreach ($pair in @(@("stdout", $stdout, $step.stdout, $step.stdoutRegex), @("stderr", $stderr, $step.stderr, $step.stderrRegex))) {
            $name, $got, $exact, $regex = $pair
            if ($null -ne $regex) {
                $re = ([string]$regex).Replace("{specVersion}", [regex]::Escape($specVersion))
                Check "$label $name" ($got -match ("^(?:" + $re + ")$")) "got: $($got -replace "`n", '\n')"
            } elseif ($null -ne $exact) {
                Check "$label $name" ($got -ceq [string]$exact) "got: $($got -replace "`n", '\n')"
            }
        }
    }
}

# ---- 2. 台本に無い確かめ
$h = Invoke-Cli $Exe @("--help")
Check "help: BOM なし" (-not ($h.Out.Length -ge 3 -and $h.Out[0] -eq 0xEF -and $h.Out[1] -eq 0xBB -and $h.Out[2] -eq 0xBF))
Check "help: CR を含まない" (-not ($h.Out -contains 13))
Check "help: 最後の行にも LF" ($h.Out.Length -gt 0 -and $h.Out[$h.Out.Length - 1] -eq 10)
$v = Invoke-Cli $Exe @("-V")
$vt = (Get-Text $v.Out)
Check "version: 1 行" (($vt -split "`n").Count -eq 2 -and $vt.EndsWith("`n"))
$sub = Invoke-Cli $Exe @("--chdir", (Join-Path $home_ "no-such-directory"), "a.txt")
Check "chdir: 無いディレクトリは 1" ($sub.Exit -eq 1 -and $sub.Out.Length -eq 0 -and (Get-Text $sub.Err).StartsWith("nem: ") -and (Get-Text $sub.Err).EndsWith("`n"))
$mcp = Invoke-Cli (Join-Path $bin "nem-mcp.exe") @("-V")
Check "nem-mcp --version は nem の版と同じ" ((Get-Text $mcp.Out) -eq ("nem-mcp " + ($vt -replace '^nem (\S+) .*$', '$1').Trim() + "+spec.$specVersion`n"))
$ag = Invoke-Cli (Join-Path $bin "nem-agent.exe") @("-V")
Check "nem-agent --version は nem の版の表記と同じ" ((Get-Text $ag.Out) -eq ("nem-agent " + $vt.Substring(4)))
$agShort = Invoke-Cli (Join-Path $bin "nem-agent.exe") @("only-one")
$agHelp = Invoke-Cli (Join-Path $bin "nem-agent.exe") @("--help")
Check "nem-agent: 引数不足は --help と同じ文を標準エラーに・2" ($agShort.Exit -eq 2 -and $agShort.Out.Length -eq 0 -and (Get-Text $agShort.Err) -ceq (Get-Text $agHelp.Out))

Remove-Item -LiteralPath $home_ -Recurse -Force -ErrorAction SilentlyContinue
if ($script:Fail -gt 0) { Write-Host "[cli-test] FAIL: $($script:Fail) / $($script:Count)"; exit 1 }
Write-Host "[cli-test] OK: $($script:Count) checks"
exit 0
