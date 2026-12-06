# 起動版を利用者の起動する場所（本体の checkout の out\nem\）へ置く。起動中の exe は殺さず、名前を変えて退ける。
#   powershell -File scripts\deploy.ps1 [-Dest <置き場>] [-BuildDir build] [-NoteFile <txt>] [-ScriptsOnly]
# -ScriptsOnly: built-in の JS（resources\scripts\*.js と nem.mac 由来の物）だけを <置き場>\nem-resources\scripts へ写して終わる。ビルドも exe の置き換えも版（修正番号）の更新もしない
#   （JS の追加・更新だけでは実行ファイルを作り直さない。external\nem.mac\docs\spec\features.md の「実行ファイルと JS の分離」）。
# 順: exe を置き換える → 置いた物がビルドの物と同じか SHA-256 で確かめる → CHANGES.txt に足す → 置いた exe に登録簿を書かせる。
# exe の置き換えか確かめに失敗したら前の版に戻し、CHANGES.txt と registry.json は書かない。
param(
    [string]$Dest = "",
    [string]$BuildDir = "",
    [string]$NoteFile = "",
    [switch]$ScriptsOnly
)
$ErrorActionPreference = "Stop"
$repo = Split-Path $PSScriptRoot -Parent
if (-not $BuildDir) { $BuildDir = Join-Path $repo "build" }
if (-not $Dest) {
    # 作業ツリーからでも本体の checkout の out\nem に置く
    $common = (& git -C $repo rev-parse --path-format=absolute --git-common-dir).Trim()
    $Dest = Join-Path (Split-Path $common -Parent) "out\nem"
}
if ($ScriptsOnly) {
    $scripts = Join-Path $Dest "nem-resources\scripts"
    New-Item -ItemType Directory -Force -Path $scripts | Out-Null
    . (Join-Path $PSScriptRoot "copy-builtin-scripts.ps1")
    $sub = Join-Path $repo "external\nem.mac"
    $drift = Get-NemSubmoduleDriftNote $sub
    if ($drift) { Write-Host "[deploy] WARN: $drift" }
    foreach ($n in @(Remove-NemStaleBuiltinScripts $sub $scripts)) { Write-Host "[deploy] removed stale built-in: $n" }
    Copy-NemBuiltinScripts $sub $scripts | Out-Null
    $legacy = @(Remove-LegacyModesDir (Join-Path $Dest "nem-resources") @(Get-ChildItem -LiteralPath $scripts -File | ForEach-Object { $_.Name }))
    if ($legacy.Count) { Write-Host "[deploy] WARN: nem-resources\modes に自分が置いた物でない物が残っている（消さない・nem は読まない）: $($legacy -join ', ')" }
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $repo "tests\builtin-bytes\check.ps1") -Placed $scripts
    if ($LASTEXITCODE -ne 0) { Write-Host "[deploy] FAIL: $scripts の built-in の JS が nem.mac の pin と違う"; exit 1 }
    foreach ($f in Get-ChildItem -LiteralPath $scripts -File -Filter "*.js") { Write-Host ("[deploy] scripts\{0} {1}" -f $f.Name, (Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash.Substring(0, 12)) }
    Write-Host "[deploy] OK: scripts だけ $scripts（exe・版は変えていない）"
    exit 0
}
if (-not (Test-Path -LiteralPath (Join-Path $BuildDir "nem.exe"))) { Write-Host "[deploy] FAIL: $BuildDir\nem.exe がない"; exit 1 }

$scripts = Join-Path $Dest "nem-resources\scripts"
New-Item -ItemType Directory -Force -Path $scripts | Out-Null
$stamp = (Get-Date -Format "yyyyMMdd-HHmmss") + "-" + $PID
# 前に退けた物は消せる物だけ消す（使用中の物は残る）
Get-ChildItem -LiteralPath $Dest -File -Filter "nem*.exe.*.deleteme" | ForEach-Object { try { [System.IO.File]::Delete($_.FullName) } catch { } }

# ---- exe を置き換える（使用中でも名前は変えられる）。外の口の道具はビルドしてあれば一緒に
$names = @("nem.exe", "nem-mcp.exe", "nem-agent.exe") | Where-Object { Test-Path -LiteralPath (Join-Path $BuildDir $_) }
$done = @()   # @{ to; backup }
$hashes = @{}
try {
    foreach ($name in $names) {
        $src = Join-Path $BuildDir $name
        $to = Join-Path $Dest $name
        $backup = $null
        if (Test-Path -LiteralPath $to) { $backup = "$to.$stamp.deleteme"; [System.IO.File]::Move($to, $backup) }
        $done += @{ to = $to; backup = $backup }
        Copy-Item -LiteralPath $src -Destination $to
        $a = (Get-FileHash -LiteralPath $src -Algorithm SHA256).Hash
        $b = (Get-FileHash -LiteralPath $to -Algorithm SHA256).Hash
        if ($a -ne $b) { throw "$name の置いた物がビルドの物と違う" }
        $hashes[$name] = $b
    }
} catch {
    Write-Host "[deploy] FAIL: exe を置き換えられない: $($_.Exception.Message)（前の版に戻す。CHANGES.txt と registry.json は書かない）"
    foreach ($d in $done) {
        try {
            if (Test-Path -LiteralPath $d.to) { [System.IO.File]::Delete($d.to) }
            if ($d.backup) { [System.IO.File]::Move($d.backup, $d.to) }
        } catch { Write-Host "[deploy] WARN: $($d.to) を戻せない（前の版: $($d.backup)）" }
    }
    exit 1
}
Get-ChildItem -LiteralPath $Dest -File -Filter "nem*.exe.*.deleteme" | ForEach-Object { try { [System.IO.File]::Delete($_.FullName) } catch { } }
foreach ($name in $names) { Write-Host ("[deploy] {0} sha256={1} (ビルドの物と一致)" -f $name, $hashes[$name].Substring(0, 16)) }

. (Join-Path $PSScriptRoot "copy-builtin-scripts.ps1")
$sub = Join-Path $repo "external\nem.mac"
$drift = Get-NemSubmoduleDriftNote $sub
if ($drift) { Write-Host "[deploy] WARN: $drift" }
foreach ($n in @(Remove-NemStaleBuiltinScripts $sub $scripts)) { Write-Host "[deploy] removed stale built-in: $n" }
Copy-NemBuiltinScripts $sub $scripts | Out-Null
$legacy = @(Remove-LegacyModesDir (Join-Path $Dest "nem-resources") @(Get-ChildItem -LiteralPath $scripts -File | ForEach-Object { $_.Name }))
if ($legacy.Count) { Write-Host "[deploy] WARN: nem-resources\modes に自分が置いた物でない物が残っている（消さない・nem は読まない）: $($legacy -join ', ')" }
# 置いた JS が pin の blob と 1 バイトも違わないこと（違えば古い JS を載せた壊れた組。exe は置いた後なので、前の版へは戻さず失敗で知らせる）
& powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $repo "tests\builtin-bytes\check.ps1") -Placed $scripts
if ($LASTEXITCODE -ne 0) { Write-Host "[deploy] FAIL: $scripts の built-in の JS が nem.mac の pin と違う"; exit 1 }
# JS の橋の頁と包み（exe に埋め込まれていなければ隣に置く）
$js = Join-Path $repo "js"
if (Test-Path -LiteralPath $js) {
    $d = Join-Path $Dest "nem-resources\js"
    New-Item -ItemType Directory -Force -Path $d | Out-Null
    Copy-Item -Path (Join-Path $js "*") -Destination $d -Recurse -Force
}

# ---- 置いた exe の版の情報（cmake/build-info.cmake）が、今の HEAD の commit か
$stamp = $null
$product = [string](Get-Item -LiteralPath (Join-Path $Dest "nem.exe")).VersionInfo.ProductVersion
if ($product -match '^(\S+) \(spec \S+, (\S+), \d{4}-\d\d-\d\d (\d\d:\d\d)\)$') { $stamp = @{ version = $Matches[1]; commit = $Matches[2]; time = $Matches[3] } }
$expected = (& git -C $repo rev-parse --short HEAD).Trim()
if ($stamp -and $stamp.commit -eq $expected) { Write-Host "[deploy] 版の情報: $product（HEAD と一致）" }
else { Write-Host "[deploy] WARN: 版の情報 '$product' が HEAD $expected と違う（commit してからビルドし直して置くこと）" }

# ---- CHANGES.txt の先頭に足す（exe を置いて確かめた直後に。組が分かるようにビルドの時刻と nem.exe の SHA-256 の頭を添える）
if ($NoteFile) {
    $changes = Join-Path $Dest "CHANGES.txt"
    $old = ""
    if (Test-Path -LiteralPath $changes) { $old = [System.IO.File]::ReadAllText($changes, [System.Text.Encoding]::UTF8) }
    $note = [System.IO.File]::ReadAllText($NoteFile, [System.Text.Encoding]::UTF8).Trim()
    $built = (Get-Item -LiteralPath (Join-Path $Dest "nem.exe")).LastWriteTime.ToString("HH:mm:ss")
    $commit = (& git -C $repo rev-parse --short HEAD).Trim()
    # 見出しの時刻と commit は置いた exe の版の情報から取る（M-x version の表示と同じ値）
    if ($stamp) { $built = $stamp.time; $commit = "$($stamp.version)・$($stamp.commit)" }
    # 見出しのコミットが後から引けるように、push してから置く
    $onRemote = @(& git -C $repo branch -r --contains HEAD) -match "origin/(main|rewrite)"
    if (-not $onRemote) { Write-Host "[deploy] WARN: HEAD $commit は origin に無い（push してから置くこと）"; $commit = "$commit（未 push）" }
    $head = "{0} 版（nem.exe のビルド {1}・{2}・sha256 {3}）" -f (Get-Date -Format "HH:mm"), $built, $commit, $hashes["nem.exe"].Substring(0, 12)
    [System.IO.File]::WriteAllText($changes, ($head + "`n" + $note + "`n`n" + $old), (New-Object System.Text.UTF8Encoding($true)))
}

# ---- 置いた版の登録簿（抜けの確かめ用）。窓は出ない。隔離した環境で走らせる。順番待ちで遅れることがある
$target = Join-Path $Dest "nem.exe"
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-dump-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$envs = @{ "NEM_HOME" = (Join-Path $tmp "nemhome"); "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
. (Join-Path $PSScriptRoot "lock.ps1")
$lock = $null
try {
    $lock = Enter-NemLock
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
Write-Host "[deploy] OK: $target"
