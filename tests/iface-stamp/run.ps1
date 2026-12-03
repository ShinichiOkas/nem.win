# iface-diff の実機の写しの有効判定の試験（#118）。regress.ps1 から呼ばれる。単独でも走る:
#   pwsh -File tests\iface-stamp\run.ps1 [-Exe build\nem.exe]
# 抽出器（scripts\iface\*.ps1・共通の部品を含む）を直したら、exe が同じでも古い写しを読まないこと:
#   win 系の写し（out\iface\win-*.json）の印に抽出器の中身の SHA-256 が入っている／live 系の写し（build\iface-diff\live-*.json）は
#   scripts\iface\*.ps1 のどれかが新しければ読まない／-Fresh（regress の全種類の回）は写しを一切読まない。
# 隔離した一時フォルダの写しの上で調べる（実物の out\iface・build\iface-diff には触れない。nem は起こさない）。
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$fail = 0
function Check([string]$Name, [bool]$Ok, [string]$Detail = "") { if ($Ok) { Write-Host "PASS $Name" } else { $script:fail++; Write-Host "FAIL $Name $Detail" } }
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-iface-stamp-" + $PID)
try {
    New-Item -ItemType Directory -Force -Path (Join-Path $tmp "scripts") | Out-Null
    Copy-Item -LiteralPath (Join-Path $root "scripts\iface") -Destination (Join-Path $tmp "scripts\iface") -Recurse
    Copy-Item -LiteralPath (Join-Path $root "scripts\lib") -Destination (Join-Path $tmp "scripts\lib") -Recurse
    foreach ($f in "lock.ps1", "webview-profile.ps1") { Copy-Item -LiteralPath (Join-Path $root "scripts\$f") -Destination (Join-Path $tmp "scripts\$f") }
    . (Join-Path $tmp "scripts\iface\_drive.ps1")
    . (Join-Path $tmp "scripts\iface\_live.ps1")
    $ctx = @{ Root = $tmp; Exe = $Exe; Static = $true; Fresh = $false; OutDir = (Join-Path $tmp "build\iface-diff") }

    # ---- win 系の写し（印 = exe の大きさ・更新時刻 + 抽出器の SHA-256）
    $recs = @([pscustomobject]@{ family = "features"; id = "a"; attrs = [ordered]@{ k = "v" }; planned = $false })
    Save-WinCache $ctx "features" $recs
    $s1 = Get-ExeStamp $ctx
    $again = @(Read-WinCache $ctx "features")
    Check "（対照）抽出器も exe も同じなら写しを読む" ($again.Count -eq 1 -and $again[0].id -eq "a") "$($again.Count)"
    $f = Join-Path $tmp "scripts\iface\features.ps1"
    [System.IO.File]::AppendAllText($f, "`n# 抽出器を直した（中身が変わる）`n")
    $script:IfaceExtractorsHash = $null
    $s2 = Get-ExeStamp $ctx
    Check "変異: 抽出器（features.ps1）の中身を変えると印が変わる" ($s1 -ne $s2) "$s1 / $s2"
    Check "変異: 抽出器を直したら、exe が同じでも古い写しを読まない（観測し直す）" ($null -eq (Read-WinCache $ctx "features"))
    $script:IfaceExtractorsHash = $null
    Save-WinCache $ctx "features" $recs
    $f2 = Join-Path $tmp "scripts\iface\_lib.ps1"
    [System.IO.File]::AppendAllText($f2, "`n# 共通の部品を直した`n")
    $script:IfaceExtractorsHash = $null
    Check "変異: 共通の部品（_lib.ps1）を直しても古い写しを読まない" ($null -eq (Read-WinCache $ctx "features"))
    $script:IfaceExtractorsHash = $null
    Save-WinCache $ctx "features" $recs
    [System.IO.File]::AppendAllText((Join-Path $tmp "scripts\lock.ps1"), "`n# lock.ps1 を直した`n")
    $script:IfaceExtractorsHash = $null
    Check "変異: lock.ps1 を直しても古い写しを読まない" ($null -eq (Read-WinCache $ctx "features"))

    # ---- live 系の写し（更新時刻）
    New-Item -ItemType Directory -Force -Path $ctx.OutDir | Out-Null
    Save-IfaceLiveCache $ctx "mcp" @{ recs = @(@{ family = "mcp"; id = "x"; attrs = @{ a = "1" } }) }
    $liveFile = Join-Path $ctx.OutDir "live-mcp.json"
    $past = [DateTime]::UtcNow.AddMinutes(-5)
    foreach ($g in @(Get-ChildItem -LiteralPath (Join-Path $tmp "scripts\iface") -Filter *.ps1) + @(Get-Item (Join-Path $tmp "scripts\lock.ps1")) + @(Get-Item $Exe | Where-Object { $false })) { $g.LastWriteTimeUtc = $past.AddMinutes(-5) }
    (Get-Item -LiteralPath $liveFile).LastWriteTimeUtc = $past
    $extFile = Join-Path $tmp "scripts\iface\mcp.ps1"
    $ctxLive = @{ Root = $tmp; Exe = (Join-Path $tmp "no-such.exe"); Static = $true; Fresh = $false; OutDir = $ctx.OutDir }
    $c = Get-IfaceLiveCache $ctxLive "mcp" $extFile
    Check "（対照）部品が写しより古ければ live の写しを読む" ($null -ne $c -and @($c.recs).Count -eq 1)
    (Get-Item -LiteralPath (Join-Path $tmp "scripts\iface\_lib.ps1")).LastWriteTimeUtc = [DateTime]::UtcNow
    Check "変異: 共通の部品（_lib.ps1）が写しより新しければ live の写しを読まない（前は exe・その抽出器・_live.ps1 だけ見ていた）" ($null -eq (Get-IfaceLiveCache $ctxLive "mcp" $extFile))
    (Get-Item -LiteralPath (Join-Path $tmp "scripts\iface\_lib.ps1")).LastWriteTimeUtc = $past.AddMinutes(-5)
    (Get-Item -LiteralPath (Join-Path $tmp "scripts\lock.ps1")).LastWriteTimeUtc = [DateTime]::UtcNow
    Check "変異: lock.ps1 が写しより新しければ live の写しを読まない" ($null -eq (Get-IfaceLiveCache $ctxLive "mcp" $extFile))
    (Get-Item -LiteralPath (Join-Path $tmp "scripts\lock.ps1")).LastWriteTimeUtc = $past.AddMinutes(-5)
    $ctxFresh = @{ Root = $tmp; Exe = (Join-Path $tmp "no-such.exe"); Static = $true; Fresh = $true; OutDir = $ctx.OutDir }
    Check "変異: -Fresh は写しがあっても読まない" ($null -eq (Get-IfaceLiveCache $ctxFresh "mcp" $extFile))
    $ctxLive2 = @{ Root = $tmp; Exe = (Join-Path $tmp "no-such.exe"); Static = $false; Fresh = $false; OutDir = $ctx.OutDir }
    Check "-Static でなければ（実機つき）写しは読まない" ($null -eq (Get-IfaceLiveCache $ctxLive2 "mcp" $extFile))
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
if ($fail) { Write-Host "FAIL iface-stamp: $fail 件"; exit 1 }
Write-Host "iface-stamp: すべて通った"
exit 0
