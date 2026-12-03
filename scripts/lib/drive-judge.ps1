# nem --drive（scripts\drive-check.ps1）の出力の判定の共通の部品（dot-source して使う）。regress.ps1・external-test.ps1・files-state-test.ps1 の Run-Case が使う。
#   . (Join-Path $PSScriptRoot "lib\drive-judge.ps1")
#   $problems = Get-DriveCaseProblems -Out $out -Code $LASTEXITCODE -Expect $expect -Forbid $forbid -Work $work -NoExpect:$noExpect
#   Assert-DriveCaseDefinition -Name $name -Expect $expect -NoExpect:$noExpect -Seen $script:CaseNames    # 定義の誤りは例外（空の期待・同名の二重定義）
# 期待の文字列が出力にある、だけで合格にしない（#120）。次のどれかがあれば失敗:
#   ⑴ drive-check の終了コードが 0 でない（時間切れは "[drive] FAIL: timeout" と exit 1）
#   ⑵ 出力に "[drive] FAIL" の行がある
#   ⑶ "[drive] exit=<N>" の N が 0 でない・その行が無い（nem --drive が結果を残さず終わった）
#   ⑷ 出力に "##### step-error"（台本の知らない行・綴りの誤り・引数の誤り。src\app\Drive.cpp）・"##### key-error"（読めないキー）がある
#   ⑸ 期待の文字列が無い・あってはならない文字列がある
function Get-DriveCaseProblems {
    param([string]$Out, $Code, [string[]]$Expect = @(), [string[]]$Forbid = @(), [string]$Work = "", [switch]$NoExpect)
    $p = New-Object System.Collections.Generic.List[string]
    if ($null -ne $Code -and [int]$Code -ne 0) { $p.Add("drive-check の終了コードが $Code") }
    foreach ($m in [regex]::Matches($Out, '(?m)^\[drive\] FAIL.*$')) { $p.Add($m.Value.TrimEnd()) }
    $ex = [regex]::Matches($Out, '(?m)^\[drive\] exit=(-?\d+)')
    if ($ex.Count -eq 0) { if ($Out -notmatch '(?m)^\[drive\] FAIL') { $p.Add("[drive] exit= の行が無い（nem --drive が結果を残さず終わった）") } }
    foreach ($m in $ex) { if ($m.Groups[1].Value -ne "0") { $p.Add("nem --drive の終了コードが $($m.Groups[1].Value)") } }
    foreach ($m in [regex]::Matches($Out, '(?m)^##### (step-error|key-error)\r?\n(.*)$')) { $p.Add("$($m.Groups[1].Value): $($m.Groups[2].Value.TrimEnd())") }
    foreach ($e in $Expect) { $s = $e.Replace("{W}", $Work); if (-not $Out.Contains($s)) { $p.Add("無い: $e") } }
    foreach ($f in $Forbid) { $s = $f.Replace("{W}", $Work); if ($Out.Contains($s)) { $p.Add("あってはならない: $f") } }
    $p.ToArray()   # 配列を包まずに返す（呼ぶ側は @() で受ける。包むと、問題が 0 件でも @(...).Count が 1 になり、全部の場面が空の失敗になった）
}
function Assert-DriveCaseDefinition {
    param([string]$Name, [string[]]$Expect = @(), [switch]$NoExpect, [hashtable]$Seen)
    if (-not $NoExpect -and @($Expect | Where-Object { $_ }).Count -eq 0) { throw "Run-Case ${Name}: 期待が空（何も確かめない場面は合格にしない。空を許す場面は -NoExpect で明示する）" }
    if ($Seen.ContainsKey($Name)) { throw "Run-Case ${Name}: 同名の場面が二重に定義されている（行が重なった・コピーの取り残し）" }
    $Seen[$Name] = $true
}
# nem --drive を Start-Process で直に起こして出力ファイルを読む入口（state-test・packages-test・bindings-test・version-test・width-sites など。#122）の判定。
# drive-check.ps1 を通らないので "[drive] FAIL"・"[drive] exit=" の行が無い。終了コード（$p.ExitCode。0 以外・取れない）と、出力の "##### step-error"（台本の知らない行）・
# "##### key-error"（読めないキー）を失敗にする。-NoKeyError: key-error を意図して確かめる台本（state-test の C-xy）は key-error を見ない（step-error と終了コードは見る）
#   $problems = @(Get-DriveRawProblems -Out $text -Code $p.ExitCode [-NoKeyError])
function Get-DriveRawProblems {
    param([string]$Out, $Code, [switch]$NoKeyError)
    $p = New-Object System.Collections.Generic.List[string]
    if ($null -eq $Code) { $p.Add("nem --drive の終了コードが取れない（終わっていない）") }
    elseif ([int]$Code -ne 0) { $p.Add("nem --drive の終了コードが $Code") }
    $kinds = if ($NoKeyError) { 'step-error' } else { 'step-error|key-error' }
    foreach ($m in [regex]::Matches($Out, "(?m)^##### ($kinds)\r?\n(.*)$")) { $p.Add("$($m.Groups[1].Value): $($m.Groups[2].Value.TrimEnd())") }
    $p.ToArray()
}
