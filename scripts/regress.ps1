# 中核の回帰（窓なしの自動の打鍵と、保存のバイト一致）。隔離した環境で scripts\drive-check.ps1 を使う。
#   powershell -File scripts\regress.ps1 [-Exe build\nem.exe]
# 外のコマンドを走らせる操作（shell・compile・grep・M-!）は入れない。
#
# 「exit 0」の意味（#115〜#120）:
#   ⑴ 使う exe（既定 build\nem.exe。-Exe で指した物も）が、今の作業ツリーのコアのソースから作られた物だと最初に 1 度だけ確かめる（scripts\lib\exe-fresh.ps1。版・更新時刻・commit。抜け道なし）。
#      全段が、その 1 つの exe を使う（exe を取る入口には必ず -Exe $Exe を渡す。tests\regress-exe\run.ps1 が、呼ぶ行を機械で確かめる）
#   ⑵ 各段の出力を out\regress-logs\<段>.log に全文保存し、失敗した段の末尾 40 行・取り直し（RETRY）・段ごとの所要を最後にまとめて出す
#   ⑶ iface-diff は全 21 種類・実機つき・写しの再利用なし（-Fresh）で 1 回走らせる。種類ごとの件数が下限未満なら失敗
#   ⑷ tests・scripts の試験・検査の入口は、regress が呼ぶか、下の「regress に含めない物」の表に理由つきで載るか、のどちらか（tests\regress-orphans\run.ps1 が機械で確かめる。孤児が増えたら失敗）
#   ⑸ Run-Case は drive の失敗（終了コード・[drive] FAIL・step-error）も失敗にし、期待が空・同名の二重定義は定義の誤り（scripts\lib\drive-judge.ps1）
#
# regress に含めない物（理由つき。書式は「# EXCLUDE: <リポジトリの根からの道> | <理由>」。tests\regress-orphans\run.ps1 が読む）:
# EXCLUDE: scripts/survival-todo.ps1 | docs\survival-todo.md を起動版の記録から作り直す道具（起動版を置くたびに走らせる生成物の道具。合否を出さない）
# EXCLUDE: tests/*/capture.ps1 | 窓の絵を撮って人・AI が見る手動の撮影の道具（合否を出さない）。画面の自動の確かめは tests\display-shots\verify.ps1・各台本が持つ
# EXCLUDE: tests/*/show.ps1 | 撮った絵・出力を見るための手動の表示の道具（合否を出さない）
# EXCLUDE: tests/packages/samples.ps1 | パッケージの見本を作る手動の道具（合否を出さない。packages の自動の確かめは scripts\packages-test.ps1）
# EXCLUDE: tests/display-shots/flake-check.ps1 | 負荷の下で撮影の揺れを調べる調査の道具（意図して負荷を掛ける。合否の回帰ではない）。揺れの取り直しは verify.ps1 が持つ
# EXCLUDE: tests/doctor/live/40-doctor-live.json | クラウドの LLM を使う実機の台本（方針で regress から使わない。偽の提供元の確かめは scripts\doctor-test.ps1）
# EXCLUDE: scripts/make-package.ps1 | 配布パッケージ dist\nem-win-x64 と zip を作る道具（本体のビルドを丸ごとやり直す。配る版を決めた時だけ走らせる。docs\package.md）
# EXCLUDE: scripts/package-privacy-scan.ps1 | 配布物の個人・PC 情報の混入検査。make-package.ps1 が走らせる部品（単独では -Dir が要る手動の道具）
# EXCLUDE: scripts/package-test.ps1 | 配布 zip を展開して install・起動・uninstall を通す試験。zip（make-package が作る）が前提で、配る版を決めた時だけ（make-package -Test から）走る
param([string]$Exe = "")
$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $Exe) { $Exe = Join-Path $root "build\nem.exe" }
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh" } else { "powershell" }
. (Join-Path $PSScriptRoot "lib\exe-fresh.ps1")
. (Join-Path $PSScriptRoot "lib\drive-judge.ps1")
# ---- 段の実行（#116）: 出力を out\regress-logs\<段>.log に全文保存し、失敗の末尾・取り直し・所要を最後にまとめて出す
$logDir = Join-Path $root "out\regress-logs"
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
Get-ChildItem -LiteralPath $logDir -Filter "*.log" -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
$script:Stages = New-Object System.Collections.Generic.List[object]   # @{ Name; Code; Seconds; Log; Failed }
$script:Retries = New-Object System.Collections.Generic.List[string]  # 「RETRY: <段> <理由>」。最後の一覧に必ず出す（取り直しで緑になった物を隠さない）
$script:StageNames = @{}
$regressStart = Get-Date
# 子の出力を UTF-8 で受ける（既定の cp932 のままだと、UTF-8 で書く子〔iface-diff・verify など〕の日本語がパイプ越しに文字化けして、ログも末尾の表示も読めない）。
# 同じコンソールを子が引き継ぐので、子の pwsh・powershell の既定の出力もこの文字コードになる。python は PYTHONUTF8。終わりに戻す
$script:OrigConsoleEnc = [Console]::OutputEncoding
[Console]::OutputEncoding = New-Object System.Text.UTF8Encoding($false)
$OutputEncoding = [Console]::OutputEncoding
$env:PYTHONUTF8 = "1"
function New-StageLog([string]$Name) {
    $base = ($Name -replace '[^\w\.\-]+', '-').Trim('-')
    if (-not $base) { $base = "stage" }
    $n = $base; $i = 2
    while ($script:StageNames.ContainsKey($n)) { $n = "$base-$i"; $i++ }
    $script:StageNames[$n] = $true
    [pscustomobject]@{ Name = $n; Log = (Join-Path $logDir "$n.log") }
}
function Add-StageRetryLines($Stage) {
    # 段の中の取り直し・揺れの行（RETRY / FLAKE で始まる行）も、最後の一覧に載せる
    foreach ($l in @(Get-Content -LiteralPath $Stage.Log -Encoding UTF8 -ErrorAction SilentlyContinue | Where-Object { $_ -match '^(RETRY|FLAKE)\b' })) { $script:Retries.Add("RETRY: $($Stage.Name) $l") }
}
function Write-RegressSummary([int]$Code) {
    Write-Host ""
    Write-Host "==== regress の結果（out\regress-logs\<段>.log に各段の出力の全文）"
    foreach ($s in $script:Stages) { Write-Host ("  {0,-4} {1,5:N0}s  {2}" -f $(if ($s.Failed) { "FAIL" } else { "ok" }), $s.Seconds, $s.Name) }
    Write-Host ("  所要の合計 {0:N0} 秒（段 {1} 本）" -f ((Get-Date) - $regressStart).TotalSeconds, $script:Stages.Count)
    if ($script:Retries.Count) { Write-Host "---- 取り直し・揺れ（緑になっても隠さない）"; $script:Retries | ForEach-Object { Write-Host $_ } }
    else { Write-Host "取り直し・揺れ: なし" }
    foreach ($s in @($script:Stages | Where-Object { $_.Failed })) {
        Write-Host "---- 失敗した段 $($s.Name) の末尾 40 行（$($s.Log)）"
        if (Test-Path -LiteralPath $s.Log) { Get-Content -LiteralPath $s.Log -Tail 40 -Encoding UTF8 | ForEach-Object { Write-Host $_ } }
    }
    Write-Host $(if ($Code -eq 0) { "==== regress: exit 0（全段が通った。上の exe に対して）" } else { "==== regress: exit $Code（失敗がある）" })
}
function Exit-Regress([int]$Code) { Write-RegressSummary $Code; try { [Console]::OutputEncoding = $script:OrigConsoleEnc } catch {}; exit $Code }
# 段を 1 つ走らせる。$Cmd の出力（標準出力・標準エラー・Write-Host）を全文ログへ保存しつつ表示し、終了コード（$LASTEXITCODE）が 0 でなければ失敗。
# -Soft: 失敗しても止まらず次へ進む（呼ぶ側が結果の Failed を見る）。付けなければ、失敗の時点で最後のまとめを出して exit 1
function Invoke-Stage {
    param([string]$Name, [string]$FailMsg, [scriptblock]$Cmd, [switch]$Soft, [switch]$PassThru)
    $s = New-StageLog $Name
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $writer = New-Object System.IO.StreamWriter($s.Log, $false, (New-Object System.Text.UTF8Encoding($false)))
    $global:LASTEXITCODE = 0
    $prev = $ErrorActionPreference; $ErrorActionPreference = "Continue"
    try { & $Cmd *>&1 | ForEach-Object { $line = [string]$_; Write-Host $line; $writer.WriteLine($line) } }
    catch { $line = "例外: $($_.Exception.Message)"; Write-Host $line; $writer.WriteLine($line); $global:LASTEXITCODE = 1 }
    finally { $ErrorActionPreference = $prev; $writer.Dispose() }
    $code = [int]$global:LASTEXITCODE
    $rec = [pscustomobject]@{ Name = $s.Name; Code = $code; Seconds = $sw.Elapsed.TotalSeconds; Log = $s.Log; Failed = ($code -ne 0) }
    $script:Stages.Add($rec)
    Add-StageRetryLines $rec
    if ($code -ne 0) {
        Write-Host $FailMsg
        if (-not $Soft) { Exit-Regress 1 }
    }
    if ($PassThru) { $rec }   # 既定は何も返さない（段の結果の行が画面とログに混ざらない）
}
# ---- 最初に 1 度だけ: 使う exe が今の作業ツリーのコアのソースから作られた物であること（#115。全段が使う exe。抜け道なし）
$exeAbs = $Exe
if (Test-Path -LiteralPath $Exe) { $exeAbs = (Resolve-Path -LiteralPath $Exe).Path }
$Exe = $exeAbs
$exeBad = $false
foreach ($e in @($Exe) + @("nem-mcp.exe", "nem-agent.exe" | ForEach-Object { Join-Path (Split-Path $Exe -Parent) $_ } | Where-Object { Test-Path -LiteralPath $_ })) {
    $fr = Test-NemExeFresh -Exe $e -Root $root -NoVersion:($e -ne $Exe)
    if ($fr.Ok) { Write-Host "exe 確認 ok: $($fr.Info)" }
    else { $exeBad = $true; Write-Host "FAIL stale-exe: $e"; $fr.Errors | ForEach-Object { Write-Host "  $_" } }
}
if ($exeBad) { Write-Host "FAIL stale-exe（使う exe が今の作業ツリーのコアのソースと対応しない。scripts\lock.ps1 経由で build.ps1 -NoInstall でビルドし直す。-Exe で別の exe を指しても同じ検査を通る）"; $global:LASTEXITCODE = 1; Write-RegressSummary 1; exit 1 }
# ---- 使う exe が実際に読む built-in の JS（<exe の置き場>\nem-resources\scripts）が、nem.mac の pin と nem.win の resources\scripts の blob と 1 バイトも違わないこと（#121。exe-fresh は exe 本体だけで、
# build 後に built-in の JS を触る・pin を上げて exe を作り直さない、を見逃した）。build\ でも out\nem\ でも、-Exe が指す exe の隣を見る。無い・多い・違うなら失敗
Invoke-Stage "exe-builtin-bytes" "FAIL exe-builtin-bytes（使う exe の隣の nem-resources\scripts の built-in JS が pin と違う。build.ps1 -NoInstall か install で置き直す。tests\builtin-bytes\check.ps1 -Placed の出力を見る）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\builtin-bytes\check.ps1") -Placed (Join-Path (Split-Path $Exe -Parent) "nem-resources\scripts") }
# ---- 検査の検査（速い。regress 自身の穴を塞ぐ部品の試験を、重い段の前に置く: 部品が壊れたら、長い走りの前に赤になる）
# 使う exe を渡す入口に -Exe $Exe を必ず渡していること、exe の新しさの検査の変異試験（#115）
Invoke-Stage "tests-regress-exe-run" "FAIL regress-exe（exe と作業ツリーの対応の検査が古い exe を見逃す・regress の呼びに -Exe が無い。tests\regress-exe\run.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\regress-exe\run.ps1") -Exe $Exe }
# 試験・検査の入口が孤児にならないこと（regress が呼ぶか、先頭の「regress に含めない物」の表に理由つきで載るか）
Invoke-Stage "tests-regress-orphans-run" "FAIL regress-orphans（regress から呼ばれず、外す理由も無い入口がある。tests\regress-orphans\run.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\regress-orphans\run.ps1") }
# Run-Case の判定（drive の失敗・step-error・期待が空・二重定義。scripts\lib\drive-judge.ps1）と、nem --drive が知らない行を黙って無視しないこと（#120）
Invoke-Stage "tests-run-case-run" "FAIL run-case（Run-Case の判定・drive の step-error。tests\run-case\run.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\run-case\run.ps1") -Exe $Exe }
# 段を 1 つも持たない台本（steps が無い・空）を実行器が合格にしないこと（#120。src\app\Conformance.cpp）
Invoke-Stage "tests-conformance-empty-run" "FAIL conformance-empty（段の無い台本が合格になる。tests\conformance-empty\run.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\conformance-empty\run.ps1") -Exe $Exe }
# iface-diff の実機の写しの有効判定（抽出器・共通の部品を直したら古い写しを読まない・-Fresh は読まない。#118）
Invoke-Stage "tests-iface-stamp-run" "FAIL iface-stamp（実機の写しの有効判定が抽出器の変更を見逃す。tests\iface-stamp\run.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\iface-stamp\run.ps1") -Exe $Exe }
# 個人・PC の情報（ユーザー名・C:\Users\<名前>\・個人のメール）が追跡中のファイルに入っていないこと（公開リポジトリ。scripts\privacy-check.ps1）と、その検査自体の試験
Invoke-Stage "privacy-check" "FAIL privacy-check（個人・PC の情報の疑い。該当の行を <user>・<TEMP>・<repo> に直す。scripts\privacy-check.ps1 の出力を見る）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "privacy-check.ps1") }
Invoke-Stage "tests-privacy-check-run" "FAIL privacy-check の試験（tests\privacy-check\run.ps1）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\privacy-check\run.ps1") }
# ファイルの文字コードの約束（.ps1 は UTF-8 BOM 付き・.bat は ASCII+CRLF・ほかは UTF-8。scripts\encoding-check.ps1。速い）と、その検査自体の試験
Invoke-Stage "encoding-check" "FAIL encoding-check（文字コードの約束を破るファイルがある。scripts\encoding-check.ps1 の出力を見る。BOM を足す／外すだけで直る）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "encoding-check.ps1") }
Invoke-Stage "tests-encoding-check-run" "FAIL encoding-check の試験（tests\encoding-check\run.ps1）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\encoding-check\run.ps1") }
# 共通仕様の写し docs\spec が nem.mac の pin と一致していること（差があれば失敗。scripts\sync-spec.ps1）と、その検査自体の試験
Invoke-Stage "sync-spec" "FAIL sync-spec（docs\spec が nem.mac の pin と違う。scripts\sync-spec.ps1 で同期する）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "sync-spec.ps1") -Check }
Invoke-Stage "tests-sync-spec-run" "FAIL sync-spec の試験（tests\sync-spec\run.ps1）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\sync-spec\run.ps1") }
# built-in の JS の出どころが nem.mac の pin（作業ツリーでなく）であること。古い作業ツリーの JS を新しい exe に載せない（tests\build-dep\run.ps1。数秒）と、
# 置いた物が pin の blob と同じバイトであること（tests\builtin-bytes\check.ps1）
Invoke-Stage "tests-build-dep-run" "FAIL build-dep（built-in の JS の出どころ。tests\build-dep\run.ps1 の出力を見る）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\build-dep\run.ps1") }
Invoke-Stage "tests-builtin-bytes-check" "FAIL builtin-bytes（built-in の JS が pin の blob と違う。tests\builtin-bytes\check.ps1 の出力を見る）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\builtin-bytes\check.ps1") }
# インストーラ（files-state.md 5.1）: 稼働中の nem は止めずに致命・自己検査が失敗なら配置しない・消してから置く（隔離・ビルドしない。tests\install\run.ps1）
Invoke-Stage "tests-install-run" "FAIL インストーラの試験（tests\install\run.ps1）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\install\run.ps1") }
# 根の install.bat の道（ビルド環境が無い PC は dist\nem-win-x64 の事前ビルド済みを入れる。道の自動選択・.git の無い木で install.bat だけで入る・--version・再実行・uninstall。隔離。tests\install-route\run.ps1・scripts\install-route.ps1）
Invoke-Stage "tests-install-route-run" "FAIL 根の install.bat の道の試験（tests\install-route\run.ps1）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\install-route\run.ps1") }
# 木の削除の部品 Remove-NemTree（scripts\lib\remove-nem-tree.ps1）: junction を含む木を消してもリンク先が残る（隔離した一時フォルダ・Windows PowerShell 5.1 と pwsh 7 の両方。tests\remove-tree\run.ps1）
Invoke-Stage "tests-remove-tree-run" "FAIL Remove-NemTree の試験（junction を含む木を消してリンク先が消える・消えない木で止まる。tests\remove-tree\run.ps1）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\remove-tree\run.ps1") }
# 作業ツリーの標準の入口 scripts\worktree.ps1（作る・junction で共有物を渡す・junction を先に外して片付ける。素の git worktree remove --force は junction の先を消す）。隔離した一時フォルダ・5.1 と pwsh 7 の両方。tests\worktree\run.ps1
Invoke-Stage "tests-worktree-run" "FAIL worktree.ps1 の試験（作業ツリーを片付けても junction の先の実体が残る。tests\worktree\run.ps1）" { & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root "tests\worktree\run.ps1") }
# 絞り込み（-Only・-Family・-Select）の入口が偽の合格を出さない（存在しない名前・引用符つきの 2 語で失敗する）と、撮影の一時フォルダの掃除（tests\only-filter\run.ps1）
Invoke-Stage "tests-only-filter-run" "FAIL 絞り込みの試験（該当する場面が 0 件でも合格になる入口がある。tests\only-filter\run.ps1）" { & $ps -NoProfile -File (Join-Path $root "tests\only-filter\run.ps1") -Exe $Exe }
# 共通仕様が OS ニュートラルであること（OS 名・OS の API・実装名・OS 流の表記・実装のソース参照が無い。検査の本体は nem.mac の scripts/spec-neutral-check.py）。
# OS の差分は docs\osdepend\ へ・実装メモは docs\spec-*-impl-win.md へ（仕様の本文に書かない）。違反があれば仕様を直すのは nem.mac
Invoke-Stage "spec-neutral-check" "FAIL spec-neutral-check（共通仕様に OS の名前・実装名・OS 流の表記がある。scripts\spec-neutral-check.ps1 の出力を見て nem.mac の docs/spec を直す）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "spec-neutral-check.ps1") }
# AD-1・AD-2 の適合（再発防止）。基線に無い違反・登録簿の不整合があればここで止める（docs\spec\ad1-commands.md §3）
Invoke-Stage "ad1-check" "FAIL ad1-check（AD-1 の違反。scripts\ad1-check.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "ad1-check.ps1") -Exe $Exe }
# 検査自体の変異試験（違反を足して失敗することを確かめる。tests\ad1-check\run.ps1。約 100 秒）
Invoke-Stage "tests-ad1-check-run" "FAIL ad1-check の変異試験（検査が違反を見逃す）" { & $ps -NoProfile -File (Join-Path $root "tests\ad1-check\run.ps1") }
# 仕様との全インタフェースの機械比較（scripts\iface-diff.ps1。差は全部エラー・許されるのは osdepend の根拠つき宣言だけ。docs\spec-audit\iface-families.md）。
# 全 21 種類を、実機つき（-Static なし）・実機の写しの再利用なし（-Fresh）で 1 回走らせる（#118。ai・terminal のキー・マウス・要求の形・文言の実機の出力、features・packages・files-state・mcp・cli・external-open の実機の観測、
# registry 系の今の exe の --dump-registry を、全部この回で取り直す）。基線は -AcceptDebt を渡さない＝負債もエラー。種類ごとの件数が下限（scripts\iface-diff.ps1 の表の min）を下回れば失敗（#117。抽出の空振りを合格にしない）。
# 約 8 分（実測。README 参照）。その後ろの変異試験は、抽出器・比べ方が差を見逃さないことの確かめ（隔離した写しの根で走るので、この回の写しとは別）。
Invoke-Stage "iface-diff-all" "FAIL iface-diff（全 21 種類・実機つき・写しの再利用なし。宣言のない差・件数が下限未満・抽出の失敗はバグ。out\regress-logs\iface-diff-all.log を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "iface-diff.ps1") -Exe $Exe -Fresh }
Invoke-Stage "tests-iface-diff-run-R" "FAIL iface-diff の変異試験 R（登録簿系が差・古い出力・dump の失敗を見逃す）" { & $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-R.ps1") }
Invoke-Stage "tests-iface-diff-run-mcp-cli-open" "FAIL iface-diff の変異試験 mcp・cli・external-open（抽出器が差を見逃す）" { & $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-mcp-cli-open.ps1") -Exe $Exe }
# nem 自身の grep（PATH に grep が無い環境で、M-x grep が仕様の既定の集合を UTF-8 の日本語も含めて探す。src/features/compile/NativeGrep.cpp。約 20 秒）
Invoke-Stage "tests-grep-native-run" "FAIL grep-native（nem 自身の grep が仕様の既定の集合を出さない）" { & $ps -NoProfile -File (Join-Path $root "tests\grep-native\run.ps1") -Exe $Exe }
Invoke-Stage "tests-iface-diff-run-C" "FAIL iface-diff の変異試験 C（features・packages・files-state・conformance-scripts の抽出器が差を見逃す）" { & $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-C.ps1") }
Invoke-Stage "tests-iface-diff-run-B" "FAIL iface-diff の変異試験 B（ai・terminal の抽出器が差を見逃す）" { & $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-B.ps1") }
Invoke-Stage "tests-iface-diff-run" "FAIL iface-diff の変異試験（検査が差を見逃す）" { & $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run.ps1") }
Invoke-Stage "tests-iface-diff-run-D" "FAIL iface-diff の変異試験（display・minibuffer・macros-registers・help-output）" { & $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-D.ps1") }
Invoke-Stage "tests-iface-diff-run-D2" "FAIL iface-diff の変異試験 D2（罫線の表・表の桁揃えの例・マクロの記録の例・一覧を読むコマンド・*Completions* の窓の比べが差を見逃す）" { & $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-D2.ps1") }
Invoke-Stage "tests-iface-diff-run-aimsg" "FAIL iface-diff の ai の文言の実機照合（_aimsg.ps1 の雛形の照合・偽の提供元の記録の読み方・場面の定義）" { & $ps -NoProfile -File (Join-Path $root "tests\iface-diff\run-aimsg.ps1") }
# 共通仕様との適合（nem.win と docs\spec の二者だけ。nem.mac は見ない。差は全部エラー）: 振る舞いの台本（scripts\conformance.ps1。登録簿の突き合わせは上の iface-diff）。
# 25-js-generate・30-doctor は共通の実行器が setup.llm の偽の提供元（プロセス内・127.0.0.1 だけ）で通す（#71）。下の generate-test・doctor-test は、
# 本体が提供元へ送った要求の形も python の偽の提供元で調べる追加の確かめ。tests\conformance-setup は setup.home・setup.args（packages.md §12.1）の自前の台本
$confFailed = $false
$covDir = Join-Path $root "build\coverage"   # 台本が走らせたコマンドの名前の一覧（scripts\script-coverage.ps1 が束ねる）
New-Item -ItemType Directory -Force -Path $covDir | Out-Null
Get-ChildItem -LiteralPath $covDir -Filter "*.txt" -ErrorAction SilentlyContinue | Remove-Item -Force
$r = Invoke-Stage "conformance-spec" "FAIL conformance（共通仕様との差。scripts\conformance.ps1 の出力を見る）" -Soft -PassThru { & $ps -NoProfile -File (Join-Path $PSScriptRoot "conformance.ps1") -Exe $Exe -CoverageOut (Join-Path $covDir "spec.txt") }   # 止まらず script-coverage まで進める（落ちた台本は「確かめていない」に数える）
if ($r.Failed) { $confFailed = $true }
$r = Invoke-Stage "conformance-setup" "FAIL conformance-setup（setup.home・setup.args の台本。scripts\conformance.ps1 -ScriptDir tests\conformance-setup の出力を見る）" -Soft -PassThru { & $ps -NoProfile -File (Join-Path $PSScriptRoot "conformance.ps1") -Exe $Exe -SkipRegistry -ScriptDir (Join-Path $root "tests\conformance-setup") -CoverageOut (Join-Path $covDir "setup.txt") }
if ($r.Failed) { $confFailed = $true }
# 起動の引数の適合台本（docs\spec\conformance\cli\*.json。cli.md §12.1。引数を渡して標準出力・標準エラー・終了コードを比べる別の形）: 実行器 scripts\conformance-cli.ps1。
# 上の conformance.ps1 は cli\ を読まない。本物の exe（nem・nem-mcp・nem-agent）を起こす。実行器自身の試験は偽の実行ファイル（tests\conformance-cli）で確かめる
Invoke-Stage "tests-conformance-cli-run" "FAIL conformance-cli の試験（実行器が差・時間切れ・台本の誤りを見逃す。tests\conformance-cli\run.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\conformance-cli\run.ps1") }
$r = Invoke-Stage "conformance-cli" "FAIL conformance-cli（起動の引数が共通仕様と違う。scripts\conformance-cli.ps1 の出力を見る。#134・#135）" -Soft -PassThru { & $ps -NoProfile -File (Join-Path $PSScriptRoot "conformance-cli.ps1") -Exe $Exe }
if ($r.Failed) { $confFailed = $true }
# 外部コマンドの失敗の案内（別の行）・場所の行の形（S-11・S-16）: 偽の子で確かめる
Invoke-Stage "external-test" "FAIL external-test（S-11・S-16。scripts/external-test.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "external-test.ps1") -Exe $Exe }
# pattern を渡す grep の非同期（S-29）: 外の口が応答を保留し、待つあいだも主スレッドが他の要求に答え、同時 2 本が独立に走り、C-g で取り消せる（本物の口・偽の子）
Invoke-Stage "tests-remote-grep-async-check" "FAIL grep-async-check（S-29。tests\remote\grep-async-check.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\remote\grep-async-check.ps1") -Exe $Exe }
Invoke-Stage "generate-test" "FAIL generate-test（25-js-generate。scripts\generate-test.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "generate-test.ps1") -Exe $Exe }
Invoke-Stage "doctor-test" "FAIL doctor-test（30-doctor。scripts\doctor-test.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "doctor-test.ps1") -Exe $Exe }
# 割り当ての宣言（bindings.js）: 抜いた・壊れた資源で起動の誤りが出る・describe-key の定義した場所（ad1-commands §5.5 の 5・7）
Invoke-Stage "bindings-test" "FAIL bindings-test（bindings.js の読み込み・起動の誤り・定義した場所。scripts\bindings-test.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "bindings-test.ps1") -Exe $Exe }
# キー状態と読み取りの順（AD-1 段 2 の独立レビュー A1・A2。nem.mac の台本に載るまでの自前の台本 tests\ad1-state）
$r = Invoke-Stage "conformance-ad1-state" "FAIL ad1-state（キー状態と読み取りの順の台本。scripts\conformance.ps1 -ScriptDir tests\ad1-state の出力を見る）" -Soft -PassThru { & $ps -NoProfile -File (Join-Path $PSScriptRoot "conformance.ps1") -Exe $Exe -SkipRegistry -ScriptDir (Join-Path $root "tests\ad1-state") -CoverageOut (Join-Path $covDir "ad1-state.txt") }
if ($r.Failed) { $confFailed = $true }
# ファイル・保存の台本（tests\files-state）と表の台本（tests\display-table）も、実行器が走らせたコマンドの一覧に入れる
foreach ($d in "files-state", "display-table", "remote") {
    $r = Invoke-Stage "conformance-$d" "FAIL $d（台本。scripts\conformance.ps1 -ScriptDir tests\$d の出力を見る）" -Soft -PassThru { & $ps -NoProfile -File (Join-Path $PSScriptRoot "conformance.ps1") -Exe $Exe -SkipRegistry -ScriptDir (Join-Path $root "tests\$d") -CoverageOut (Join-Path $covDir "$d.txt") }
    if ($r.Failed) { $confFailed = $true }
}
# 台本から「確かめた」コマンドが登録簿の実装済み全部（AD-1: 全コマンドが台本から対話なしで呼べ、確かめられる。conformance.md「全コマンドが台本から確かめられる」。1 件でも欠ければ失敗）。
# 上の実行器が書いた一覧（build\coverage\*.txt）を束ねて、今の exe の登録簿（--dump-registry）と突き合わせる
Invoke-Stage "script-coverage" "FAIL script-coverage（台本で確かめていないコマンドがある。scripts\script-coverage.ps1 の出力を見て、台本の段に expect・error・check を足す）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "script-coverage.ps1") -Exe $Exe -Files ((Get-ChildItem -LiteralPath $covDir -Filter "*.txt").FullName -join ",") }
Invoke-Stage "tests-script-coverage-run" "FAIL script-coverage の試験（検査が欠けた一覧・走っただけの一覧を見逃す）" { & $ps -NoProfile -File (Join-Path $root "tests\script-coverage\run.ps1") -Exe $Exe }
if ($confFailed) { Write-Host "FAIL 台本（上の conformance・conformance-cli・conformance-setup・ad1-state・files-state・display-table・remote のどれかが落ちた。落ちた台本のコマンドは script-coverage で「確かめていない」に数えた）"; Exit-Regress 1 }
# ファイル・保存・IME・JS の回復（S-28・S-30・S-37・S-39・S-48・S-62）: 台本 tests\files-state・tests\conformance-setup と、自動の打鍵（scripts\files-state-test.ps1）
Invoke-Stage "files-state-test" "FAIL files-state-test（scripts\files-state-test.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "files-state-test.ps1") -Exe $Exe }
# ---- 窓なしの試験群（#119。前は regress から呼ばれず、退行が赤にならなかった物）。どれも隔離した環境で、利用者の ~/.nem・クリップボード・前面に触れない
Invoke-Stage "state-test" "FAIL state-test（~/.nem の状態〔起動の知らせ・読み込み・書き出し〕。scripts\state-test.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "state-test.ps1") -Exe $Exe }
Invoke-Stage "packages-test" "FAIL packages-test（packages.md の読み込みの順・要求・誤り・list-packages。scripts\packages-test.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "packages-test.ps1") -Exe $Exe }
Invoke-Stage "open-test" "FAIL open-test（起動の口〔+行・nemac://〕。scripts\open-test.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "open-test.ps1") -Exe $Exe }
Invoke-Stage "cli-test" "FAIL cli-test（起動の引数 --help・--version・誤り・終了コード。共通仕様 conformance/cli の台本を実行ファイルで。scriptsi-test.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "cli-test.ps1") -Exe $Exe }
Invoke-Stage "audit-features" "FAIL audit-features（features.md の必須を窓なしの打鍵で。scripts\audit-features.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "audit-features.ps1") -Exe $Exe }
Invoke-Stage "spec-test" "FAIL spec-test（振る舞いの台本〔JS API・options・modes・highlight ほか〕。scripts\spec-test.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "spec-test.ps1") -Exe $Exe }
Invoke-Stage "version-test" "FAIL version-test（M-x version と起動中の exe の入れ替え。scripts\version-test.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "version-test.ps1") -Exe $Exe }
Invoke-Stage "long-line-ime" "FAIL long-line-ime（長い行の IME の回帰。tests\long-line-ime\check.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\long-line-ime\check.ps1") -Exe $Exe }
Invoke-Stage "width-sites" "FAIL width-sites（字の桁数の表が 1 か所であること。tests\width-sites\run.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\width-sites\run.ps1") -Exe $Exe }
# 仕様の監査（概念・コマンド・キー。docs\spec-audit\ck。#124）: 台本 30 本〔-nojs は JS の無い状態で別に〕と一覧の文書の最新確認・画面と打鍵の道（drive 19 場面）・AI の道（偽の Ollama）・nem-mcp のツールの一覧・起動し直しの保存・OS の打鍵の純関数（keys-os の 2 種）。
# どれも隔離した環境（利用者の ~/.nem・クリップボード・前面・クラウドに触れない）。所要は実測（2026-12-03）: ck-run 約 50 秒・ck-drive 約 70 秒・ck-ai-fake 約 30 秒・ck-mcp-tools 約 20 秒・ck-persist 約 20 秒・ck-keys-os 各約 10 秒
Invoke-Stage "ck-run" "FAIL ck-run（監査の台本 docs\spec-audit\ck\*.nemt。out\ck-run.log と docs\spec-audit\ck\run.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "docs\spec-audit\ck\run.ps1") -Exe $Exe }
Invoke-Stage "ck-drive" "FAIL ck-drive（監査の画面と打鍵の道。docs\spec-audit\ck\drive.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "docs\spec-audit\ck\drive.ps1") -Exe $Exe }
Invoke-Stage "ck-ai-fake" "FAIL ck-ai-fake（監査の AI の道〔偽の Ollama〕。docs\spec-audit\ck\ai-fake.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "docs\spec-audit\ck\ai-fake.ps1") -Exe $Exe }
Invoke-Stage "ck-mcp-tools" "FAIL ck-mcp-tools（nem-mcp のツールの一覧。docs\spec-audit\ck\mcp-tools.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "docs\spec-audit\ck\mcp-tools.ps1") -Exe $Exe }
Invoke-Stage "ck-persist" "FAIL ck-persist（マクロ・履歴の保存と起動し直し。docs\spec-audit\ck\persist.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "docs\spec-audit\ck\persist.ps1") -Exe $Exe }
Invoke-Stage "ck-keys-os" "FAIL ck-keys-os（OS の打鍵 → キー名・IME の判断・端末のバイト列の純関数。docs\spec-audit\ck\keys-os.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "docs\spec-audit\ck\keys-os.ps1") }
Invoke-Stage "ck-keys-os-observer" "FAIL ck-keys-os-observer（記録の観測者。docs\spec-audit\ck\keys-os.ps1 -Observer の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "docs\spec-audit\ck\keys-os.ps1") -Observer }
# ck-run の変異試験（通る台本だけなら 0・期待のずれ・台本 0 本・gen.py の失敗・JS の無い状態の台本・exe が無い、が全部 exit 1。偽の合格を出さない。約 1 分）
Invoke-Stage "tests-ck-run-run" "FAIL ck-run の変異試験（監査の台本の失敗が終了コードにならない。tests\ck-run\run.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\ck-run\run.ps1") -Exe $Exe }
# 起動の確かめ（scripts\launch-check.ps1。隔離・画面の外・前面を取らず SendInput 不使用）: 窓が出る・PostMessage の打鍵・既定の口と nem-mcp の往復・WM_CLOSE で終わる・撮影が残る。約 10 秒
Invoke-Stage "launch-check" "FAIL launch-check（窓が出ない・口の往復が失敗・WM_CLOSE で終わらない。scripts\launch-check.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $PSScriptRoot "launch-check.ps1") -Exe $Exe -Png (Join-Path $root "out\launch-check.png") -Type abc -McpCheck }
# 速さ・軽さの予算（scripts\perf.ps1 -Budget。主な 4 測定: 空の起動の 2 回目以降の最初の描画・最初の打鍵・10 万行を開く・C-v。中央値が予算＝実測の 3 倍前後を超えたら失敗。超過は 1 回だけ取り直して RETRY に出す）と、予算判定の変異試験。約 45 秒
Invoke-Stage "tests-perf-budget-run" "FAIL perf-budget（起動・10 万行を開く・スクロールの中央値が予算を超えた。tests\perf-budget\run.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\perf-budget\run.ps1") -Exe $Exe }
Invoke-Stage "socket-check" "FAIL socket-check（外の口と nem-mcp の本物の口の必須。-Slow なし。tests\remote\socket-check.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\remote\socket-check.ps1") -Exe $Exe }
# 表のランダムな編集（持ち越した測りと測り直しの桁の置き方が一致するか。種 1〜16。最後の行が bad 0 なら一致）
Invoke-Stage "display-table-fuzz" "FAIL display-table-fuzz（表の桁の置き方が一致しない。tests\display-table\fuzz.py の出力を見る）" {
    $fz = @(& python (Join-Path $root "tests\display-table\fuzz.py") $Exe 1 16 2>&1 | ForEach-Object { [string]$_ })
    $fz | ForEach-Object { Write-Host $_ }
    $fzOk = ($LASTEXITCODE -eq 0) -and ($fz.Count -gt 0) -and ($fz[-1] -match '\bbad 0\b')
    $global:LASTEXITCODE = [int](-not $fzOk)
}
# 窓も WebView2 も外のプロセスも要らない単体の確かめ（nem-package-test・nem-term-test・nem-term-spec を組んで走らせる。罫線の位置の nem-box-test は iface-diff の display が組んで走らせる）
Invoke-Stage "selftest-units" "FAIL selftest（単体の確かめ 3 種。scripts\selftest.ps1 の出力を見る）" { & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "selftest.ps1") }
# 実機の見え方（画面の外の窓の撮影＋画素の確かめ）: モードラインのクリック・ドラッグ・highlight-regexp・*Occur*・warning の橙の太字・JS の時間切れの回復後の顔（明暗）
$vr = Invoke-Stage -PassThru "tests-display-shots-verify" "FAIL display-shots\verify（実機の見え方。tests\display-shots\verify.ps1 の出力と build\verify-shots の絵を見る）" -Soft { & $ps -NoProfile -File (Join-Path $root "tests\display-shots\verify.ps1") -Exe $Exe }
if ($vr.Failed -and -not (Get-Content -LiteralPath $vr.Log -Encoding UTF8 | Where-Object { $_ -match '^verify: ' -or $_ -match '^FAIL stale-exe' })) {
    # verify が自分の結果の行を出さずに終わった（異常終了。場面ごとの取り直し〔verify.ps1 の Invoke-Scene〕では吸収できない）。全体を 1 回だけ取り直し、通ったら「揺れ」として出す（隠さない。最後の一覧にも載せる）
    $script:Retries.Add("RETRY: display-shots\verify 異常終了（終了コード $($vr.Code)・結果の行なし）。全体を取り直した")
    Write-Host "RETRY display-shots\verify: 異常終了（終了コード $($vr.Code)・結果の行なし）。全体を取り直す"
    $vr.Failed = $false   # 1 回目の記録は失敗のまま残さず、取り直しの結果で上書きする（1 回目のログは verify.log に残る）
    $null = Invoke-Stage "tests-display-shots-verify-retry" "FAIL display-shots\verify（取り直しでも落ちた。実機の見え方。build\verify-shots の絵を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\display-shots\verify.ps1") -Exe $Exe }
    Write-Host "FLAKE display-shots\verify: 全体の取り直しで通った（1 回目は異常終了。out\regress-logs\$($vr.Name).log）"
    $script:Retries.Add("RETRY: display-shots\verify 取り直しで通った（1 回目のログ $($vr.Name).log）")
} elseif ($vr.Failed) { Exit-Regress 1 }
# 端末（偽の PTY）の char・copy モードの実機の比較: 端末のキー処理を名前付きコマンドへ移す前の版（0.1.20）の絵とバイト列（基線 tests\display-shots\term-baseline）と一致
# 落ちても止めない（-Soft）: 後ろの IME・場面の段まで走らせる。失敗は最後の exit に反映する（$termFailed。#132: 基線の大きさ違いで 3 件落ち、後ろの段が走らなかった）
$tc = Invoke-Stage "tests-display-shots-term-compare" "FAIL term-compare（端末の char・copy モードが変更前の版と違う。tests\display-shots\term-compare.ps1）" -Soft -PassThru { & $ps -NoProfile -File (Join-Path $root "tests\display-shots\term-compare.ps1") -Exe $Exe }
$termFailed = [bool]$tc.Failed
# IME（TSF）の検証用の台座: 本物の Ime 層を隠れた窓につなぎ、偽の TIP で TSF の合成（開始・更新・確定・取り消し・候補窓の位置・直接の挿入）を起こす（tests\ime。実入力の注入なし）
Invoke-Stage "tests-ime-run" "FAIL ime-harness（TSF の合成の確かめ。tests\ime\run.ps1 の出力を見る）" { & $ps -NoProfile -File (Join-Path $root "tests\ime\run.ps1") }
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-regress-" + $PID)
New-Item -ItemType Directory -Force -Path $work, (Join-Path $work "dir\sub") | Out-Null
$utf8 = New-Object System.Text.UTF8Encoding($false)
$script:failed = 0
# 場面の判定は scripts\lib\drive-judge.ps1（#120）: 期待の文字列があるだけで合格にしない。drive の失敗（終了コード・[drive] FAIL・step-error・key-error）も失敗。
# 期待が空の場面・同名の二重定義は定義の誤り（例外）。場面ごとの出力は out\regress-logs\case-<名前>.log に残る
$script:CaseNames = @{}
$script:CaseFails = New-Object System.Collections.Generic.List[string]
function Save-CaseLog([string]$name, [string]$text) {
    $f = Join-Path $logDir ("case-" + ($name -replace '[^\w\.\-]+', '-') + ".log")
    [System.IO.File]::WriteAllText($f, $text, (New-Object System.Text.UTF8Encoding($false)))
    $f
}
function Run-Case([string]$name, [string]$steps, [string[]]$expect, [switch]$NoExpect) {
    Assert-DriveCaseDefinition -Name $name -Expect $expect -NoExpect:$NoExpect -Seen $script:CaseNames
    $file = Join-Path $work "$name.txt"
    [System.IO.File]::WriteAllText($file, $steps.Replace("{W}", $work), $utf8)
    $global:LASTEXITCODE = 0
    $out = (& (Join-Path $PSScriptRoot "drive-check.ps1") -Script $file -Exe $Exe 6>&1 | Out-String)
    $code = $LASTEXITCODE
    $log = Save-CaseLog $name $out
    $problems = Get-DriveCaseProblems -Out $out -Code $code -Expect $expect -Work $work -NoExpect:$NoExpect
    if ($problems.Count) { $script:failed++; $script:CaseFails.Add($log); Write-Host "FAIL $name"; $problems | ForEach-Object { Write-Host "  $_" }; Write-Host $out }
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
        Assert-DriveCaseDefinition -Name $name -Expect @("x") -Seen $script:CaseNames
        if (@($checks).Count -eq 0) { throw "Test-Sections ${name}: 確かめる項目が空（何も確かめない場面は合格にしない）" }
        $file = Join-Path $work "$name.steps"
        [System.IO.File]::WriteAllText($file, $steps.Replace("{W}", $work), $utf8)
        $global:LASTEXITCODE = 0
        $out = (& (Join-Path $PSScriptRoot "drive-check.ps1") -Script $file -Exe $Exe 6>&1 | Out-String)
        $code = $LASTEXITCODE
        $log = Save-CaseLog $name $out
        $sections = @{}
        foreach ($part in ($out -split "##### ")) {
            $head = ($part -split "`r?`n")[0].Trim()
            if ($head) { $sections[$head] = $part }
        }
        $bad = @(Get-DriveCaseProblems -Out $out -Code $code -NoExpect)
        foreach ($c in $checks) {
            $dump = "dump " + $c[0]
            if (-not $sections.ContainsKey($dump)) { $bad += "$($c[0]): 画面が無い（終わった）"; continue }
            if ($c[1] -eq "has" -and -not $sections[$dump].Contains($c[2])) { $bad += "$($c[0]) に無い: $($c[2])" }
            if ($c[1] -eq "not" -and $sections[$dump].Contains($c[2])) { $bad += "$($c[0]) に在る: $($c[2])" }
        }
        if ($bad.Count) { $script:failed++; $script:CaseFails.Add($log); Write-Host "FAIL $name"; $bad | ForEach-Object { Write-Host "  $_" }; Write-Host $out }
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
    $qr = Invoke-Stage -PassThru "quit-check" "FAIL quit-check" -Soft { & (Get-Process -Id $PID).Path -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "quit-check.ps1") -Exe $Exe }
    if ($qr.Failed) { $script:failed++ }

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
if ($script:CaseFails.Count) {
    Write-Host "---- 失敗した場面の出力（全文は out\regress-logs\case-<名前>.log）"
    foreach ($f in $script:CaseFails) { Write-Host "  $f" }
}
Exit-Regress ([int](($script:failed -gt 0) -or $termFailed))
