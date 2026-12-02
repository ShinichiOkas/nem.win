# 抽出器: 登録簿（registry.json）が持つ種類。仕様の側 = docs\spec\generated\registry.json（docs\spec の中身だけに依存）、実機 = --dump-registry。
#   種類: commands・options・modes・keymaps・faces・hooks・remote
param([string]$Party, [hashtable]$Ctx)
. (Join-Path $PSScriptRoot "_lib.ps1")
$reg = if ($Party -eq "spec") { Get-SpecRegistry $Ctx } else { Get-WinRegistry $Ctx }
$out = New-Object System.Collections.ArrayList
function Add([object]$r) { [void]$out.Add($r) }
$nul = "<無>"
foreach ($c in $reg.commands) {
    $a = @{ returnType = [string]$c.returnType; recordable = [string]$c.recordable; remote = [string]$c.remote }
    if ($Party -eq "spec") { $a.implemented = "true" } else { $a.implemented = [string]$c.implemented }
    foreach ($p in $c.params) {
        $def = if ($null -ne $p.PSObject.Properties["default"]) { ConvertTo-Canon $p.default } else { $nul }
        $a["param." + $p.name] = "type=" + $p.type + " required=" + [string]$p.required + " default=" + $def
    }
    Add (New-IfaceRec -Family commands -Id $c.name -Attrs $a)
}
foreach ($o in $reg.options) {
    Add (New-IfaceRec -Family options -Id $o.name -Attrs @{ type = $o.type; default = (ConvertTo-Canon $o.default); scope = $o.scope })
}
foreach ($m in $reg.majorModes) {
    $a = @{ kind = "major"; parent = [string]$m.parent; readOnly = [string]$m.readOnly; indent = [string]($null -ne $m.indent -and $m.indent -ne $false)
            syntax = [string]($null -ne $m.syntax -and $m.syntax -ne $false); preview = [string]($null -ne $m.preview -and $m.preview -ne $false)
            electricChars = (ConvertTo-Canon $m.electricChars); optionDefaults = (ConvertTo-Canon $m.optionDefaults)
            filePatterns = ((@($m.filePatterns) | Sort-Object) -join ",") }
    Add (New-IfaceRec -Family modes -Id ("major:" + $m.name) -Attrs $a)
    foreach ($k in $m.keymap) { Add (New-IfaceRec -Family keymaps -Id ("mode:" + $m.name + "/" + $k.key) -Attrs @{ command = $k.command }) }
}
foreach ($m in $reg.minorModes) {
    Add (New-IfaceRec -Family modes -Id ("minor:" + $m.name) -Attrs @{ kind = "minor"; global = [string]$m.global; derived = [string]$m.derived })
    foreach ($k in $m.keymap) { Add (New-IfaceRec -Family keymaps -Id ("mode:" + $m.name + "/" + $k.key) -Attrs @{ command = $k.command }) }
}
foreach ($mapName in @($reg.keymaps.PSObject.Properties.Name)) {
    foreach ($k in $reg.keymaps.$mapName) { Add (New-IfaceRec -Family keymaps -Id ($mapName + "/" + $k.key) -Attrs @{ command = $k.command }) }
}
foreach ($f in $reg.faces) { Add (New-IfaceRec -Family faces -Id $f.name -Attrs @{ style = (ConvertTo-Canon $f.style) }) }
foreach ($h in $reg.hooks) { Add (New-IfaceRec -Family hooks -Id ([string]$h) -Attrs @{}) }
foreach ($n in $reg.remote.read) { Add (New-IfaceRec -Family remote -Id ("read/" + $n) -Attrs @{}) }
foreach ($n in $reg.remote.never) { Add (New-IfaceRec -Family remote -Id ("never/" + $n) -Attrs @{}) }
$out.ToArray()
