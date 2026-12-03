# 回帰: とても長い 1 行を手で横に送り、カーソルが窓の外のまま IME の変換を始めても、UI が写しの行の範囲の外を引かない
# （4da1120 で入り 3ab5b69 で直した穴。写しに載せる範囲がカーソルを含まなかった）。2 段:
#   1) 窓なしの打鍵（--drive）: カーソルの位置が、写しのカーソルの行の中（0 … 書記素の数）にある。範囲の外を引いても
#      落ちるとは限らない（読んだ先が割り当て済みなら黙って通る）ので、回帰はこの段で捕まえる
#   2) 画面の外の窓: 変換中の文字を差し込んでも起きていて、絵が変わる。前面もキー入力も取らず、IME・クリップボード・
#      利用者の設定に触れない。変換中の文字は試験の形だけの差し込み口 NEM_TEST_COMPOSITION
#   pwsh -File tests\long-line-ime\check.ps1 [-Exe build\nem.exe]
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
$utf8 = New-Object System.Text.UTF8Encoding($false)
. (Join-Path $repo "scripts\lock.ps1")
. (Join-Path $repo "scripts\lib\drive-judge.ps1")   # drive の終了コード・step-error を失敗にする（#122）
# 落ちた時に Windows の誤りの窓を画面に出さない（この殻が起こす子に引き継がれる）
Add-Type -Namespace NemTest -Name Native -MemberDefinition '[DllImport("kernel32.dll")] public static extern uint SetErrorMode(uint mode);'
$oldMode = [NemTest.Native]::SetErrorMode(0x8003)

# 4,000,000 字の 1 行。外れた距離が長いほど、範囲の外を引くと確かに落ちる
$long = "abcdefghij" * 400000
$open = 'nem.findFile("{TMP}/long.txt"); nem.keys("C-x x t");'
$cases = @(
    @{ name = "cursor-left-of-window"; init = $open + 'nem.keys("C-u 4 0 0 0 0 0 0 C-x <");' },
    @{ name = "cursor-right-of-window"; init = $open + 'nem.keys("C-u 3 9 9 9 0 0 0 C-f"); nem.keys("C-u 4 0 0 0 0 0 0 C-x >");' }
)
$failed = 0

# ---- 1) 窓なしの打鍵: カーソルの位置が写しの行の中
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-longime-drive-{0}" -f $PID)
New-Item -ItemType Directory -Force -Path $work | Out-Null
try {
    [System.IO.File]::WriteAllText((Join-Path $work "long.txt"), $long + "`nshort`n", $utf8)
    $open = @("key C-x", "key C-f", "type long.txt", "key RET", "key C-x", "key x", "key t")
    $moves = @{
        "cursor-left-of-window" = @("key C-u", "type 4000000", "key C-x", "key <")
        "cursor-right-of-window" = @("key C-u", "type 3999000", "key C-f", "key C-u", "type 4000000", "key C-x", "key >")
    }
    foreach ($c in $cases) {
        $script = Join-Path $work ($c.name + ".txt")
        [System.IO.File]::WriteAllText($script, (($open + $moves[$c.name] + @("dump cells " + $c.name)) -join "`n") + "`n", $utf8)
        $global:LASTEXITCODE = 0
        $out = @(& (Join-Path $repo "scripts\drive-check.ps1") -Script $script -Exe $Exe -WorkDir $work 6>&1 | ForEach-Object { "$_" })
        $dp = @(Get-DriveCaseProblems -Out ($out -join "`n") -Code $LASTEXITCODE -NoExpect)
        if ($dp.Count) { $failed++; Write-Host "FAIL $($c.name)（打鍵）: drive が失敗: $($dp -join '; ')"; continue }
        $rows = @($out | Where-Object { $_ -match "<cursor (-?\d+)>" -and $_ -match "<x [\d ]+" })
        if ($rows.Count -ne 1) { $failed++; Write-Host "FAIL $($c.name)（打鍵）: カーソルの行が出ない"; continue }
        $cursor = [long]([regex]::Match($rows[0], "<cursor (-?\d+)>").Groups[1].Value)
        $count = ([regex]::Match($rows[0], "<x ([\d ]+)").Groups[1].Value.Trim() -split " ").Count - 1
        $h = [regex]::Match($rows[0], "<H (\d+)>").Groups[1].Value
        if ($cursor -lt 0 -or $cursor -gt $count) { $failed++; Write-Host "FAIL $($c.name)（打鍵）: カーソルの位置 $cursor が写しの行（書記素 $count 個・H $h）の外" }
        else { Write-Host "PASS $($c.name)（打鍵）: 位置 $cursor・書記素 $count 個・H $h" }
    }
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}

# ---- 2) 画面の外の窓で変換中の文字を差し込む
try {
    foreach ($c in $cases) {
        $tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-longime-{0}-{1}" -f $PID, $c.name)
        New-Item -ItemType Directory -Force -Path (Join-Path $tmp "nemhome"), (Join-Path $tmp "local") | Out-Null
        [System.IO.File]::WriteAllText((Join-Path $tmp "long.txt"), $long + "`nshort`n", $utf8)
        [System.IO.File]::WriteAllText((Join-Path $tmp "nemhome\init.js"), $c.init.Replace("{TMP}", $tmp.Replace('\', '/')), $utf8)
        $bmp = Join-Path $tmp "shot.bmp"
        $envs = @{ NEM_HOME = (Join-Path $tmp "nemhome"); USERPROFILE = $tmp; LOCALAPPDATA = (Join-Path $tmp "local"); NEM_NO_SHELL_REGISTER = "1"
            NEM_NO_CLIPBOARD = "1"; NEM_NO_CREDENTIALS = "1"; NEM_SHELL_OFFSCREEN = "1"; NEM_NO_ACTIVATE = "1"; NEM_SNAPSHOT = $bmp
            NEM_TEST_COMPOSITION = "にほんごへんかん"; NEM_TEST_COMPOSITION_MS = "5000"; NEM_TEST_COMPOSITION_TARGET = "4,8"
            NEM_TEST_COMPOSITION_CARET = "8" }
        $lock = Enter-NemLock
        $saved = @{}
        $p = $null
        $before = $null; $after = $null; $early = $null
        try {
            foreach ($k in $envs.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k); [Environment]::SetEnvironmentVariable($k, $envs[$k]) }
            $p = Start-Process -FilePath $Exe -WorkingDirectory $tmp -PassThru
            $null = $p.Handle
            if ($p.WaitForExit(4000)) { $early = $p.ExitCode }
            else {
                if (Test-Path -LiteralPath $bmp) { $before = (Get-FileHash -LiteralPath $bmp).Hash }
                if ($p.WaitForExit(5000)) { $early = $p.ExitCode }
                elseif (Test-Path -LiteralPath $bmp) { $after = (Get-FileHash -LiteralPath $bmp).Hash }
            }
        } finally {
            if ($p -and -not $p.HasExited) { $p.Kill(); $p.WaitForExit(5000) | Out-Null }  # この台本が起こした窓だけ
            foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k]) }
            Exit-NemLock $lock
        }
        if ($null -ne $early) { $failed++; Write-Host ("FAIL {0}: 落ちた（exit=0x{1:X8}）" -f $c.name, $early) }
        elseif (-not $before -or -not $after) { $failed++; Write-Host "FAIL $($c.name): 絵が無い" }
        elseif ($before -eq $after) { $failed++; Write-Host "FAIL $($c.name): 差し込みで絵が変わらない（変換中の文字が出ていない）" }
        else { Write-Host "PASS $($c.name)" }
        Start-Sleep -Milliseconds 500
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
    }
} finally {
    $null = [NemTest.Native]::SetErrorMode($oldMode)
}
Write-Host "--- 失敗 $failed"
exit $(if ($failed) { 1 } else { 0 })
