# 端末（偽の PTY）の char モード・copy モードの実機の比較。画面の外の窓で、キーを打った後の絵（NEM_SNAPSHOT）と、端末の子へ書いたバイト列
# （NEM_TEST_PTY_LOG）を撮り、基線（端末のキー処理を AD-1 段 4 で名前付きコマンドへ移す前の版 960d381 = 0.1.20 を隔離ビルドして撮った物）と比べる。
#   pwsh -File tests\display-shots\term-compare.ps1 [-Exe build\nem.exe]                    基線と比べる（regress.ps1 から呼ばれる）
#   pwsh -File tests\display-shots\term-compare.ps1 -Exe <新> -OldExe <変更前の版> [-WriteBaseline]   変更前の版と直に比べる（基線を書き直す）
# バイト列は完全一致、絵は画素の差が 1% 以下（字の端のアンチエイリアスの揺れの余裕）。
param(
    [string]$Exe = "",
    [string]$OldExe = "",
    [switch]$WriteBaseline,
    [string]$Out = ""
)
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if (-not $Exe) { $Exe = Join-Path $repo "build\nem.exe" }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if (-not $Out) { $Out = Join-Path $repo "build\term-shots" }
New-Item -ItemType Directory -Force -Path $Out | Out-Null
$Out = (Resolve-Path -LiteralPath $Out).Path
$baseDir = Join-Path $PSScriptRoot "term-baseline"
. (Join-Path $repo "scripts\lock.ps1")
. (Join-Path $PSScriptRoot "shot-lib.ps1")

$e = [char]27
$pty = "PS C:\work> demo`r`n" + "$e[31mred$e[0m $e[32;1mbold-green$e[0m $e[4munderline$e[0m`r`n" + "line3 日本語 abc`r`nline4`r`nline5`r`nline6`r`n" + "PS C:\work> "
# char モード: 文字・RET・矢印・編集キー・Meta・F キー・Shift つき・エディタが取るキー（C-x の続き・M-x を打つ前に C-g）
# 偽の PTY の出力は端末を開いた後に非同期で流れ込むので、キーは 2 秒後（出力が写った後）に打つ
$charKeys = 'nem.call("terminal"); nem.setTimeout(function () { nem.keys("a b c RET"); nem.keys("<up> <down> <left> <right> <home> <end> TAB DEL <delete> <prior> <next>"); nem.keys("C-d C-a C-e C-k C-l M-f M-b M-d <f5> S-<up> C-<left> S-<f5>"); nem.insert("日本語"); nem.keys("C-c C-c"); nem.keys("C-y"); }, 2000);'
# copy モード: C-c C-j で入り、移動・領域・検索・戻る
$copyKeys = 'nem.call("terminal"); nem.setTimeout(function () { nem.keys("x y RET"); nem.keys("C-c C-j"); nem.keys("C-p C-p C-f C-f C-SPC C-n C-n C-e"); nem.keys("C-x C-x"); nem.keys("M-<"); nem.keys("C-s"); nem.insert("line"); nem.keys("RET"); nem.keys("C-x C-x"); }, 2000);'
# copy → char に戻る（C-c C-k）→ 戻った後の打鍵が端末へ行く
$backKeys = 'nem.call("terminal"); nem.setTimeout(function () { nem.keys("C-c C-j"); nem.keys("C-p C-SPC C-n"); nem.keys("C-c C-k"); nem.keys("z RET"); nem.keys("C-c C-j"); nem.keys("C-c C-k"); nem.keys("w"); }, 2000);'
$cases = @(
    @{ name = "term-char"; init = $charKeys }
    @{ name = "term-copy"; init = $copyKeys }
    @{ name = "term-back"; init = $backKeys }
)

function Invoke-TermCase([string]$exe, [hashtable]$c, [string]$theme) {
    $log = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-pty-" + $PID + "-" + $c.name + ".bin")
    Remove-Item -LiteralPath $log -ErrorAction SilentlyContinue
    $ptyFile = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-pty-out-" + $PID + ".bin")
    [System.IO.File]::WriteAllText($ptyFile, $pty, (New-Object System.Text.UTF8Encoding($false)))
    $s = Start-NemShot -Exe $exe -Init $c.init -Theme $theme -Env @{ NEM_TEST_FAKE_PTY = $ptyFile; NEM_TEST_PTY_LOG = $log }
    try {
        if ($s.Hwnd -eq [IntPtr]::Zero) { return $null }
        $b = Get-NemBmp $s 600 15000 { param($b) $b.NotBg(0, 0, $b.W, 100, $b.Px(300, 300), 40) -gt 100 }
        Start-Sleep -Milliseconds 5000   # 2 秒後のタイマーのキーが全部済むまで
        $b = Get-NemBmp $s 600 8000
        $bytes = [byte[]]@()
        if (Test-Path -LiteralPath $log) { $bytes = [System.IO.File]::ReadAllBytes($log) }
        return [pscustomobject]@{ Bmp = $b; Bytes = [byte[]]$bytes }
    } finally {
        Stop-NemShot $s
        Remove-Item -LiteralPath $log, $ptyFile -ErrorAction SilentlyContinue
    }
}

function Compare-Bytes([byte[]]$a, [byte[]]$b) { return ([Convert]::ToBase64String($a) -eq [Convert]::ToBase64String($b)) }
function Hex([byte[]]$a) { return (($a | ForEach-Object { "{0:x2}" -f $_ }) -join "") }

$fail = 0
$ranCases = 0   # 比べ終えた場面の数。0 件なら偽の合格にしない
foreach ($c in $cases) {
    $new = Invoke-TermCase $Exe $c "light"
    if (-not $new -or -not $new.Bmp) { Write-Host "FAIL $($c.name): 実機の絵が撮れない"; $fail++; continue }
    Save-NemPng $new.Bmp (Join-Path $Out "$($c.name)-new.png")
    [System.IO.File]::WriteAllBytes((Join-Path $Out "$($c.name)-new.pty"), $new.Bytes)
    if ($OldExe) {
        $old = Invoke-TermCase $OldExe $c "light"
        if (-not $old -or -not $old.Bmp) { Write-Host "FAIL $($c.name): 変更前の版の絵が撮れない"; $fail++; continue }
        Save-NemPng $old.Bmp (Join-Path $Out "$($c.name)-old.png")
        [System.IO.File]::WriteAllBytes((Join-Path $Out "$($c.name)-old.pty"), $old.Bytes)
        $refBytes = $old.Bytes; $refBmp = $old.Bmp
        if ($WriteBaseline) {
            New-Item -ItemType Directory -Force -Path $baseDir | Out-Null
            [System.IO.File]::WriteAllBytes((Join-Path $baseDir "$($c.name).pty"), $old.Bytes)
            Save-NemPng $old.Bmp (Join-Path $baseDir "$($c.name).png")
        }
    } else {
        $png = Join-Path $baseDir "$($c.name).png"
        $ptyBase = Join-Path $baseDir "$($c.name).pty"
        if (-not (Test-Path -LiteralPath $png) -or -not (Test-Path -LiteralPath $ptyBase)) { Write-Host "FAIL $($c.name): 基線が無い（$baseDir。-OldExe で作る）"; $fail++; continue }
        $refBytes = [System.IO.File]::ReadAllBytes($ptyBase)
        $bm = New-Object System.Drawing.Bitmap($png)
        $r = New-Object System.Drawing.Rectangle(0, 0, $bm.Width, $bm.Height)
        $d = $bm.LockBits($r, [System.Drawing.Imaging.ImageLockMode]::ReadOnly, [System.Drawing.Imaging.PixelFormat]::Format32bppRgb)
        $data = New-Object byte[] ($bm.Width * $bm.Height * 4)
        [System.Runtime.InteropServices.Marshal]::Copy($d.Scan0, $data, 0, $data.Length)
        $bm.UnlockBits($d)
        $refBmp = [NemBmp]::new(); $refBmp.W = $bm.Width; $refBmp.H = $bm.Height; $refBmp.D = $data; $bm.Dispose()
    }
    $ranCases++
    $okBytes = Compare-Bytes $new.Bytes $refBytes
    if ($okBytes) { Write-Host "PASS $($c.name): 子へ書いたバイト列が一致（$($refBytes.Length) バイト）" }
    else { $fail++; Write-Host "FAIL $($c.name): 子へ書いたバイト列が違う`n  変更前: $(Hex $refBytes)`n  いま  : $(Hex $new.Bytes)" }
    $diff = $new.Bmp.Diff($refBmp, 0, 0, $new.Bmp.W, $new.Bmp.H)
    $limit = [int]($new.Bmp.W * $new.Bmp.H * 0.01)
    if ($diff -le $limit) { Write-Host "PASS $($c.name): 絵が一致（差 $diff 画素 / 許容 $limit）" }
    elseif ($diff -eq [int]::MaxValue) { $fail++; Write-Host "FAIL $($c.name): 絵の大きさが基線と合わない（いま $($new.Bmp.W)x$($new.Bmp.H) / 基線 $($refBmp.W)x$($refBmp.H)。窓の中身の既定は 900x700。基線は -OldExe <変更前の版> -WriteBaseline で撮り直す）" }
    else { $fail++; Write-Host "FAIL $($c.name): 絵が違う（差 $diff 画素 / 許容 $limit）" }
}
if ($ranCases -eq 0) { Write-Host "FAIL term-compare: 比べ終えた場面が 0 件（該当する場面が無い）"; exit 1 }
if ($fail) { Write-Host "term-compare: $fail 件失敗"; exit 1 }
Write-Host "term-compare: すべて通った（撮影: $Out）"
exit 0
