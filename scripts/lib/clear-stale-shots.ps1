# 撮影の一時フォルダの掃除の部品（dot-source して使う。tests\display-shots\shot-lib.ps1 が開始時に呼ぶ）。
# 前提: scripts\lib\remove-nem-tree.ps1（Remove-NemTree）。
. (Join-Path $PSScriptRoot "remove-nem-tree.ps1")
# 前の実行が残した撮影の一時フォルダ（%TEMP%\nemshot-*）を掃除する。消すのは、更新から $MinAgeHours 時間以上たち（フォルダ自身と直下の物の最新の更新）、
# 名前をコマンドラインに持つプロセス（nem.exe・msedgewebview2.exe など）が無い物だけ。他の役が実行中の物・直前の物は残る。消すのは Remove-NemTree（junction を先に外す）
# で、Remove-Item -Recurse は撃たない。消した数を返す。shot-lib.ps1 が dot-source された時（verify・capture・term-compare の開始）に 1 回呼ばれる
function Clear-NemStaleShots([double]$MinAgeHours = 2, [string]$Root = "") {
    if (-not $Root) { $Root = [System.IO.Path]::GetTempPath() }
    $dirs = @(Get-ChildItem -LiteralPath $Root -Directory -Filter "nemshot-*" -ErrorAction SilentlyContinue)
    if ($dirs.Count -eq 0) { return 0 }
    $limit = (Get-Date).AddHours(-$MinAgeHours)
    $old = @()
    foreach ($d in $dirs) {
        $newest = $d.LastWriteTime
        foreach ($c in @(Get-ChildItem -LiteralPath $d.FullName -Force -ErrorAction SilentlyContinue)) { if ($c.LastWriteTime -gt $newest) { $newest = $c.LastWriteTime } }
        if ($newest -lt $limit) { $old += $d }
    }
    if ($old.Count -eq 0) { return 0 }
    $cmdlines = @(Get-CimInstance -ClassName Win32_Process -ErrorAction SilentlyContinue | Where-Object { $_.CommandLine -and $_.CommandLine.Contains("nemshot-") } | ForEach-Object { $_.CommandLine })
    $removed = 0
    foreach ($d in $old) {
        $name = $d.Name
        if (@($cmdlines | Where-Object { $_.Contains($name) }).Count -gt 0) { continue }   # 中で動いているプロセスがある
        if (Remove-NemTree $d.FullName) { $removed++ }
    }
    if ($removed -gt 0) { Write-Host "[shot] 古い撮影の一時フォルダを $removed 個消した（更新から ${MinAgeHours} 時間以上・動いているプロセスなし）" }
    return $removed
}
