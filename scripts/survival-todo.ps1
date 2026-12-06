# docs/survival-todo.md を作り直す。項目は旧い一覧（docs/archive/survival-todo-oldcode.md）の全部と、
# 仕様の survival-card.js にあって旧い一覧に無い操作。旧いコードで付けたチェックと備考は引き継がない。
# 「起動版で確かめた」は docs/survival-todo-checked.json（ID -> 確かめた時刻とひとこと）からだけ付く。
# -Dump に起動版の登録簿の出力（仕様の registry.json と同じ形の commands）を渡すと「コマンド」の欄が埋まる。
# 出力は手で直さない。
param(
    [string]$Spec = (Join-Path $PSScriptRoot '..\external\nem.mac'),
    [string]$Dump
)
$ErrorActionPreference = 'Stop'
$root = Join-Path $PSScriptRoot '..'
$old = Get-Content (Join-Path $root 'docs\archive\survival-todo-oldcode.md') -Encoding UTF8
$card = Get-Content (Join-Path $Spec 'Resources\scripts\survival-card.js') -Raw -Encoding UTF8
$reg = Get-Content (Join-Path $Spec 'docs\spec\generated\registry.json') -Raw -Encoding UTF8 | ConvertFrom-Json

$checked = @{}
$checkedPath = Join-Path $root 'docs\survival-todo-checked.json'
if (Test-Path $checkedPath) {
    $j = Get-Content $checkedPath -Raw -Encoding UTF8 | ConvertFrom-Json
    foreach ($p in $j.PSObject.Properties) { $checked[$p.Name] = $p.Value }
}
$have = $null
if ($Dump) {
    $d = Get-Content $Dump -Raw -Encoding UTF8 | ConvertFrom-Json
    $have = @{}
    foreach ($c in @($d.commands)) { $have[$c.name] = [bool]$c.implemented }
}
$byKey = New-Object 'System.Collections.Generic.Dictionary[string,string]' ([System.StringComparer]::Ordinal)
foreach ($mapName in @('global', 'minibuffer')) {
    foreach ($b in @($reg.keymaps.$mapName)) { if (-not $byKey.ContainsKey($b.key)) { $byKey[$b.key] = $b.command } }
}
$names = @{}
foreach ($c in @($reg.commands)) { $names[$c.name] = $true }

function Get-CommandOf([string]$text) {
    $plain = (($text -replace '`', '') -replace '（.*$', '').Replace('\|', '|').Trim()
    if ($plain -match '^M-x ([a-z0-9-]+)' -and $names.ContainsKey($Matches[1])) { return $Matches[1] }
    if ($byKey.ContainsKey($plain)) { return $byKey[$plain] }
    return $null
}
$script:total = 0; $script:done = 0
# 旧い一覧の文が今の仕様と合わなくなった項目は、ここで置き換える
$textOverride = @{
    'N08'  = '表（`\|` と区切りの行を table の色。列の位置をそろえる。display.md §6）'
    'T068' = '改行の指定は `C-x RET f` の `-dos`・`-unix`。`C-x RET r` は文字コードを指定して読み直す'
}
function Add-Row($rows, [string]$id, [string]$text, [string]$cmd) {
    if ($textOverride.ContainsKey($id)) { $text = $textOverride[$id] }
    $script:total++
    $impl = ''
    if ($cmd) { if ($null -ne $have -and $have[$cmd]) { $impl = '実装あり' } else { $impl = '未実装' } }
    $state = '☐'
    if ($checked.ContainsKey($id)) { $state = '☑ ' + $checked[$id]; $script:done++ }
    $rows.Add("| $state | $id | $text | $impl |")
}
function Add-Table($rows, [string]$title) {
    $rows.Add(''); $rows.Add("## $title"); $rows.Add('')
    $rows.Add('| 確かめた | ID | 内容 | コマンド |'); $rows.Add('|---|---|---|---|')
}
function Split-Row([string]$line) { @([regex]::Split($line.Trim().Trim('|'), '(?<!\\)\|') | ForEach-Object { $_.Trim() }) }

$rows = New-Object System.Collections.Generic.List[string]
$covered = @{}

Add-Table $rows '利用者の皆さんから受けた報告'
$reports = @{}
foreach ($l in $old) { if ($l -match '^\| (R0\d) \|') { $c = Split-Row $l; $reports[$c[0]] = $c[1] } }
if (-not $reports.ContainsKey('R03')) { $reports['R03'] = 'C-x 5 系のフレーム操作に対応できていない' }
foreach ($id in ($reports.Keys | Sort-Object)) { Add-Row $rows $id $reports[$id] $null }

$section = ''; $shown = ''
foreach ($l in $old) {
    if ($l -match '^## (.+)$') { $section = $Matches[1] }
    if ($l -match '^\| (T\d{3}) \|') {
        $c = Split-Row $l
        if ($shown -ne $section) { Add-Table $rows "操作: $section"; $shown = $section }
        $cmd = Get-CommandOf $c[1]
        if ($cmd) { $covered[$cmd] = $true }
        Add-Row $rows $c[0] $c[1] $cmd
    }
}

Add-Table $rows 'Survival Card にあって上の操作の表に無いコマンド（仕様 083963f の survival-card.js）'
$n = 0
foreach ($i in [regex]::Matches($card, '\["([^"]+)",\s*"((?:[^"\\]|\\.)*)"\]')) {
    $name = $i.Groups[1].Value
    if (-not $names.ContainsKey($name) -or $covered.ContainsKey($name)) { continue }
    $n++; $covered[$name] = $true
    Add-Row $rows ('C{0:d2}' -f $n) ('`' + $name + '` ' + $i.Groups[2].Value.Replace('|', '\|')) $name
}

Add-Table $rows 'Markdown の見せ方'
foreach ($l in $old) { if ($l -match '^\| (N\d\d) \|') { $c = Split-Row $l; Add-Row $rows $c[0] $c[2] $null } }

Add-Table $rows '終了の確認とマウス'
foreach ($l in $old) { if ($l -match '^\| (I-\d) \|') { $c = Split-Row $l; Add-Row $rows $c[0] $c[1] $null } }

Add-Table $rows '外部の道具の状態の表示と失敗の表示'
foreach ($l in $old) { if ($l -match '^\| (H-[A-Z]\d?) \|') { $c = Split-Row $l; Add-Row $rows $c[0] $c[1] $null } }

Add-Table $rows '古いコードで見つけた不具合（新しい版で起こさないこと）'
$inBugs = $false; $n = 0
foreach ($l in $old) {
    if ($l -match '^## ') { $inBugs = $l -like '## 残り・見つけた不具合*' }
    if ($inBugs -and $l.StartsWith('| ') -and -not $l.StartsWith('| 内容 |')) {
        $c = Split-Row $l; $n++
        Add-Row $rows ('B{0:d2}' -f $n) ($c[0] -replace '^【[^】]*】', '') $null
    }
}

$stamp = Get-Date -Format 'MM-dd HH:mm'
$head = @(
    '# Survival Card の TODO（抜けの確かめ。作り直しの版）', '',
    "**確かめた: $($script:done) / $($script:total)**（$stamp 作成）", '',
    '- **旧いコードで付けたチェックは全部外した。** 項目は旧い一覧の全部（確かめた記録の備考は外した。`docs/archive/survival-todo-oldcode.md`）と、Survival Card にあって旧い一覧に無いコマンド。',
    '- ☑ は、確かめた記録（`docs/survival-todo-checked.json`）があるものだけ。起動版そのものではなく、**役が自分でビルドした版で確かめたものは、欄に「役のビルド」と書く**（その変更が起動版に入る前は ☑ を付けない）。自動の打鍵と画面の外の撮影による確認で、実際のキーボードと日本語入力の道は通っていない。',
    '- 「コマンド」の欄の「実装あり」は起動版の登録簿からの自動の判定で、**正しく動くことの確認ではない。** 空欄はコマンド 1 つに対応しない項目。',
    '- **☑ の記録の最後の通しは 04:28 の起動版（997619d）まで。** その後の AD-1 の変更（0.1.12〜0.1.41）を含む 08:02 の起動版 0.1.41 では、共通の台本 38 / 38 合格・audit-features 14 本中 12 本合格（赤 2 本は #81）まで再確認した。**項目ごとの再確認の記録は未なので、☑ は 04:28 までの記録であり、夜間の変更の後の確かめではない。**',
    '- `scripts/survival-todo.ps1` が作る（この表は手で直さない）。全体の進み具合は `docs/todo.md`。'
)
[System.IO.File]::WriteAllText((Join-Path $root 'docs\survival-todo.md'), (($head + $rows) -join "`n") + "`n", (New-Object System.Text.UTF8Encoding($false)))
"項目 $($script:total)・確かめた $($script:done)"
