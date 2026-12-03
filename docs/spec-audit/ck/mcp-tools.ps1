# commands §3.2: ツールの一覧は名前の順・未実装は含めない・宣言の形。窓なしの nem（--drive）の口に nem-mcp でつなぐ（隔離した NEM_HOME）。
#   powershell -File docs\spec-audit\ck\mcp-tools.ps1 [-Exe build\nem.exe]
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$exe = (Resolve-Path -LiteralPath $Exe).Path
$mcp = Join-Path (Split-Path $exe -Parent) "nem-mcp.exe"   # nem-mcp は nem と同じ場所に組まれる
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ck-mcp-" + $PID)
$nemHome = Join-Path $tmp "nemhome"
New-Item -ItemType Directory -Force -Path $nemHome | Out-Null
$envs = @{ "NEM_HOME" = $nemHome; "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1"; "NEM_SOCKET" = (Join-Path $nemHome "nem.sock") }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
$utf8 = New-Object System.Text.UTF8Encoding($false)
. (Join-Path $repo "scripts\lock.ps1")
$lock = Enter-NemLock
$script:failed = 0
$nem = $null
function Expect([string]$what, [bool]$ok, [string]$detail = "") {
    if ($ok) { Write-Host "PASS $what" } else { $script:failed++; Write-Host "FAIL $what $detail" }
}
try {
    $steps = Join-Path $tmp "serve.txt"
    [System.IO.File]::WriteAllText($steps, "sleep 15000`n", $utf8)
    $nem = Start-Process -FilePath $exe -ArgumentList "--drive", "`"$steps`"", "`"$(Join-Path $tmp 'serve.out')`"" -WorkingDirectory $tmp -PassThru
    $null = $nem.Handle
    $until = (Get-Date).AddSeconds(10)
    while (-not (Test-Path -LiteralPath $envs["NEM_SOCKET"]) -and (Get-Date) -lt $until) { Start-Sleep -Milliseconds 200 }
    Start-Sleep -Milliseconds 800
    $req = '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{}}}' + "`n" +
           '{"jsonrpc":"2.0","id":2,"method":"tools/list"}' + "`n" +
           '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"point","arguments":{}}}' + "`n"
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $mcp
    $psi.UseShellExecute = $false
    $psi.RedirectStandardInput = $true
    $psi.RedirectStandardOutput = $true
    $psi.StandardOutputEncoding = $utf8
    $m = [System.Diagnostics.Process]::Start($psi)
    $bytes = $utf8.GetBytes($req)
    $m.StandardInput.BaseStream.Write($bytes, 0, $bytes.Length)
    $m.StandardInput.Close()
    $read = $m.StandardOutput.ReadToEndAsync()
    if (-not $m.WaitForExit(20000)) { $m.Kill() }
    $lines = @($read.Result -split "`n" | Where-Object { $_.Trim() })
    $list = $lines | ForEach-Object { $_ | ConvertFrom-Json } | Where-Object { $_.id -eq 2 }
    $tools = @($list.result.tools)
    $names = [string[]]@($tools | ForEach-Object { $_.name })
    Expect "tools/list が返る" ($names.Count -gt 20) "$($names.Count)"
    $sorted = [string[]]$names.Clone()
    [Array]::Sort($sorted, [System.StringComparer]::Ordinal)
    Expect "名前の順" (($names -join ",") -ceq ($sorted -join ",")) ($names -join ",")
    Expect "未実装は含めない" (@($names | Where-Object { $_ -in @("transpose-chars", "capitalize-word", "upcase-word", "downcase-word", "redo") }).Count -eq 0)
    Expect "required は空でも付く" (@($tools | Where-Object { $null -eq $_.inputSchema.PSObject.Properties["required"] }).Count -eq 0)
    $call = $lines | ForEach-Object { $_ | ConvertFrom-Json } | Where-Object { $_.id -eq 3 }
    Expect "tools/call point" ($call.result.content[0].text -eq "0") ($call | ConvertTo-Json -Depth 6 -Compress)
    Write-Host "tools: $($names.Count)"
    if (-not $nem.WaitForExit(30000)) { $nem.Kill() }
} finally {
    if ($nem -and -not $nem.HasExited) { $nem.Kill() }
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host "--- 失敗 $script:failed"
exit ([int]($script:failed -gt 0))
