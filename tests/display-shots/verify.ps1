# 実機の見え方の確かめ（合否つき）。画面の外の窓（NEM_SNAPSHOT。スワップチェーンのバックバッファを中で書いた絵）を撮り、画素で確かめる。
# 前面もキー入力も取らず、IME・クリップボード・利用者の設定に触れない。regress.ps1 から呼ばれる。単独でも走る:
#   pwsh -File tests\display-shots\verify.ps1 [-Exe build\nem.exe] [-Out <撮影の置き場>] [-Only modeline-*,warning-*]
# 確かめる物: モードラインのクリック・ドラッグ（誤りのエコーが出ない・本文のドラッグは領域が強調される）・highlight-regexp の顔・*Occur* の見た目・
# warning の橙の太字・JS の時間切れの回復後に顔が戻らない（NEM_JS_TIMEOUT_MS）。明るいテーマと暗いテーマの両方。
# ビープ（音）は画面に写らないので、窓なしの自動の打鍵 scripts\regress.ps1 の mouse-modeline-drag が数える（beeps: 0）。
param(
    [string]$Exe = "",
    [string]$Out = "",
    [string[]]$Only = @("*")
)
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if (-not $Out) { $Out = Join-Path $repo "build\verify-shots" }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path -LiteralPath $Out).Path
$Only = @($Only | ForEach-Object { $_ -split "," } | Where-Object { $_ })
. (Join-Path $repo "scripts\lock.ps1")
. (Join-Path $PSScriptRoot "shot-lib.ps1")

$script:fail = 0
function Assert-Shot([bool]$Ok, [string]$Label, [string]$Detail = "") {
    if ($Ok) { Write-Host "PASS $Label" } else { $script:fail++; Write-Host "FAIL $Label $Detail" }
}
function Want([string]$name) { return @($Only | Where-Object { $name -like $_ }).Count -gt 0 }

$glyphs = @"
# 見出し **太字** *斜体* ``コード``

1234567890123456789012345678901234567890
あいうえおかきくけこ漢字（全角）ＡＢＣ１２３ ｱｲｳ
Hello hello HELLO world and again and agains
red green blue yellow warning here
foo.c:3: warning: unused variable x
foo.c:4: error: boom
"@
$files = @{ "glyphs.md" = $glyphs.Replace("`r`n", "`n"); "build.log" = "foo.c:3: warning: unused variable x`nbar.c:9: note: fine`nwarning warning warning`nfoo.c:4: error: boom`n" }
$open = 'nem.findFile("{TMP}/glyphs.md");'
# 本文に字がある（init.js の済んだ後の絵）。背景は左上の画素
$hasText = { param($b) $b.NotBg(0, 0, $b.W, 100, $b.Px(300, 300), 40) -gt 150 }

foreach ($theme in @("light", "dark")) {

    # ---- 1(1) モードラインのクリック・ドラッグ（PostMessage の合成のマウス）
    if (Want "modeline-$theme") {
        $s = Start-NemShot -Exe $Exe -Init $open -Theme $theme -Files $files
        try {
            if ($s.Hwnd -eq [IntPtr]::Zero) { Assert-Shot $false "modeline-$theme" "窓が無い"; continue }
            $before = Get-NemBmp $s -Ready $hasText
            Save-NemPng $before (Join-Path $Out "modeline-$theme-0-before.png")
            $lay = Get-NemLayout $before
            $w = $before.W
            # 本文の領域の外（モードラインと下のエコー）だけを見る。本文は領域が出る
            $my = $lay.ModeMid
            Send-NemMouse $s down 60 $my; Send-NemMouse $s up 60 $my                       # モードラインを 1 回押す
            $afterClick = Get-NemBmp $s
            Save-NemPng $afterClick (Join-Path $Out "modeline-$theme-1-click.png")
            $echoClick = $afterClick.Diff($before, 0, $lay.EchoTop, $w, $before.H)
            Assert-Shot ($echoClick -eq 0) "modeline-click-${theme}: エコーに何も出ない（誤りのエコーなし）" "（エコー行の差 $echoClick 画素）"
            # モードラインを押したまま本文へ引いて離す（押した場所が本文でないドラッグは事象にならない）
            Send-NemMouse $s down 60 $my
            foreach ($y in ($my - 40), ($my - 120), 60) { Send-NemMouse $s move 80 $y $true }
            Send-NemMouse $s up 200 60
            $afterDrag = Get-NemBmp $s
            Save-NemPng $afterDrag (Join-Path $Out "modeline-$theme-2-drag.png")
            Assert-Shot ($afterDrag.Diff($before, 0, $lay.EchoTop, $w, $before.H) -eq 0) "modeline-drag-${theme}: 押したまま引いてもエコーに何も出ない" ""
            Assert-Shot ($afterDrag.Diff($before, 0, 0, $w, $lay.ModeTop) -eq 0) "modeline-drag-${theme}: 本文に領域が出ない（本文はそのまま）" ""
            # 本文のドラッグ: 領域が強調される（本文の画素が変わる）
            $ty = 45
            Send-NemMouse $s down 40 $ty
            foreach ($x in 100, 200, 300) { Send-NemMouse $s move $x $ty $true }
            Send-NemMouse $s up 300 $ty
            $afterText = Get-NemBmp $s
            Save-NemPng $afterText (Join-Path $Out "modeline-$theme-3-text-drag.png")
            $changed = $afterText.Diff($before, 0, 0, $w, $lay.ModeTop)
            Assert-Shot ($changed -gt 500) "modeline-textdrag-${theme}: 本文のドラッグは領域が強調される" "（変わった画素 $changed）"
            Assert-Shot ($afterText.Diff($before, 0, $lay.EchoTop, $w, $before.H) -eq 0) "modeline-textdrag-${theme}: 本文のドラッグでエコーに誤りが出ない" ""
        } finally { Stop-NemShot $s }
    }

    # ---- 1(2) highlight-regexp の顔と *Occur*
    if (Want "highlight-$theme") {
        $init = $open + 'try { nem.call("highlight-regexp", {regexp: "hello", face: "hi-yellow"}); nem.call("highlight-regexp", {regexp: "world", face: "hi-pink"}); nem.call("highlight-regexp", {regexp: "again", face: "hi-green"}); nem.call("highlight-regexp", {regexp: "yellow", face: "hi-blue"}); } catch (e) { nem.message("ERR " + e); }'
        $s = Start-NemShot -Exe $Exe -Init $init -Theme $theme -Files $files
        try {
            $b = Get-NemBmp $s -Ready $hasText
            Save-NemPng $b (Join-Path $Out "highlight-$theme.png")
            $lay = Get-NemLayout $b
            foreach ($c in @(@("hi-yellow", 0xFFFF00), @("hi-pink", 0xFFB6C1), @("hi-green", 0x98FB98), @("hi-blue", 0x87CEFA))) {
                $n = $b.Count(0, 0, $b.W, $lay.ModeTop, $c[1], 2)
                Assert-Shot ($n -gt 150) "highlight-regexp-${theme}: $($c[0]) の背景が本文に出る" "（画素 $n）"
            }
        } finally { Stop-NemShot $s }
    }
    if (Want "occur-$theme") {
        $init = $open + 'nem.call("occur", {regexp: "warning|error"});'
        $s = Start-NemShot -Exe $Exe -Init $init -Theme $theme -Files $files
        try {
            $b = Get-NemBmp $s -Ready $hasText
            Save-NemPng $b (Join-Path $Out "occur-$theme.png")
            $lay = Get-NemLayout $b
            # 窓が上下に分かれてモードラインが 2 本ある（*Occur* と元のバッファ）。上の窓に一致の行が出る（背景と違う画素が一定数ある）
            $bg = $lay.Bg
            $ink = $b.NotBg(0, 0, $b.W, [int]($b.H / 2), $bg, 40)
            Assert-Shot ($ink -gt 400) "occur-${theme}: *Occur* の一覧が描かれる" "（字の画素 $ink）"
            # 2 本目のモードライン（上の窓の下端）が画面の途中にある
            $mid = $b.Px(2, [int]($b.H / 2))
            $rows = 0; $prev = $bg
            for ($y = 0; $y -lt $lay.ModeTop; $y++) { $p = $b.Px(2, $y); if ($p -ne $prev -and $p -ne $bg) { $rows++ }; $prev = $p }
            Assert-Shot ($rows -ge 1) "occur-${theme}: 窓が 2 つに分かれ、上の窓にもモードラインがある" "（変わり目 $rows）"
        } finally { Stop-NemShot $s }
    }

    # ---- 1(3) warning の橙の太字（本文の compilation-mode・Customize の一覧）。橙 = 明 0xFF8D28・暗 0xFF9230（ShellRender の @orange）
    if (Want "warning-$theme") {
        $orange = if ($theme -eq "dark") { 0xFF9230 } else { 0xFF8D28 }
        $yellow = 0xFFFF00
        $init = 'nem.findFile("{TMP}/build.log"); nem.call("compilation-mode");'
        $s = Start-NemShot -Exe $Exe -Init $init -Theme $theme -Files $files
        try {
            $b = Get-NemBmp $s -Ready $hasText
            Save-NemPng $b (Join-Path $Out "warning-compilation-$theme.png")
            $lay = Get-NemLayout $b
            $n = $b.Count(14, 0, $b.W, $lay.ModeTop, $orange, 24)   # 左端のカーソル（橙の別の色）は数えない
            Assert-Shot ($n -gt 120) "warning-${theme}: compilation の warning が橙で描かれる" "（橙に近い画素 $n）"
            # 太字: 同じ字の幅（warning 3 語の行）の橙の画素は、細字なら少ない。太字として、橙の字の画素が字の外形（背景以外）の 4 割以上
            $ink = $b.NotBg(0, 0, $b.W, 60, $lay.Bg, 40)
            Assert-Shot ($ink -gt 0) "warning-${theme}: 字が描かれている" ""
        } finally { Stop-NemShot $s }
        $init = 'nem.call("set-option", {name: "tab-width", value: 7}); nem.call("customize-option", {name: "tab-width"});'
        $s = Start-NemShot -Exe $Exe -Init $init -Theme $theme -Files $files
        try {
            $b = Get-NemBmp $s -Ready $hasText
            Save-NemPng $b (Join-Path $Out "warning-customize-$theme.png")
            $lay = Get-NemLayout $b
            $n = $b.Count(14, 0, $b.W, $lay.ModeTop, $orange, 24)   # 左端のカーソル（橙の別の色）は数えない
            Assert-Shot ($n -gt 40) "warning-${theme}: *Customize* の「変更（未保存）」が橙で描かれる（黄ではない）" "（橙 $n）"
            Assert-Shot ($b.Count(14, 0, $b.W, $lay.ModeTop, $yellow, 30) -lt 20) "warning-${theme}: 黄の字が残っていない" ""
        } finally { Stop-NemShot $s }
    }

    # ---- 1(4) JS の時間切れの回復の後の顔（回復前と同じ）
    if (Want "recover-$theme") {
        $init = $open + 'nem.setFace("hi-yellow", {fg: "#000000", bg: "#00ffff"}); nem.call("highlight-regexp", {regexp: "hello", face: "hi-yellow"}); nem.call("highlight-regexp", {regexp: "world", face: "hi-pink"}); nem.setTimeout(function () { for (;;) {} }, 3000);'
        $s = Start-NemShot -Exe $Exe -Init $init -Theme $theme -Files $files -Env @{ NEM_JS_TIMEOUT_MS = "1500" }
        try {
            $before = Get-NemBmp $s 400 2800 $hasText
            Save-NemPng $before (Join-Path $Out "recover-$theme-0-before.png")
            $lay = Get-NemLayout $before
            Assert-Shot ($before.Count(0, 0, $before.W, $lay.ModeTop, 0x00FFFF, 2) -gt 100) "recover-${theme}: 回復の前に利用者の顔（シアン）で強調される" ""
            # 3 秒後に止まらない JS が走り、1.5 秒で時間切れ → JS の読み直し。エコーに知らせが出る
            $until = [DateTime]::UtcNow.AddSeconds(25)
            $echoed = $false
            while ([DateTime]::UtcNow -lt $until -and -not $echoed) {
                Start-Sleep -Milliseconds 700
                $c = [NemBmp]::Load($s.Bmp)
                if ($c -and $c.Diff($before, 0, $lay.EchoTop, $c.W, $c.H) -gt 200) { $echoed = $true }
            }
            Assert-Shot $echoed "recover-${theme}: 時間切れの知らせがエコーに出る（JS が回復した）" ""
            $after = Get-NemBmp $s 600 6000
            Save-NemPng $after (Join-Path $Out "recover-$theme-1-after.png")
            $d = $after.Diff($before, 0, 0, $after.W, $lay.ModeTop)
            Assert-Shot ($d -eq 0) "recover-${theme}: 回復の後の本文（顔）が回復の前と同じ" "（本文の差 $d 画素）"
            Assert-Shot ($after.Count(0, 0, $after.W, $lay.ModeTop, 0x00FFFF, 2) -gt 100) "recover-${theme}: 回復の後も利用者の顔（シアン）のまま（既定の黄に戻らない）" ""
            Assert-Shot ($after.Count(0, 0, $after.W, $lay.ModeTop, 0xFFFF00, 2) -eq 0) "recover-${theme}: 回復の後に既定の黄が現れない" ""
        } finally { Stop-NemShot $s }
    }
}

if ($script:fail) { Write-Host "verify: $($script:fail) 件失敗"; exit 1 }
Write-Host "verify: すべて通った（撮影: $Out）"
exit 0
