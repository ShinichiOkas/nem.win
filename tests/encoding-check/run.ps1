# scripts\encoding-check.ps1 の試験: 約束を破るファイルを足した小さな git リポジトリで失敗し、正しいファイルだけなら合格する。
$ErrorActionPreference = "Continue"   # git の警告（stderr）で止めない。結果は終了コードと出力で見る
$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$chk = Join-Path $root "scripts\encoding-check.ps1"
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh" } else { "powershell" }
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-encchk-" + [Guid]::NewGuid().ToString("N").Substring(0, 8))
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$fail = 0
try {
    & git -C $tmp init -q 2>$null
    $bom = [byte[]](0xEF, 0xBB, 0xBF)
    $jp = [System.Text.Encoding]::UTF8.GetBytes("# 日本語`r`n")
    [System.IO.File]::WriteAllBytes((Join-Path $tmp "ok.ps1"), $bom + $jp)
    [System.IO.File]::WriteAllBytes((Join-Path $tmp "ok.bat"), [System.Text.Encoding]::ASCII.GetBytes("@echo off`r`n"))
    [System.IO.File]::WriteAllBytes((Join-Path $tmp "ok.txt"), $jp)
    & git -C $tmp add -A 2>$null
    & $ps -NoProfile -File $chk -Root $tmp | Out-Null
    if ($LASTEXITCODE -ne 0) { Write-Host "FAIL 正しいファイルだけなのに失敗した"; $fail++ }
    $cases = @{
        "ps1-no-bom" = @("bad.ps1", $jp)
        "bat-not-crlf" = @("bad.bat", [System.Text.Encoding]::ASCII.GetBytes("@echo off`n"))
        "bat-not-ascii" = @("bad2.bat", $jp)
        "bom" = @("bad.txt", $bom + $jp)
        "not-utf8" = @("bad2.txt", [byte[]](0x61, 0xFF, 0xFE, 0x62))
    }
    foreach ($k in $cases.Keys) {
        $name = $cases[$k][0]
        [System.IO.File]::WriteAllBytes((Join-Path $tmp $name), [byte[]]$cases[$k][1])
        & git -C $tmp add -A 2>$null
        $out = & $ps -NoProfile -File $chk -Root $tmp
        if ($LASTEXITCODE -ne 1 -or -not ($out -match ($k + " " + [regex]::Escape($name)))) { Write-Host "FAIL $k を見逃した"; $fail++ }
        & git -C $tmp rm -q -f --cached $name 2>$null
        Remove-Item -LiteralPath (Join-Path $tmp $name) -Force
    }
} finally { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue }
if ($fail) { exit 1 }
Write-Host "encoding-check の試験: OK"
exit 0