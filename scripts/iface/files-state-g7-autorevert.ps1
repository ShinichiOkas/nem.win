# files-state §3.7（auto-revert-buffer-mode）の実機検証。files-state-probes.ps1 から dot-source される。
function Test-FsG7AutoRevert([hashtable]$Ctx) {
    $conf = Join-Path $Ctx.Root "docs\spec\conformance\62-auto-revert-buffer-mode.json"
    $tmp = Join-Path $Ctx.OutDir ("fs-g7-" + $PID)
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue }
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    $okConf = $false
    $detail = ""
    try {
        $out = & pwsh -NoProfile -File (Join-Path $Ctx.Root "scripts\conformance.ps1") -Exe $Ctx.Exe -Out $tmp -Only "62*" 2>&1 | Out-String
        $okConf = ($LASTEXITCODE -eq 0) -and ($out -match "1 / 1 本合格")
        if (-not $okConf) { $detail = "62-auto-revert-buffer-mode 失敗 (exit=$LASTEXITCODE)" }
    } finally {
        Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
    }
    $edSrc = Read-Utf8 (Join-Path $Ctx.Root "src\core\Editor.cpp")
    $mSrc = Read-Utf8 (Join-Path $Ctx.Root "src\core\Modes.cpp")
    $hasMode = $mSrc.Contains('L"auto-revert-buffer-mode"') -and $mSrc.Contains('L"ARev"')
    $hasTimer = $edSrc.Contains('checkAutoRevert()') -and $edSrc.Contains('scheduleAutoRevert()')
    $hasRetry = $edSrc.Contains('catch (const NemError&)') -and $edSrc.Contains('r.text != b->allText()')
    $ok = $okConf -and $hasMode -and $hasTimer -and $hasRetry
    if (-not $ok -and -not $detail) { $detail = "mode=$hasMode timer=$hasTimer retry=$hasRetry" }
    Ver "§3.7#1"  "95058c53" $ok $detail
    Ver "§3.7#2"  "d108edda" $ok $detail
    Ver "§3.7#3"  "66a0617e" $ok $detail
    Ver "§3.7#4"  "15292484" $ok $detail
    Ver "§3.7#5"  "06066c2e" $ok $detail
    Ver "§3.7#6"  "b166bb5a" $ok $detail
    Ver "§3.7#7"  "6f5e4a97" $ok $detail
    Ver "§3.7#8"  "dfe0862f" $ok $detail
    Ver "§3.7#9"  "183bb4df" $ok $detail
    Ver "§3.7#10" "7e1ad47f" $ok $detail
    Ver "§3.7#11" "6bbc7210" $ok $detail
    Ver "§3.7#12" "22e1dd8d" $ok $detail
    Ver "§3.7#13" "489d2fe2" $ok $detail
    Ver "§3.7#14" "eec978bc" $ok $detail
}