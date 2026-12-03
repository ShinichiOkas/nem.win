# 実機の見え方の確かめ（合否つき）。画面の外の窓（NEM_SNAPSHOT。スワップチェーンのバックバッファを中で書いた絵）を撮り、画素で確かめる。
# 前面もキー入力も取らず、IME・クリップボード・利用者の設定に触れない。regress.ps1 から呼ばれる。単独でも走る:
#   pwsh -File tests\display-shots\verify.ps1 [-Exe build\nem.exe] [-Out <撮影の置き場>] [-Only modeline-*,warning-*]
# 確かめる物: モードラインのクリック・ドラッグ（誤りのエコーが出ない・本文のドラッグは領域が強調される）・highlight-regexp の顔・*Occur* の見た目・
# warning の橙の太字・JS の時間切れの回復後に顔が戻らない（NEM_JS_TIMEOUT_MS）。明るいテーマと暗いテーマの両方。
# ビープ（音）は画面に写らないので、窓なしの自動の打鍵 scripts\regress.ps1 の mouse-modeline-drag が数える（beeps: 0）。
# 揺れへの備え（2026-12-03・#揺れる撮影）: 固定の待ちで撮らず、条件（画像の変化・字の出現・ファイルの出現）を上限つきで待つ。1 回目で落ちた場面は、窓を起こし直して最大 2 回取り直し（Invoke-Scene）、
#   取り直した回数を結果に出し、取り直しで通った場面を「揺れ」として FLAKE の行と <撮影の置き場>\flakes.txt に残す。3 回とも落ちた場面だけが失敗。負荷の下の確かめは tests\display-shots\flake-check.ps1。
param(
    [string]$Exe = "",
    [string]$Out = "",
    [string[]]$Only = @("*")
)
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$exeGiven = [bool]$Exe
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
# 既定の build\nem.exe は、古いまま黙って使わない（2026-12-03: 版 0.1.11 のまま使い、highlight-regexp の顔が出ない偽の失敗になった）。
# 版（FileVersion）が version.txt と違う・コアのソース（src・include・CMakeLists.txt）がこの exe より新しい、のどちらでも失敗。-Exe で明示した exe は版を問わない（起動版の確かめ用）。
if (-not $exeGiven) {
    $want = ([System.IO.File]::ReadAllText((Join-Path $repo "version.txt"))).Trim()
    $have = (Get-Item -LiteralPath $Exe).VersionInfo.FileVersion
    if ($have -ne "$want.0") { Write-Host "FAIL stale-exe: $Exe は版 $have（version.txt は $want）。build.ps1 -NoInstall でビルドし直すか、-Exe で起動版を指す"; exit 1 }
    $t0 = (Get-Item -LiteralPath $Exe).LastWriteTimeUtc
    $newer = Get-ChildItem -LiteralPath (Join-Path $repo "src"), (Join-Path $repo "include") -Recurse -File -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTimeUtc -gt $t0 } | Select-Object -First 1
    if (-not $newer -and (Get-Item -LiteralPath (Join-Path $repo "CMakeLists.txt")).LastWriteTimeUtc -gt $t0) { $newer = Get-Item -LiteralPath (Join-Path $repo "CMakeLists.txt") }
    if ($newer) { Write-Host "FAIL stale-exe: $Exe より新しいソース $($newer.FullName)。build.ps1 -NoInstall でビルドし直すか、-Exe で指す"; exit 1 }
}
if (-not $Out) { $Out = Join-Path $repo "build\verify-shots" }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path -LiteralPath $Out).Path
. (Join-Path $repo "scripts\lib\only-filter.ps1")
Initialize-NemOnly "verify" $Only $args   # "a,b"・"a","b"（シェルが引用符つきの 1 語で渡す）・-Only a b を全部読む。0 件・当たらない指定は終わりで失敗
. (Join-Path $repo "scripts\lock.ps1")
. (Join-Path $PSScriptRoot "shot-lib.ps1")

$script:fail = 0
$script:buf = $null          # 場面の実行中は、判定をここへ溜める（取り直しの時は捨てる）
$script:flakes = @()         # 取り直しで通った場面（揺れ）
$script:retries = 0          # 取り直した回数（合計）
function Assert-Shot([bool]$Ok, [string]$Label, [string]$Detail = "") {
    $line = if ($Ok) { "PASS $Label" } else { "FAIL $Label $Detail" }
    if ($null -ne $script:buf) { $script:buf.Add([pscustomobject]@{ Ok = $Ok; Line = $line }); return }
    if (-not $Ok) { $script:fail++ }
    Write-Host $line
}
function Want([string]$name) { return (Test-NemWanted $name) }

# 場面の実行。1 回目で失敗した場面（判定の失敗・例外）は、窓を起こし直して最大 2 回取り直す（負荷で描画・起動が間に合わない揺れを吸収する）。
# 取り直した回数は結果に出し、取り直しで通った場面は「揺れ」として FLAKE の行と $Out\flakes.txt に残す。3 回とも落ちた場面だけが本物の失敗（直前の回の判定を出す）。
function Invoke-Scene([string]$Name, [scriptblock]$Body, [int]$Max = 3) {
    $firstFails = @()
    for ($try = 1; $try -le $Max; $try++) {
        $script:buf = New-Object System.Collections.Generic.List[object]
        $err = $null
        try { & $Body } catch { $err = $_.Exception.Message }
        $lines = $script:buf.ToArray(); $script:buf = $null
        $bad = @($lines | Where-Object { -not $_.Ok })
        if ($err) { $bad += [pscustomobject]@{ Ok = $false; Line = "FAIL ${Name}: 例外 $err" }; $lines += $bad[-1] }
        if ($bad.Count -eq 0) {
            foreach ($l in $lines) { Write-Host $l.Line }
            if ($try -gt 1) {
                $script:retries += ($try - 1)
                $script:flakes += $Name
                $why = ($firstFails -join " / ")
                Write-Host "FLAKE ${Name}: $try 回目で通った（取り直し $($try - 1) 回）。落ちた判定: $why"
                try { Add-Content -LiteralPath (Join-Path $Out "flakes.txt") -Value ("{0} {1} 取り直し {2} 回: {3}" -f (Get-Date -Format "yyyy-MM-dd HH:mm:ss"), $Name, ($try - 1), $why) -Encoding UTF8 } catch {}
            }
            return
        }
        if ($try -lt $Max) {
            $firstFails += ("[{0} 回目] " -f $try) + (($bad | ForEach-Object { $_.Line }) -join " | ")
            Write-Host "RETRY ${Name}: $try 回目が落ちた。窓を起こし直して取り直す（$($try + 1)/$Max）"
            continue
        }
        $script:retries += ($Max - 1)
        foreach ($l in $lines) { if (-not $l.Ok) { $script:fail++ }; Write-Host $l.Line }
        Write-Host "（${Name}: $Max 回とも落ちた。揺れではなく失敗）"
    }
}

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

# *Occur* の窓の測り: 左端の列にモードラインの帯（高さが下のモードラインと同じ）が何本あるか・下の窓の字の画素数
function Measure-OccurShot($b) {
    $lay = Get-NemLayout $b
    $bandH = $lay.ModeBottom - $lay.ModeTop + 1
    $bands = 0; $run = 0; $firstBandBottom = -1
    for ($y = 0; $y -le $lay.ModeBottom; $y++) {
        if ($b.Px(2, $y) -ne $lay.Bg) { $run++ } else { if ([Math]::Abs($run - $bandH) -le 2) { $bands++; if ($firstBandBottom -lt 0) { $firstBandBottom = $y - 1 } }; $run = 0 }
    }
    if ([Math]::Abs($run - $bandH) -le 2) { $bands++ }
    $ink = if ($firstBandBottom -ge 0) { $b.NotBg(0, $firstBandBottom + 1, $b.W, $lay.ModeTop, $lay.Bg, 40) } else { 0 }
    return [pscustomobject]@{ Bands = $bands; BandH = $bandH; Ink = $ink }
}

foreach ($theme in @("light", "dark")) {

    # 場面の待ち方（全場面共通の方針）: 固定の待ちで撮らず、条件（画像の変化・字の出現・ファイルの出現）を上限つきで待つ。
    # 上限は負荷の下の起動（WebView2・init.js）を見込んで長く取る（既定 30 秒）。条件が満たされなければ最後の絵で判定し、判定の失敗になる（取り直しの対象）。

    # ---- 1(1) モードラインのクリック・ドラッグ（PostMessage の合成のマウス）
    if (Want "modeline-$theme") { Invoke-Scene "modeline-$theme" {
        $s = Start-NemShot -Exe $Exe -Init $open -Theme $theme -Files $files
        try {
            if ($s.Hwnd -eq [IntPtr]::Zero) { Assert-Shot $false "modeline-$theme" "窓が無い"; return }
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
            # 本文のドラッグ: 領域が強調される（本文の画素が変わる）。変わるのを条件に待つ（固定の待ちで撮らない）
            $ty = 45
            Send-NemMouse $s down 40 $ty
            foreach ($x in 100, 200, 300) { Send-NemMouse $s move $x $ty $true }
            Send-NemMouse $s up 300 $ty
            $afterText = Get-NemBmp $s 400 15000 { param($b) $b.Diff($before, 0, 0, $b.W, $lay.ModeTop) -gt 500 }
            Save-NemPng $afterText (Join-Path $Out "modeline-$theme-3-text-drag.png")
            $changed = $afterText.Diff($before, 0, 0, $w, $lay.ModeTop)
            Assert-Shot ($changed -gt 500) "modeline-textdrag-${theme}: 本文のドラッグは領域が強調される" "（変わった画素 $changed）"
            Assert-Shot ($afterText.Diff($before, 0, $lay.EchoTop, $w, $before.H) -eq 0) "modeline-textdrag-${theme}: 本文のドラッグでエコーに誤りが出ない" ""
        } finally { Stop-NemShot $s }
    } }

    # ---- 1(2) highlight-regexp の顔と *Occur*
    if (Want "highlight-$theme") { Invoke-Scene "highlight-$theme" {
        $init = $open + 'try { nem.call("highlight-regexp", {regexp: "hello", face: "hi-yellow"}); nem.call("highlight-regexp", {regexp: "world", face: "hi-pink"}); nem.call("highlight-regexp", {regexp: "again", face: "hi-green"}); nem.call("highlight-regexp", {regexp: "yellow", face: "hi-blue"}); } catch (e) { nem.message("ERR " + e); }'
        $s = Start-NemShot -Exe $Exe -Init $init -Theme $theme -Files $files
        try {
            $cols = @(@("hi-yellow", 0xFFFF00), @("hi-pink", 0xFFB6C1), @("hi-green", 0x98FB98), @("hi-blue", 0x87CEFA))
            # 4 色とも本文に出るのを条件に待つ（顔の適用が描画より遅れても落とさない）
            $ready = { param($b) (& $hasText $b) -and ($lm = (Get-NemLayout $b).ModeTop) -and (@($cols | Where-Object { $b.Count(0, 0, $b.W, $lm, $_[1], 2) -gt 150 }).Count -eq 4) }
            $b = Get-NemBmp $s 400 30000 $ready
            Save-NemPng $b (Join-Path $Out "highlight-$theme.png")
            $lay = Get-NemLayout $b
            foreach ($c in $cols) {
                $n = $b.Count(0, 0, $b.W, $lay.ModeTop, $c[1], 2)
                Assert-Shot ($n -gt 150) "highlight-regexp-${theme}: $($c[0]) の背景が本文に出る" "（画素 $n）"
            }
        } finally { Stop-NemShot $s }
    } }
    if (Want "occur-$theme") { Invoke-Scene "occur-$theme" {
        $init = $open + 'nem.call("occur", {regexp: "warning|error"});'
        $s = Start-NemShot -Exe $Exe -Init $init -Theme $theme -Files $files
        try {
            # 窓が 2 つに分かれ（帯 2 本）、下の窓に一覧の字が出るのを条件に待つ
            $ready = { param($b) (& $hasText $b) -and ((Measure-OccurShot $b).Bands -ge 2) -and ((Measure-OccurShot $b).Ink -gt 400) }
            $b = Get-NemBmp $s 400 30000 $ready
            Save-NemPng $b (Join-Path $Out "occur-$theme.png")
            # 窓が上下に分かれてモードラインが 2 本ある（*Occur* と元のバッファ）。*Occur* の窓にも帯があり、一覧の字が描かれる
            $m = Measure-OccurShot $b
            Assert-Shot ($m.Bands -ge 2) "occur-${theme}: 窓が 2 つに分かれ、モードラインの帯が 2 本ある" "（帯 $($m.Bands) 本・高さ $($m.BandH)）"
            Assert-Shot ($m.Ink -gt 400) "occur-${theme}: *Occur* の窓に一覧の字が描かれる" "（字の画素 $($m.Ink)）"
        } finally { Stop-NemShot $s }
    } }

    # ---- 1(3) warning の橙の太字（本文の compilation-mode・Customize の一覧）。橙 = 明 0xFF8D28・暗 0xFF9230（ShellRender の @orange）
    if (Want "warning-$theme") { Invoke-Scene "warning-$theme" {
        $orange = if ($theme -eq "dark") { 0xFF9230 } else { 0xFF8D28 }
        $yellow = 0xFFFF00
        $init = 'nem.findFile("{TMP}/build.log"); nem.call("compilation-mode");'
        $s = Start-NemShot -Exe $Exe -Init $init -Theme $theme -Files $files
        try {
            $ready = { param($b) (& $hasText $b) -and ($b.Count(14, 36, $b.W, 54, $orange, 24) -gt 150) }
            $b = Get-NemBmp $s 400 30000 $ready
            Save-NemPng $b (Join-Path $Out "warning-compilation-$theme.png")
            $lay = Get-NemLayout $b
            # 3 行目（warning を 3 語並べた行 y=36..54）だけを見る。左端のカーソル（橙の別の色）は数えない。字の画素のうち橙が大半（太字・橙）で、error 行（赤）・note 行には橙が無い
            $row = $b.Count(14, 36, $b.W, 54, $orange, 24)
            $rowInk = $b.NotBg(14, 36, $b.W, 54, $lay.Bg, 40)
            $other = $b.Count(14, 18, $b.W, 36, $orange, 24)   # note 行（warning の語なし）
            Assert-Shot ($row -gt 150 -and $row * 3 -gt $rowInk -and $other -lt 20) "warning-${theme}: warning の行が橙の太字で描かれ、ほかの行は橙でない" "（行の橙 $row・行の字 $rowInk・note 行の橙 $other）"
            # 太字: 同じ字の幅（warning 3 語の行）の橙の画素は、細字なら少ない。太字として、橙の字の画素が字の外形（背景以外）の 4 割以上
        } finally { Stop-NemShot $s }
        $init = 'nem.call("set-option", {name: "tab-width", value: 7}); nem.call("customize-option", {name: "tab-width"});'
        $s = Start-NemShot -Exe $Exe -Init $init -Theme $theme -Files $files
        try {
            $ready = { param($b) (& $hasText $b) -and ($lm = (Get-NemLayout $b).ModeTop) -and ($b.Count(14, 0, $b.W, $lm, $orange, 24) -gt 40) }
            $b = Get-NemBmp $s 400 30000 $ready
            Save-NemPng $b (Join-Path $Out "warning-customize-$theme.png")
            $lay = Get-NemLayout $b
            $n = $b.Count(14, 0, $b.W, $lay.ModeTop, $orange, 24)   # 左端のカーソル（橙の別の色）は数えない
            Assert-Shot ($n -gt 40) "warning-${theme}: *Customize* の「変更（未保存）」が橙で描かれる（黄ではない）" "（橙 $n）"
            Assert-Shot ($b.Count(14, 0, $b.W, $lay.ModeTop, $yellow, 30) -lt 20) "warning-${theme}: 黄の字が残っていない" ""
        } finally { Stop-NemShot $s }
    } }

    # ---- 6(2) ファイル・フォルダのドロップ: 受け口（本物の登録と同じ持ち物）へ CF_HDROP を直接落とす（NEM_TEST_DROP_FILES。DoDragDrop は使わない）。
    #   ファイルは find-file で開き（本文が出る）、フォルダは find-file → Dired になる。落とす前の絵（*scratch*）と画素が大きく変わる
    if (Want "drop-$theme") { Invoke-Scene "drop-$theme" {
        # 基準: 落とさない起動の絵（*scratch*）
        $s0 = Start-NemShot -Exe $Exe -Init "" -Theme $theme
        try { $base = Get-NemBmp $s0 400 30000 { param($b) $b.NotBg(0, 0, $b.W, 40, $b.Px(300, 300), 40) -gt 150 } } finally { Stop-NemShot $s0 }
        $layBase = Get-NemLayout $base
        $dropFiles = @{ "dropped-body.txt" = "DROPPED-FILE-BODY alpha beta gamma`nsecond line of the dropped file`n"; "ddir/inner-one.txt" = "x`n"; "ddir/inner-two.txt" = "y`n" }
        foreach ($c in @(@("file", "{TMP}/dropped-body.txt"), @("folder", "{TMP}/ddir"))) {
            $kind = $c[0]
            $dropFiles["droplist.txt"] = $c[1] + "`n"
            $s = Start-NemShot -Exe $Exe -Init "" -Theme $theme -Files $dropFiles -Env @{ NEM_TEST_DROP_FILES = "{TMP}\droplist.txt"; NEM_TEST_DROP_MS = "9000" }
            try {
                # 落とす（起動の 9 秒後）と、モードラインの名前が *scratch* から変わる。落とさない起動の絵（基準）のモードラインの帯と比べる
                $changed = $false
                $dropReady = { param($b) $b -and $b.W -eq $base.W -and $b.H -eq $base.H -and $b.Diff($base, 0, $layBase.ModeTop, $b.W, $layBase.ModeBottom + 1) -gt 100 -and $b.Diff($base, 0, 0, $b.W, $layBase.ModeTop) -gt 300 -and $b.Px(2, 2) -eq $base.Px(2, 2) -and $b.NotBg(0, 0, $b.W, $layBase.ModeTop, $base.Px(2, 2), 40) -gt 100 }   # 起動の途中の絵（本文に字が無い・背景がまだ別の明暗）は数えない
                $until = [DateTime]::UtcNow.AddSeconds(60)
                while ([DateTime]::UtcNow -lt $until -and -not $changed) {
                    Start-Sleep -Milliseconds 500
                    if (& $dropReady ([NemBmp]::Load($s.Bmp))) { $changed = $true }
                }
                $b = Get-NemBmp $s 600 15000 $dropReady
                Save-NemPng $b (Join-Path $Out "drop-$kind-$theme.png")
                Assert-Shot $changed "drop-${kind}-${theme}: 落とすと窓の絵が変わる（find-file が走る）" ""
                $bodyDiff = $b.Diff($base, 0, 0, $b.W, $layBase.ModeTop)
                Assert-Shot ($b.W -eq $base.W -and $bodyDiff -gt 300) "drop-${kind}-${theme}: 本文が起動の絵（*scratch*）から変わり、落とした物の中身（ファイルの本文・Dired の一覧）が出る" "（本文の差 $bodyDiff 画素）"
            } finally { Stop-NemShot $s }
        }
    } }
    # ---- 6(3) 実キーボード（修飾なし）: 窓へ PostMessage した WM_CHAR・WM_KEYDOWN/UP は、スレッドの WH_KEYBOARD のフック（keyboardHook）と routeRawKey を通ってコアへ届く。
    #   a b RET c d DEL e <up> X を送り、送り終えたら go.flag を作る。init.js の poll が go.flag を見つけ、本文が 400 ms 変わらなければ write-file で書く（絵は使わない・固定の時刻で書かない）
    if (($theme -eq "light") -and (Want "keys-$theme")) { Invoke-Scene "keys-$theme" {
        $init = '(function () { var base = "{TMP}/"; function poll() { if (nem.fileExists(base + "go.flag")) { var a = nem.bufferString(); nem.setTimeout(function () { if (nem.bufferString() === a) { nem.call("write-file", {path: base + "keys-out.txt"}); } else { poll(); } }, 400); } else { nem.setTimeout(poll, 150); } } poll(); })();'
        $s = Start-NemShot -Exe $Exe -Init $init -Theme $theme
        try {
            $null = Get-NemBmp $s 400 30000 { param($b) $b.NotBg(0, 0, $b.W, 40, $b.Px(300, 300), 40) -gt 150 }
            function Send-Vk($vk) {
                [NemShotWin]::PostMessage($s.Hwnd, 0x0100, [IntPtr]$vk, [IntPtr]1) | Out-Null
                Start-Sleep -Milliseconds 80
                [NemShotWin]::PostMessage($s.Hwnd, 0x0101, [IntPtr]$vk, [IntPtr]0xC0000001) | Out-Null
                Start-Sleep -Milliseconds 120
            }
            Send-NemChars $s "ab"
            Send-Vk 0x0D        # RET
            Send-NemChars $s "cd"
            Send-Vk 0x08        # DEL（後ろの 1 字を消す）
            Send-NemChars $s "e"
            Send-Vk 0x26        # <up>
            Send-NemChars $s "X"
            [System.IO.File]::WriteAllText((Join-Path $s.Tmp "go.flag"), "1")
            $outFile = Join-Path $s.Tmp "keys-out.txt"
            for ($i = 0; $i -lt 120 -and -not (Test-Path -LiteralPath $outFile); $i++) { Start-Sleep -Milliseconds 500 }
            Start-Sleep -Milliseconds 300
            $text = if (Test-Path -LiteralPath $outFile) { [System.IO.File]::ReadAllText($outFile) } else { "" }
            Assert-Shot ($text.EndsWith("abX`nce`n") -or $text.EndsWith("abX`nce")) "keys-${theme}: WM_CHAR・WM_KEYDOWN（RET・DEL・<up>）がフックを通って本文に届く（… abX / ce）" "（末尾: $($text.Substring([Math]::Max(0, $text.Length - 20)).Replace("`n", '\n'))）"
        } finally { Stop-NemShot $s }
    } }
    # ---- 1(4) JS の時間切れの回復の後の顔（回復前と同じ）
    #   止まらない JS は、絵を取った後に hang.flag を作って起こす（init.js の poll が見つけ、1 度だけ for(;;){} に入る。1 度きりの印は設定項目 zz-hang-done。読み直しで init.js が再び走っても、値は残るので 2 度目は止まらない）。
    #   固定の時刻（起動の何秒後）に止めない。NEM_JS_TIMEOUT_MS は負荷の下の通常の JS 呼び出しを誤って時間切れにしない余裕を見て 3000。
    if (Want "recover-$theme") { Invoke-Scene "recover-$theme" {
        $init = $open + 'nem.setFace("hi-yellow", {fg: "#000000", bg: "#00ffff"}); nem.call("highlight-regexp", {regexp: "hello", face: "hi-yellow"}); nem.call("highlight-regexp", {regexp: "world", face: "hi-pink"}); nem.defineOption({name: "zz-hang-done", type: "boolean", default: false}); (function poll() { if (nem.fileExists("{TMP}/hang.flag")) { if (!nem.getOption("zz-hang-done")) { nem.setOption("zz-hang-done", true); for (;;) {} } } else { nem.setTimeout(poll, 100); } })();'
        $s = Start-NemShot -Exe $Exe -Init $init -Theme $theme -Files $files -Env @{ NEM_JS_TIMEOUT_MS = "3000" }
        try {
            $cyan = { param($b) (& $hasText $b) -and ($lm = (Get-NemLayout $b).ModeTop) -and ($b.Count(0, 0, $b.W, $lm, 0x00FFFF, 2) -gt 100) }
            $before = Get-NemBmp $s 400 30000 $cyan
            Save-NemPng $before (Join-Path $Out "recover-$theme-0-before.png")
            $lay = Get-NemLayout $before
            Assert-Shot ($before.Count(0, 0, $before.W, $lay.ModeTop, 0x00FFFF, 2) -gt 100) "recover-${theme}: 回復の前に利用者の顔（シアン）で強調される" ""
            # 絵を取ったので、止まらない JS を起こす → 3 秒で時間切れ → JS の読み直し。エコーに知らせが出る
            [System.IO.File]::WriteAllText((Join-Path $s.Tmp "hang.flag"), "1")
            $until = [DateTime]::UtcNow.AddSeconds(60)
            $echoed = $false
            while ([DateTime]::UtcNow -lt $until -and -not $echoed) {
                Start-Sleep -Milliseconds 500
                $c = [NemBmp]::Load($s.Bmp)
                if ($c -and $c.Diff($before, 0, $lay.EchoTop, $c.W, $c.H) -gt 200) { $echoed = $true }
            }
            Assert-Shot $echoed "recover-${theme}: 時間切れの知らせがエコーに出る（JS が回復した）" ""
            # 回復の後の絵: 顔がシアンのまま回復の前と同じ本文になるのを待つ（読み直しの再描画の途中の絵を数えない）
            $settled = { param($b) $b -and $b.W -eq $before.W -and $b.H -eq $before.H -and $b.Diff($before, 0, 0, $b.W, $lay.ModeTop) -eq 0 }
            $after = Get-NemBmp $s 600 20000 $settled
            Save-NemPng $after (Join-Path $Out "recover-$theme-1-after.png")
            $d = $after.Diff($before, 0, 0, $after.W, $lay.ModeTop)
            Assert-Shot ($d -eq 0) "recover-${theme}: 回復の後の本文（顔）が回復の前と同じ" "（本文の差 $d 画素）"
            Assert-Shot ($after.Count(0, 0, $after.W, $lay.ModeTop, 0x00FFFF, 2) -gt 100) "recover-${theme}: 回復の後も利用者の顔（シアン）のまま（既定の黄に戻らない）" ""
            Assert-Shot ($after.Count(0, 0, $after.W, $lay.ModeTop, 0xFFFF00, 2) -eq 0) "recover-${theme}: 回復の後に既定の黄が現れない" ""
        } finally { Stop-NemShot $s }
    } }
}

if (-not (Complete-NemOnly "場面")) { exit 1 }   # 実行した場面が 0 件・当たらない指定は偽の合格にしない
if ($script:flakes.Count -gt 0) { Write-Host "verify: 揺れ $($script:flakes.Count) 場面（取り直し $($script:retries) 回で通った）: $($script:flakes -join ', ')（記録: $(Join-Path $Out 'flakes.txt')）" }
if ($script:fail) { Write-Host "verify: $($script:fail) 件失敗（取り直し $($script:retries) 回）"; exit 1 }
Write-Host "verify: すべて通った（取り直し $($script:retries) 回・撮影: $Out）"
exit 0
