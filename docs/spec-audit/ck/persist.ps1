# commands §9.6（名前を付けたマクロの保存）・concepts §9.3（savehist）: 同じ NEM_HOME（一時フォルダ）で nem-next を 2 回起こして確かめる。
#   powershell -File docs\spec-audit\ck\persist.ps1 [-Exe next\build\nem-next.exe]
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "next\build\nem-next.exe" }
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ck-persist-" + $PID)
$nemHome = Join-Path $tmp "nemhome"
New-Item -ItemType Directory -Force -Path $nemHome | Out-Null
$envs = @{ "NEM_HOME" = $nemHome; "USERPROFILE" = $tmp; "LOCALAPPDATA" = (Join-Path $tmp "local"); "NEM_NO_SHELL_REGISTER" = "1"; "NEM_NO_CLIPBOARD" = "1" }
$saved = @{}
foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
$utf8 = New-Object System.Text.UTF8Encoding($false)
. (Join-Path $repo "next\lock.ps1")
$lock = Enter-NemLock
$script:failed = 0
function Run-Nem([string]$name, [string]$steps) {
    $file = Join-Path $tmp "$name.txt"
    $out = Join-Path $tmp "$name.out"
    [System.IO.File]::WriteAllText($file, $steps, $utf8)
    $p = Start-Process -FilePath (Resolve-Path $Exe).Path -ArgumentList "--drive", "`"$file`"", "`"$out`"" -WorkingDirectory $tmp -PassThru
    $null = $p.Handle
    if (-not $p.WaitForExit(90000)) { $p.Kill(); throw "timeout" }
    return [System.IO.File]::ReadAllText($out, $utf8)
}
function Expect([string]$what, [string]$text, [string]$part) {
    if ($text.Contains($part)) { Write-Host "PASS $what" } else { $script:failed++; Write-Host "FAIL $what : 無い $part"; Write-Host $text }
}
try {
    $first = Run-Nem "first" @"
sleep 2500
key C-x
key (
type saved!
key C-x
key )
key M-x
type name-last-kbd-macro
key RET
type my-saved
key RET
key M-x
type buffer-name
key RET
sleep 300
"@
    $macros = [System.IO.File]::ReadAllText((Join-Path $nemHome "macros.json"), $utf8) | ConvertFrom-Json
    Expect "macros.json の形" ($macros."my-saved"[0].name + "|" + $macros."my-saved"[0].args.text) "self-insert-command|saved!"
    $hist = [System.IO.File]::ReadAllText((Join-Path $nemHome "history.json"), $utf8) | ConvertFrom-Json
    Expect "history.json の形（古い順）" (($hist.command) -join ",") "name-last-kbd-macro,buffer-name"
    $second = Run-Nem "second" @"
sleep 2500
key M-x
type my-saved
key RET
dump macro
key M-x
key M-p
dump history1
key M-p
key M-p
dump history2
key C-g
key M-x
type clear-minibuffer-history
key RET
key RET
sleep 300
dump cleared
"@
    Expect "起動し直してもマクロがコマンドになる" $second "| saved!    <cursor 6>"
    Expect "起動し直しても履歴が出る（新しい方）" $second "mb: M-x my-saved"
    Expect "前の起動の履歴は古い側に並ぶ" $second "mb: M-x name-last-kbd-macro"
    $after = Test-Path -LiteralPath (Join-Path $nemHome "history.json")
    $left = if ($after) { [System.IO.File]::ReadAllText((Join-Path $nemHome "history.json"), $utf8) } else { "(なし)" }
    Write-Host "history.json after clear: $left"
    # savehist-mode が nil の間は書かない
    $null = Run-Nem "nohist" @"
sleep 2500
key M-:
type nem.call("set-option",{name:"savehist-mode",value:false})
key RET
sleep 300
key M-x
type buffer-name
key RET
sleep 300
"@
    $now = if (Test-Path -LiteralPath (Join-Path $nemHome "history.json")) { [System.IO.File]::ReadAllText((Join-Path $nemHome "history.json"), $utf8) } else { "" }
    Expect "savehist-mode が nil なら書かない" ("[" + $(if ($now.Contains("buffer-name")) { "書いた" } else { "書かない" }) + "]") "[書かない]"
    Remove-Item -LiteralPath (Join-Path $nemHome "custom.json") -Force -ErrorAction SilentlyContinue
    # 組み込みと同じ名前のマクロは登録しない（読めなかったものとして知らせる）
    [System.IO.File]::WriteAllText((Join-Path $nemHome "macros.json"), '{"forward-char": [{"name":"self-insert-command","args":{"text":"X"}}], "ok-one": [{"name":"self-insert-command"},{"args":{}}]}', $utf8)
    $third = Run-Nem "third" @"
sleep 2500
dump start
type ab
key C-b
key M-x
type forward-char
key RET
dump builtin-kept
"@
    Expect "組み込みの名前のマクロは登録しない" $third "| ab    <cursor 2>"
    Expect "読めなかったものを知らせる" $third "forward-char"
} finally {
    Exit-NemLock $lock
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host "--- 失敗 $script:failed"
exit ([int]($script:failed -gt 0))
