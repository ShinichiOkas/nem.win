# files-state の win 側の検証（実機を隔離した NEM_HOME で動かして測る）。files-state.ps1 から dot-source される。
#   検証の結果は 2 種類のレコードで返す:
#     構造のレコード（file:・shape:・order:・builtin:・startup-msg:・accept:・alias:・hook: ほか）… 実機で測った値
#     rule:<ID>（attrs.digest）… 仕様のその行を検証したら、その行の digest（Ver が返す）。通らなければ「不合格: 理由」
#   Ver の digest は、検証したときの仕様の行の digest。仕様の行が書き換わると合わなくなり、検証し直すまでエラー。
#   グループごとに files-state-g<N>-<名前>.ps1 に分ける（1 つが長くなりすぎないように）。
#   ⚠ PowerShell では R・V などの 1 字の関数名は別名（Invoke-History など）に負ける。Put・Ver を使う。
$script:Recs = $null
function Put([string]$Id, [hashtable]$Attrs) {
    foreach ($k in @($Attrs.Keys)) { if ($Attrs[$k] -is [bool] -or $Attrs[$k] -ceq "True" -or $Attrs[$k] -ceq "False") { $Attrs[$k] = ([string]$Attrs[$k]).ToLower() } }   # 比べるときは大文字小文字を区別する。真偽は小文字
    [void]$script:Recs.Add((New-IfaceRec -Family files-state -Id $Id -Attrs $Attrs))
}
function Ver([string]$Id, [string]$Digest, [bool]$Ok, [string]$Detail = "") {
    $d = if ($Ok) { $Digest } else { "不合格: $Detail" }
    [void]$script:Recs.Add((New-IfaceRec -Family files-state -Id ("rule:" + $Id) -Attrs @{ digest = $d }))
}
function Write-F([string]$p, [string]$t) { New-Item -ItemType Directory -Force -Path (Split-Path $p -Parent) | Out-Null; [System.IO.File]::WriteAllText($p, $t, $script:Utf8) }
function Write-B([string]$p, [byte[]]$b) { New-Item -ItemType Directory -Force -Path (Split-Path $p -Parent) | Out-Null; [System.IO.File]::WriteAllBytes($p, $b) }

# 1 回起動して JS の式（文字列を返す）を評価する。戻り値: @{ result; start = 起動直後のエコー; text = 出力全体 }
function Invoke-FsRun([hashtable]$Ctx, [string]$Dir, [string]$Expr, [string[]]$ExtraArgs = @(), [string[]]$Before = @(), [string[]]$After = @()) {
    $Expr = ($Expr -replace "\r?\n", " ")
    $resultFile = Join-Path $Dir "result.txt"
    if (Test-Path -LiteralPath $resultFile) { Remove-Item -LiteralPath $resultFile -Force }
    $slash = $resultFile.Replace([string][char]92, "/")
    $lines = @("dump") + @($Before) + @("key M-:", "type nem.setBufferText('*scratch*', ($Expr)); nem.call('write-file', {path: '$slash'}); 1", "key RET") + @($After) + @("dump")
    $text = Invoke-IfaceDrive $Ctx $Dir $lines $ExtraArgs
    $res = if (Test-Path -LiteralPath $resultFile) { Read-Utf8 $resultFile } else { $null }
    $first = ($text -split "##### dump")[1]
    $echo = ""
    if ($first -match "(?m)^echo: (.*)$") { $echo = $Matches[1] }
    @{ result = $res; start = $echo; text = $text }
}
function New-FsHome([hashtable]$Ctx, [string]$Name, [scriptblock]$Setup) { New-IfaceHome $Ctx ("fs-" + $Name) $Setup }
function Get-FsFile([string]$Dir, [string]$Name) { $p = Join-Path (Join-Path $Dir "home") $Name; if (Test-Path -LiteralPath $p) { [System.IO.File]::ReadAllBytes($p) } else { $null } }
function Get-FsText([string]$Dir, [string]$Name) { $b = Get-FsFile $Dir $Name; if ($null -eq $b) { $null } else { [System.Text.Encoding]::UTF8.GetString($b) } }
# 雛形（<…>・… を任意の文字列に）から正規表現を作る
function ConvertTo-TemplateRegex([string]$Tpl) {
    $tail = ""
    if ($Tpl -match ",\s*…$") { $Tpl = $Tpl -replace ",\s*…$", ""; $tail = "(?:, .+)?" }   # 末尾の「, …」は「続けて 0 個以上」
    $parts = [regex]::Split($Tpl, "<[^>]*>|…")
    "^" + (($parts | ForEach-Object { [regex]::Escape($_) }) -join ".+?") + $tail + "$"
}

# グループの読み込み（files-state-g*.ps1 を全部。各ファイルは Test-Fs<名前> を定義する）
foreach ($f in @(Get-ChildItem -LiteralPath $PSScriptRoot -Filter "files-state-g*.ps1" | Sort-Object Name)) { . $f.FullName }

function Invoke-FsProbes([hashtable]$Ctx, [string]$FsMd) {
    $script:Recs = New-Object System.Collections.ArrayList
    foreach ($fn in @(Get-Command -CommandType Function -Name "Test-FsG*" | Sort-Object Name)) { & $fn.Name $Ctx }
    $script:Recs.ToArray()
}
