# 起動版を利用者の起動する場所（本体の checkout の out\next\）へ置く。起動中の exe は殺さず、名前を変えて退ける。
#   powershell -File next\deploy.ps1 [-Dest S:\work\develop\nem.win\out\next] [-BuildDir next\build]
param(
    [string]$Dest = "",
    [string]$BuildDir = "",
    [string]$NoteFile = ""
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$repo = Split-Path $root -Parent
if (-not $BuildDir) { $BuildDir = Join-Path $root "build" }
if (-not $Dest) {
    # 作業ツリーからでも本体の checkout の out\next に置く
    $common = (& git -C $repo rev-parse --path-format=absolute --git-common-dir).Trim()
    $Dest = Join-Path (Split-Path $common -Parent) "out\next"
}
$exe = Join-Path $BuildDir "nem-next.exe"
if (-not (Test-Path -LiteralPath $exe)) { Write-Host "[deploy] FAIL: $exe がない"; exit 1 }

$modes = Join-Path $Dest "nem-resources\modes"
New-Item -ItemType Directory -Force -Path $modes | Out-Null
$stamp = (Get-Date -Format "yyyyMMdd-HHmmss") + "-" + $PID
$target = Join-Path $Dest "nem-next.exe"
# 前に退けた物は消せる物だけ消す
Get-ChildItem -LiteralPath $Dest -File -Filter "nem-next.exe.*.deleteme" | ForEach-Object { try { [System.IO.File]::Delete($_.FullName) } catch { } }
if (Test-Path -LiteralPath $target) { [System.IO.File]::Move($target, "$target.$stamp.deleteme") }
Copy-Item -LiteralPath $exe -Destination $target
# 外の口の道具（ビルドしてあれば隣に置く）。使用中なら名前を変えて退ける
foreach ($name in @("nem-mcp.exe", "nem-agent.exe")) {
    $src = Join-Path $BuildDir $name
    if (-not (Test-Path -LiteralPath $src)) { continue }
    $to = Join-Path $Dest $name
    Get-ChildItem -LiteralPath $Dest -File -Filter "$name.*.deleteme" | ForEach-Object { try { [System.IO.File]::Delete($_.FullName) } catch { } }
    if (Test-Path -LiteralPath $to) { [System.IO.File]::Move($to, "$to.$stamp.deleteme") }
    Copy-Item -LiteralPath $src -Destination $to
}
Get-ChildItem -LiteralPath $Dest -File -Filter "nem-*.exe.*.deleteme" | ForEach-Object { try { [System.IO.File]::Delete($_.FullName) } catch { } }
Copy-Item -Path (Join-Path $repo "external\nem.mac\Resources\modes\*.js") -Destination $modes -Force
# JS の橋の頁と包み（exe に埋め込まれていなければ隣に置く）
$js = Join-Path $root "js"
if (Test-Path -LiteralPath $js) {
    $d = Join-Path $Dest "nem-resources\js"
    New-Item -ItemType Directory -Force -Path $d | Out-Null
    Copy-Item -Path (Join-Path $js "*") -Destination $d -Recurse -Force
}
Get-ChildItem -LiteralPath $Dest -File -Filter "nem-next.exe.*.deleteme" | ForEach-Object { try { [System.IO.File]::Delete($_.FullName) } catch { } }

# 置いた版の登録簿（抜けの確かめ用）。窓は出ない。隔離した環境で走らせる。
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-next-dump-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
. (Join-Path $root "lock.ps1")
$lock = Enter-NemLock
try {
    $out = Join-Path $Dest "registry.json"
    $p = Start-Process -FilePath $target -ArgumentList "--dump-registry", ('"' + $out + '"') -WorkingDirectory $tmp -PassThru
    $null = $p.Handle
    if (-not $p.WaitForExit(60000)) { $p.Kill(); Write-Host "[deploy] WARN: --dump-registry timeout" }
    else {
        $cmds = (Get-Content -Raw -Encoding UTF8 -LiteralPath $out | ConvertFrom-Json).commands
        Write-Host ("[deploy] registry.json: commands={0} implemented={1}" -f @($cmds).Count, @($cmds | Where-Object { $_.implemented }).Count)
    }
} finally {
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}

# CHANGES.txt の先頭に足す
if ($NoteFile) {
    $changes = Join-Path $Dest "CHANGES.txt"
    $old = ""
    if (Test-Path -LiteralPath $changes) { $old = [System.IO.File]::ReadAllText($changes, [System.Text.Encoding]::UTF8) }
    $note = [System.IO.File]::ReadAllText($NoteFile, [System.Text.Encoding]::UTF8).Trim()
    $text = (Get-Date -Format "HH:mm") + " 版`n" + $note + "`n`n" + $old
    [System.IO.File]::WriteAllText($changes, $text, (New-Object System.Text.UTF8Encoding($true)))
}
Write-Host "[deploy] OK: $target"
