# docs/survival-todo.md を作り直す。項目は同梱の survival-card.js、キーは仕様の registry.json から引く。
# -Dump に起動版の登録簿の出力（仕様の registry.json と同じ形の commands と keymaps）を渡すと、起動版の欄が埋まる。
# 欄は手で直さない。
param(
    [string]$Spec = (Join-Path $PSScriptRoot '..\.claude\worktrees\rewrite-lead\external\nem.mac'),
    [string]$Dump,
    [string]$Out = (Join-Path $PSScriptRoot '..\docs\survival-todo.md')
)
$ErrorActionPreference = 'Stop'
$card = Get-Content (Join-Path $Spec 'Resources\modes\survival-card.js') -Raw -Encoding UTF8
$reg = Get-Content (Join-Path $Spec 'docs\spec\generated\registry.json') -Raw -Encoding UTF8 | ConvertFrom-Json

function Get-KeyTable($registry) {
    $table = @{}
    foreach ($mapName in @('global', 'minibuffer')) {
        foreach ($b in @($registry.keymaps.$mapName)) {
            if (-not $table.ContainsKey($b.command)) { $table[$b.command] = New-Object System.Collections.Generic.List[string] }
            $table[$b.command].Add($b.key)
        }
    }
    $table
}
$keys = Get-KeyTable $reg
$preferred = @{}
$prefBlock = [regex]::Match($card, '(?s)preferredKeys:\s*\{(.*?)\n\s*\},').Groups[1].Value
foreach ($m in [regex]::Matches($prefBlock, '"([^"]+)":\s*\[([^\]]*)\]')) {
    $preferred[$m.Groups[1].Value] = @([regex]::Matches($m.Groups[2].Value, '"([^"]+)"') | ForEach-Object { $_.Groups[1].Value })
}

$have = $null
if ($Dump) {
    $d = Get-Content $Dump -Raw -Encoding UTF8 | ConvertFrom-Json
    $have = @{}
    foreach ($c in @($d.commands)) { $have[$c.name] = [bool]$c.implemented }
}

$rows = New-Object System.Collections.Generic.List[string]
$total = 0; $done = 0
foreach ($s in [regex]::Matches($card, '(?s)\{title:\s*"((?:[^"\\]|\\.)*)",\s*items:\s*\[(.*?)\n\s*\]\}')) {
    $rows.Add(''); $rows.Add('## ' + $s.Groups[1].Value.Replace('\\', '\')); $rows.Add('')
    $rows.Add('| キー | コマンド | 説明 | 起動版 |'); $rows.Add('|---|---|---|---|')
    foreach ($i in [regex]::Matches($s.Groups[2].Value, '\["([^"]+)",\s*"((?:[^"\\]|\\.)*)"\]')) {
        $name = $i.Groups[1].Value
        $k = if ($preferred.ContainsKey($name)) { $preferred[$name] } elseif ($keys.ContainsKey($name)) { @($keys[$name])[0] } else { @("M-x $name") }
        $kt = (@($k) | ForEach-Object { '`' + $_.Replace('|', '\|').Replace('`', '``') + '`' }) -join ' / '
        if ($null -eq $have) { $st = '未実装' } elseif ($have[$name]) { $st = '実装あり' } else { $st = '未実装' }
        $total++; if ($st -eq '実装あり') { $done++ }
        $rows.Add("| $kt | ``$name`` | $($i.Groups[2].Value.Replace('|', '\|')) | $st |")
    }
}
$stamp = Get-Date -Format 'MM-dd HH:mm'
$source = if ($Dump) { '起動版の登録簿から自動で判定' } else { '起動版には編集のコマンドがまだ無いので、全部 未実装' }
$head = @(
    '# Survival Card の TODO（抜けの確かめ。作り直しの版）', '',
    "**起動版で実装あり: $done / $total**（$stamp。$source）", '',
    '- 項目は Mac の同梱の `survival-card.js`（仕様 083963f）の全部。キーは仕様の登録簿の割り当て。`scripts/survival-todo.ps1` が作る（手で直さない）。',
    '- 「実装あり」は、起動版の登録簿でそのコマンドが実装済みになっていること。**キーを押して正しく動くことの確認ではない。**',
    '- 作り直す前のコードで付けた「済」は引き継がない（旧い一覧は `docs/archive/survival-todo-oldcode.md`）。',
    '- 全体の進み具合は `docs/todo.md`（大きい機能の単位）。この一覧は抜けを見つけるためのもの。'
)
[System.IO.File]::WriteAllText($Out, (($head + $rows) -join "`n") + "`n", (New-Object System.Text.UTF8Encoding($false)))
"項目 $total・実装あり $done -> $Out"
