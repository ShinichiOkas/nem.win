# scripts\iface-diff.ps1 の抽出器が使う道具（dot-source して使う）。
#   レコードの形（抽出器の契約。docs\spec-audit\iface-families.md §2）:
#     New-IfaceRec -Family <種類> -Id <種類の中で一意の ID> -Attrs @{属性名 = 文字列値} [-Planned]
#     -Planned: 仕様が「予定」と書いた物（実装に無くても欠けとは数えない）
$ErrorActionPreference = "Stop"
$script:Utf8 = New-Object System.Text.UTF8Encoding($false)

function New-IfaceRec([string]$Family, [string]$Id, [hashtable]$Attrs = @{}, [switch]$Planned) {
    $a = [ordered]@{}
    foreach ($k in ($Attrs.psbase.Keys | Sort-Object)) { $a[$k] = [string]$Attrs[$k] }
    [pscustomobject]@{ family = $Family; id = $Id; attrs = $a; planned = [bool]$Planned }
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
# 実機の登録簿（--dump-registry。-Static のときは out\nem\registry.json＝直近の起動版の出力）
function Get-WinRegistry([hashtable]$Ctx) {
    if (-not $Ctx.WinRegistry) {
        if ($Ctx.Static) {
            $p = Join-Path $Ctx.Root "out\nem\registry.json"
        } else {
            $dir = Join-Path $Ctx.OutDir "registry"
            New-Item -ItemType Directory -Force -Path $dir | Out-Null
            $null = & (Join-Path $Ctx.Root "scripts\conformance.ps1") -Exe $Ctx.Exe -Out $dir -SkipScripts 6>&1 2>&1
            $p = Join-Path $dir "registry.json"
        }
        $Ctx.WinRegistry = ConvertFrom-Json (Read-Utf8 $p)
    }
    $Ctx.WinRegistry
}
