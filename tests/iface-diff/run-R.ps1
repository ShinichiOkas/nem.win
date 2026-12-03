# iface-diff の登録簿系（commands・options・modes・keymaps・faces・hooks・remote）の変異試験。
#   確かめること: 実機の登録簿（nem --dump-registry）の差（implemented の変異・hooks の欠落）を見逃さない／
#   前の回の registry.json を黙って読まない（dump が失敗しても古い出力で合格にしない）／exe の不在・終了コード非 0・出力なし・壊れた JSON は抽出器の失敗＝エラー／
#   -Static は古い写し（exe より古い・別の場所の exe）を読まず実機を起こし直す。
#   実機は本物の nem を使わず、試験用の偽の exe（env FAKE_MODE・FAKE_SRC で挙動を決める。--dump-registry だけ）を一時フォルダに作って使う。
#   使い方: powershell -NoProfile -File tests\iface-diff\run-R.ps1
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$u8 = New-Object System.Text.UTF8Encoding($false)
$script:fail = 0; $script:checks = 0
function Check([string]$name, [bool]$ok, [string]$detail = "") { $script:checks++; if ($ok) { Write-Host "PASS $name" } else { $script:fail++; Write-Host "FAIL $name $detail" } }
$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("iface-diff-R-" + $PID)
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
try {
    # ---- 偽の exe（Windows PowerShell 5.1 の Add-Type で作る。OS 同梱の物だけを使う）
    $cs = @'
using System;
using System.IO;
public static class P {
    public static int Main(string[] a) {
        string mode = Environment.GetEnvironmentVariable("FAKE_MODE") ?? "ok";
        string src = Environment.GetEnvironmentVariable("FAKE_SRC");
        if (a.Length < 2 || a[0] != "--dump-registry") return 2;
        if (mode == "fail") return 3;
        if (mode == "nooutput") return 0;
        if (mode == "badjson") { File.WriteAllText(a[1], "{not json"); return 0; }
        if (mode == "empty") { File.WriteAllText(a[1], "{}"); return 0; }
        File.Copy(src, a[1], true);
        File.SetLastWriteTimeUtc(a[1], DateTime.UtcNow);
        return 0;
    }
}
'@
    $csFile = Join-Path $tmp "fake.cs"; [System.IO.File]::WriteAllText($csFile, $cs, $u8)
    $fakeExe = Join-Path $tmp "fake-nem.exe"
    & powershell.exe -NoProfile -Command "Add-Type -TypeDefinition (Get-Content -Raw -LiteralPath '$csFile') -OutputAssembly '$fakeExe' -OutputType ConsoleApplication" 2>&1 | Out-Null
    if (-not (Test-Path -LiteralPath $fakeExe)) { throw "偽の exe を作れない" }

    $specReg = Join-Path $repo "docs\spec\generated\registry.json"
    $good = [System.IO.File]::ReadAllText($specReg, $u8)
    # 変異した登録簿（実機の出力として偽の exe に出させる）
    $mut = Join-Path $tmp "mut"; New-Item -ItemType Directory -Force -Path $mut | Out-Null
    $pGood = Join-Path $mut "good.json"; [System.IO.File]::WriteAllText($pGood, $good, $u8)
    $nl = if ($good.Contains("`r`n")) { "`r`n" } else { "`n" }
    $hookLine = '    "doctor-mode-hook",' + $nl
    if (-not $good.Contains($hookLine)) { throw "仕様の登録簿に doctor-mode-hook の行が無い（試験の前提）" }
    $pNoHook = Join-Path $mut "nohook.json"; [System.IO.File]::WriteAllText($pNoHook, $good.Replace($hookLine, ""), $u8)
    $implName = @((ConvertFrom-Json $good).commands | Where-Object { $_.implemented -eq $true })[0].name
    $k = '"implemented" : true'
    $ix = $good.IndexOf($k); if ($ix -lt 0) { throw "implemented : true が無い（試験の前提）" }
    $pImpl = Join-Path $mut "impl.json"; [System.IO.File]::WriteAllText($pImpl, $good.Substring(0, $ix) + '"implemented" : false' + $good.Substring($ix + $k.Length), $u8)

    . (Join-Path $repo "scripts\webview-profile.ps1")
    $wvVersion = Get-NemWebViewRuntimeVersion
    function New-Root([string]$name) {
        $r = Join-Path $tmp $name
        foreach ($d in @("docs\spec\generated", "docs\osdepend", "docs\spec-audit", "scripts\iface", "out\nem")) { New-Item -ItemType Directory -Force -Path (Join-Path $r $d) | Out-Null }
        Copy-Item -Force $specReg (Join-Path $r "docs\spec\generated")
        Copy-Item -Force (Join-Path $repo "scripts\iface-diff.ps1") (Join-Path $r "scripts")
        Copy-Item -Force (Join-Path $repo "scripts\lock.ps1") (Join-Path $r "scripts")
        New-Item -ItemType Directory -Force -Path (Join-Path $r "scripts\lib") | Out-Null   # _lib.ps1 が scripts\lib\remove-nem-tree.ps1 を読む
        Copy-Item -Force (Join-Path $repo "scripts\lib\*.ps1") (Join-Path $r "scripts\lib")
        # scripts\iface\_lib.ps1 の Invoke-DumpRegistry は lock.ps1・webview-profile.ps1 を読み、暖めた WebView2 の雛形を探す。偽の exe は暖められないので、
        # 「できた」印だけの空の雛形を置く（置かないと偽の exe で暖めを 3 回試して遅く、WARN を出す）
        Copy-Item -Force (Join-Path $repo "scripts\webview-profile.ps1") (Join-Path $r "scripts")
        # scripts\lib\*.ps1（Remove-NemTree など。_lib.ps1・webview-profile.ps1 が読む）は丸ごと写す（部品が増えても試験の木が足りなくならない）
        New-Item -ItemType Directory -Force -Path (Join-Path $r "scripts\lib") | Out-Null
        Copy-Item -Force (Join-Path $repo "scripts\lib\*.ps1") (Join-Path $r "scripts\lib")
        $tpl = Join-Path $r ("out\webview2-template\" + $wvVersion)
        New-Item -ItemType Directory -Force -Path (Join-Path $tpl "local") | Out-Null
        Set-Content -LiteralPath (Join-Path $tpl "ready") -Value "fake"
        Copy-Item -Force (Join-Path $repo "scripts\iface\*.ps1") (Join-Path $r "scripts\iface")
        Copy-Item -Force (Join-Path $repo "version.txt") $r
        Copy-Item -Force $fakeExe (Join-Path $r "out\nem\nem.exe")
        $r
    }
    # 偽の実機の出力 $src と挙動 $mode で iface-diff を走らせる。戻り = 終了コード（出力は $script:out）
    function Run([string]$root, [string]$mode, [string]$src, [string[]]$extra = @()) {
        $env:FAKE_MODE = $mode; $env:FAKE_SRC = $src
        try {
            $o = & powershell -NoProfile -File (Join-Path $root "scripts\iface-diff.ps1") -Root $root -Exe (Join-Path $root "out\nem\nem.exe") -Today 2026-12-03 -Family commands,options,modes,keymaps,faces,hooks,remote @extra 2>&1 | Out-String
        } finally { Remove-Item Env:FAKE_MODE -ErrorAction SilentlyContinue; Remove-Item Env:FAKE_SRC -ErrorAction SilentlyContinue }
        $script:out = $o; $LASTEXITCODE
    }
    $staleDir = "build\iface-diff\registry"

    $r = New-Root "base"
    # 1. 実機が仕様と同じ登録簿を出せば合格（差 0）
    Check "実機が仕様と同じなら合格" ((Run $r "ok" $pGood) -eq 0) $script:out
    # 2. hooks の欠落・implemented の変異は差として検出する
    Check "hooks の欠落（doctor-mode-hook）を検出する" ((Run $r "ok" $pNoHook) -eq 1 -and $script:out -match "doctor-mode-hook")
    Check "implemented の変異を検出する（$implName）" ((Run $r "ok" $pImpl) -eq 1 -and $script:out -match [regex]::Escape($implName))
    # 3. 古い registry.json の再利用: 前の回の合格する出力が置いてあり、dump が出力を作らない・失敗する → エラー（偽の合格にしない）
    foreach ($m in @("nooutput", "fail", "badjson", "empty")) {
        $r2 = New-Root ("stale-" + $m)
        New-Item -ItemType Directory -Force -Path (Join-Path $r2 $staleDir) | Out-Null
        Copy-Item -Force $pGood (Join-Path $r2 "$staleDir\registry.json")
        $code = Run $r2 $m $pGood
        Check "dump が $m のとき前の回の出力で合格にしない（exit 1・実機の登録簿が取れない）" ($code -eq 1 -and $script:out -match "実機の登録簿が取れない") $script:out
    }
    # 4. exe の不在
    $r3 = New-Root "noexe"; Remove-Item -Force (Join-Path $r3 "out\nem\nem.exe")
    Check "exe が無いとエラー" ((Run $r3 "ok" $pGood) -eq 1 -and $script:out -match "実行ファイルが無い") $script:out
    # 5. -Static: 新しい（exe 以降の）写しは使う／古い写しは読まず実機を起こし直す
    $r4 = New-Root "static-fresh"
    Copy-Item -Force $pGood (Join-Path $r4 "out\nem\registry.json")
    (Get-Item (Join-Path $r4 "out\nem\nem.exe")).LastWriteTimeUtc = [DateTime]::UtcNow.AddMinutes(-10)
    (Get-Item (Join-Path $r4 "out\nem\registry.json")).LastWriteTimeUtc = [DateTime]::UtcNow
    Check "-Static: exe 以降の写しは実機を起こさず使う（dump が失敗する exe でも合格）" ((Run $r4 "fail" $pGood @("-Static")) -eq 0) $script:out
    $r5 = New-Root "static-stale"
    Copy-Item -Force $pGood (Join-Path $r5 "out\nem\registry.json")
    (Get-Item (Join-Path $r5 "out\nem\registry.json")).LastWriteTimeUtc = [DateTime]::UtcNow.AddMinutes(-10)
    (Get-Item (Join-Path $r5 "out\nem\nem.exe")).LastWriteTimeUtc = [DateTime]::UtcNow
    Check "-Static: exe より古い写しは読まない（実機の出力の hooks 欠落を検出）" ((Run $r5 "ok" $pNoHook @("-Static")) -eq 1 -and $script:out -match "doctor-mode-hook") $script:out
    Check "-Static: exe より古い写しで dump が失敗すれば合格にしない" ((Run $r5 "fail" $pGood @("-Static")) -eq 1 -and $script:out -match "実機の登録簿が取れない") $script:out
} finally {
    for ($i = 0; $i -lt 10 -and (Test-Path -LiteralPath $tmp); $i++) { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue; if (Test-Path -LiteralPath $tmp) { Start-Sleep -Milliseconds 300 } }
}
if ($script:fail -gt 0) { Write-Host "run-R: $($script:fail) / $($script:checks) 件が不合格"; exit 1 }
Write-Host "run-R: $($script:checks) 件すべて合格"
exit 0
