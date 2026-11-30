# nem.win の速度と軽さの計測

利用者の依頼（原文）: 「折角いろいろと自動操作しているなら、速度プロファイルも取れるとありがたいです。本プロジェクトの評価軸として快速、軽快があるので」

担当: 役 K。順番は測定器（P6）が先。測定器の上に P1〜P5 を場面の定義として足して測る（利用者の指摘「先に速度測定器を作って各種実験をしたほうが二度手間にならないのでは？」）。

## 測定器の使い方

### 測る

先に `build.ps1`（または `install.bat`）でビルドする。測るのはこの checkout の `build\nem.exe`（Release）で、導入先の nem と利用者の状態には触れない。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\perf.ps1                 # 全部の場面
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\perf.ps1 -List           # 場面の一覧
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\perf.ps1 -Select P2      # 名前の先頭が合う場面だけ（P4.js,P5 のように並べられる）
```

- 結果は `out\perf\<日時>\result.json`（場面・指標ごとの n・中央値・p95・最大・最小と、測定の条件）。打鍵 1 つずつの生の記録は同じ場所の `logs\` に残る（`out\` は commit しない）
- `-Quick` は繰り返しを減らす（場面を書いた直後の動作確認用。数値は使わない）
- `-Exe <nem.exe>` で別の exe を測る。`-Label <名前>` で出力フォルダに名前を付ける

道具が自分で行うこと（呼ぶ人の環境に依らない）:

- **隔離**: `NEM_HOME`・`USERPROFILE`・`LOCALAPPDATA`（WebView2 の利用者データ）・`PSModuleAnalysisCachePath` を自分の一時フォルダ（`%TEMP%\npf<pid>`）へ向け、`NEM_NO_SHELL_REGISTER=1`・`NEM_NO_CLIPBOARD=1` を立てる。`NEM_SELFTEST_LIVE_LLM`・`NEM_SOCKET` などは消す。終わったら一時フォルダを消して環境を戻す。`LOCALAPPDATA` も分けるので、利用者が起動中の nem とブラウザのプロセスを共有しない
- **打鍵**: 自分が起こした nem の窓へ `PostMessage` で送る（実入力は注入しない）。1 打ごとに、nem がその打鍵を処理して描き終えるまで待ってから次を送る。測定の nem は撮影と同じく（`NEM_SNAPSHOT_PNG` を立てる。W-30）前面もキー入力も取らず、ほかの窓の下に出る。利用者がそのとき打った字は入らない（前面の窓に付く優先の底上げは測定値に含まれない）
- **排他と負荷**: 場面ごとに名前付きミューテックス `Global\nem-win-build` を取って放す（1 回の保持は 3 分以内）。前後の CPU の使用率とコンパイラの有無を記録し、使用率が 12%（`-BusyThreshold`）を超えるかコンパイラが動いていればやり直す（2 回まで）。直らなければ「採らない」と印を付け、表に入れない
- **画面が隠れた状態**: 描画のたびに Direct2D の `CheckWindowState` を記録する。「隠れている」描画は、描き終わりの時間と描画の区間（`draw.*`）に入れない。測定の間は画面が消えないようにする（消えている画面を点けることはしない）
- nem は同時に 1 つだけで、必ず終わらせる

### 値の読み方

| 指標 | 意味 |
|---|---|
| 処理（`handle`） | nem が打鍵のメッセージを受けてから、その処理（コマンド）を終えるまで |
| →描き始め（`toDraw`） | 受信から Direct2D の描画を始める直前まで。コマンドの処理と描画の準備（色付け・FrameModel の組み立て）が入る。**画面が隠れていても正しい** |
| →描き終わり（`total`） | 受信から `EndDraw` が返るまで。**画面が見えている描画だけ** |
| `postToDrawn` | 道具が打鍵を送ってから描き終わるまで（キューの待ちを含む。見えている描画だけ） |
| 区間（`span:名前`） | アプリの中の名前つきの区間の「自分の時間」（中の区間を引いた分。足し合わせられる） |
| 印（`mark:名前`） | 起動の段などの、プロセスの開始からの時刻 |

中央値は偶数個なら中の 2 つの平均。p95 は順位を切り上げて取る（n が 20 未満なら最大と同じになる）。

### 前と後を比べる（直しの実験）

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\perf.ps1 -Select P4.js -Label before
# （手を入れてビルドする）
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\perf.ps1 -Select P4.js -Label after -Compare out\perf\<before の回>\result.json
# 測らずに 2 つの結果を比べる
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\perf.ps1 -Diff <前の result.json> -With <後の result.json>
```

`-UpdateSummary` を付けると、採れた場面を `docs/perf/summary.json`（commit する要約）へ入れ替え、この文書の表（`<!-- perf:begin … -->` と `<!-- perf:end … -->` の間）を作り直し、前に要約へ入っていた値との比較を「前回との比較」に書く。

### 場面を足す

`scripts/perf-scenarios.ps1` の `Get-PerfScenarios` に 1 件足す。ほかのファイルは触らない。

```powershell
$list.Add(@{
    Id = "P2.dired"; Group = "P2"; Kind = "keys"; Title = "Dired の移動"
    File = @{ Name = "a.txt"; Kind = "text"; Lines = 1000 }      # 開くファイルを作る（Kind: text / js / longline。Needles=K で "needle" を K 個）
    Env = @{ }                                                   # この場面だけの環境変数（省ける）
    Steps = @(
        @{ Name = "setup"; Keys = @('M-<'); Measure = $false },  # 測らない準備
        @{ Name = "C-n"; Keys = @('C-n'); Repeat = 50 },         # 1 打ずつ測る（'text:abc' は 3 打）
        @{ Name = "M-x"; Keys = @('M-x'); After = @('C-g'); Repeat = 20 },   # Before / After は繰り返しのたびに送る（測らない）
        @{ Name = "memory"; Action = "memory" }                  # ほかに idle（Seconds）・jsbench（Count）・sleep（Milliseconds）
    )
})
```

- 手順の `MaxSeconds`（既定 15）を超えたら繰り返しを打ち切る（1 回は必ず送る）。`Timeout`（既定 60 秒）を超えた打鍵は「打ち切り」として記録し、その場面を中断する。1 つの場面は 150 秒を超えたら残りの手順を飛ばす
- 起動を測る場面は `Kind = "launch"`（`Runs` 回起こす。`FreshCopy` で 1 回目を「新しい写しの nem.exe と空の利用者データ」にする。`Memory` で最後の回のメモリ）。ほかに `overhead`（測定器の影響）・`sizes`（大きさ）

### アプリの中の計測点を足す

環境変数 `NEM_PERF_LOG`（書き出し先）があるときだけ働く。無いときの費用は旗の判定 1 つ。区間は 1 行で足せる（`src/NemCore/Perf.h`）。

```cpp
const perf::Span span("buffer.lineCount");   // この行から波括弧の終わりまでを測る
perf::mark("webview2.ready");                // 起動の段などの 1 点
```

記録するのは UI スレッドだけ。記録はメモリに貯め、打鍵と打鍵の間に道具が書き出させる（測っている区間の中ではファイルに書かない）。計測のときだけ、描画の命令の送り出し（`draw.flush`）と提示（`draw.present`）を分けるための `Flush` が 1 回増える。

## 内訳と状態

| ID | 内容 | 状態 |
|---|---|---|
| P6 | 測定器: アプリの中の計測点と `scripts/perf.ps1`（場面の定義・隔離・ミューテックス・CPU の記録・隠れの検出・中央値/p95/最大・JSON・前後の比較）。測定器自体の確からしさ | 済（道具と確からしさの測定。画面が見えている状態の描き終わりは未確認） |
| P1 | 起動: プロセスの開始 → 窓が最初に描かれるまで／打鍵を受け付けるまで。内訳。空の起動とファイル指定の起動。初回と 2 回目以降 | 着手中（基準の測定は済。分析を書いている） |
| P2 | 打鍵から描画まで: 文字の入力・C-f・C-n・C-e・M-x の開始・補完の TAB。中央値・p95・最大と内訳 | 着手中（基準の測定は済。分析を書いている） |
| P3 | 大きいファイルを開いて最初に描くまで（行数を変える・日本語を含む・長い 1 行） | 着手中（基準の測定は済。分析を書いている） |
| P4 | 大きいファイルでの操作（挿入と削除・C-n・M->・M-<・C-v・C-s・M-%・C-x u）。大きさに比例して遅くなる箇所の特定 | 着手中（基準の測定は済。分析を書いている） |
| P5 | 軽さ: メモリ（nem と WebView2 の子プロセス）・待機中の CPU・exe と配置物の大きさ・JS の往復 | 着手中（基準の測定は済。分析を書いている） |

状態の値: 未着手／着手中／済（測って記録した）／未確認（理由を備考に書く）。

## 前回との比較

<!-- perf:begin compare -->

今回測った場面を、前に要約へ入れていた値と比べた（commit 4ad48f1、2026-11-30 17:48）。打鍵の「→描き始め」「→描き終わり」と起動の主な印のうち、1 割以上かつ 1 ms 以上変わったものだけを出す。

| 場面 | 指標 | 前（中央値） | 後（中央値） | 差 | 前 p95 | 後 p95 |
|---|---|---:|---:|---:|---:|---:|
| P1.empty | again/mark:paint.first | 368 | 315 | -14.3% | 372 | 328 |
| P1.empty | again/mark:paint.firstAfterStartup | 479 | 399 | -16.8% | 495 | 424 |
| P1.file | again/mark:paint.first | 371 | 311 | -16.0% | 403 | 318 |
| P1.file | again/mark:paint.firstAfterStartup | 487 | 404 | -16.9% | 526 | 424 |
| P1.file | again/open.toFirstDrawn | 46.2 | 7.63 | -83.5% | 51.2 | 8.28 |
| P2.js | RET/toDraw | 4.50 | 18.4 | +309.9% | 5.87 | 19.7 |
| P2.js | TAB（JS の字下げ）/toDraw | 2.80 | 17.0 | +508.6% | 3.09 | 17.8 |
| P2.js | 閉じ波括弧（electric の字下げ）/toDraw | 2.95 | 17.2 | +482.9% | 3.93 | 18.2 |
| P3.txt.1k | again/mark:paint.first | 355 | 308 | -13.1% | 369 | 312 |
| P3.txt.1k | again/mark:paint.firstAfterStartup | 516 | 427 | -17.2% | 519 | 432 |
| P3.txt.1k | again/open.toFirstDrawn | 85.1 | 35.3 | -58.5% | 88.0 | 35.5 |
| P3.txt.10k | again/mark:paint.first | 367 | 304 | -17.1% | 371 | 307 |
| P3.txt.10k | again/mark:ready | 465 | 412 | -11.4% | 473 | 416 |
| P3.txt.10k | again/mark:paint.firstAfterStartup | 545 | 445 | -18.3% | 552 | 448 |
| P3.txt.10k | again/open.toFirstDrawn | 108 | 55.1 | -49.0% | 113 | 56.9 |
| P3.txt.100k | again/mark:paint.first | 369 | 311 | -15.8% | 384 | 311 |
| P3.txt.100k | again/mark:ready | 740 | 610 | -17.6% | 746 | 612 |
| P3.txt.100k | again/mark:paint.firstAfterStartup | 824 | 647 | -21.4% | 831 | 650 |
| P3.txt.100k | again/open.toFirstDrawn | 377 | 253 | -32.8% | 383 | 257 |
| P3.js.1k | again/mark:paint.first | 360 | 304 | -15.5% | 373 | 312 |
| P3.js.1k | again/mark:ready | 434 | 390 | -10.1% | 440 | 393 |
| P3.js.1k | again/mark:paint.firstAfterStartup | 484 | 398 | -17.8% | 496 | 401 |
| P3.js.1k | again/open.toFirstDrawn | 51.4 | 8.62 | -83.2% | 57.7 | 9.26 |
| P3.js.10k | again/mark:paint.first | 371 | 307 | -17.3% | 373 | 311 |
| P3.js.10k | again/mark:paint.firstAfterStartup | 504 | 410 | -18.5% | 543 | 417 |
| P3.js.10k | again/open.toFirstDrawn | 78.3 | 12.6 | -83.9% | 79.3 | 13.1 |
| P3.js.100k | again/mark:paint.first | 369 | 312 | -15.6% | 384 | 334 |
| P3.js.100k | again/mark:paint.firstAfterStartup | 750 | 461 | -38.5% | 763 | 491 |
| P3.js.100k | again/open.toFirstDrawn | 317 | 60.5 | -80.9% | 318 | 61.6 |
| P3.longline.10k | again/mark:paint.first | 384 | 306 | -20.3% | 385 | 308 |
| P3.longline.10k | again/mark:ready | 444 | 395 | -11.0% | 455 | 405 |
| P3.longline.10k | again/mark:paint.firstAfterStartup | 488 | 397 | -18.7% | 492 | 408 |
| P3.longline.10k | again/open.toFirstDrawn | 47.6 | 2.81 | -94.1% | 49.7 | 2.91 |
| P3.longline.100k | again/mark:paint.first | 358 | 310 | -13.6% | 364 | 317 |
| P3.longline.100k | again/mark:paint.firstAfterStartup | 467 | 404 | -13.5% | 469 | 405 |
| P3.longline.100k | again/open.toFirstDrawn | 43.4 | 5.04 | -88.4% | 44.6 | 5.06 |
| P3.longline.1m | again/mark:paint.first | 362 | 310 | -14.4% | 370 | 313 |
| P3.longline.1m | again/mark:paint.firstAfterStartup | 517 | 453 | -12.4% | 523 | 458 |
| P3.longline.1m | again/open.toFirstDrawn | 77.8 | 27.0 | -65.3% | 78.9 | 27.4 |
| P4.txt.10k | 挿入@先頭/toDraw | 22.9 | 19.8 | -13.3% | 33.9 | 20.2 |
| P4.txt.10k | C-f@先頭/toDraw | 1.72 | 0.44 | -74.3% | 1.94 | 0.49 |
| P4.txt.10k | C-n@先頭/toDraw | 2.67 | 0.47 | -82.4% | 3.20 | 0.56 |
| P4.txt.10k | C-v/toDraw | 3.13 | 0.57 | -81.7% | 3.60 | 0.72 |
| P4.txt.10k | M->（初回）/toDraw | 4.49 | 2.66 | -40.8% | 4.49 | 2.66 |
| P4.txt.10k | M-</toDraw | 2.52 | 1.14 | -54.9% | 2.82 | 2.07 |
| P4.txt.10k | C-n@中ほど/toDraw | 3.92 | 1.87 | -52.2% | 4.79 | 2.11 |
| P4.txt.10k | C-x u（挿入の取り消し）/toDraw | 12.5 | 10.8 | -12.9% | 23.8 | 28.2 |
| P4.txt.10k | C-s（開始）/toDraw | 2.08 | 0.55 | -73.4% | 2.08 | 0.55 |
| P4.txt.10k | C-s の 1 字（末尾の ZZEND を探す）/toDraw | 26.2 | 32.7 | +24.9% | 34.9 | 35.4 |
| P4.txt.100k | C-f@先頭/toDraw | 16.8 | 3.52 | -79.0% | 19.6 | 4.28 |
| P4.txt.100k | C-n@先頭/toDraw | 25.4 | 3.45 | -86.4% | 29.3 | 3.94 |
| P4.txt.100k | C-v/toDraw | 30.7 | 3.24 | -89.4% | 35.3 | 3.62 |
| P4.txt.100k | M->（初回）/toDraw | 36.6 | 24.7 | -32.4% | 36.6 | 24.7 |
| P4.txt.100k | M-</toDraw | 21.4 | 8.27 | -61.3% | 21.4 | 8.31 |
| P4.txt.100k | 削除@中ほど/toDraw | 224 | 278 | +24.4% | 262 | 306 |
| P4.txt.100k | C-n@中ほど/toDraw | 40.7 | 17.9 | -56.1% | 53.2 | 20.4 |
| P4.txt.100k | C-x u（挿入の取り消し）/toDraw | 125 | 109 | -12.5% | 268 | 243 |
| P4.txt.100k | C-s（開始）/toDraw | 18.9 | 3.27 | -82.7% | 18.9 | 3.27 |
| P4.js.1k | 挿入@先頭/toDraw | 3.14 | 0.77 | -75.4% | 3.52 | 1.04 |
| P4.js.1k | 削除@先頭/toDraw | 3.06 | 0.78 | -74.6% | 3.51 | 1.40 |
| P4.js.1k | C-f@先頭/toDraw | 2.26 | 0.26 | -88.3% | 4.35 | 0.28 |
| P4.js.1k | C-n@先頭/toDraw | 2.30 | 0.27 | -88.1% | 2.76 | 0.37 |
| P4.js.1k | C-v/toDraw | 2.57 | 0.40 | -84.3% | 2.93 | 0.43 |
| P4.js.1k | M-</toDraw | 2.24 | 0.38 | -82.9% | 2.49 | 0.44 |
| P4.js.1k | 挿入@中ほど/toDraw | 3.23 | 0.73 | -77.4% | 3.55 | 0.84 |
| P4.js.1k | 削除@中ほど/toDraw | 3.23 | 0.77 | -76.0% | 4.07 | 1.25 |
| P4.js.1k | C-n@中ほど/toDraw | 2.82 | 0.33 | -88.3% | 3.25 | 0.54 |
| P4.js.1k | C-x u（挿入の取り消し）/toDraw | 3.03 | 0.55 | -81.8% | 3.85 | 1.07 |
| P4.js.1k | C-s（開始）/toDraw | 2.28 | 0.28 | -87.5% | 2.28 | 0.28 |
| P4.js.10k | 挿入@先頭/toDraw | 24.6 | 5.23 | -78.7% | 25.2 | 5.30 |
| P4.js.10k | 削除@先頭/toDraw | 24.4 | 5.30 | -78.3% | 34.1 | 5.58 |
| P4.js.10k | C-f@先頭/toDraw | 19.3 | 0.35 | -98.2% | 20.5 | 0.49 |
| P4.js.10k | C-n@先頭/toDraw | 19.8 | 0.35 | -98.3% | 24.9 | 0.45 |
| P4.js.10k | C-v/toDraw | 20.3 | 0.44 | -97.8% | 22.9 | 0.47 |
| P4.js.10k | M-</toDraw | 19.7 | 0.54 | -97.3% | 23.1 | 0.61 |
| P4.js.10k | 挿入@末尾/toDraw | 8.03 | 5.73 | -28.6% | 8.68 | 6.01 |
| P4.js.10k | 削除@末尾/toDraw | 10.9 | 5.75 | -47.4% | 11.3 | 5.95 |
| P4.js.10k | 挿入@中ほど/toDraw | 29.4 | 5.48 | -81.3% | 34.3 | 5.59 |
| P4.js.10k | 削除@中ほど/toDraw | 29.6 | 5.49 | -81.5% | 40.3 | 5.76 |
| P4.js.10k | C-n@中ほど/toDraw | 25.3 | 0.72 | -97.2% | 28.5 | 0.90 |
| P4.js.10k | C-x u（挿入の取り消し）/toDraw | 27.3 | 3.22 | -88.2% | 29.7 | 8.31 |
| P4.js.10k | C-s（開始）/toDraw | 19.3 | 0.33 | -98.3% | 19.3 | 0.33 |
| P4.js.10k | C-s の 1 字（末尾の ZZEND を探す）/toDraw | 10.4 | 5.95 | -43.0% | 11.3 | 8.87 |
| P4.js.100k | 挿入@先頭/toDraw | 247 | 49.4 | -80.0% | 273 | 62.5 |
| P4.js.100k | 削除@先頭/toDraw | 249 | 61.2 | -75.4% | 273 | 71.8 |
| P4.js.100k | C-f@先頭/toDraw | 198 | 1.02 | -99.5% | 226 | 1.26 |
| P4.js.100k | C-n@先頭/toDraw | 206 | 1.03 | -99.5% | 222 | 1.27 |
| P4.js.100k | C-v/toDraw | 201 | 2.68 | -98.7% | 219 | 6.96 |
| P4.js.100k | M-</toDraw | 196 | 2.13 | -98.9% | 222 | 2.29 |
| P4.js.100k | 挿入@末尾/toDraw | 80.7 | 58.8 | -27.2% | 110 | 74.6 |
| P4.js.100k | 削除@末尾/toDraw | 80.2 | 60.7 | -24.3% | 109 | 71.0 |
| P4.js.100k | 挿入@中ほど/toDraw | 301 | 55.1 | -81.7% | 339 | 78.9 |
| P4.js.100k | 削除@中ほど/toDraw | 303 | 53.3 | -82.4% | 351 | 70.4 |
| P4.js.100k | C-n@中ほど/toDraw | 252 | 4.91 | -98.1% | 269 | 5.55 |
| P4.js.100k | C-x u（挿入の取り消し）/toDraw | 270 | 27.7 | -89.7% | 305 | 73.6 |
| P4.js.100k | C-s（開始）/toDraw | 198 | 0.88 | -99.6% | 198 | 0.88 |
| P4.js.100k | C-s の 1 字（末尾の ZZEND を探す）/toDraw | 93.5 | 60.0 | -35.9% | 115 | 92.0 |
| P4.longline.1m | C-f@行頭/toDraw | 1.87 | 0.46 | -75.3% | 2.02 | 0.54 |
| P4.longline.1m | C-e/toDraw | 2.80 | 1.50 | -46.5% | 2.81 | 1.53 |
| P4.longline.1m | C-b@行末/toDraw | 2.87 | 1.51 | -47.6% | 4.01 | 3.02 |

<!-- perf:end compare -->

## P1 起動

<!-- perf:begin P1 -->

#### P1.empty — 空の起動

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2.2% / 中 9.2% / 後 1.6%、隠れた描画なし（30 件）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | 25.7 | 5 | 0.69 | 0.73 | 0.73 | 10 |
| spawnToReadySeenOutside | 466 | 5 | 398 | 424 | 424 | 10 |
| mark:wWinMain | 19.8 | 5 | 10.9 | 11.8 | 11.8 | 10 |
| mark:ole | 23.7 | 5 | 15.0 | 16.4 | 16.4 | 10 |
| mark:appUserModelId | 23.7 | 5 | 15.0 | 16.4 | 16.4 | 10 |
| mark:editor | 33.2 | 5 | 24.3 | 25.9 | 25.9 | 10 |
| mark:theme | 44.0 | 5 | 35.4 | 37.7 | 37.7 | 10 |
| mark:renderer | 45.9 | 5 | 37.1 | 39.5 | 39.5 | 10 |
| mark:window | 48.7 | 5 | 40.6 | 44.4 | 44.4 | 10 |
| mark:showWindow | 55.8 | 5 | 47.4 | 53.2 | 53.2 | 10 |
| mark:tsf | 60.7 | 5 | 52.3 | 60.1 | 60.1 | 10 |
| mark:beforeWebView2 | 65.0 | 5 | 56.3 | 64.3 | 64.3 | 10 |
| mark:webview2.environment | 70.6 | 5 | 61.4 | 70.7 | 70.7 | 10 |
| mark:webview2.startCalled | 75.5 | 5 | 64.7 | 74.2 | 74.2 | 10 |
| mark:paint.first | 330 | 5 | 315 | 328 | 328 | 10 |
| mark:webview2.controller | 343 | 5 | 331 | 348 | 348 | 10 |
| mark:webview2.ready | 398 | 5 | 377 | 403 | 403 | 10 |
| mark:js.load ai-presets.js | 403 | 5 | 379 | 405 | 405 | 10 |
| mark:js.load c-family.js | 409 | 5 | 385 | 412 | 412 | 10 |
| mark:js.load grep.js | 412 | 5 | 387 | 414 | 414 | 10 |
| mark:js.load markdown.js | 433 | 5 | 392 | 417 | 417 | 10 |
| mark:js.load project-types.js | 437 | 5 | 394 | 419 | 419 | 10 |
| mark:js.loaded | 437 | 5 | 394 | 419 | 419 | 10 |
| mark:assistant | 437 | 5 | 394 | 419 | 419 | 10 |
| mark:remote | 440 | 5 | 396 | 422 | 422 | 10 |
| mark:ready | 440 | 5 | 397 | 422 | 422 | 10 |
| mark:paint.firstAfterStartup | 442 | 5 | 399 | 424 | 424 | 10 |
| span:draw.createDevice | 226 | 5 | 223 | 232 | 232 | 10 |
| span:js.eval | 87.0 | 5 | 82.6 | 91.7 | 91.7 | 10 |
| span:draw.flush | 16.2 | 5 | 15.4 | 16.4 | 16.4 | 10 |
| span:icu.graphemeBoundaries | 7.98 | 5 | 8.02 | 8.21 | 8.21 | 10 |
| span:draw.record | 7.49 | 5 | 7.11 | 7.68 | 7.68 | 10 |
| span:draw.present | 3.83 | 5 | 3.30 | 5.54 | 5.54 | 10 |
| span:js.host | 3.01 | 5 | 2.95 | 3.10 | 3.10 | 10 |
| span:init.fonts | 1.73 | 5 | 1.68 | 1.91 | 1.91 | 10 |

#### P1.file — ファイルを指定した起動（200 行の .js。色付けあり）

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.9% / 中 7.8% / 後 2%、隠れた描画なし（30 件）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | 25.9 | 5 | 0.68 | 0.76 | 0.76 | 10 |
| spawnToReadySeenOutside | 479 | 5 | 399 | 419 | 419 | 10 |
| open.findFile | 0.45 | 5 | 0.39 | 0.40 | 0.40 | 10 |
| open.toFirstDrawn | 7.77 | 5 | 7.63 | 8.28 | 8.28 | 10 |
| mark:wWinMain | 21.3 | 5 | 11.1 | 11.7 | 11.7 | 10 |
| mark:ole | 26.1 | 5 | 14.9 | 16.2 | 16.2 | 10 |
| mark:appUserModelId | 26.1 | 5 | 14.9 | 16.2 | 16.2 | 10 |
| mark:editor | 35.9 | 5 | 24.2 | 25.6 | 25.6 | 10 |
| mark:theme | 46.4 | 5 | 35.0 | 36.4 | 36.4 | 10 |
| mark:renderer | 48.1 | 5 | 36.8 | 38.3 | 38.3 | 10 |
| mark:window | 51.7 | 5 | 39.9 | 42.2 | 42.2 | 10 |
| mark:showWindow | 59.4 | 5 | 45.7 | 50.3 | 50.3 | 10 |
| mark:tsf | 64.0 | 5 | 51.1 | 55.1 | 55.1 | 10 |
| mark:beforeWebView2 | 68.5 | 5 | 54.9 | 59.5 | 59.5 | 10 |
| mark:webview2.environment | 74.0 | 5 | 59.7 | 65.3 | 65.3 | 10 |
| mark:webview2.startCalled | 77.7 | 5 | 63.1 | 68.8 | 68.8 | 10 |
| mark:paint.first | 333 | 5 | 311 | 318 | 318 | 10 |
| mark:webview2.controller | 350 | 5 | 326 | 342 | 342 | 10 |
| mark:webview2.ready | 415 | 5 | 378 | 395 | 395 | 10 |
| mark:js.load ai-presets.js | 418 | 5 | 381 | 397 | 397 | 10 |
| mark:js.load c-family.js | 424 | 5 | 385 | 405 | 405 | 10 |
| mark:js.load grep.js | 427 | 5 | 386 | 407 | 407 | 10 |
| mark:js.load markdown.js | 448 | 5 | 392 | 411 | 411 | 10 |
| mark:js.load project-types.js | 451 | 5 | 394 | 414 | 414 | 10 |
| mark:js.loaded | 451 | 5 | 394 | 414 | 414 | 10 |
| mark:assistant | 451 | 5 | 395 | 414 | 414 | 10 |
| mark:remote | 453 | 5 | 397 | 416 | 416 | 10 |
| mark:startupFiles | 454 | 5 | 397 | 417 | 417 | 10 |
| mark:ready | 454 | 5 | 397 | 417 | 417 | 10 |
| mark:paint.firstAfterStartup | 461 | 5 | 404 | 424 | 424 | 10 |
| span:draw.createDevice | 225 | 5 | 222 | 228 | 228 | 10 |
| span:js.eval | 83.1 | 5 | 80.4 | 98.2 | 98.2 | 10 |
| span:draw.flush | 16.0 | 5 | 15.6 | 16.5 | 16.5 | 10 |
| span:draw.record | 13.1 | 5 | 11.8 | 12.6 | 12.6 | 10 |
| span:icu.graphemeBoundaries | 8.11 | 5 | 8.13 | 8.29 | 8.29 | 10 |
| span:draw.present | 5.24 | 5 | 4.08 | 4.89 | 4.89 | 10 |
| span:js.host | 2.84 | 5 | 2.80 | 3.11 | 3.11 | 10 |
| span:init.fonts | 1.72 | 5 | 1.65 | 1.79 | 1.79 | 10 |

<!-- perf:end P1 -->

## P2 打鍵から描画まで（小さいファイル）

<!-- perf:begin P2 -->

#### P2.js — 200 行の .js での打鍵

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.3% / 中 4% / 後 2.1%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（368 件）、1 打で 2 回以上描いた打鍵 55 件、打鍵の処理の途中に配られた打鍵のメッセージ 40 件

| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| type | 60 | 0.18 | 0.40 | 0.66 | 3.79 | 16.1 | 16.7 | 17.4 | draw.present 11.6、draw.record 3.79、draw.flush 0.33、icu.graphemeBoundaries 0.11 |
| DEL | 40 | 0.16 | 0.38 | 0.44 | 1.01 | 15.3 | 16.2 | 18.2 | draw.present 10.8、draw.record 3.67、draw.flush 0.33 |
| C-f | 60 | 0.08 | 0.29 | 0.55 | 5.46 | 15.3 | 16.0 | 17.0 | draw.present 10.9、draw.record 3.75、draw.flush 0.33 |
| C-n | 60 | 0.09 | 0.30 | 5.22 | 6.99 | 15.1 | 16.2 | 18.5 | draw.present 10.5、draw.record 4.01、draw.flush 0.34 |
| C-e | 40 | 0.08 | 0.28 | 0.50 | 0.56 | 15.4 | 16.0 | 16.5 | draw.present 10.9、draw.record 3.79、draw.flush 0.33 |
| RET | 20 | 18.2 | 18.4 | 19.7 | 20.5 | 31.8 | 32.5 | 32.7 | draw.present 21.3、draw.record 3.51、js.eval 2.94、draw.flush 2.42 |
| M-x | 20 | 0.20 | 0.41 | 0.54 | 0.82 | 15.5 | 15.8 | 16.7 | draw.present 13.0、draw.record 0.97、draw.flush 0.81、command 0.18 |
| M-x TAB（forw を補完） | 15 | 0.12 | 0.32 | 0.39 | 0.39 | 15.5 | 16.0 | 16.0 | draw.present 13.1、draw.record 0.96、draw.flush 0.82 |
| M-x TAB（空。全部の一覧） | 8 | 0.38 | 0.58 | 0.73 | 0.73 | 15.4 | 15.8 | 15.8 | draw.present 13.5、draw.flush 0.77、draw.record 0.58、command 0.20 |
| C-x C-f TAB | 10 | 0.36 | 0.58 | 0.68 | 0.68 | 15.4 | 15.7 | 15.7 | draw.present 13.9、draw.flush 0.54、draw.record 0.43、command 0.32 |
| TAB（JS の字下げ） | 20 | 16.8 | 17.0 | 17.8 | 19.5 | 32.0 | 32.3 | 32.4 | draw.present 23.5、draw.record 6.30、js.eval 1.55、draw.flush 0.20 |
| 閉じ波括弧（electric の字下げ） | 15 | 17.0 | 17.2 | 18.2 | 18.2 | 32.1 | 32.9 | 32.9 | draw.present 22.9、draw.record 6.74、js.eval 1.60、draw.flush 0.16 |

| 指標 | n | 中央値 | p95 | 最大 | 単位 |
|---|---:|---:|---:|---:|---|
| RET/paintsPerKey（2 回以上描いた打鍵の描画の回数） | 20 | 2.00 | 2.00 | 2.00 | count |
| TAB（JS の字下げ）/paintsPerKey（2 回以上描いた打鍵の描画の回数） | 20 | 2.00 | 2.00 | 2.00 | count |
| 閉じ波括弧（electric の字下げ）/paintsPerKey（2 回以上描いた打鍵の描画の回数） | 15 | 2.00 | 2.00 | 2.00 | count |

#### P2.txt — 200 行の .txt での打鍵

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 3.2% / 中 4.7% / 後 1.3%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（333 件）

| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| type | 60 | 0.40 | 0.55 | 0.72 | 0.80 | 29.5 | 30.6 | 31.5 | draw.record 28.3、icu.graphemeBoundaries 0.35、draw.present 0.33、draw.flush 0.25 |
| DEL | 40 | 0.45 | 0.64 | 1.21 | 6.91 | 31.0 | 45.7 | 48.5 | draw.record 29.8、icu.graphemeBoundaries 0.35、draw.present 0.35、draw.flush 0.25 |
| C-f | 60 | 0.07 | 0.25 | 0.34 | 0.48 | 29.8 | 47.0 | 50.6 | draw.record 28.9、draw.present 0.32、draw.flush 0.25 |
| C-n | 60 | 0.07 | 0.24 | 0.39 | 0.50 | 28.4 | 45.7 | 48.9 | draw.record 27.9、draw.present 0.31 |
| C-e | 40 | 0.07 | 0.25 | 0.30 | 0.31 | 28.6 | 44.8 | 49.3 | draw.record 26.5、draw.flush 1.39、draw.present 0.32 |
| RET | 20 | 0.48 | 0.65 | 0.85 | 1.13 | 20.9 | 37.1 | 44.7 | draw.record 19.7、draw.flush 0.80、icu.graphemeBoundaries 0.41、draw.present 0.30 |
| M-x | 20 | 0.18 | 0.38 | 0.54 | 0.56 | 15.4 | 17.0 | 17.7 | draw.record 9.66、draw.present 4.78、command 0.16、draw.flush 0.11 |
| M-x TAB（forw を補完） | 15 | 0.11 | 0.30 | 0.34 | 0.34 | 15.6 | 16.6 | 16.6 | draw.record 9.80、draw.present 5.15、draw.flush 0.11 |
| M-x TAB（空。全部の一覧） | 8 | 0.45 | 0.68 | 0.81 | 0.81 | 14.1 | 17.4 | 17.4 | draw.record 9.39、draw.present 2.96、draw.flush 1.24、command 0.22 |
| C-x C-f TAB | 10 | 0.35 | 0.54 | 0.73 | 0.73 | 15.6 | 16.0 | 16.0 | draw.present 7.89、draw.record 6.29、draw.flush 0.70、command 0.31 |

<!-- perf:end P2 -->

## P3 大きいファイルを開いて最初に描くまで

<!-- perf:begin P3 -->

#### P3.js.1k — 1000 行の .js を指定して起動

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2.5% / 中 7.4% / 後 3%、隠れた描画なし（6 件）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.61 | 0.63 | 0.63 | 3 |
| spawnToReadySeenOutside | - | - | 392 | 394 | 394 | 3 |
| open.findFile | - | - | 0.82 | 0.87 | 0.87 | 3 |
| open.toFirstDrawn | - | - | 8.62 | 9.26 | 9.26 | 3 |
| mark:wWinMain | - | - | 10.7 | 10.8 | 10.8 | 3 |
| mark:ole | - | - | 14.4 | 14.4 | 14.4 | 3 |
| mark:appUserModelId | - | - | 14.4 | 14.5 | 14.5 | 3 |
| mark:editor | - | - | 23.8 | 25.1 | 25.1 | 3 |
| mark:theme | - | - | 34.6 | 36.3 | 36.3 | 3 |
| mark:renderer | - | - | 36.3 | 38.0 | 38.0 | 3 |
| mark:window | - | - | 39.4 | 42.1 | 42.1 | 3 |
| mark:showWindow | - | - | 45.4 | 49.9 | 49.9 | 3 |
| mark:tsf | - | - | 50.5 | 56.1 | 56.1 | 3 |
| mark:beforeWebView2 | - | - | 54.4 | 59.9 | 59.9 | 3 |
| mark:webview2.environment | - | - | 59.0 | 64.9 | 64.9 | 3 |
| mark:webview2.startCalled | - | - | 62.0 | 69.1 | 69.1 | 3 |
| mark:paint.first | - | - | 304 | 312 | 312 | 3 |
| mark:webview2.controller | - | - | 316 | 332 | 332 | 3 |
| mark:webview2.ready | - | - | 370 | 376 | 376 | 3 |
| mark:js.load ai-presets.js | - | - | 372 | 378 | 378 | 3 |
| mark:js.load c-family.js | - | - | 376 | 383 | 383 | 3 |
| mark:js.load grep.js | - | - | 377 | 384 | 384 | 3 |
| mark:js.load markdown.js | - | - | 384 | 388 | 388 | 3 |
| mark:js.load project-types.js | - | - | 386 | 389 | 389 | 3 |
| mark:js.loaded | - | - | 386 | 389 | 389 | 3 |
| mark:assistant | - | - | 387 | 389 | 389 | 3 |
| mark:remote | - | - | 389 | 392 | 392 | 3 |
| mark:startupFiles | - | - | 390 | 393 | 393 | 3 |
| mark:ready | - | - | 390 | 393 | 393 | 3 |
| mark:paint.firstAfterStartup | - | - | 398 | 401 | 401 | 3 |
| span:draw.createDevice | - | - | 217 | 218 | 218 | 3 |
| span:js.eval | - | - | 75.0 | 81.3 | 81.3 | 3 |
| span:draw.flush | - | - | 15.2 | 15.4 | 15.4 | 3 |
| span:draw.record | - | - | 11.9 | 12.5 | 12.5 | 3 |
| span:icu.graphemeBoundaries | - | - | 8.53 | 8.78 | 8.78 | 3 |
| span:draw.present | - | - | 3.58 | 3.74 | 3.74 | 3 |
| span:js.host | - | - | 2.73 | 2.95 | 2.95 | 3 |
| span:init.fonts | - | - | 1.58 | 1.59 | 1.59 | 3 |

#### P3.js.10k — 10000 行の .js を指定して起動

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.3% / 中 8.1% / 後 1.3%、隠れた描画なし（6 件）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.58 | 0.59 | 0.59 | 3 |
| spawnToReadySeenOutside | - | - | 404 | 412 | 412 | 3 |
| open.findFile | - | - | 5.21 | 5.27 | 5.27 | 3 |
| open.toFirstDrawn | - | - | 12.6 | 13.1 | 13.1 | 3 |
| mark:wWinMain | - | - | 11.0 | 11.2 | 11.2 | 3 |
| mark:ole | - | - | 15.3 | 16.3 | 16.3 | 3 |
| mark:appUserModelId | - | - | 15.3 | 16.4 | 16.4 | 3 |
| mark:editor | - | - | 24.9 | 26.1 | 26.1 | 3 |
| mark:theme | - | - | 35.7 | 36.8 | 36.8 | 3 |
| mark:renderer | - | - | 37.3 | 38.7 | 38.7 | 3 |
| mark:window | - | - | 40.7 | 42.5 | 42.5 | 3 |
| mark:showWindow | - | - | 46.7 | 49.6 | 49.6 | 3 |
| mark:tsf | - | - | 52.4 | 54.3 | 54.3 | 3 |
| mark:beforeWebView2 | - | - | 56.7 | 58.2 | 58.2 | 3 |
| mark:webview2.environment | - | - | 61.6 | 62.8 | 62.8 | 3 |
| mark:webview2.startCalled | - | - | 65.2 | 66.6 | 66.6 | 3 |
| mark:paint.first | - | - | 307 | 311 | 311 | 3 |
| mark:webview2.controller | - | - | 322 | 325 | 325 | 3 |
| mark:webview2.ready | - | - | 378 | 388 | 388 | 3 |
| mark:js.load ai-presets.js | - | - | 383 | 390 | 390 | 3 |
| mark:js.load c-family.js | - | - | 387 | 394 | 394 | 3 |
| mark:js.load grep.js | - | - | 389 | 396 | 396 | 3 |
| mark:js.load markdown.js | - | - | 393 | 400 | 400 | 3 |
| mark:js.load project-types.js | - | - | 394 | 402 | 402 | 3 |
| mark:js.loaded | - | - | 394 | 402 | 402 | 3 |
| mark:assistant | - | - | 394 | 402 | 402 | 3 |
| mark:remote | - | - | 397 | 404 | 404 | 3 |
| mark:startupFiles | - | - | 402 | 410 | 410 | 3 |
| mark:ready | - | - | 402 | 410 | 410 | 3 |
| mark:paint.firstAfterStartup | - | - | 410 | 417 | 417 | 3 |
| span:draw.createDevice | - | - | 216 | 221 | 221 | 3 |
| span:js.eval | - | - | 84.1 | 87.3 | 87.3 | 3 |
| span:draw.flush | - | - | 14.8 | 16.4 | 16.4 | 3 |
| span:icu.graphemeBoundaries | - | - | 12.5 | 12.5 | 12.5 | 3 |
| span:draw.record | - | - | 11.9 | 12.7 | 12.7 | 3 |
| span:draw.present | - | - | 3.70 | 4.85 | 4.85 | 3 |
| span:js.host | - | - | 2.86 | 2.87 | 2.87 | 3 |
| span:init.fonts | - | - | 1.53 | 1.74 | 1.74 | 3 |

#### P3.js.100k — 100000 行の .js を指定して起動

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.5% / 中 5.3% / 後 2.8%、隠れた描画なし（6 件）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.57 | 0.63 | 0.63 | 3 |
| spawnToReadySeenOutside | - | - | 452 | 483 | 483 | 3 |
| open.findFile | - | - | 51.1 | 51.5 | 51.5 | 3 |
| open.toFirstDrawn | - | - | 60.5 | 61.6 | 61.6 | 3 |
| mark:wWinMain | - | - | 10.6 | 10.7 | 10.7 | 3 |
| mark:ole | - | - | 14.5 | 14.7 | 14.7 | 3 |
| mark:appUserModelId | - | - | 14.5 | 14.8 | 14.8 | 3 |
| mark:editor | - | - | 24.2 | 24.3 | 24.3 | 3 |
| mark:theme | - | - | 34.9 | 35.4 | 35.4 | 3 |
| mark:renderer | - | - | 36.9 | 37.1 | 37.1 | 3 |
| mark:window | - | - | 40.3 | 40.5 | 40.5 | 3 |
| mark:showWindow | - | - | 47.1 | 47.3 | 47.3 | 3 |
| mark:tsf | - | - | 52.0 | 52.8 | 52.8 | 3 |
| mark:beforeWebView2 | - | - | 56.0 | 56.4 | 56.4 | 3 |
| mark:webview2.environment | - | - | 60.7 | 61.0 | 61.0 | 3 |
| mark:webview2.startCalled | - | - | 64.2 | 65.0 | 65.0 | 3 |
| mark:paint.first | - | - | 312 | 334 | 334 | 3 |
| mark:webview2.controller | - | - | 324 | 354 | 354 | 3 |
| mark:webview2.ready | - | - | 380 | 395 | 395 | 3 |
| mark:js.load ai-presets.js | - | - | 382 | 399 | 399 | 3 |
| mark:js.load c-family.js | - | - | 386 | 414 | 414 | 3 |
| mark:js.load grep.js | - | - | 390 | 418 | 418 | 3 |
| mark:js.load markdown.js | - | - | 395 | 426 | 426 | 3 |
| mark:js.load project-types.js | - | - | 396 | 428 | 428 | 3 |
| mark:js.loaded | - | - | 396 | 428 | 428 | 3 |
| mark:assistant | - | - | 397 | 428 | 428 | 3 |
| mark:remote | - | - | 399 | 431 | 431 | 3 |
| mark:startupFiles | - | - | 451 | 482 | 482 | 3 |
| mark:ready | - | - | 451 | 482 | 482 | 3 |
| mark:paint.firstAfterStartup | - | - | 461 | 491 | 491 | 3 |
| span:draw.createDevice | - | - | 222 | 246 | 246 | 3 |
| span:js.eval | - | - | 81.8 | 114 | 114 | 3 |
| span:icu.graphemeBoundaries | - | - | 53.1 | 53.7 | 53.7 | 3 |
| span:draw.flush | - | - | 15.0 | 15.5 | 15.5 | 3 |
| span:draw.record | - | - | 12.5 | 13.1 | 13.1 | 3 |
| span:draw.present | - | - | 4.09 | 4.65 | 4.65 | 3 |
| span:file.decode | - | - | 3.14 | 3.19 | 3.19 | 3 |
| span:js.host | - | - | 2.96 | 3.37 | 3.37 | 3 |
| span:startup.findFile | - | - | 1.90 | 2.07 | 2.07 | 3 |
| span:init.fonts | - | - | 1.66 | 1.87 | 1.87 | 3 |
| span:buffer.lineCount | - | - | 1.15 | 1.17 | 1.17 | 3 |
| span:file.read | - | - | 0.96 | 0.97 | 0.97 | 3 |

#### P3.longline.10k — 長い 1 行（10000 字の .txt）を指定して起動

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.9% / 中 8.4% / 後 1%、隠れた描画なし（6 件）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.58 | 0.60 | 0.60 | 3 |
| spawnToReadySeenOutside | - | - | 396 | 408 | 408 | 3 |
| open.findFile | - | - | 0.55 | 0.56 | 0.56 | 3 |
| open.toFirstDrawn | - | - | 2.81 | 2.91 | 2.91 | 3 |
| mark:wWinMain | - | - | 10.9 | 11.3 | 11.3 | 3 |
| mark:ole | - | - | 15.1 | 15.4 | 15.4 | 3 |
| mark:appUserModelId | - | - | 15.2 | 15.5 | 15.5 | 3 |
| mark:editor | - | - | 24.5 | 24.9 | 24.9 | 3 |
| mark:theme | - | - | 35.0 | 35.4 | 35.4 | 3 |
| mark:renderer | - | - | 37.1 | 37.2 | 37.2 | 3 |
| mark:window | - | - | 40.2 | 41.1 | 41.1 | 3 |
| mark:showWindow | - | - | 46.8 | 47.2 | 47.2 | 3 |
| mark:tsf | - | - | 51.8 | 52.7 | 52.7 | 3 |
| mark:beforeWebView2 | - | - | 55.8 | 56.6 | 56.6 | 3 |
| mark:webview2.environment | - | - | 61.0 | 61.2 | 61.2 | 3 |
| mark:webview2.startCalled | - | - | 64.2 | 64.5 | 64.5 | 3 |
| mark:paint.first | - | - | 306 | 308 | 308 | 3 |
| mark:webview2.controller | - | - | 320 | 322 | 322 | 3 |
| mark:webview2.ready | - | - | 373 | 384 | 384 | 3 |
| mark:js.load ai-presets.js | - | - | 377 | 387 | 387 | 3 |
| mark:js.load c-family.js | - | - | 381 | 394 | 394 | 3 |
| mark:js.load grep.js | - | - | 383 | 396 | 396 | 3 |
| mark:js.load markdown.js | - | - | 389 | 400 | 400 | 3 |
| mark:js.load project-types.js | - | - | 391 | 402 | 402 | 3 |
| mark:js.loaded | - | - | 392 | 402 | 402 | 3 |
| mark:assistant | - | - | 392 | 402 | 402 | 3 |
| mark:remote | - | - | 394 | 405 | 405 | 3 |
| mark:startupFiles | - | - | 395 | 405 | 405 | 3 |
| mark:ready | - | - | 395 | 405 | 405 | 3 |
| mark:paint.firstAfterStartup | - | - | 397 | 408 | 408 | 3 |
| span:draw.createDevice | - | - | 217 | 218 | 218 | 3 |
| span:js.eval | - | - | 82.1 | 90.9 | 90.9 | 3 |
| span:draw.flush | - | - | 15.5 | 16.2 | 16.2 | 3 |
| span:icu.graphemeBoundaries | - | - | 8.09 | 8.14 | 8.14 | 3 |
| span:draw.record | - | - | 7.46 | 7.68 | 7.68 | 3 |
| span:draw.present | - | - | 3.34 | 3.73 | 3.73 | 3 |
| span:js.host | - | - | 2.88 | 2.93 | 2.93 | 3 |
| span:init.fonts | - | - | 1.77 | 1.96 | 1.96 | 3 |

#### P3.longline.100k — 長い 1 行（100000 字の .txt）を指定して起動

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.8% / 中 8.6% / 後 1.2%、隠れた描画なし（6 件）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.61 | 0.62 | 0.62 | 3 |
| spawnToReadySeenOutside | - | - | 403 | 404 | 404 | 3 |
| open.findFile | - | - | 2.70 | 2.72 | 2.72 | 3 |
| open.toFirstDrawn | - | - | 5.04 | 5.06 | 5.06 | 3 |
| mark:wWinMain | - | - | 10.6 | 11.6 | 11.6 | 3 |
| mark:ole | - | - | 14.3 | 15.7 | 15.7 | 3 |
| mark:appUserModelId | - | - | 14.4 | 15.8 | 15.8 | 3 |
| mark:editor | - | - | 23.5 | 25.7 | 25.7 | 3 |
| mark:theme | - | - | 34.1 | 36.8 | 36.8 | 3 |
| mark:renderer | - | - | 35.9 | 38.5 | 38.5 | 3 |
| mark:window | - | - | 39.6 | 41.6 | 41.6 | 3 |
| mark:showWindow | - | - | 45.8 | 47.6 | 47.6 | 3 |
| mark:tsf | - | - | 51.3 | 53.7 | 53.7 | 3 |
| mark:beforeWebView2 | - | - | 55.3 | 58.0 | 58.0 | 3 |
| mark:webview2.environment | - | - | 60.2 | 62.8 | 62.8 | 3 |
| mark:webview2.startCalled | - | - | 65.4 | 66.0 | 66.0 | 3 |
| mark:paint.first | - | - | 310 | 317 | 317 | 3 |
| mark:webview2.controller | - | - | 329 | 329 | 329 | 3 |
| mark:webview2.ready | - | - | 381 | 382 | 382 | 3 |
| mark:js.load ai-presets.js | - | - | 383 | 384 | 384 | 3 |
| mark:js.load c-family.js | - | - | 388 | 389 | 389 | 3 |
| mark:js.load grep.js | - | - | 390 | 392 | 392 | 3 |
| mark:js.load markdown.js | - | - | 394 | 396 | 396 | 3 |
| mark:js.load project-types.js | - | - | 396 | 398 | 398 | 3 |
| mark:js.loaded | - | - | 396 | 398 | 398 | 3 |
| mark:assistant | - | - | 396 | 398 | 398 | 3 |
| mark:remote | - | - | 399 | 401 | 401 | 3 |
| mark:startupFiles | - | - | 402 | 403 | 403 | 3 |
| mark:ready | - | - | 402 | 403 | 403 | 3 |
| mark:paint.firstAfterStartup | - | - | 404 | 405 | 405 | 3 |
| span:draw.createDevice | - | - | 220 | 226 | 226 | 3 |
| span:js.eval | - | - | 84.6 | 84.8 | 84.8 | 3 |
| span:draw.flush | - | - | 15.5 | 15.5 | 15.5 | 3 |
| span:icu.graphemeBoundaries | - | - | 10.2 | 10.4 | 10.4 | 3 |
| span:draw.record | - | - | 7.72 | 8.11 | 8.11 | 3 |
| span:draw.present | - | - | 4.04 | 4.39 | 4.39 | 3 |
| span:js.host | - | - | 2.99 | 2.99 | 2.99 | 3 |
| span:init.fonts | - | - | 1.58 | 1.68 | 1.68 | 3 |

#### P3.longline.1m — 長い 1 行（1000000 字の .txt）を指定して起動

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2.9% / 中 9.5% / 後 1.2%、隠れた描画なし（6 件）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.58 | 0.58 | 0.58 | 3 |
| spawnToReadySeenOutside | - | - | 452 | 456 | 456 | 3 |
| open.findFile | - | - | 24.0 | 24.2 | 24.2 | 3 |
| open.toFirstDrawn | - | - | 27.0 | 27.4 | 27.4 | 3 |
| mark:wWinMain | - | - | 10.7 | 11.0 | 11.0 | 3 |
| mark:ole | - | - | 14.7 | 15.0 | 15.0 | 3 |
| mark:appUserModelId | - | - | 14.7 | 15.0 | 15.0 | 3 |
| mark:editor | - | - | 24.0 | 25.3 | 25.3 | 3 |
| mark:theme | - | - | 34.5 | 36.1 | 36.1 | 3 |
| mark:renderer | - | - | 36.1 | 37.8 | 37.8 | 3 |
| mark:window | - | - | 39.6 | 42.2 | 42.2 | 3 |
| mark:showWindow | - | - | 45.6 | 48.5 | 48.5 | 3 |
| mark:tsf | - | - | 50.8 | 53.7 | 53.7 | 3 |
| mark:beforeWebView2 | - | - | 54.9 | 57.5 | 57.5 | 3 |
| mark:webview2.environment | - | - | 60.0 | 62.5 | 62.5 | 3 |
| mark:webview2.startCalled | - | - | 64.5 | 66.8 | 66.8 | 3 |
| mark:paint.first | - | - | 310 | 313 | 313 | 3 |
| mark:webview2.controller | - | - | 327 | 336 | 336 | 3 |
| mark:webview2.ready | - | - | 382 | 408 | 408 | 3 |
| mark:js.load ai-presets.js | - | - | 385 | 409 | 409 | 3 |
| mark:js.load c-family.js | - | - | 393 | 414 | 414 | 3 |
| mark:js.load grep.js | - | - | 396 | 418 | 418 | 3 |
| mark:js.load markdown.js | - | - | 411 | 422 | 422 | 3 |
| mark:js.load project-types.js | - | - | 424 | 427 | 427 | 3 |
| mark:js.loaded | - | - | 424 | 427 | 427 | 3 |
| mark:assistant | - | - | 424 | 428 | 428 | 3 |
| mark:remote | - | - | 426 | 430 | 430 | 3 |
| mark:startupFiles | - | - | 450 | 455 | 455 | 3 |
| mark:ready | - | - | 450 | 455 | 455 | 3 |
| mark:paint.firstAfterStartup | - | - | 453 | 458 | 458 | 3 |
| span:draw.createDevice | - | - | 216 | 222 | 222 | 3 |
| span:js.eval | - | - | 113 | 119 | 119 | 3 |
| span:icu.graphemeBoundaries | - | - | 28.1 | 28.4 | 28.4 | 3 |
| span:draw.flush | - | - | 16.3 | 16.3 | 16.3 | 3 |
| span:draw.record | - | - | 7.88 | 7.97 | 7.97 | 3 |
| span:draw.present | - | - | 3.71 | 4.33 | 4.33 | 3 |
| span:js.host | - | - | 2.97 | 3.14 | 3.14 | 3 |
| span:file.decode | - | - | 2.14 | 2.20 | 2.20 | 3 |
| span:init.fonts | - | - | 1.53 | 1.66 | 1.66 | 3 |
| span:startup.findFile | - | - | 1.01 | 1.05 | 1.05 | 3 |
| span:file.read | - | - | 0.64 | 0.68 | 0.68 | 3 |

#### P3.txt.1k — 1000 行の .txt を指定して起動

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.9% / 中 7.5% / 後 1.4%、隠れた描画なし（6 件）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.58 | 0.58 | 0.58 | 3 |
| spawnToReadySeenOutside | - | - | 396 | 401 | 401 | 3 |
| open.findFile | - | - | 2.42 | 2.45 | 2.45 | 3 |
| open.toFirstDrawn | - | - | 35.3 | 35.5 | 35.5 | 3 |
| mark:wWinMain | - | - | 10.9 | 10.9 | 10.9 | 3 |
| mark:ole | - | - | 15.0 | 15.0 | 15.0 | 3 |
| mark:appUserModelId | - | - | 15.0 | 15.1 | 15.1 | 3 |
| mark:editor | - | - | 24.4 | 24.5 | 24.5 | 3 |
| mark:theme | - | - | 35.0 | 35.3 | 35.3 | 3 |
| mark:renderer | - | - | 36.7 | 37.2 | 37.2 | 3 |
| mark:window | - | - | 39.8 | 40.4 | 40.4 | 3 |
| mark:showWindow | - | - | 45.8 | 48.2 | 48.2 | 3 |
| mark:tsf | - | - | 51.3 | 53.6 | 53.6 | 3 |
| mark:beforeWebView2 | - | - | 55.3 | 57.4 | 57.4 | 3 |
| mark:webview2.environment | - | - | 61.1 | 61.9 | 61.9 | 3 |
| mark:webview2.startCalled | - | - | 65.1 | 65.7 | 65.7 | 3 |
| mark:paint.first | - | - | 308 | 312 | 312 | 3 |
| mark:webview2.controller | - | - | 320 | 323 | 323 | 3 |
| mark:webview2.ready | - | - | 373 | 375 | 375 | 3 |
| mark:js.load ai-presets.js | - | - | 377 | 378 | 378 | 3 |
| mark:js.load c-family.js | - | - | 382 | 382 | 382 | 3 |
| mark:js.load grep.js | - | - | 383 | 384 | 384 | 3 |
| mark:js.load markdown.js | - | - | 387 | 392 | 392 | 3 |
| mark:js.load project-types.js | - | - | 389 | 394 | 394 | 3 |
| mark:js.loaded | - | - | 389 | 394 | 394 | 3 |
| mark:assistant | - | - | 390 | 394 | 394 | 3 |
| mark:remote | - | - | 392 | 397 | 397 | 3 |
| mark:startupFiles | - | - | 394 | 399 | 399 | 3 |
| mark:ready | - | - | 394 | 399 | 399 | 3 |
| mark:paint.firstAfterStartup | - | - | 427 | 432 | 432 | 3 |
| span:draw.createDevice | - | - | 217 | 220 | 220 | 3 |
| span:js.eval | - | - | 78.9 | 79.2 | 79.2 | 3 |
| span:draw.record | - | - | 37.8 | 38.3 | 38.3 | 3 |
| span:draw.flush | - | - | 15.6 | 15.9 | 15.9 | 3 |
| span:icu.graphemeBoundaries | - | - | 9.83 | 9.87 | 9.87 | 3 |
| span:draw.present | - | - | 3.57 | 4.05 | 4.05 | 3 |
| span:js.host | - | - | 2.83 | 3.03 | 3.03 | 3 |
| span:init.fonts | - | - | 1.65 | 1.74 | 1.74 | 3 |

#### P3.txt.10k — 10000 行の .txt を指定して起動

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2.1% / 中 7.5% / 後 1.8%、隠れた描画なし（6 件）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.58 | 0.61 | 0.61 | 3 |
| spawnToReadySeenOutside | - | - | 414 | 417 | 417 | 3 |
| open.findFile | - | - | 21.6 | 21.8 | 21.8 | 3 |
| open.toFirstDrawn | - | - | 55.1 | 56.9 | 56.9 | 3 |
| mark:wWinMain | - | - | 10.8 | 10.9 | 10.9 | 3 |
| mark:ole | - | - | 14.5 | 14.9 | 14.9 | 3 |
| mark:appUserModelId | - | - | 14.5 | 14.9 | 14.9 | 3 |
| mark:editor | - | - | 23.7 | 24.6 | 24.6 | 3 |
| mark:theme | - | - | 34.4 | 35.4 | 35.4 | 3 |
| mark:renderer | - | - | 36.0 | 37.3 | 37.3 | 3 |
| mark:window | - | - | 39.4 | 41.7 | 41.7 | 3 |
| mark:showWindow | - | - | 45.5 | 47.7 | 47.7 | 3 |
| mark:tsf | - | - | 50.2 | 52.3 | 52.3 | 3 |
| mark:beforeWebView2 | - | - | 54.0 | 56.6 | 56.6 | 3 |
| mark:webview2.environment | - | - | 58.5 | 62.3 | 62.3 | 3 |
| mark:webview2.startCalled | - | - | 61.4 | 65.9 | 65.9 | 3 |
| mark:paint.first | - | - | 304 | 307 | 307 | 3 |
| mark:webview2.controller | - | - | 314 | 321 | 321 | 3 |
| mark:webview2.ready | - | - | 370 | 375 | 375 | 3 |
| mark:js.load ai-presets.js | - | - | 372 | 377 | 377 | 3 |
| mark:js.load c-family.js | - | - | 377 | 385 | 385 | 3 |
| mark:js.load grep.js | - | - | 378 | 386 | 386 | 3 |
| mark:js.load markdown.js | - | - | 385 | 390 | 390 | 3 |
| mark:js.load project-types.js | - | - | 387 | 391 | 391 | 3 |
| mark:js.loaded | - | - | 387 | 391 | 391 | 3 |
| mark:assistant | - | - | 388 | 392 | 392 | 3 |
| mark:remote | - | - | 390 | 394 | 394 | 3 |
| mark:startupFiles | - | - | 412 | 416 | 416 | 3 |
| mark:ready | - | - | 412 | 416 | 416 | 3 |
| mark:paint.firstAfterStartup | - | - | 445 | 448 | 448 | 3 |
| span:draw.createDevice | - | - | 216 | 217 | 217 | 3 |
| span:js.eval | - | - | 80.0 | 81.2 | 81.2 | 3 |
| span:draw.record | - | - | 37.6 | 39.1 | 39.1 | 3 |
| span:icu.graphemeBoundaries | - | - | 26.3 | 26.3 | 26.3 | 3 |
| span:draw.flush | - | - | 15.2 | 15.5 | 15.5 | 3 |
| span:draw.present | - | - | 4.23 | 4.25 | 4.25 | 3 |
| span:js.host | - | - | 2.95 | 3.00 | 3.00 | 3 |
| span:file.decode | - | - | 1.83 | 1.85 | 1.85 | 3 |
| span:init.fonts | - | - | 1.75 | 1.79 | 1.79 | 3 |
| span:startup.findFile | - | - | 0.97 | 1.04 | 1.04 | 3 |
| span:file.read | - | - | 0.58 | 0.59 | 0.59 | 3 |

#### P3.txt.100k — 100000 行の .txt を指定して起動

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.4% / 中 5.6% / 後 2.4%、隠れた描画なし（6 件）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.58 | 0.58 | 0.58 | 3 |
| spawnToReadySeenOutside | - | - | 613 | 614 | 614 | 3 |
| open.findFile | - | - | 216 | 218 | 218 | 3 |
| open.toFirstDrawn | - | - | 253 | 257 | 257 | 3 |
| mark:wWinMain | - | - | 10.5 | 10.8 | 10.8 | 3 |
| mark:ole | - | - | 14.4 | 14.6 | 14.6 | 3 |
| mark:appUserModelId | - | - | 14.4 | 14.7 | 14.7 | 3 |
| mark:editor | - | - | 23.9 | 24.0 | 24.0 | 3 |
| mark:theme | - | - | 34.4 | 34.8 | 34.8 | 3 |
| mark:renderer | - | - | 36.1 | 36.4 | 36.4 | 3 |
| mark:window | - | - | 39.7 | 39.7 | 39.7 | 3 |
| mark:showWindow | - | - | 45.7 | 45.9 | 45.9 | 3 |
| mark:tsf | - | - | 50.3 | 51.2 | 51.2 | 3 |
| mark:beforeWebView2 | - | - | 54.7 | 55.3 | 55.3 | 3 |
| mark:webview2.environment | - | - | 59.1 | 60.2 | 60.2 | 3 |
| mark:webview2.startCalled | - | - | 62.5 | 63.5 | 63.5 | 3 |
| mark:paint.first | - | - | 311 | 311 | 311 | 3 |
| mark:webview2.controller | - | - | 323 | 323 | 323 | 3 |
| mark:webview2.ready | - | - | 374 | 375 | 375 | 3 |
| mark:js.load ai-presets.js | - | - | 378 | 380 | 380 | 3 |
| mark:js.load c-family.js | - | - | 383 | 385 | 385 | 3 |
| mark:js.load grep.js | - | - | 385 | 386 | 386 | 3 |
| mark:js.load markdown.js | - | - | 389 | 390 | 390 | 3 |
| mark:js.load project-types.js | - | - | 391 | 391 | 391 | 3 |
| mark:js.loaded | - | - | 391 | 391 | 391 | 3 |
| mark:assistant | - | - | 391 | 392 | 392 | 3 |
| mark:remote | - | - | 394 | 394 | 394 | 3 |
| mark:startupFiles | - | - | 610 | 612 | 612 | 3 |
| mark:ready | - | - | 610 | 612 | 612 | 3 |
| mark:paint.firstAfterStartup | - | - | 647 | 650 | 650 | 3 |
| span:draw.createDevice | - | - | 222 | 222 | 222 | 3 |
| span:icu.graphemeBoundaries | - | - | 193 | 195 | 195 | 3 |
| span:js.eval | - | - | 76.8 | 83.9 | 83.9 | 3 |
| span:draw.record | - | - | 37.9 | 38.7 | 38.7 | 3 |
| span:file.decode | - | - | 18.4 | 18.5 | 18.5 | 3 |
| span:draw.flush | - | - | 15.8 | 16.4 | 16.4 | 3 |
| span:startup.findFile | - | - | 7.44 | 7.50 | 7.50 | 3 |
| span:file.read | - | - | 5.41 | 5.47 | 5.47 | 3 |
| span:buffer.lineCount | - | - | 4.65 | 4.72 | 4.72 | 3 |
| span:draw.present | - | - | 3.62 | 3.64 | 3.64 | 3 |
| span:js.host | - | - | 2.92 | 2.97 | 2.97 | 3 |
| span:init.fonts | - | - | 1.53 | 1.64 | 1.64 | 3 |

<!-- perf:end P3 -->

## P4 大きいファイルでの操作

<!-- perf:begin P4 -->

#### P4.js（.js の操作）

| 操作（打鍵→描き始めの中央値 ms。括弧は自分の時間が最も大きい区間） | P4.js.1k | P4.js.10k | P4.js.100k |
|---|---:|---:|---:|
| 挿入@先頭 | 0.77（draw.present 10.4） | 5.23（draw.present 5.80） | 49.4（icu.graphemeBoundaries 45.2） |
| 削除@先頭 | 0.78（draw.present 10.3） | 5.30（draw.present 5.46） | 61.2（icu.graphemeBoundaries 58.1） |
| C-f@先頭 | 0.26（draw.present 11.3） | 0.35（draw.present 11.1） | 1.02（draw.present 9.08） |
| C-n@先頭 | 0.27（draw.present 11.1） | 0.35（draw.present 11.1） | 1.03（draw.present 9.51） |
| C-v | 0.40（draw.present 10.9） | 0.44（draw.present 10.7） | 2.68（draw.record 5.69） |
| M->（初回） | 1.37（draw.present 12.1） | 21.2（highlight 18.7） | 249（highlight 220） |
| M-< | 0.38（draw.present 10.4） | 0.54（draw.present 10.2） | 2.13（draw.record 5.41） |
| 挿入@末尾 | 0.72（draw.present 13.2） | 5.73（draw.present 8.34） | 58.8（icu.graphemeBoundaries 47.1） |
| 削除@末尾 | 0.72（draw.present 13.1） | 5.75（draw.present 7.99） | 60.7（icu.graphemeBoundaries 49.1） |
| 挿入@中ほど | 0.73（draw.present 10.7） | 5.48（draw.present 5.95） | 55.1（icu.graphemeBoundaries 47.9） |
| 削除@中ほど | 0.77（draw.present 10.5） | 5.49（draw.present 5.43） | 53.3（icu.graphemeBoundaries 46.3） |
| C-n@中ほど | 0.33（draw.present 10.8） | 0.72（draw.present 10.3） | 4.91（draw.present 5.63） |
| C-x u（挿入の取り消し） | 0.55（draw.present 9.89） | 3.22（draw.present 7.46） | 27.7（icu.graphemeBoundaries 22.1） |
| C-s（開始） | 0.28（draw.present 11.0） | 0.33（draw.present 11.1） | 0.88（draw.present 9.04） |
| C-s の 1 字（末尾の ZZEND を探す） | 0.72（draw.present 13.8） | 5.95（draw.present 8.44） | 60.0（search.graphemes 51.0） |

- P4.js.1k 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2.5% / 中 5% / 後 1.4%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（134 件）
- P4.js.10k 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.1% / 中 4.4% / 後 2.7%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（134 件）
- P4.js.100k 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 0.9% / 中 5.5% / 後 4.2%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（134 件）

#### P4.longline（長い）

| 操作（打鍵→描き始めの中央値 ms。括弧は自分の時間が最も大きい区間） | P4.longline.10k | P4.longline.100k | P4.longline.1m |
|---|---:|---:|---:|
| 挿入@行頭 | 0.37（draw.present 13.5） | 2.53（draw.present 11.9） | 21.4（icu.graphemeBoundaries 19.9） |
| 削除@行頭 | 0.43（draw.present 13.4） | 2.45（draw.present 11.6） | 21.1（icu.graphemeBoundaries 19.6） |
| C-f@行頭 | 0.21（draw.present 13.6） | 0.24（draw.present 13.8） | 0.46（draw.present 13.5） |
| C-e | 0.22（draw.present 14.3） | 0.31（draw.present 11.9） | 1.50（draw.record 22.5） |
| 挿入@行末 | 0.41（draw.present 14.3） | 2.25（draw.present 10.6） | 22.0（draw.record 22.5） |
| 削除@行末 | 0.39（draw.present 14.3） | 2.45（draw.present 9.85） | 22.1（draw.record 22.4） |
| C-b@行末 | 0.22（draw.present 14.1） | 0.34（draw.present 11.8） | 1.51（draw.record 23.0） |

- P4.longline.10k 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2.7% / 中 5.1% / 後 3.1%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（47 件）
- P4.longline.100k 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.2% / 中 6% / 後 1.7%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（47 件）
- P4.longline.1m 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 0.9% / 中 6.3% / 後 1.2%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（47 件）

#### P4.replace（全置換:）

| 操作（打鍵→描き始めの中央値 ms。括弧は自分の時間が最も大きい区間） | P4.replace.1k-100 | P4.replace.10k-10 | P4.replace.10k-100 | P4.replace.10k-1000 | P4.replace.100k-10 | P4.replace.100k-100 |
|---|---:|---:|---:|---:|---:|---:|
| 全置換（!） | 559（icu.graphemeBoundaries 352） | 622（icu.graphemeBoundaries 363） | 6264（icu.graphemeBoundaries 3876） | 58869（icu.graphemeBoundaries 36719） | 6926（icu.graphemeBoundaries 3984） | 60114（icu.graphemeBoundaries 36973） |
| C-x u（全置換の取り消し） | 350（icu.graphemeBoundaries 345） | 378（icu.graphemeBoundaries 368） | 4070（icu.graphemeBoundaries 3989） | 37473（icu.graphemeBoundaries 36704） | 4169（icu.graphemeBoundaries 4081） | 37983（icu.graphemeBoundaries 37180） |

- P4.replace.1k-100 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 4.5% / 中 6.3% / 後 2.6%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（2 件）
- P4.replace.10k-10 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2.2% / 中 5.3% / 後 1.8%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（2 件）
- P4.replace.10k-100 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.5% / 中 4.6% / 後 2.4%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（2 件）
- P4.replace.10k-1000 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.3% / 中 4.1% / 後 4.3%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（2 件）
- P4.replace.100k-10 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.8% / 中 5% / 後 4.6%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（2 件）
- P4.replace.100k-100 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 6.2% / 中 4.8% / 後 3.1%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（2 件）

#### P4.txt（.txt の操作）

| 操作（打鍵→描き始めの中央値 ms。括弧は自分の時間が最も大きい区間） | P4.txt.1k | P4.txt.10k | P4.txt.100k |
|---|---:|---:|---:|
| 挿入@先頭 | 2.23（draw.record 29.0） | 19.8（draw.record 29.6） | 196（icu.graphemeBoundaries 185） |
| 削除@先頭 | 2.11（draw.record 28.8） | 20.4（draw.record 29.5） | 206（icu.graphemeBoundaries 196） |
| C-f@先頭 | 0.25（draw.record 29.1） | 0.44（draw.record 29.1） | 3.52（draw.record 31.8） |
| C-n@先頭 | 0.27（draw.record 28.9） | 0.47（draw.record 29.4） | 3.45（draw.record 28.6） |
| C-v | 0.30（draw.record 29.3） | 0.57（draw.record 33.5） | 3.24（draw.record 28.7） |
| M->（初回） | 0.64（draw.record 21.4） | 2.66（draw.record 13.1） | 24.7（buffer.lineOf 18.6） |
| M-< | 0.27（draw.record 29.4） | 1.14（draw.record 42.3） | 8.27（draw.record 28.5） |
| 挿入@末尾 | 2.40（draw.record 12.5） | 21.4（icu.graphemeBoundaries 17.9） | 240（icu.graphemeBoundaries 203） |
| 削除@末尾 | 2.48（draw.record 12.6） | 22.3（icu.graphemeBoundaries 18.7） | 242（icu.graphemeBoundaries 205） |
| 挿入@中ほど | 2.30（draw.record 28.7） | 20.8（draw.record 29.8） | 218（icu.graphemeBoundaries 194） |
| 削除@中ほど | 2.59（draw.record 32.3） | 21.5（draw.record 29.4） | 278（icu.graphemeBoundaries 254） |
| C-n@中ほど | 0.39（draw.record 29.5） | 1.87（draw.record 30.0） | 17.9（draw.record 28.9） |
| C-x u（挿入の取り消し） | 1.37（draw.record 29.9） | 10.8（draw.record 29.3） | 109（icu.graphemeBoundaries 90.8） |
| C-s（開始） | 0.31（draw.record 36.4） | 0.55（draw.record 36.0） | 3.27（draw.record 29.2） |
| C-s の 1 字（末尾の ZZEND を探す） | 2.20（draw.record 14.4） | 32.7（search.graphemes 20.7） | 275（search.graphemes 242） |

- P4.txt.1k 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2% / 中 5.2% / 後 3.7%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（134 件）
- P4.txt.10k 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2.5% / 中 4.5% / 後 1%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（134 件）
- P4.txt.100k 測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2.6% / 中 4.4% / 後 3.6%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（134 件）

<!-- perf:end P4 -->

## P5 軽さ

<!-- perf:begin P5 -->

#### P5.empty — 空の起動の後のメモリ・待機中の CPU・JS の往復

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2% / 中 2.7% / 後 2.8%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（0 件）

| 指標 | n | 中央値 | p95 | 最大 | 単位 |
|---|---:|---:|---:|---:|---|
| memory/nem.privateWorkingSet | 1 | 14.2 | 14.2 | 14.2 | MB |
| memory/webview2.privateWorkingSet | 1 | 63.6 | 63.6 | 63.6 | MB |
| memory/total.privateWorkingSet | 1 | 77.8 | 77.8 | 77.8 | MB |
| memory/nem.commit | 1 | 67.0 | 67.0 | 67.0 | MB |
| memory/webview2.commit | 1 | 133 | 133 | 133 | MB |
| memory/total.commit | 1 | 200 | 200 | 200 | MB |
| memory/nem.workingSet | 1 | 61.3 | 61.3 | 61.3 | MB |
| memory/webview2.workingSet | 1 | 280 | 280 | 280 | MB |
| memory/total.workingSet | 1 | 341 | 341 | 341 | MB |
| memory/webview2.processes | 1 | 6.00 | 6.00 | 6.00 | count |
| idle/nem.cpuMsPer10s | 1 | 0.00 | 0.00 | 0.00 | ms |
| idle/webview2.cpuMsPer10s | 1 | 46.9 | 46.9 | 46.9 | ms |
| idle/nem.megaCyclesPer10s | 1 | 22.5 | 22.5 | 22.5 | Mcycles |
| idle/webview2.megaCyclesPer10s | 1 | 73.6 | 73.6 | 73.6 | Mcycles |
| idle/count:msg.0xC39F | 1 | 1.00 | 1.00 | 1.00 | count |
| jsbench/js.hostToV8 | 200 | 0.25 | 0.32 | 0.61 | ms |
| jsbench/js.v8ToHost | 5 | 0.12 | 0.18 | 0.18 | ms |

#### P5.js1k — 1000 行の .js を開いた後（末尾まで送って戻る）のメモリ・待機中の CPU

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.5% / 中 2.8% / 後 3.1%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（0 件）

| 指標 | n | 中央値 | p95 | 最大 | 単位 |
|---|---:|---:|---:|---:|---|
| memory/nem.privateWorkingSet | 1 | 14.9 | 14.9 | 14.9 | MB |
| memory/webview2.privateWorkingSet | 1 | 60.8 | 60.8 | 60.8 | MB |
| memory/total.privateWorkingSet | 1 | 75.6 | 75.6 | 75.6 | MB |
| memory/nem.commit | 1 | 65.4 | 65.4 | 65.4 | MB |
| memory/webview2.commit | 1 | 129 | 129 | 129 | MB |
| memory/total.commit | 1 | 194 | 194 | 194 | MB |
| memory/nem.workingSet | 1 | 62.3 | 62.3 | 62.3 | MB |
| memory/webview2.workingSet | 1 | 277 | 277 | 277 | MB |
| memory/total.workingSet | 1 | 339 | 339 | 339 | MB |
| memory/webview2.processes | 1 | 6.00 | 6.00 | 6.00 | count |
| idle/nem.cpuMsPer10s | 1 | 15.6 | 15.6 | 15.6 | ms |
| idle/webview2.cpuMsPer10s | 1 | 0.00 | 0.00 | 0.00 | ms |
| idle/nem.megaCyclesPer10s | 1 | 21.0 | 21.0 | 21.0 | Mcycles |
| idle/webview2.megaCyclesPer10s | 1 | 46.9 | 46.9 | 46.9 | Mcycles |
| idle/count:msg.0xC39F | 1 | 1.00 | 1.00 | 1.00 | count |

#### P5.js100k — 10 万行の .js を開いた後（末尾まで送って戻る）のメモリ・待機中の CPU

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2.6% / 中 3.4% / 後 3.1%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（0 件）

| 指標 | n | 中央値 | p95 | 最大 | 単位 |
|---|---:|---:|---:|---:|---|
| memory/nem.privateWorkingSet | 1 | 53.3 | 53.3 | 53.3 | MB |
| memory/webview2.privateWorkingSet | 1 | 60.9 | 60.9 | 60.9 | MB |
| memory/total.privateWorkingSet | 1 | 114 | 114 | 114 | MB |
| memory/nem.commit | 1 | 105 | 105 | 105 | MB |
| memory/webview2.commit | 1 | 130 | 130 | 130 | MB |
| memory/total.commit | 1 | 235 | 235 | 235 | MB |
| memory/nem.workingSet | 1 | 101 | 101 | 101 | MB |
| memory/webview2.workingSet | 1 | 277 | 277 | 277 | MB |
| memory/total.workingSet | 1 | 378 | 378 | 378 | MB |
| memory/webview2.processes | 1 | 6.00 | 6.00 | 6.00 | count |
| idle/nem.cpuMsPer10s | 1 | 0.00 | 0.00 | 0.00 | ms |
| idle/webview2.cpuMsPer10s | 1 | 7.81 | 7.81 | 7.81 | ms |
| idle/nem.megaCyclesPer10s | 1 | 22.9 | 22.9 | 22.9 | Mcycles |
| idle/webview2.megaCyclesPer10s | 1 | 91.5 | 91.5 | 91.5 | Mcycles |
| idle/count:msg.0xC39F | 1 | 1.00 | 1.00 | 1.00 | count |

#### P5.size — exe と配置物の大きさ

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 3.7% / 中 6.2% / 後 5%、隠れた描画なし（0 件）

| 指標 | n | 中央値 | p95 | 最大 | 最小 | 単位 |
|---|---:|---:|---:|---:|---:|---|
| size/nem.exe | 1 | 2727 | 2727 | 2727 | 2727 | KB |
| size/nem-mcp.exe | 1 | 91.5 | 91.5 | 91.5 | 91.5 | KB |
| size/nem-agent.exe | 1 | 2053 | 2053 | 2053 | 2053 | KB |
| size/nem-resources(modes) | 1 | 36.5 | 36.5 | 36.5 | 36.5 | KB |
| size/installedTotal | 1 | 4908 | 4908 | 4908 | 4908 | KB |

#### P5.txt100k — 10 万行の .txt を開いた後（末尾まで送って戻る）のメモリ・待機中の CPU

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.1% / 中 2.6% / 後 1%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（0 件）

| 指標 | n | 中央値 | p95 | 最大 | 単位 |
|---|---:|---:|---:|---:|---|
| memory/nem.privateWorkingSet | 1 | 122 | 122 | 122 | MB |
| memory/webview2.privateWorkingSet | 1 | 60.6 | 60.6 | 60.6 | MB |
| memory/total.privateWorkingSet | 1 | 183 | 183 | 183 | MB |
| memory/nem.commit | 1 | 174 | 174 | 174 | MB |
| memory/webview2.commit | 1 | 130 | 130 | 130 | MB |
| memory/total.commit | 1 | 304 | 304 | 304 | MB |
| memory/nem.workingSet | 1 | 169 | 169 | 169 | MB |
| memory/webview2.workingSet | 1 | 276 | 276 | 276 | MB |
| memory/total.workingSet | 1 | 446 | 446 | 446 | MB |
| memory/webview2.processes | 1 | 6.00 | 6.00 | 6.00 | count |
| idle/nem.cpuMsPer10s | 1 | 0.00 | 0.00 | 0.00 | ms |
| idle/webview2.cpuMsPer10s | 1 | 7.81 | 7.81 | 7.81 | ms |
| idle/nem.megaCyclesPer10s | 1 | 21.3 | 21.3 | 21.3 | Mcycles |
| idle/webview2.megaCyclesPer10s | 1 | 48.9 | 48.9 | 48.9 | Mcycles |
| idle/count:msg.0xC39F | 1 | 1.00 | 1.00 | 1.00 | count |

<!-- perf:end P5 -->

## P6 測定器の確からしさ

2026-11-30 の測定（表は下）。

| 確かめたこと | 結果 |
|---|---|
| 同じ場面を続けて測ったときのばらつき | 「→描き始め」の中央値は 1 回目と 2 回目で C-f 0.26／0.25、文字の入力 0.57／0.58、C-n 0.26／0.24 ms（差 0.02 ms 以内）。p95 の差は 0.03 ms 以内 |
| 既知の待ちが正しく出る | 描き始めの前に 50 ms の待ちを入れると、区間 `perf.testDelay` の中央値は 50.0 ms、「→描き始め」は 0.25 → 50.3 ms（+50.0 ms）。測定器の時刻と区間の割り振りは合っている |
| 計測の有効と無効の差（外の時計だけで比べる） | 起動（起こしてから `nem.ready` を外から見るまで）は無効 446／有効 445 ms、C-f 1000 打の束は 134／132 ms。どちらも差は繰り返しの幅（±15 ms ほど）より小さく、影響は見えない |
| 計測のときだけ足す `Flush` の影響 | 「→描き始め」は変わらない（`Flush` は描き始めの後）。描き終わりへの影響は、この回は画面が隠れていたため**未確認** |

この回の描画はすべて Direct2D が「隠れている」と答えた（直前の利用者の入力が 9 分以上前で、画面の消灯の設定は 5 分。ロックはしていなかった。消灯が原因とみる）。**描き終わりの時間と `draw.*` の区間は、画面が見えている状態では確かめていない。**

<!-- perf:begin P6 -->

#### P6.delay50 — 描き始めの前に既知の待ち 50 ms を入れる（NEM_PERF_TEST_DELAY_MS=50）

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2.5% / 中 4.8% / 後 2.9%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（180 件）

| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| C-f | 60 | 0.07 | 50.2 | 50.4 | 51.6 | 79.4 | 97.6 | 102 | perf.testDelay 50.0、draw.record 28.5、draw.present 0.33、draw.flush 0.25 |
| type | 60 | 0.40 | 50.5 | 50.9 | 50.9 | 79.8 | 92.2 | 97.7 | perf.testDelay 50.0、draw.record 28.3、draw.flush 1.38、icu.graphemeBoundaries 0.35 |
| C-n | 60 | 0.08 | 50.3 | 50.3 | 50.8 | 79.8 | 94.7 | 101 | perf.testDelay 50.0、draw.record 27.4、draw.flush 1.44、draw.present 0.37 |

#### P6.noflush — 計測のときだけ足している Flush を外す（NEM_PERF_NO_FLUSH=1。描き終わりの時間が変わらないかを見る）

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.6% / 中 5.2% / 後 2%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（180 件）

| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| C-f | 60 | 0.07 | 0.23 | 0.38 | 0.50 | 29.6 | 45.5 | 49.8 | draw.record 28.8、draw.present 0.59 |
| type | 60 | 0.56 | 0.74 | 0.98 | 3.11 | 36.5 | 45.0 | 49.2 | draw.record 34.0、draw.present 1.75、icu.graphemeBoundaries 0.50 |
| C-n | 60 | 0.07 | 0.24 | 0.28 | 0.30 | 28.7 | 40.3 | 45.7 | draw.record 26.7、draw.present 1.68 |

#### P6.overhead — 計測の有効（on）と無効（off）を外の時計で比べる（2000 行の .js、C-f 1000 打の束）

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 3.8% / 中 6.7% / 後 3.1%、隠れた描画なし（0 件）

| 指標 | n | 中央値 | p95 | 最大 | 最小 | 単位 |
|---|---:|---:|---:|---:|---:|---|
| off/spawnToReadySeenOutside | 7 | 398 | 595 | 595 | 382 | ms |
| off/burstToWindowClosed | 7 | 77.6 | 118 | 118 | 73.6 | ms |
| on/spawnToReadySeenOutside | 7 | 400 | 408 | 408 | 390 | ms |
| on/burstToWindowClosed | 7 | 94.7 | 119 | 119 | 75.4 | ms |

#### P6.repeatA — 同じ場面の 1 回目（200 行の .txt）

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 2.7% / 中 4.7% / 後 2.7%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（180 件）

| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| C-f | 60 | 0.07 | 0.24 | 0.44 | 0.66 | 29.8 | 36.8 | 45.5 | draw.record 29.0、draw.present 0.33、draw.flush 0.26 |
| type | 60 | 0.41 | 0.58 | 1.15 | 2.58 | 30.2 | 45.1 | 46.0 | draw.record 28.9、draw.flush 1.41、icu.graphemeBoundaries 0.35、draw.present 0.32 |
| C-n | 60 | 0.08 | 0.24 | 0.45 | 0.88 | 29.0 | 42.7 | 50.8 | draw.record 27.0、draw.flush 1.38、draw.present 0.30 |

#### P6.repeatB — 同じ場面の 2 回目（ばらつきを見る）

測定: 2026-11-30 17:48、commit 4ad48f1、Release、CPU 前 1.5% / 中 5.2% / 後 0.8%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（180 件）

| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| C-f | 60 | 0.07 | 0.25 | 0.41 | 0.52 | 29.7 | 43.9 | 50.7 | draw.record 28.9、draw.present 0.33、draw.flush 0.26 |
| type | 60 | 0.43 | 0.58 | 0.96 | 2.91 | 30.3 | 48.8 | 50.0 | draw.record 28.9、draw.flush 1.39、icu.graphemeBoundaries 0.39、draw.present 0.32 |
| C-n | 60 | 0.09 | 0.28 | 0.35 | 1.14 | 30.0 | 46.6 | 50.1 | draw.record 27.9、draw.flush 1.42、draw.present 0.32 |

<!-- perf:end P6 -->
