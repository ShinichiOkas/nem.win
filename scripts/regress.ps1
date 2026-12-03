# 中核の回帰（窓なしの自動の打鍵と、保存のバイト一致）。隔離した環境で scripts\drive-check.ps1 を使う。
#   powershell -File scripts\regress.ps1 [-Exe build\nem.exe]
# 外のコマンドを走らせる操作（shell・compile・grep・M-!）は入れない。
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh" } else { "powershell" }
# 個人・PC の情報（ユーザー名・C:\Users\<名前>\・個人のメール）が追跡中のファイルに入っていないこと（公開リポジトリ。scripts\privacy-check.ps1）と、その検査自体の試験
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "privacy-check.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL privacy-check（個人・PC の情報の疑い。該当の行を <user>・<TEMP>・<repo> に直す。scripts\privacy-check.ps1 の出力を見る）"; exit 1 }
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\privacy-check\run.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL privacy-check の試験（tests\privacy-check\run.ps1）"; exit 1 }
# ファイルの文字コードの約束（.ps1 は UTF-8 BOM 付き・.bat は ASCII+CRLF・ほかは UTF-8。scripts\encoding-check.ps1。速い）と、その検査自体の試験
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "encoding-check.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL encoding-check（文字コードの約束を破るファイルがある。scripts\encoding-check.ps1 の出力を見る。BOM を足す／外すだけで直る）"; exit 1 }
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\encoding-check\run.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL encoding-check の試験（tests\encoding-check\run.ps1）"; exit 1 }
# 共通仕様の写し docs\spec が nem.mac の pin と一致していること（差があれば失敗。scripts\sync-spec.ps1）と、その検査自体の試験
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "sync-spec.ps1") -Check
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL sync-spec（docs\spec が nem.mac の pin と違う。scripts\sync-spec.ps1 で同期する）"; exit 1 }
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\sync-spec\run.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL sync-spec の試験（tests\sync-spec\run.ps1）"; exit 1 }
# built-in の JS の出どころが nem.mac の pin（作業ツリーでなく）であること。古い作業ツリーの JS を新しい exe に載せない（tests\build-dep\run.ps1。数秒）と、
# 置いた物が pin の blob と同じバイトであること（tests\builtin-bytes\check.ps1）
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\build-dep\run.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL build-dep（built-in の JS の出どころ。tests\build-dep\run.ps1 の出力を見る）"; exit 1 }
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\builtin-bytes\check.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL builtin-bytes（built-in の JS が pin の blob と違う。tests\builtin-bytes\check.ps1 の出力を見る）"; exit 1 }
# インストーラ（files-state.md 5.1）: 稼働中の nem は止めずに致命・自己検査が失敗なら配置しない・消してから置く（隔離・ビルドしない。tests\install\run.ps1）
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\install\run.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL インストーラの試験（tests\install\run.ps1）"; exit 1 }
# 木の削除の部品 Remove-NemTree（scripts\lib\remove-nem-tree.ps1）: junction を含む木を消してもリンク先が残る（隔離した一時フォルダ・Windows PowerShell 5.1 と pwsh 7 の両方。tests\remove-tree\run.ps1）
& $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\remove-tree\run.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL Remove-NemTree の試験（junction を含む木を消してリンク先が消える・消えない木で止まる。tests\remove-tree\run.ps1）"; exit 1 }
# 絞り込み（-Only・-Family・-Select）の入口が偽の合格を出さない（存在しない名前・引用符つきの 2 語で失敗する）と、撮影の一時フォルダの掃除（tests\only-filter\run.ps1）
& $ps -NoProfile -File (Join-Path $root "tests\only-filter\run.ps1") -Exe $Exe
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL 絞り込みの試験（該当する場面が 0 件でも合格になる入口がある。tests\only-filter\run.ps1）"; exit 1 }
# 共通仕様が OS ニュートラルであること（OS 名・OS の API・実装名・OS 流の表記・実装のソース参照が無い。検査の本体は nem.mac の scripts/spec-neutral-check.py）。
# OS の差分は docs\osdepend\ へ・実装メモは docs\spec-*-impl-win.md へ（仕様の本文に書かない）。違反があれば仕様を直すのは nem.mac
& $ps -NoProfile -File (Join-Path $PSScriptRoot "spec-neutral-check.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL spec-neutral-check（共通仕様に OS の名前・実装名・OS 流の表記がある。scripts\spec-neutral-check.ps1 の出力を見て nem.mac の docs/spec を直す）"; exit 1 }
# AD-1・AD-2 の適合（再発防止）。基線に無い違反・登録簿の不整合があればここで止める（docs\spec\ad1-commands.md §3）
& $ps -NoProfile -File (Join-Path $PSScriptRoot "ad1-check.ps1") -Exe $Exe
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL ad1-check（AD-1 の違反。scripts\ad1-check.ps1 の出力を見る）"; exit 1 }
# 検査自体の変異試験（違反を足して失敗することを確かめる。tests\ad1-check\run.ps1。約 100 秒）
& $ps -NoProfile -File (Join-Path $root "tests\ad1-check\run.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL ad1-check の変異試験（検査が違反を見逃す）"; exit 1 }
# 仕様との全インタフェースの機械比較（scripts\iface-diff.ps1。差は全部エラー・許されるのは osdepend の根拠つき宣言だけ。docs\spec-audit\iface-families.md）。
# 抽出器ができた種類だけをここに並べる（できた種類を足していく。基線は -AcceptDebt を渡さない＝負債もエラー）。実機の列挙を含む完全な回は scripts\iface-diff.ps1（-Static なし）
# registry 系 7 種類は、今の exe の --dump-registry（約 10 秒）で比べる（-Static は前に置いた古い registry.json を読むので、置き直していないと偽の差・偽の合格になる）
& $ps -NoProfile -File (Join-Path $PSScriptRoot "iface-diff.ps1") -Exe $Exe -Family commands,options,modes,keymaps,faces,hooks,remote
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff（registry 系。宣言のない差はバグ）"; exit 1 }
& $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-R.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff の変異試験 R（登録簿系が差・古い出力・dump の失敗を見逃す）"; exit 1 }
& $ps -NoProfile -File (Join-Path $PSScriptRoot "iface-diff.ps1") -Static -Family js-api
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff（仕様との差。宣言のない差はバグ。scripts\iface-diff.ps1 の出力を見る）"; exit 1 }
# features・packages・files-state は実機の写し（out\iface\win-*.json）を読む。無い・実行ファイルが変わったときは実機を起こして作り直す（初回は約 2〜3 分）
& $ps -NoProfile -File (Join-Path $PSScriptRoot "iface-diff.ps1") -Static -Exe $Exe -Family features,packages,files-state
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff（features・packages・files-state。宣言のない差はバグ）"; exit 1 }
# mcp・cli・external-open は実機の観測の残し（build\iface-diff\live-*.json）を読む。無い・exe か抽出器が新しいときは実機を起こして作り直す（初回は約 3〜5 分）
& $ps -NoProfile -File (Join-Path $PSScriptRoot "iface-diff.ps1") -Static -Exe $Exe -Family mcp,cli,external-open
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff（mcp・cli・external-open。宣言のない差はバグ）"; exit 1 }
& $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-mcp-cli-open.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff の変異試験 mcp・cli・external-open（抽出器が差を見逃す）"; exit 1 }
# nem 自身の grep（PATH に grep が無い環境で、M-x grep が仕様の既定の集合を UTF-8 の日本語も含めて探す。src/features/compile/NativeGrep.cpp。約 20 秒）
& $ps -NoProfile -File (Join-Path $root "tests\grep-native\run.ps1") -Exe $Exe
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL grep-native（nem 自身の grep が仕様の既定の集合を出さない）"; exit 1 }
& $ps -NoProfile -File (Join-Path $PSScriptRoot "iface-diff.ps1") -Static -Family conformance-scripts
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff（conformance-scripts。実行器が受けない段・setup の鍵がある。宣言のない差はバグ）"; exit 1 }
& $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-C.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff の変異試験 C（features・packages・files-state・conformance-scripts の抽出器が差を見逃す）"; exit 1 }
& $ps -NoProfile -File (Join-Path $PSScriptRoot "iface-diff.ps1") -Static -Exe $Exe -Family ai,terminal
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff（ai・terminal。宣言のない差はバグ。キー・マウス・要求の形を実機で通す完全な回は scripts\iface-diff.ps1 -Family ai,terminal）"; exit 1 }
& $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-B.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff の変異試験 B（ai・terminal の抽出器が差を見逃す）"; exit 1 }
& $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff の変異試験（検査が差を見逃す）"; exit 1 }
# display・minibuffer・macros-registers・help-output（隔離した nem --drive で実機を観測する種類。実機つきで走らせる）と、その変異試験（実機の記録の写しで検査）
& $ps -NoProfile -File (Join-Path $PSScriptRoot "iface-diff.ps1") -Exe $Exe -Family display,minibuffer,macros-registers,help-output
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff（display・minibuffer・macros-registers・help-output。宣言のない差はバグ）"; exit 1 }
& $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-D.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff の変異試験（display・minibuffer・macros-registers・help-output）"; exit 1 }
& $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-D2.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff の変異試験 D2（罫線の表・表の桁揃えの例・マクロの記録の例・一覧を読むコマンド・*Completions* の窓の比べが差を見逃す）"; exit 1 }
& $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-aimsg.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL iface-diff の ai の文言の実機照合（_aimsg.ps1 の雛形の照合・偽の提供元の記録の読み方・場面の定義）"; exit 1 }
# 共通仕様との適合（nem.win と docs\spec の二者だけ。nem.mac は見ない。差は全部エラー）: 振る舞いの台本（scripts\conformance.ps1。登録簿の突き合わせは上の iface-diff）。
# 25-js-generate・30-doctor は共通の実行器が setup.llm の偽の提供元（プロセス内・127.0.0.1 だけ）で通す（#71）。下の generate-test・doctor-test は、
# 本体が提供元へ送った要求の形も python の偽の提供元で調べる追加の確かめ。tests\conformance-setup は setup.home・setup.args（packages.md §12.1）の自前の台本
$confFailed = $false
$covDir = Join-Path $root "build\coverage"   # 台本が走らせたコマンドの名前の一覧（scripts\script-coverage.ps1 が束ねる）
New-Item -ItemType Directory -Force -Path $covDir | Out-Null
Get-ChildItem -LiteralPath $covDir -Filter "*.txt" -ErrorAction SilentlyContinue | Remove-Item -Force
& $ps -NoProfile -File (Join-Path $PSScriptRoot "conformance.ps1") -Exe $Exe -CoverageOut (Join-Path $covDir "spec.txt")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL conformance（共通仕様との差。scripts\conformance.ps1 の出力を見る）"; $confFailed = $true }   # 止まらず script-coverage まで進める（落ちた台本は「確かめていない」に数える）
& $ps -NoProfile -File (Join-Path $PSScriptRoot "conformance.ps1") -Exe $Exe -SkipRegistry -ScriptDir (Join-Path $root "tests\conformance-setup") -CoverageOut (Join-Path $covDir "setup.txt")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL conformance-setup（setup.home・setup.args の台本。scripts\conformance.ps1 -ScriptDir tests\conformance-setup の出力を見る）"; $confFailed = $true }
# 外部コマンドの失敗の案内（別の行）・場所の行の形（S-11・S-16）: 偽の子で確かめる
& $ps -NoProfile -File (Join-Path $PSScriptRoot "external-test.ps1") -Exe $Exe
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL external-test（S-11・S-16。scripts/external-test.ps1 の出力を見る）"; exit 1 }
# pattern を渡す grep の非同期（S-29）: 外の口が応答を保留し、待つあいだも主スレッドが他の要求に答え、同時 2 本が独立に走り、C-g で取り消せる（本物の口・偽の子）
& $ps -NoProfile -File (Join-Path $root "tests\remote\grep-async-check.ps1") -Exe $Exe
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL grep-async-check（S-29。tests\remote\grep-async-check.ps1 の出力を見る）"; exit 1 }
& $ps -NoProfile -File (Join-Path $PSScriptRoot "generate-test.ps1") -Exe $Exe
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL generate-test（25-js-generate。scripts\generate-test.ps1 の出力を見る）"; exit 1 }
& $ps -NoProfile -File (Join-Path $PSScriptRoot "doctor-test.ps1") -Exe $Exe
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL doctor-test（30-doctor。scripts\doctor-test.ps1 の出力を見る）"; exit 1 }
# 割り当ての宣言（bindings.js）: 抜いた・壊れた資源で起動の誤りが出る・describe-key の定義した場所（ad1-commands §5.5 の 5・7）
& $ps -NoProfile -File (Join-Path $PSScriptRoot "bindings-test.ps1") -Exe $Exe
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL bindings-test（bindings.js の読み込み・起動の誤り・定義した場所。scripts\bindings-test.ps1 の出力を見る）"; exit 1 }
# キー状態と読み取りの順（AD-1 段 2 の独立レビュー A1・A2。nem.mac の台本に載るまでの自前の台本 tests\ad1-state）
& $ps -NoProfile -File (Join-Path $PSScriptRoot "conformance.ps1") -Exe $Exe -SkipRegistry -ScriptDir (Join-Path $root "tests\ad1-state") -CoverageOut (Join-Path $covDir "ad1-state.txt")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL ad1-state（キー状態と読み取りの順の台本。scripts\conformance.ps1 -ScriptDir tests\ad1-state の出力を見る）"; $confFailed = $true }
# ファイル・保存の台本（tests\files-state）と表の台本（tests\display-table）も、実行器が走らせたコマンドの一覧に入れる
foreach ($d in "files-state", "display-table") {
    & $ps -NoProfile -File (Join-Path $PSScriptRoot "conformance.ps1") -Exe $Exe -SkipRegistry -ScriptDir (Join-Path $root "tests\$d") -CoverageOut (Join-Path $covDir "$d.txt")
    if ($LASTEXITCODE -ne 0) { Write-Host "FAIL $d（台本。scripts\conformance.ps1 -ScriptDir tests\$d の出力を見る）"; $confFailed = $true }
}
# 台本から「確かめた」コマンドが登録簿の実装済み全部（AD-1: 全コマンドが台本から対話なしで呼べ、確かめられる。conformance.md「全コマンドが台本から確かめられる」。1 件でも欠ければ失敗）。
# 上の実行器が書いた一覧（build\coverage\*.txt）を束ねて、今の exe の登録簿（--dump-registry）と突き合わせる
& $ps -NoProfile -File (Join-Path $PSScriptRoot "script-coverage.ps1") -Exe $Exe -Files ((Get-ChildItem -LiteralPath $covDir -Filter "*.txt").FullName -join ",")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL script-coverage（台本で確かめていないコマンドがある。scripts\script-coverage.ps1 の出力を見て、台本の段に expect・error・check を足す）"; exit 1 }
& $ps -NoProfile -File (Join-Path $root "tests\script-coverage\run.ps1") -Exe $Exe
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL script-coverage の試験（検査が欠けた一覧・走っただけの一覧を見逃す）"; exit 1 }
if ($confFailed) { Write-Host "FAIL 台本（上の conformance・conformance-setup・ad1-state・files-state・display-table のどれかが落ちた。落ちた台本のコマンドは script-coverage で「確かめていない」に数えた）"; exit 1 }
# ファイル・保存・IME・JS の回復（S-28・S-30・S-37・S-39・S-48・S-62）: 台本 tests\files-state・tests\conformance-setup と、自動の打鍵（scripts\files-state-test.ps1）
& $ps -NoProfile -File (Join-Path $PSScriptRoot "files-state-test.ps1") -Exe $Exe
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL files-state-test（scripts\files-state-test.ps1 の出力を見る）"; exit 1 }
# 実機の見え方（画面の外の窓の撮影＋画素の確かめ）: モードラインのクリック・ドラッグ・highlight-regexp・*Occur*・warning の橙の太字・JS の時間切れの回復後の顔（明暗）
$vlines = New-Object System.Collections.Generic.List[string]
& $ps -NoProfile -File (Join-Path $root "tests\display-shots\verify.ps1") -Exe $Exe *>&1 | ForEach-Object { Write-Host $_; $vlines.Add([string]$_) }
$vcode = $LASTEXITCODE
if ($vcode -ne 0 -and -not ($vlines | Where-Object { $_ -match '^verify: ' -or $_ -match '^FAIL stale-exe' })) {
    # verify が自分の結果の行を出さずに終わった（異常終了。場面ごとの取り直し〔verify.ps1 の Invoke-Scene〕では吸収できない）。全体を 1 回だけ取り直し、通ったら「揺れ」として出す（隠さない）
    Write-Host "RETRY display-shots\verify: 異常終了（終了コード $vcode・結果の行なし）。全体を取り直す"
    & $ps -NoProfile -File (Join-Path $root "tests\display-shots\verify.ps1") -Exe $Exe
    $vcode = $LASTEXITCODE
    if ($vcode -eq 0) { Write-Host "FLAKE display-shots\verify: 全体の取り直しで通った（1 回目は異常終了。上の出力）" }
}
if ($vcode -ne 0) { Write-Host "FAIL display-shots\verify（実機の見え方。tests\display-shots\verify.ps1 の出力と build\verify-shots の絵を見る）"; exit 1 }
# 端末（偽の PTY）の char・copy モードの実機の比較: 端末のキー処理を名前付きコマンドへ移す前の版（0.1.20）の絵とバイト列（基線 tests\display-shots\term-baseline）と一致
& $ps -NoProfile -File (Join-Path $root "tests\display-shots\term-compare.ps1") -Exe $Exe
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL term-compare（端末の char・copy モードが変更前の版と違う。tests\display-shots\term-compare.ps1）"; exit 1 }
# IME（TSF）の検証用の台座: 本物の Ime 層を隠れた窓につなぎ、偽の TIP で TSF の合成（開始・更新・確定・取り消し・候補窓の位置・直接の挿入）を起こす（tests\ime。実入力の注入なし）
& $ps -NoProfile -File (Join-Path $root "tests\ime\run.ps1")
if ($LASTEXITCODE -ne 0) { Write-Host "FAIL ime-harness（TSF の合成の確かめ。tests\ime\run.ps1 の出力を見る）"; exit 1 }
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-regress-" + $PID)
New-Item -ItemType Directory -Force -Path $work, (Join-Path $work "dir\sub") | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
$script:failed = 0
function Run-Case([string]$name, [string]$steps, [string[]]$expect) {
    $file = Join-Path $work "$name.txt"
    [System.IO.File]::WriteAllText($file, $steps.Replace("{W}", $work), $utf8)
    $out = (& (Join-Path $PSScriptRoot "drive-check.ps1") -Script $file -Exe $Exe 6>&1 | Out-String)
    $missing = @($expect | Where-Object { -not $out.Contains($_.Replace("{W}", $work)) })
    if ($missing.Count) { $script:failed++; Write-Host "FAIL $name"; $missing | ForEach-Object { Write-Host "  無い: $_" }; Write-Host $out }
    else { Write-Host "PASS $name" }
}
try {
    [System.IO.File]::WriteAllText((Join-Path $work "dir\a.txt"), "a`n", $utf8)
    [System.IO.File]::WriteAllText((Join-Path $work "t.c"), "int main()`n", $utf8)

    Run-Case "edit-files" @"
sleep 1500
key C-x
key C-f
key C-a
key C-k
type {W}\w.txt
key RET
type abc
key RET
type 日本語の行
key C-p
key C-e
type !
key C-x
key C-s
dump saved
key C-/
dump undo
key M-x
type split-win
key TAB
dump complete
type b
key TAB
key RET
key C-x
key o
key C-x
key C-b
dump buffers
key C-x
key 1
key C-u
key 4
type x
key C-SPC
key C-b
key C-b
key C-w
key C-y
key C-y
dump killyank
key C-x
key C-c
dump exitask
type yes
key RET
"@ @("Wrote {W}\w.txt", "| abc    <cursor 3>", "M-x split-window-", "*Buffer List*", "| abcxxxxxx    <cursor 9>", "exit anyway? (yes or no) ", "##### [exit]")

    Run-Case "search" @"
sleep 1500
type one two two two end
key M-<
key C-x
key (
key C-s
type two
key C-s
key C-s
key RET
key C-x
key )
key M-x
type eval-expression
key RET
type JSON.stringify(nem.call("kbd-macro-contents"))+" "+nem.point()
key RET
dump rec1
key M-<
key M-%
type two
key RET
type 2
key RET
type y
type n
type !
dump qr
key C-/
dump qrundo
"@ @('[{"name":"search-forward","args":{"string":"two","count":3}}] 15', "Replaced 2 occurrences", "| one two two two end")

    Run-Case "js-modes" @"
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\t.c
key RET
key C-e
key C-c
key C-b
dump cblock
"@ @("| int main(){", "0-3:type 4-8:function-name", "(C)")

    Run-Case "dired" @"
sleep 1500
key C-x
key d
key C-a
key C-k
type {W}\dir
key RET
dump dired
"@ @("(Dired)", "a.txt", "sub/")

    # ディスクに無いファイルのバッファの読み直しは誤りで、本文を残す（空にしない）
    Run-Case "revert-missing" @"
sleep 1500
key C-x
key C-f
key C-a
key C-k
type {W}\nofile.txt
key RET
type keepme
key M-x
type revert-buffer
key RET
dump r1
key M-x
type revert-buffer-with-coding-system
key RET
type cp932
key RET
dump r2
"@ @("| keepme    <cursor 6>")

    # ---- 内容を失わない（役 S）
    # setBufferText の後も打った分を取り消しで戻せる・自分を呼ぶ JS のコマンドで落ちない・JS からの終了も未保存を確かめる
    [System.IO.File]::WriteAllText((Join-Path $work "js.txt"), "original`n", $utf8)
    Run-Case "keep-content" @"
sleep 2500
key C-x
key C-f
key C-a
key C-k
type {W}\js.txt
key RET
type typed 
key M-:
type nem.setBufferText("js.txt", "GONE")
key RET
sleep 500
key C-/
dump undo-set
key M-:
type nem.defineCommand("rec",function(){nem.call("rec")})
key RET
sleep 300
key M-x
type rec
key RET
sleep 1000
key C-g
type Q
dump alive
key M-:
type nem.call("save-buffers-kill-terminal")
key RET
sleep 800
dump quit-asks
"@ @("| typed original", "Q", "Modified buffers exist (js.txt); exit anyway? (yes or no) ")

    # ---- 終了の確かめ（役 T）: 未保存があるとき、閉じるボタン・もう一度の閉じるボタン・C-g・no・空の答えのどれでも終わらない
    # 場面ごとの dump を分けて見る（どこかに在るだけの確かめにしない）。最後に打った字が出れば、終わっていない
    function Test-Sections([string]$name, [string]$steps, $checks) {
        $file = Join-Path $work "$name.steps"
        [System.IO.File]::WriteAllText($file, $steps.Replace("{W}", $work), $utf8)
        $out = (& (Join-Path $PSScriptRoot "drive-check.ps1") -Script $file -Exe $Exe 6>&1 | Out-String)
        $sections = @{}
        foreach ($part in ($out -split "##### ")) {
            $head = ($part -split "`r?`n")[0].Trim()
            if ($head) { $sections[$head] = $part }
        }
        $bad = @()
        foreach ($c in $checks) {
            $dump = "dump " + $c[0]
            if (-not $sections.ContainsKey($dump)) { $bad += "$($c[0]): 画面が無い（終わった）"; continue }
            if ($c[1] -eq "has" -and -not $sections[$dump].Contains($c[2])) { $bad += "$($c[0]) に無い: $($c[2])" }
            if ($c[1] -eq "not" -and $sections[$dump].Contains($c[2])) { $bad += "$($c[0]) に在る: $($c[2])" }
        }
        if ($bad.Count) { $script:failed++; Write-Host "FAIL $name"; $bad | ForEach-Object { Write-Host "  無い: $_" }; Write-Host $out }
        else { Write-Host "PASS $name" }
    }
    [System.IO.File]::WriteAllText((Join-Path $work "qc.txt"), "orig`n", $utf8)
    Test-Sections "quit-confirm" @"
sleep 1500
key C-x
key C-f
key C-a
key C-k
type {W}\qc.txt
key RET
type X
close
dump button
close
dump button-again
key C-g
dump cg
key C-g
key C-x
key C-c
type no
key RET
dump no
key C-x
key C-c
key RET
dump empty
type ALIVE
dump alive
"@ @(
        @("button", "has", "Modified buffers exist (qc.txt); exit anyway? (yes or no) "),
        @("button-again", "has", "qc.txt"),
        @("cg", "has", "qc.txt"),
        @("no", "not", "exit anyway?"),
        @("empty", "not", "exit anyway?"),
        @("alive", "has", "ALIVE"))
    if ([System.IO.File]::ReadAllText((Join-Path $work "qc.txt")) -ne "orig`n") { $script:failed++; Write-Host "FAIL quit-confirm-file-untouched" }

    # 置換の問いの最中の閉じるボタン: 置換を終えてから終了を尋ねる。答えの字が置換に入って本文が変わらない（B15）
    [System.IO.File]::WriteAllText((Join-Path $work "qr.txt"), "aaa`nbbb`n", $utf8)
    Test-Sections "quit-during-replace" @"
sleep 1500
key C-x
key C-f
key C-a
key C-k
type {W}\qr.txt
key RET
type X
key M-%
type a
key RET
type Z
key RET
dump replacing
close
dump ask
type yno
key C-a
key C-k
type no
key RET
dump after
type ALIVE
dump alive
"@ @(
        @("replacing", "has", "Z"),
        @("ask", "has", "Modified buffers exist (qr.txt); exit anyway? (yes or no) "),
        @("after", "has", "| Xaaa"),
        @("alive", "has", "ALIVE"))
    if ([System.IO.File]::ReadAllText((Join-Path $work "qr.txt")) -ne "aaa`nbbb`n") { $script:failed++; Write-Host "FAIL quit-during-replace-file-untouched" }

    # 2 つのフレームの片方の閉じるボタンを続けて押しても、終了の確かめにも終了にも進まない
    Test-Sections "close-twice-two-frames" @"
sleep 1500
key C-x
key C-f
key C-a
key C-k
type {W}\qc.txt
key RET
type Y
key C-x
key 5
key 2
sleep 300
dump before
close 2
close 2
sleep 500
dump after
type ALIVE
dump alive
"@ @(
        @("before", "has", "--- frame 2"),
        @("after", "not", "--- frame 2"),
        @("after", "not", "exit anyway?"),
        @("alive", "has", "ALIVE"))

    # Windows のシャットダウン・サインアウトの問いと、閉じるボタンの連打（画面の外の窓。scripts\quit-check.ps1）
    & (Get-Process -Id $PID).Path -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "quit-check.ps1") -Exe $Exe
    if ($LASTEXITCODE -ne 0) { $script:failed++; Write-Host "FAIL quit-check" }

    # 240 字の名前のファイルを開いて保存できる
    $long = ("n" * 240) + ".txt"
    [System.IO.File]::WriteAllText("\\?\" +(Join-Path $work $long), "keep`n", $utf8)
    Run-Case "long-path" @"
sleep 1500
key C-x
key C-f
key C-a
key C-k
type {W}\$long
key RET
type Z
key C-x
key C-s
dump long
"@ @("| Zkeep", "echo: Wrote {W}\$long")

    # isearch の C-w（features §9。Emacs の isearch-yank-word-or-char。2026-12-03 の決定は spec-sync）。以前は検索を終えてから kill-region が走り、マークから一致までの本文が消えた
    Run-Case "isearch-cw" @"
sleep 1500
key M-:
type nem.setBufferText("*scratch*","alpha beta"); nem.call("goto-char",{position:1}); nem.call("set-mark",{position:1})
key RET
key C-s
key C-w
dump cw-mid
key C-g
key C-g
key M-:
type nem.setBufferText("*scratch*","one two three"); nem.call("goto-char",{position:0}); nem.call("set-mark",{position:0})
key RET
key C-s
key C-w
key C-w
dump cw-seq2
key DEL
dump cw-seq-del1
key DEL
dump cw-seq-del2
key C-g
key C-g
key M-:
type nem.setBufferText("*scratch*","Hello hello HELLO"); nem.call("goto-char",{position:0}); nem.call("set-mark",{position:0})
key RET
key C-s
key C-w
key C-s
key C-s
dump cw-fold
key C-g
key C-g
key M-:
type nem.setBufferText("*scratch*","a.b x a.b"); nem.call("goto-char",{position:0}); nem.call("set-mark",{position:0})
key RET
key C-M-s
key C-w
key C-w
key C-s
dump cw-regex
key C-g
key C-g
key M-:
type nem.setBufferText("*scratch*","red green red"); nem.call("goto-char",{position:10}); nem.call("set-mark",{position:10})
key RET
key C-r
key C-w
dump cw-back1
key C-r
dump cw-back2
key C-g
key C-g
key M-:
type nem.setBufferText("*scratch*","日本語 テスト z"); nem.call("goto-char",{position:0}); nem.call("set-mark",{position:0})
key RET
key C-s
key C-w
key C-w
dump cw-ja
key C-g
key C-g
key M-:
type nem.setBufferText("*scratch*","ab\ncd"); nem.call("goto-char",{position:2}); nem.call("set-mark",{position:2})
key RET
key C-s
key C-w
dump cw-eol
key C-g
key C-g
key M-:
type nem.setBufferText("*scratch*","endword"); nem.call("goto-char",{position:7}); nem.call("set-mark",{position:7})
key RET
key C-s
key C-w
dump cw-eob
key C-g
key C-g
key M-:
type nem.setBufferText("*scratch*","keep this text"); nem.call("goto-char",{position:0}); nem.call("set-mark",{position:14})
key RET
key C-s
key C-w
key C-w
key RET
dump cw-keep
key C-g
key C-g
key M-:
type nem.setBufferText("*scratch*","foo bar foo"); nem.call("goto-char",{position:0}); nem.call("set-mark",{position:0})
key RET
key C-s
type b
key C-w
dump cw-typed
key C-g
key C-g
"@ @(
        "| alpha beta    <cursor 5>    <region 1-5>    <isearch 1-5>", "echo: I-search: lpha",
        "| one two three    <cursor 7>    <region 0-7>    <isearch 0-7>", "echo: I-search: one two",
        "| one two three    <cursor 3>    <region 0-3>    <isearch 0-3>", "echo: I-search: one",
        "| Hello hello HELLO    <cursor 17>    <region 0-17>    <isearch 12-17>", "echo: I-search: hello",
        "echo: Regexp I-search: a\.b",
        "| red green red    <cursor 10>    <isearch 10-13>", "echo: I-search backward: red",
        "echo: I-search: 日本語 テスト",
        "echo: I-search: ^Jcd",
        "echo: I-search:  End of buffer",
        "| keep this text    <cursor 9>",
        "echo: I-search: bar"
    )

    # 検索中の describe-bindings・describe-key（ad1-commands §5.1・§5.2・features §9。独立レビューの指摘）: 状態のキーマップ（isearch）の節と SPC .. ~ の行が出る。
    # 検索中は M-x・M-: が検索を終えるので、isearch のキーマップに C-t（describe-bindings）・C-y（describe-key）を足して検索中に呼ぶ。
    # describe-key の次の 1 打（a）は状態のキーマップで引き isearch-printing-char（読み取りは状態より新しい）。検索語は変わらない
    # describe-bindings の一覧は行数が増える（isearch の割り当て）ので、利用者の割り当て C-t が窓に見える行数に頼らず、*Help* の全体から探す（search-lines）
    Run-Case "isearch-describe-bindings" @"
    Run-Case "isearch-describe-bindings" @"
sleep 1500
key M-:
type nem.bindKey("C-t","describe-bindings",{keymap:"isearch"}); nem.bindKey("C-y","describe-key",{keymap:"isearch"})
key RET
key C-s
type two
key C-y
key a
dump key-a
key C-t
key RET
key M-:
type (function(){var t=nem.call("search-lines",{regexp:"isearch-repeat-forward|SPC [.][.] ~|isearch-printing-char|C-t +describe-bindings",buffer:"*Help*"}); return (t.indexOf("isearch-repeat-forward")>=0 && t.indexOf("SPC .. ~")>=0 && /C-t +describe-bindings/.test(t) ? "BINDINGS-STATE-OK" : "BINDINGS-STATE-MISSING ") + t.length})()
key RET
dump bindings
"@ @("two a runs the command isearch-printing-char", "echo: BINDINGS-STATE-OK")

    # isearch の C-w の条件（Emacs の isearch--yank-char-or-syntax。issue #61）: char-after かその次の文字が語なら forward-word、そうでなければ 1 文字。直前の文字は見ない。
    # 空白 1 字を取り込んだ後の一致は、ゆるい空白（search-whitespace-regexp の [ \t]+。isearch-lax-whitespace の既定は有効）で空白の連なり全部（foo  bar は 3-5）になる
    Run-Case "isearch-cw-emacs" @"
sleep 1500
key M-:
type nem.setBufferText("*scratch*","foo, bar"); nem.call("goto-char",{position:3}); nem.call("set-mark",{position:3})
key RET
key C-s
key C-w
dump cw61-comma
key C-g
key C-g
key M-:
type nem.setBufferText("*scratch*","(foo"); nem.call("goto-char",{position:0}); nem.call("set-mark",{position:0})
key RET
key C-s
key C-w
dump cw61-paren
key C-g
key C-g
key M-:
type nem.setBufferText("*scratch*","foo  bar"); nem.call("goto-char",{position:3}); nem.call("set-mark",{position:3})
key RET
key C-s
key C-w
dump cw61-spaces
key C-g
key C-g
"@ @(
        "| foo, bar    <cursor 4>    <region 3-4>    <isearch 3-4>", "echo: I-search: ,",
        "| (foo    <cursor 4>    <region 0-4>    <isearch 0-4>", "echo: I-search: (foo",
        "| foo  bar    <cursor 5>    <region 3-5>    <isearch 3-5>", "echo: I-search:  "
    )

    # C-SPC を続けて打つとマークを積まず領域の有効・無効を切り替える（Emacs の set-mark-command。concepts §4.2。独立レビュー F1）
    Run-Case "set-mark-repeat" @"
sleep 1500
key M-:
type nem.setBufferText("*scratch*","foo bar"); nem.call("goto-char",{position:3})
key RET
key C-SPC
dump sm1
key C-SPC
dump sm2
key C-SPC
dump sm3
"@ @(
        "echo: Mark set",
        "echo: Mark deactivated",
        "echo: Mark activated"
    )
    # エコーの接頭辞（Emacs の isearch-message-prefix。isearch.el 3538。独立レビュー N6）: Failing・Wrapped（失敗の後の C-s で端から探し直した）・
    # Overwrapped（回り込んだ後に始めた位置を越えた）・Regexp・case-sensitive（失敗していて大小を区別）。共通仕様の台本はエコーを読めないのでここで見る
    Run-Case "isearch-echo-prefix" @"
sleep 1500
key M-:
type nem.setBufferText("*scratch*","foo bar foo\nbaz foo bar\n"); nem.call("goto-char",{position:12}); nem.call("set-mark",{position:12})
key RET
key C-s
type foo
dump ep-found
key C-s
dump ep-failing
key C-s
dump ep-wrapped1
key C-s
dump ep-wrapped2
key C-s
dump ep-over
key C-g
key C-g
key M-:
type nem.call("goto-char",{position:0})
key RET
key C-M-s
type zzz
dump ep-regexp
key C-g
key C-g
key C-s
type F
dump ep-case
key C-g
key C-g
key C-r
type zzz
dump ep-back
key C-g
key C-g
"@ @(
        "echo: I-search: foo",
        "echo: Failing I-search: foo",
        "echo: Wrapped I-search: foo",
        "echo: Overwrapped I-search: foo",
        "echo: Failing regexp I-search: zzz",
        "echo: Failing case-sensitive I-search: F",
        "echo: Failing I-search backward: zzz"
    )

    # 検索中の文字キーは、下位のキーマップ（*Help* の n・q・SPC）に取られず検索語に入る（キー状態のキーマップが引き順の 0 番。ad1-commands §5.1）。割り当ての無いキーで検索を終えて普通に処理、前置引数は検索を終えない
    Run-Case "isearch-state-keys" @"
sleep 1500
key <f1>
key b
key C-s
type nq
key SPC
dump state-help-chars
key C-g
key C-g
key M-:
type nem.setBufferText("*scratch*","one two two two end"); nem.call("goto-char",{position:0})
key RET
key C-s
type two
key C-u
key 2
key C-s
dump state-prefix
key C-e
dump state-exit
"@ @(
        "echo: Failing I-search: nq ", "| 全体:", "| one two two two end    <cursor 15>    <isearch 12-15>", "echo: I-search: two", "| one two two two end    <cursor 19>"
    )

    # isearch の続けての検索は、重なる一致を 1 つの一致として次へ進む（issue #82。Emacs の isearch-repeat。<isearch a-b> が一致の範囲）。
    # 前向き・後ろ向き・向きの替え・正規表現・次が無い（失敗）・空の一致を、本文を変えて 1 つずつ
    $ovSet = { param($text, $pos) "key M-:`ntype nem.setBufferText(`"*scratch*`",`"$text`"); nem.call(`"goto-char`",{position:$pos})`nkey RET" }
    Run-Case "isearch-overlap" @"
sleep 1500
$(& $ovSet 'aaaa' 0)
key C-s
type aa
key C-s
dump ov-fwd
key C-g
key C-g
$(& $ovSet 'bbbb' 4)
key C-r
type bb
key C-r
dump ov-back
key C-g
key C-g
$(& $ovSet 'ccc' 0)
key C-s
type cc
key C-s
dump ov-odd-fwd
key C-g
key C-g
$(& $ovSet 'ddd' 3)
key C-r
type dd
key C-r
dump ov-odd-back
key C-g
key C-g
$(& $ovSet 'eeee' 0)
key C-s
type ee
key C-r
key C-s
dump ov-turn
key C-g
key C-g
$(& $ovSet 'ffff' 0)
key C-M-s
type ff
key C-s
dump ov-re-fwd
key C-g
key C-g
$(& $ovSet 'gggg' 4)
key C-M-r
type gg
key C-r
dump ov-re-back
key C-g
key C-g
$(& $ovSet 'yy' 0)
key C-M-s
type x*
key C-s
key C-s
dump ov-empty
"@ @(
        "| aaaa    <cursor 4>    <isearch 2-4>", "| bbbb    <cursor 0>    <isearch 0-2>", "| ccc    <cursor 2>    <isearch 0-2>", "| ddd    <cursor 1>    <isearch 1-3>",
        "| eeee    <cursor 2>    <isearch 0-2>", "| ffff    <cursor 4>    <isearch 2-4>", "| gggg    <cursor 0>    <isearch 0-2>", "| yy    <cursor 2>"
    )

    # kmacro の繰り返しのキーは、呼んだキー列の最後のキー（issue #78。C-x e なら e・C-c m なら m。F4 は状態を作らず、全体の割り当てが同じ働きをする）
    Run-Case "kmacro-repeat-key" @"
sleep 1500
key C-x
key (
type a
key C-x
key )
key C-x
key e
key e
key e
dump km-e
key e
key a
key e
dump km-end
key M-:
type nem.setBufferText("*scratch*","")
key RET
key M-:
type nem.bindKey("C-c m","call-last-kbd-macro")
key RET
key C-c
key m
key m
key m
key m
key e
dump km-m
key M-:
type nem.setBufferText("*scratch*","")
key RET
key <f3>
type a
key <f4>
key <f4>
key <f4>
key e
dump km-f4
"@ @(
        "| aaaa    <cursor 4>", "| aaaaaae    <cursor 7>", "| aaaae    <cursor 5>", "| aaae    <cursor 4>"
    )
    # kmacro の繰り返しのキーは、引数なしか正の数のときだけ（issue #104。kmacro.el の kmacro-call-macro の `(or (null arg) (> arg 0))`）。
    # C-u 0 C-x e（0 は誤りまで）と C-u - 1 C-x e（負）の後の e は普通の文字・C-u 2 C-x e の後の e は 1 回ずつ流す
    Run-Case "kmacro-repeat-count" @"
sleep 1500
key M-:
type nem.setBufferText("*scratch*","123"); nem.call("goto-char",{position:0})
key RET
key C-x
key (
key C-d
key C-x
key )
key C-u
type 0
key C-x
key e
key e
dump kc-zero
key M-:
type nem.setBufferText("*scratch*","1234"); nem.call("goto-char",{position:0})
key RET
key C-u
key -
type 1
key C-x
key e
key e
dump kc-neg
key M-:
type nem.setBufferText("*scratch*","12345"); nem.call("goto-char",{position:0})
key RET
key C-u
type 2
key C-x
key e
dump kc-two
key e
dump kc-two-e
key x
dump kc-two-x
"@ @(
        "| e    <cursor 1>", "| e    <cursor 1>", "| 345    <cursor 0>", "| 45    <cursor 0>", "| x45    <cursor 1>"
    )

    # 後ろ向きの正規表現の探す頭は文字（書記素）の境目だけ（issue #102）: ポイントの直前のサロゲートペア・結合文字つきの字・国旗を . で探すと、その字の頭に着く
    $sgSet = { param($text, $pos, $re) "key M-:`ntype nem.setBufferText(`"*scratch*`",`"$text`"); nem.call(`"goto-char`",{position:$pos}); nem.call(`"re-search-backward`",{regexp:`"$re`"})`nkey RET" }
    Run-Case "regex-backward-surrogate" @"
sleep 1500
$(& $sgSet 'x\ud83d\ude00' 2 '.')
dump sg-1
$(& $sgSet '\ud83d\ude00' 1 '\ud83d\ude00')
dump sg-2
$(& $sgSet 'xe\u0301' 2 '.')
dump sg-3
$(& $sgSet 'a\ud83c\uddef\ud83c\uddf5' 2 '.')
dump sg-4
"@ @(
        "| x😀    <cursor 1>", "| 😀    <cursor 0>", ("| xe" + [string][char]0x301 + "    <cursor 1>"), "| a🇯🇵    <cursor 1>"
    )
    # 端末のマウス（AD-1 段 5）: char モードの端末の窓のマウスの事象は、terminal-char に割り当ての無いものが terminal-mouse を呼ぶ。
    # アプリが求めていれば端末へ送り（SGR: 押す ESC[<0;5;1M・ドラッグ <32;9;1M・離す <0;9;1m・ホイール <64;…M）、求めていなければ
    # ドラッグは copy モードに入って領域にする（terminal.md §8.3・§8.4）
    $esc = [string][char]27
    Run-Case "terminal-mouse-event" @"
fake 0 ok x
key M-x
type terminal
key RET
sleep 600
ptyout hello world from term\r\n
sleep 400
ptyout $esc[?1000h$esc[?1002h$esc[?1006h
sleep 300
mouse down 0 4
mouse drag 0 8
mouse up 0 8
mouse wheelup 0 0
sleep 300
dump app-wants
ptyout $esc[?1000l$esc[?1002l
sleep 300
mouse down 0 2
mouse drag 0 9
mouse up 0 9
sleep 300
dump copy-region
"@ @(
        "##### pty-write 1B 5B 3C 30 3B 35 3B 31 4D", "##### pty-write 1B 5B 3C 33 32 3B 39 3B 31 4D",
        "##### pty-write 1B 5B 3C 30 3B 39 3B 31 6D", "##### pty-write 1B 5B 3C 36 34 3B 31 3B 31 4D",
        "<region 2-9>", "(Term:copy)"
    )

    # マウスの本文でない所のドラッグ・離し（AD-1 段 5・6 の独立レビュー）: モードラインを押したまま動かして離しても、事象にならない
    # （誤り「mouse-set-region: 引数 start が要ります」もビープも出ない）。本文のドラッグは今までどおり領域にする
    Run-Case "mouse-modeline-drag" @"
sleep 800
type hello world
mouse down -2 0
mouse drag 0 5
mouse drag 0 6
mouse up 0 6
mouse down 0 2
mouse drag 0 8
mouse up 0 8
dump modeline-drag
"@ @(
        "| hello world    <cursor 8>    <region 2-8>", "beeps: 0"
    )

    # ホイールは溜まった分を束ねても、刻みの合計は変わらない（10 刻みで 30 行。ad1-commands §8.1・S-84）
    $wheelSteps = "sleep 800" + [char]10 + ((1..60 | ForEach-Object { "type line$_" + [char]10 + "key RET" + [char]10 }) -join "") + "key M-<" + [char]10 + "sleep 300" + [char]10 +
        ((1..10 | ForEach-Object { "mouse wheeldown 0 0" + [char]10 }) -join "") + "sleep 300" + [char]10 + "dump wheel-10"
    Run-Case "mouse-wheel-coalesce" $wheelSteps @("L31 ", "beeps: 0")

    # 端末の char モードの where-is（commands §11.5。ad1-commands §5.2）: 効くキーは「先頭のキーを terminal-char が取る（割り当て・null の印）列」だけ。
    # コアにエディタキーの表は無く、terminal-char の登録簿から導く。C-y・S-<insert> は terminal-paste、nem.bindKey で足した C-t も出る。
    # 打つキーの文字列も同じ表で決まるので、cursor の物でなく where-is の結果（echo）で見る
    Run-Case "terminal-char-where-is" @"
fake 0 ok x
key M-x
type terminal
key RET
sleep 600
key M-x
type where-is
key RET
type terminal-paste
key RET
sleep 300
dump wi-paste
key M-x
type where-is
key RET
type terminal-interrupt
key RET
sleep 300
dump wi-interrupt
key M-x
type where-is
key RET
type forward-char
key RET
sleep 300
dump wi-hidden
key M-x
type eval-expression
key RET
type nem.bindKey("C-t","undo",{keymap:"terminal-char"})
key RET
key M-x
type where-is
key RET
type undo
key RET
sleep 300
dump wi-bound
"@ @(
        "echo: terminal-paste is on C-y", "echo: terminal-interrupt is on C-c C-c", "echo: forward-char is not on any key", "echo: undo is on C-t"
    )
    # 1 打を値として読む入力待ち（read-char・read-key-sequence。AD-1 段 3）: describe-key（キー列を引く）・レジスタ名の 1 打（SPC は空白のレジスタ）。
    # 中断の C-g は Editor が鍵の層の判定 1 か所で扱う（describe-key の途中の C-x のあとの C-g も、レジスタ名を読む途中の C-g も Quit）
    Run-Case "read-key-value" @"
sleep 1500
key <f1>
key k
key C-x
key C-f
dump dk-seq
key <f1>
key k
key C-x
key C-g
dump dk-quit
key M-:
type nem.setBufferText("*scratch*","hello world"); nem.call("goto-char",{position:0}); nem.call("set-mark",{position:5})
key RET
key C-x
key r
key s
key SPC
dump reg-space
key C-x
key r
key s
key C-g
dump reg-quit
key C-x
key r
key s
key a
key C-x
key r
key i
key a
key C-x
key r
key i
key SPC
dump reg-insert
"@ @(
        "echo: C-x C-f runs the command find-file", "echo: Quit", "echo: Copied to register ", "| hellohellohello world    <cursor 0>"
    )

    # ---- 保存のバイト一致（利用者のファイルを壊さない）
    $enc932 = $null
    try { [System.Text.Encoding]::RegisterProvider([System.Text.CodePagesEncodingProvider]::Instance) } catch { }
    $enc932 = [System.Text.Encoding]::GetEncoding(932)
    $cases = [ordered]@{
        "crlf-bom.txt" = [byte[]](@(0xEF, 0xBB, 0xBF) + $utf8.GetBytes("あい`r`nうえ`r`n"))
        "cp932.txt"    = $enc932.GetBytes("日本語`r`n二行目`r`n")
        "lf.txt"       = $utf8.GetBytes("a`nb`n")
        "noeol.txt"    = $utf8.GetBytes("a`nb")
        "bin.dat"      = [byte[]](0xFF, 0xFE, 0x00, 0x81, 0x00, 0xFF, 0xFF, 0x80)
        "empty.txt"    = [byte[]]@()
    }
    $steps = @("sleep 1500")
    foreach ($n in $cases.Keys) {
        [System.IO.File]::WriteAllBytes((Join-Path $work $n), [byte[]]$cases[$n])
        $steps += "key C-x", "key C-f", "key C-a", "key C-k", "type {W}\$n", "key RET", "dump open $n"
        $steps += "type x", "key DEL", "key C-x", "key C-s", "key C-x", "key k", "key RET"
    }
    Run-Case "save-open" ($steps -join "`n") @("文字コードが読めません")
    foreach ($n in $cases.Keys) {
        $after = [System.IO.File]::ReadAllBytes((Join-Path $work $n))
        if ([Convert]::ToBase64String($after) -ne [Convert]::ToBase64String([byte[]]$cases[$n])) { $script:failed++; Write-Host "FAIL save-bytes $n" }
        else { Write-Host "PASS save-bytes $n" }
    }
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
Write-Host "--- 失敗 $script:failed"
exit ([int]($script:failed -gt 0))
