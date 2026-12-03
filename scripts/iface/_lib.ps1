# scripts\iface-diff.ps1 の抽出器が使う道具（dot-source して使う）。
#   レコードの形（抽出器の契約。docs\spec-audit\iface-families.md §2）:
#     New-IfaceRec -Family <種類> -Id <種類の中で一意の ID> -Attrs @{属性名 = 文字列値} [-Planned]
#     -Planned: 仕様が「予定」と書いた物（実装に無くても欠けとは数えない）
$ErrorActionPreference = "Stop"
$script:Utf8 = New-Object System.Text.UTF8Encoding($false)
. (Join-Path (Split-Path $PSScriptRoot -Parent) "lib\remove-nem-tree.ps1")   # Remove-NemTree（junction を残したまま木を消さない）

#     -CaseInsensitive <属性名…>: 仕様が大文字小文字を区別しないと定める属性（HTTP のヘッダ名など）だけに付ける印。既定は全部区別する（C-x e と C-x E は別）
function New-IfaceRec([string]$Family, [string]$Id, [hashtable]$Attrs = @{}, [switch]$Planned, [string[]]$CaseInsensitive = @()) {
    $a = New-Object System.Collections.Specialized.OrderedDictionary ([System.StringComparer]::Ordinal)
    foreach ($k in ($Attrs.psbase.Keys | Sort-Object)) { $a[$k] = [string]$Attrs[$k] }
    [pscustomobject]@{ family = $Family; id = $Id; attrs = $a; planned = [bool]$Planned; ci = @($CaseInsensitive) }
}
# 属性値の比較。既定は大文字小文字を区別する。$CiKeys に属性名が入っているときだけ区別しない
function Test-AttrSame([string]$Key, [string]$A, [string]$B, [string[]]$CiKeys = @()) {
    if ($CiKeys -ccontains $Key) { return ($A -ieq $B) }
    return ($A -ceq $B)
}

function Read-Utf8([string]$Path) { [System.IO.File]::ReadAllText($Path, $script:Utf8) }

# 値を鍵の順に並べた正規形の JSON 文字列（比べる用）
function ConvertTo-Canon($v) {
    if ($null -eq $v) { return "null" }
    if ($v -is [string]) { $bs = [string][char]92; return ('"' + $v.Replace($bs, $bs + $bs).Replace('"', $bs + '"') + '"') }
    if ($v -is [bool]) { return $(if ($v) { "true" } else { "false" }) }
    if ($v -is [System.ValueType]) { return ([string]$v) }
    if ($v -is [System.Collections.IEnumerable] -and $v -isnot [pscustomobject]) {
        return "[" + ((@($v) | ForEach-Object { ConvertTo-Canon $_ }) -join ",") + "]"
    }
    $props = @($v.PSObject.Properties | Sort-Object Name)
    return "{" + (($props | ForEach-Object { ('"' + $_.Name + '":' + (ConvertTo-Canon $_.Value)) }) -join ",") + "}"
}

# 仕様の機械出力の登録簿（OS ニュートラルな共通仕様の機械出力）
function Get-SpecRegistry([hashtable]$Ctx) {
    ConvertFrom-Json (Read-Utf8 (Join-Path $Ctx.Root "docs\spec\generated\registry.json"))
}
# 実機の登録簿（`nem --dump-registry`）。偽の合格を作らない作り:
#   - 古い出力を先に消す。exe の終了コード・出力の更新時刻（今回の起動以降）・JSON として読めること・commands と hooks があることを確かめ、
#     どれか欠ければ例外（抽出器の失敗 = エラー。前の回の registry.json を黙って読まない）。
#   - -Static のときは、out\nem\registry.json が「Ctx.Exe と同じ場所の exe」より新しく、中身が読めるときだけ使う（deploy.ps1 が置く物）。
#     無い・古い・別の exe のときは実機を起こして作り直す（古い写しを読まない）。
function Test-WinRegistryShape($reg) {
    $null -ne $reg -and @($reg.commands).Count -gt 0 -and @($reg.hooks).Count -gt 0 -and $null -ne $reg.keymaps -and $null -ne $reg.options
}
function Invoke-DumpRegistry([hashtable]$Ctx) {
    if (-not (Test-Path -LiteralPath $Ctx.Exe)) { throw "実機の登録簿が取れない: 実行ファイルが無い（$($Ctx.Exe)）" }
    $dir = Join-Path $Ctx.OutDir "registry"
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $iso = Join-Path $dir "iso"
    if (Test-Path -LiteralPath (Join-Path $iso "home")) { $null = Remove-NemTree (Join-Path $iso "home") -Throw }   # webview2 の子が local\ を握っていることがあるので home だけ作り直す
    New-Item -ItemType Directory -Force -Path (Join-Path $iso "home"), (Join-Path $iso "local") | Out-Null
    # 空のプロファイルの WebView2 の初回の起動は、混んでいると 120 秒を超える（#72・#80）。暖めた雛形を写す（scripts\webview-profile.ps1）
    . (Join-Path (Split-Path $PSScriptRoot -Parent) "lock.ps1")   # 雛形を作る Get-NemWebViewTemplate が Enter-NemLock を使う（先に読む。#81）
    . (Join-Path (Split-Path $PSScriptRoot -Parent) "webview-profile.ps1")
    Copy-NemWebViewProfile -Template (Get-NemWebViewTemplate -Exe $Ctx.Exe -Repo $Ctx.Root) -LocalDir (Join-Path $iso "local")
    $p = Join-Path $dir "registry.json"
    if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force }   # 前の回の出力を残さない
    $envs = @{ NEM_HOME = (Join-Path $iso "home"); USERPROFILE = $iso; LOCALAPPDATA = (Join-Path $iso "local"); NEM_NO_SHELL_REGISTER = "1"
        NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1" }
    $saved = @{}
    . (Join-Path (Split-Path $PSScriptRoot -Parent) "lock.ps1")
    $lock = Enter-NemLock
    $code = $null
    $started = [DateTime]::UtcNow.AddSeconds(-2)
    try {
        foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
        $proc = Start-Process -FilePath $Ctx.Exe -ArgumentList @("--dump-registry", ('"' + $p + '"')) -WorkingDirectory $iso -PassThru -WindowStyle Hidden
        $null = $proc.Handle
        if (-not $proc.WaitForExit(120000)) { $proc.Kill(); $proc.WaitForExit(5000) | Out-Null; throw "実機の登録簿が取れない: nem --dump-registry が 120 秒で終わらない" }
        $code = $proc.ExitCode
    } finally {
        Exit-NemLock $lock
        foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    }
    if ($code -ne 0) { throw "実機の登録簿が取れない: nem --dump-registry の終了コード $code" }
    if (-not (Test-Path -LiteralPath $p)) { throw "実機の登録簿が取れない: nem --dump-registry が出力（$p）を作らない" }
    if ((Get-Item -LiteralPath $p).LastWriteTimeUtc -lt $started) { throw "実機の登録簿が取れない: 出力の更新時刻が今回の起動より前（古い物）" }
    try { $reg = ConvertFrom-Json (Read-Utf8 $p) } catch { throw "実機の登録簿が取れない: 出力が JSON として読めない（$($_.Exception.Message)）" }
    if (-not (Test-WinRegistryShape $reg)) { throw "実機の登録簿が取れない: 出力に commands・hooks・keymaps・options のどれかが無い・空" }
    $reg
}
function Get-WinRegistry([hashtable]$Ctx) {
    if (-not $Ctx.WinRegistry) {
        $reg = $null
        if ($Ctx.Static) {
            $p = Join-Path $Ctx.Root "out\nem\registry.json"
            $same = (Test-Path -LiteralPath $p) -and (Test-Path -LiteralPath $Ctx.Exe) -and
                ((Split-Path (Resolve-Path -LiteralPath $Ctx.Exe).Path -Parent) -ieq (Split-Path (Resolve-Path -LiteralPath $p).Path -Parent)) -and
                ((Get-Item -LiteralPath $p).LastWriteTimeUtc -ge (Get-Item -LiteralPath $Ctx.Exe).LastWriteTimeUtc)
            if ($same) {
                try { $r = ConvertFrom-Json (Read-Utf8 $p); if (Test-WinRegistryShape $r) { $reg = $r } } catch { $reg = $null }
            }
        }
        if (-not $reg) { $reg = Invoke-DumpRegistry $Ctx }
        $Ctx.WinRegistry = $reg
    }
    $Ctx.WinRegistry
}