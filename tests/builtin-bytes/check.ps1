# built-in の JS が nem.mac の submodule の pin（nem.win の index のコミット）の blob と 1 バイトも違わないことの回帰（作業ツリーでなく pin。古い作業ツリーの JS を新しい exe に載せない）。窓も exe も起こさない。
#   powershell -File tests\builtin-bytes\check.ps1 [-Placed <置いた先の nem-resources\scripts>]
#   -Placed が無ければ、一時フォルダに写して確かめる
param([string]$Placed = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$submodule = Join-Path $repo "external\nem.mac"
. (Join-Path $repo "scripts\copy-builtin-scripts.ps1")
$tmp = $null
if (-not $Placed) {
    $tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-builtin-" + $PID)
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $Placed = $tmp
    foreach ($n in @(Copy-NemBuiltinScripts $submodule $tmp)) { Write-Host "[builtin] WARN: $n は pin と違う" }
}
$failed = 0
try {
    $blobs = Get-NemBuiltinBlobs $submodule
    if ($blobs.Count -eq 0) { Write-Host "[builtin] FAIL: pin の blob が読めない"; exit 1 }
    foreach ($name in $blobs.Keys) {
        $path = Join-Path $Placed $name
        if (-not (Test-Path -LiteralPath $path)) { Write-Host "[builtin] FAIL: $name が無い"; $failed++ }
        elseif ((Get-NemBlobId ([System.IO.File]::ReadAllBytes($path))) -ne $blobs[$name]) { Write-Host "[builtin] FAIL: $name のバイトが blob と違う"; $failed++ }
    }
    Write-Host "[builtin] $($blobs.Count) 本・違い $failed"
    # nem.win が足した built-in（resources\scripts\）: 置いた物がリポジトリの物（作業ツリーと HEAD の blob）と同じバイト
    $ownBlobs = @{}
    foreach ($line in @(& git -C $repo ls-tree HEAD "resources/scripts/")) { if ($line -match '^\d+ blob ([0-9a-f]{40})\t(.+)$') { $ownBlobs[(Split-Path $Matches[2] -Leaf)] = $Matches[1] } }
    $ownFailed = 0
    $own = @(Get-NemWinBuiltinScripts)
    foreach ($f in $own) {
        $path = Join-Path $Placed $f.Name
        if (-not (Test-Path -LiteralPath $path)) { Write-Host "[builtin] FAIL: $($f.Name) が無い"; $ownFailed++; continue }
        $id = Get-NemBlobId ([System.IO.File]::ReadAllBytes($path))
        if ($id -ne (Get-NemBlobId ([System.IO.File]::ReadAllBytes($f.FullName)))) { Write-Host "[builtin] FAIL: $($f.Name) が resources\scripts\ の物と違う"; $ownFailed++ }
        elseif ($ownBlobs[$f.Name] -ne $id) { Write-Host "[builtin] FAIL: $($f.Name) が HEAD の blob と違う（commit していないか、バイトが変わっている）"; $ownFailed++ }
    }
    Write-Host "[builtin] nem.win の built-in $($own.Count) 本・違い $ownFailed"
    $failed += $ownFailed
    # exe は scripts の *.js を全部読む。pin にも resources\scripts にも無い古い物（上流で消えた・名前が変わった物）が残っていれば失敗
    $known = @($blobs.Keys) + @($own | ForEach-Object { $_.Name })
    $stale = @(Get-ChildItem -LiteralPath $Placed -File -Filter "*.js" -ErrorAction SilentlyContinue | Where-Object { $known -notcontains $_.Name })
    foreach ($s in $stale) { Write-Host "[builtin] FAIL: $($s.Name) は pin にも resources\scripts にも無い古い物（exe が読んでしまう）"; $failed++ }
} finally {
    if ($tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue }
}
if ($failed) { exit 1 }
exit 0
