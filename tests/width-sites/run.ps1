# 字の桁数の表は 1 か所（display.md §1.1。src\boundary\Cells.cpp）。fill-paragraph など別の場所が自前の表（U+1100 以上は全部 2 桁など）を持たないことの確かめ。
#   U+F8FF（私用領域。§1.1 の外＝1 桁）30 字の語を 2 つ並べた段落（30 + 1 + 30 = 61 桁 <= 70）は、fill-paragraph で 1 行のまま。自前の表だと 2 桁に数えて 2 行に折れる。
#   powershell -File tests\width-sites\run.ps1 [-Exe out\nem\nem.exe]
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch {}
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "out\nem\nem.exe" }
$Exe = (Resolve-Path $Exe).Path
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-widthsites-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$word = [string]([char]0xF8FF) * 30
$js = 'nem.setBufferText("*scratch*", "' + $word + " " + $word + '"); nem.call("fill-paragraph")'
$scr = "sleep 6000`nkey M-:`ntype $js`nkey RET`ndump cells r`n"
$in = Join-Path $tmp "in.txt"; $out = Join-Path $tmp "out.txt"
[System.IO.File]::WriteAllText($in, $scr, (New-Object System.Text.UTF8Encoding($false)))
$envs = @{ NEM_HOME = (Join-Path $tmp "home"); USERPROFILE = $tmp; LOCALAPPDATA = (Join-Path $tmp "local"); NEM_NO_SHELL_REGISTER = "1"; NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1" }
$saved = @{}; foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
. (Join-Path $repo "scripts\lock.ps1")
. (Join-Path $repo "scripts\lib\drive-judge.ps1")   # 終了コード・step-error を失敗にする（#122）
$lock = Enter-NemLock
try {
    $p = Start-Process -FilePath $Exe -ArgumentList "--drive", ('"' + $in + '"'), ('"' + $out + '"') -WorkingDirectory $tmp -PassThru
    $null = $p.Handle
    if (-not $p.WaitForExit(120000)) { $p.Kill(); throw "時間切れ" }
} finally {
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
}
$driveText = [System.IO.File]::ReadAllText($out, (New-Object System.Text.UTF8Encoding($false)))
$dp = @(Get-DriveRawProblems -Out $driveText -Code $p.ExitCode)
if ($dp.Count) { Write-Host ("FAIL drive: " + ($dp -join "; ")); exit 1 }
$rows = @(Get-Content -LiteralPath $out -Encoding UTF8 | Where-Object { $_ -match '^\|' })
Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
if ($rows.Count -eq 1) { Write-Host "PASS fill-paragraph: U+F8FF は 1 桁（段落は 1 行）"; exit 0 }
Write-Host ("FAIL fill-paragraph: U+F8FF を 2 桁に数えて " + $rows.Count + " 行に折れた"); exit 1
