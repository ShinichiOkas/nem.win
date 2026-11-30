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
<!-- perf:end compare -->

## P1 起動

<!-- perf:begin P1 -->

#### P1.empty — 空の起動

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 2.7% / 中 9.1% / 後 1.7%、**画面が隠れた描画 30 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | 25.8 | 5 | 0.67 | 0.85 | 0.85 | 10 |
| spawnToReadySeenOutside | 517 | 5 | 437 | 457 | 457 | 10 |
| mark:wWinMain | 19.2 | 5 | 10.8 | 11.5 | 11.5 | 10 |
| mark:ole | 23.4 | 5 | 14.9 | 16.2 | 16.2 | 10 |
| mark:appUserModelId | 23.4 | 5 | 14.9 | 16.2 | 16.2 | 10 |
| mark:editor | 32.9 | 5 | 24.6 | 25.7 | 25.7 | 10 |
| mark:theme | 43.6 | 5 | 35.2 | 36.7 | 36.7 | 10 |
| mark:renderer | 45.5 | 5 | 36.8 | 38.6 | 38.6 | 10 |
| mark:window | 48.5 | 5 | 40.1 | 42.2 | 42.2 | 10 |
| mark:showWindow | 53.9 | 5 | 45.8 | 48.9 | 48.9 | 10 |
| mark:tsf | 59.5 | 5 | 51.3 | 53.8 | 53.8 | 10 |
| mark:beforeWebView2 | 63.7 | 5 | 55.2 | 58.3 | 58.3 | 10 |
| mark:webview2.environment | 70.2 | 5 | 61.2 | 64.0 | 64.0 | 10 |
| mark:webview2.startCalled | 74.9 | 5 | 65.4 | 68.9 | 68.9 | 10 |
| mark:paint.first | 382 | 5 | 368 | 372 | 372 | 10 |
| mark:webview2.controller | 400 | 5 | 382 | 394 | 394 | 10 |
| mark:webview2.ready | 447 | 5 | 413 | 437 | 437 | 10 |
| mark:js.load ai-presets.js | 449 | 5 | 418 | 439 | 439 | 10 |
| mark:js.load c-family.js | 458 | 5 | 424 | 443 | 443 | 10 |
| mark:js.load grep.js | 462 | 5 | 425 | 445 | 445 | 10 |
| mark:js.load markdown.js | 483 | 5 | 430 | 450 | 450 | 10 |
| mark:js.load project-types.js | 486 | 5 | 432 | 452 | 452 | 10 |
| mark:js.loaded | 487 | 5 | 432 | 452 | 452 | 10 |
| mark:assistant | 487 | 5 | 433 | 453 | 453 | 10 |
| mark:remote | 490 | 5 | 436 | 455 | 455 | 10 |
| mark:ready | 490 | 5 | 436 | 455 | 455 | 10 |
| mark:paint.firstAfterStartup | 529 | 5 | 479 | 495 | 495 | 10 |
| span:draw.createDevice | 275 | 5 | 275 | 279 | 279 | 10 |
| span:js.eval | 79.6 | 5 | 62.5 | 81.1 | 81.1 | 10 |
| span:draw.present | 39.6 | 5 | 43.4 | 50.7 | 50.7 | 10 |
| span:draw.flush | 18.1 | 5 | 18.0 | 19.0 | 19.0 | 10 |
| span:icu.graphemeBoundaries | 8.01 | 5 | 8.04 | 8.28 | 8.28 | 10 |
| span:draw.record | 8.54 | 5 | 7.50 | 8.09 | 8.09 | 10 |
| span:js.host | 3.09 | 5 | 2.78 | 3.40 | 3.40 | 10 |
| span:init.fonts | 1.65 | 5 | 1.55 | 1.91 | 1.91 | 10 |

#### P1.file — ファイルを指定した起動（200 行の .js。色付けあり）

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.4% / 中 9.3% / 後 2.6%、**画面が隠れた描画 30 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | 25.7 | 5 | 0.71 | 0.81 | 0.81 | 10 |
| spawnToReadySeenOutside | 508 | 5 | 442 | 485 | 485 | 10 |
| open.findFile | 0.50 | 5 | 0.52 | 0.58 | 0.58 | 10 |
| open.toFirstDrawn | 48.4 | 5 | 46.2 | 51.2 | 51.2 | 10 |
| mark:wWinMain | 20.1 | 5 | 10.9 | 32.3 | 32.3 | 10 |
| mark:ole | 23.9 | 5 | 15.0 | 46.1 | 46.1 | 10 |
| mark:appUserModelId | 23.9 | 5 | 15.1 | 46.1 | 46.1 | 10 |
| mark:editor | 33.4 | 5 | 24.5 | 55.7 | 55.7 | 10 |
| mark:theme | 44.1 | 5 | 35.8 | 66.2 | 66.2 | 10 |
| mark:renderer | 45.8 | 5 | 37.5 | 67.9 | 67.9 | 10 |
| mark:window | 49.3 | 5 | 40.8 | 71.6 | 71.6 | 10 |
| mark:showWindow | 55.5 | 5 | 47.2 | 77.2 | 77.2 | 10 |
| mark:tsf | 60.5 | 5 | 52.6 | 82.2 | 82.2 | 10 |
| mark:beforeWebView2 | 65.5 | 5 | 56.5 | 86.6 | 86.6 | 10 |
| mark:webview2.environment | 71.6 | 5 | 61.8 | 93.7 | 93.7 | 10 |
| mark:webview2.startCalled | 75.7 | 5 | 66.0 | 97.4 | 97.4 | 10 |
| mark:paint.first | 381 | 5 | 371 | 403 | 403 | 10 |
| mark:webview2.controller | 393 | 5 | 385 | 416 | 416 | 10 |
| mark:webview2.ready | 441 | 5 | 418 | 463 | 463 | 10 |
| mark:js.load ai-presets.js | 443 | 5 | 422 | 465 | 465 | 10 |
| mark:js.load c-family.js | 449 | 5 | 428 | 470 | 470 | 10 |
| mark:js.load grep.js | 451 | 5 | 430 | 471 | 471 | 10 |
| mark:js.load markdown.js | 473 | 5 | 435 | 476 | 476 | 10 |
| mark:js.load project-types.js | 476 | 5 | 437 | 481 | 481 | 10 |
| mark:js.loaded | 476 | 5 | 437 | 481 | 481 | 10 |
| mark:assistant | 476 | 5 | 437 | 481 | 481 | 10 |
| mark:remote | 479 | 5 | 441 | 484 | 484 | 10 |
| mark:startupFiles | 480 | 5 | 441 | 484 | 484 | 10 |
| mark:ready | 480 | 5 | 441 | 484 | 484 | 10 |
| mark:paint.firstAfterStartup | 532 | 5 | 487 | 526 | 526 | 10 |
| span:draw.createDevice | 274 | 5 | 276 | 298 | 298 | 10 |
| span:js.eval | 70.9 | 5 | 63.8 | 89.2 | 89.2 | 10 |
| span:draw.present | 43.2 | 5 | 39.7 | 45.8 | 45.8 | 10 |
| span:draw.flush | 17.5 | 5 | 17.4 | 19.5 | 19.5 | 10 |
| span:draw.record | 12.6 | 5 | 12.9 | 15.7 | 15.7 | 10 |
| span:icu.graphemeBoundaries | 8.16 | 5 | 8.28 | 8.50 | 8.50 | 10 |
| span:js.host | 3.04 | 5 | 3.33 | 3.72 | 3.72 | 10 |
| span:init.fonts | 1.58 | 5 | 1.59 | 1.78 | 1.78 | 10 |
| span:highlight | 0.62 | 5 | 0.63 | 0.68 | 0.68 | 10 |

<!-- perf:end P1 -->

## P2 打鍵から描画まで（小さいファイル）

<!-- perf:begin P2 -->

#### P2.js — 200 行の .js での打鍵

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 3.8% / 中 2.4% / 後 0.9%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 368 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）、1 打で 2 回以上描いた打鍵 55 件、打鍵の処理の途中に配られた打鍵のメッセージ 40 件

| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| type | 60 | 0.17 | 0.89 | 1.11 | 1.19 | - | - | - | buffer.lineCount 0.38、buffer.lineStartOfLine 0.11、icu.graphemeBoundaries 0.10 |
| DEL | 40 | 0.17 | 0.88 | 1.19 | 1.23 | - | - | - | buffer.lineCount 0.38、buffer.lineStartOfLine 0.12 |
| C-f | 60 | 0.08 | 0.79 | 0.96 | 1.17 | - | - | - | buffer.lineCount 0.38、buffer.lineStartOfLine 0.12 |
| C-n | 60 | 0.09 | 0.78 | 0.95 | 1.15 | - | - | - | buffer.lineCount 0.38、buffer.lineStartOfLine 0.12 |
| C-e | 40 | 0.08 | 0.67 | 0.83 | 1.03 | - | - | - | buffer.lineCount 0.29、buffer.lineStartOfLine 0.11 |
| RET | 20 | 3.86 | 4.50 | 5.87 | 7.08 | - | - | - | js.eval 2.54、buffer.lineCount 0.69、highlight 0.38、buffer.lineStartOfLine 0.25 |
| M-x | 20 | 0.20 | 0.85 | 1.03 | 1.11 | - | - | - | buffer.lineCount 0.32、command 0.18、buffer.lineStartOfLine 0.13 |
| M-x TAB（forw を補完） | 15 | 0.11 | 0.80 | 1.15 | 1.15 | - | - | - | buffer.lineCount 0.33、buffer.lineStartOfLine 0.14 |
| M-x TAB（空。全部の一覧） | 8 | 0.33 | 0.95 | 1.24 | 1.24 | - | - | - | buffer.lineCount 0.29、command 0.18、buffer.lineStartOfLine 0.12、icu.graphemeBoundaries 0.11 |
| C-x C-f TAB | 10 | 0.37 | 0.97 | 1.27 | 1.27 | - | - | - | command 0.33、buffer.lineCount 0.28、buffer.lineStartOfLine 0.12 |
| TAB（JS の字下げ） | 20 | 2.17 | 2.80 | 3.09 | 6.49 | - | - | - | js.eval 1.47、buffer.lineCount 0.63、buffer.lineStartOfLine 0.26、paint.lineStyles 0.11 |
| 閉じ波括弧（electric の字下げ） | 15 | 2.36 | 2.95 | 3.93 | 3.93 | - | - | - | js.eval 1.60、buffer.lineCount 0.59、buffer.lineStartOfLine 0.25、paint.lineStyles 0.11 |

| 指標 | n | 中央値 | p95 | 最大 | 単位 |
|---|---:|---:|---:|---:|---|
| RET/paintsPerKey（2 回以上描いた打鍵の描画の回数） | 20 | 2.00 | 2.00 | 2.00 | count |
| TAB（JS の字下げ）/paintsPerKey（2 回以上描いた打鍵の描画の回数） | 20 | 2.00 | 2.00 | 2.00 | count |
| 閉じ波括弧（electric の字下げ）/paintsPerKey（2 回以上描いた打鍵の描画の回数） | 15 | 2.00 | 2.00 | 2.00 | count |

#### P2.txt — 200 行の .txt での打鍵

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.7% / 中 3.3% / 後 5.4%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 333 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| type | 60 | 0.43 | 0.59 | 0.79 | 0.91 | - | - | - | icu.graphemeBoundaries 0.36 |
| DEL | 40 | 0.41 | 0.58 | 0.81 | 0.99 | - | - | - | icu.graphemeBoundaries 0.34 |
| C-f | 60 | 0.07 | 0.23 | 0.32 | 0.49 | - | - | - |  |
| C-n | 60 | 0.09 | 0.26 | 0.32 | 0.86 | - | - | - |  |
| C-e | 40 | 0.08 | 0.26 | 0.38 | 0.43 | - | - | - |  |
| RET | 20 | 0.41 | 0.58 | 0.84 | 0.87 | - | - | - | icu.graphemeBoundaries 0.34 |
| M-x | 20 | 0.20 | 0.39 | 0.46 | 0.47 | - | - | - | command 0.18 |
| M-x TAB（forw を補完） | 15 | 0.11 | 0.28 | 0.35 | 0.35 | - | - | - |  |
| M-x TAB（空。全部の一覧） | 8 | 0.35 | 0.55 | 0.74 | 0.74 | - | - | - | command 0.21、icu.graphemeBoundaries 0.11 |
| C-x C-f TAB | 10 | 0.37 | 0.57 | 0.64 | 0.64 | - | - | - | command 0.32 |

<!-- perf:end P2 -->

## P3 大きいファイルを開いて最初に描くまで

<!-- perf:begin P3 -->

#### P3.js.1k — 1000 行の .js を指定して起動

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.8% / 中 8.1% / 後 1.4%、**画面が隠れた描画 6 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.60 | 0.61 | 0.61 | 3 |
| spawnToReadySeenOutside | - | - | 436 | 442 | 442 | 3 |
| open.findFile | - | - | 1.18 | 1.23 | 1.23 | 3 |
| open.toFirstDrawn | - | - | 51.4 | 57.7 | 57.7 | 3 |
| mark:wWinMain | - | - | 10.8 | 10.9 | 10.9 | 3 |
| mark:ole | - | - | 14.6 | 14.9 | 14.9 | 3 |
| mark:appUserModelId | - | - | 14.7 | 15.0 | 15.0 | 3 |
| mark:editor | - | - | 24.1 | 24.6 | 24.6 | 3 |
| mark:theme | - | - | 34.8 | 35.6 | 35.6 | 3 |
| mark:renderer | - | - | 36.4 | 37.4 | 37.4 | 3 |
| mark:window | - | - | 40.1 | 40.9 | 40.9 | 3 |
| mark:showWindow | - | - | 46.7 | 47.1 | 47.1 | 3 |
| mark:tsf | - | - | 51.9 | 52.5 | 52.5 | 3 |
| mark:beforeWebView2 | - | - | 56.0 | 57.4 | 57.4 | 3 |
| mark:webview2.environment | - | - | 61.9 | 63.5 | 63.5 | 3 |
| mark:webview2.startCalled | - | - | 65.8 | 67.1 | 67.1 | 3 |
| mark:paint.first | - | - | 360 | 373 | 373 | 3 |
| mark:webview2.controller | - | - | 373 | 387 | 387 | 3 |
| mark:webview2.ready | - | - | 413 | 415 | 415 | 3 |
| mark:js.load ai-presets.js | - | - | 416 | 420 | 420 | 3 |
| mark:js.load c-family.js | - | - | 422 | 426 | 426 | 3 |
| mark:js.load grep.js | - | - | 424 | 428 | 428 | 3 |
| mark:js.load markdown.js | - | - | 428 | 433 | 433 | 3 |
| mark:js.load project-types.js | - | - | 430 | 435 | 435 | 3 |
| mark:js.loaded | - | - | 430 | 435 | 435 | 3 |
| mark:assistant | - | - | 430 | 435 | 435 | 3 |
| mark:remote | - | - | 433 | 438 | 438 | 3 |
| mark:startupFiles | - | - | 434 | 440 | 440 | 3 |
| mark:ready | - | - | 434 | 440 | 440 | 3 |
| mark:paint.firstAfterStartup | - | - | 484 | 496 | 496 | 3 |
| span:draw.createDevice | - | - | 266 | 279 | 279 | 3 |
| span:js.eval | - | - | 68.5 | 70.9 | 70.9 | 3 |
| span:draw.present | - | - | 42.7 | 48.9 | 48.9 | 3 |
| span:draw.flush | - | - | 18.7 | 19.1 | 19.1 | 3 |
| span:draw.record | - | - | 13.3 | 13.6 | 13.6 | 3 |
| span:icu.graphemeBoundaries | - | - | 8.91 | 8.99 | 8.99 | 3 |
| span:js.host | - | - | 3.14 | 3.65 | 3.65 | 3 |
| span:buffer.lineCount | - | - | 2.29 | 2.51 | 2.51 | 3 |
| span:init.fonts | - | - | 1.68 | 1.73 | 1.73 | 3 |
| span:highlight | - | - | 0.67 | 0.68 | 0.68 | 3 |

#### P3.js.10k — 10000 行の .js を指定して起動

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 3.3% / 中 7.6% / 後 1.5%、**画面が隠れた描画 6 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.62 | 0.63 | 0.63 | 3 |
| spawnToReadySeenOutside | - | - | 441 | 471 | 471 | 3 |
| open.findFile | - | - | 7.39 | 8.10 | 8.10 | 3 |
| open.toFirstDrawn | - | - | 78.3 | 79.3 | 79.3 | 3 |
| mark:wWinMain | - | - | 10.7 | 11.4 | 11.4 | 3 |
| mark:ole | - | - | 14.5 | 15.7 | 15.7 | 3 |
| mark:appUserModelId | - | - | 14.5 | 15.8 | 15.8 | 3 |
| mark:editor | - | - | 24.0 | 26.0 | 26.0 | 3 |
| mark:theme | - | - | 35.1 | 36.7 | 36.7 | 3 |
| mark:renderer | - | - | 37.0 | 38.6 | 38.6 | 3 |
| mark:window | - | - | 40.3 | 42.0 | 42.0 | 3 |
| mark:showWindow | - | - | 47.0 | 48.0 | 48.0 | 3 |
| mark:tsf | - | - | 52.0 | 53.9 | 53.9 | 3 |
| mark:beforeWebView2 | - | - | 56.2 | 58.6 | 58.6 | 3 |
| mark:webview2.environment | - | - | 62.1 | 66.1 | 66.1 | 3 |
| mark:webview2.startCalled | - | - | 66.2 | 70.2 | 70.2 | 3 |
| mark:paint.first | - | - | 371 | 373 | 373 | 3 |
| mark:webview2.controller | - | - | 386 | 386 | 386 | 3 |
| mark:webview2.ready | - | - | 412 | 443 | 443 | 3 |
| mark:js.load ai-presets.js | - | - | 414 | 445 | 445 | 3 |
| mark:js.load c-family.js | - | - | 418 | 453 | 453 | 3 |
| mark:js.load grep.js | - | - | 420 | 455 | 455 | 3 |
| mark:js.load markdown.js | - | - | 427 | 459 | 459 | 3 |
| mark:js.load project-types.js | - | - | 428 | 461 | 461 | 3 |
| mark:js.loaded | - | - | 428 | 461 | 461 | 3 |
| mark:assistant | - | - | 429 | 462 | 462 | 3 |
| mark:remote | - | - | 431 | 464 | 464 | 3 |
| mark:startupFiles | - | - | 439 | 470 | 470 | 3 |
| mark:ready | - | - | 439 | 470 | 470 | 3 |
| mark:paint.firstAfterStartup | - | - | 504 | 543 | 543 | 3 |
| span:draw.createDevice | - | - | 273 | 278 | 278 | 3 |
| span:js.eval | - | - | 70.0 | 85.0 | 85.0 | 3 |
| span:draw.present | - | - | 45.5 | 49.3 | 49.3 | 3 |
| span:buffer.lineCount | - | - | 21.4 | 21.5 | 21.5 | 3 |
| span:draw.flush | - | - | 18.0 | 18.3 | 18.3 | 3 |
| span:icu.graphemeBoundaries | - | - | 14.8 | 15.1 | 15.1 | 3 |
| span:draw.record | - | - | 12.1 | 13.2 | 13.2 | 3 |
| span:js.host | - | - | 2.97 | 2.99 | 2.99 | 3 |
| span:init.fonts | - | - | 1.82 | 1.88 | 1.88 | 3 |

#### P3.js.100k — 100000 行の .js を指定して起動

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 0.9% / 中 5.4% / 後 3.2%、**画面が隠れた描画 6 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.59 | 0.73 | 0.73 | 3 |
| spawnToReadySeenOutside | - | - | 496 | 501 | 501 | 3 |
| open.findFile | - | - | 53.2 | 53.2 | 53.2 | 3 |
| open.toFirstDrawn | - | - | 317 | 318 | 318 | 3 |
| mark:wWinMain | - | - | 10.7 | 11.5 | 11.5 | 3 |
| mark:ole | - | - | 14.7 | 15.5 | 15.5 | 3 |
| mark:appUserModelId | - | - | 14.7 | 15.5 | 15.5 | 3 |
| mark:editor | - | - | 24.1 | 25.5 | 25.5 | 3 |
| mark:theme | - | - | 34.7 | 36.2 | 36.2 | 3 |
| mark:renderer | - | - | 36.5 | 37.8 | 37.8 | 3 |
| mark:window | - | - | 40.2 | 41.2 | 41.2 | 3 |
| mark:showWindow | - | - | 46.4 | 46.7 | 46.7 | 3 |
| mark:tsf | - | - | 51.3 | 52.2 | 52.2 | 3 |
| mark:beforeWebView2 | - | - | 55.4 | 56.3 | 56.3 | 3 |
| mark:webview2.environment | - | - | 61.0 | 62.4 | 62.4 | 3 |
| mark:webview2.startCalled | - | - | 64.7 | 66.1 | 66.1 | 3 |
| mark:paint.first | - | - | 369 | 384 | 384 | 3 |
| mark:webview2.controller | - | - | 383 | 397 | 397 | 3 |
| mark:webview2.ready | - | - | 425 | 427 | 427 | 3 |
| mark:js.load ai-presets.js | - | - | 427 | 429 | 429 | 3 |
| mark:js.load c-family.js | - | - | 432 | 436 | 436 | 3 |
| mark:js.load grep.js | - | - | 433 | 437 | 437 | 3 |
| mark:js.load markdown.js | - | - | 437 | 441 | 441 | 3 |
| mark:js.load project-types.js | - | - | 438 | 443 | 443 | 3 |
| mark:js.loaded | - | - | 438 | 443 | 443 | 3 |
| mark:assistant | - | - | 439 | 443 | 443 | 3 |
| mark:remote | - | - | 441 | 446 | 446 | 3 |
| mark:startupFiles | - | - | 494 | 499 | 499 | 3 |
| mark:ready | - | - | 494 | 499 | 499 | 3 |
| mark:paint.firstAfterStartup | - | - | 750 | 763 | 763 | 3 |
| span:draw.createDevice | - | - | 280 | 292 | 292 | 3 |
| span:buffer.lineCount | - | - | 212 | 220 | 220 | 3 |
| span:js.eval | - | - | 55.5 | 65.9 | 65.9 | 3 |
| span:icu.graphemeBoundaries | - | - | 53.8 | 54.7 | 54.7 | 3 |
| span:draw.present | - | - | 39.2 | 48.4 | 48.4 | 3 |
| span:draw.flush | - | - | 17.6 | 18.0 | 18.0 | 3 |
| span:draw.record | - | - | 11.6 | 11.8 | 11.8 | 3 |
| span:file.decode | - | - | 3.93 | 4.25 | 4.25 | 3 |
| span:js.host | - | - | 2.78 | 3.22 | 3.22 | 3 |
| span:startup.findFile | - | - | 2.03 | 2.11 | 2.11 | 3 |
| span:init.fonts | - | - | 1.69 | 1.72 | 1.72 | 3 |
| span:file.read | - | - | 1.11 | 1.16 | 1.16 | 3 |

#### P3.longline.10k — 長い 1 行（10000 字の .txt）を指定して起動

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 2.1% / 中 8.2% / 後 0.7%、**画面が隠れた描画 6 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.61 | 0.62 | 0.62 | 3 |
| spawnToReadySeenOutside | - | - | 446 | 457 | 457 | 3 |
| open.findFile | - | - | 0.75 | 0.80 | 0.80 | 3 |
| open.toFirstDrawn | - | - | 47.6 | 49.7 | 49.7 | 3 |
| mark:wWinMain | - | - | 10.3 | 11.1 | 11.1 | 3 |
| mark:ole | - | - | 14.1 | 15.1 | 15.1 | 3 |
| mark:appUserModelId | - | - | 14.1 | 15.1 | 15.1 | 3 |
| mark:editor | - | - | 23.6 | 25.1 | 25.1 | 3 |
| mark:theme | - | - | 34.4 | 36.1 | 36.1 | 3 |
| mark:renderer | - | - | 36.1 | 37.9 | 37.9 | 3 |
| mark:window | - | - | 39.6 | 41.1 | 41.1 | 3 |
| mark:showWindow | - | - | 45.9 | 46.9 | 46.9 | 3 |
| mark:tsf | - | - | 52.3 | 52.9 | 52.9 | 3 |
| mark:beforeWebView2 | - | - | 56.7 | 56.8 | 56.8 | 3 |
| mark:webview2.environment | - | - | 62.1 | 63.2 | 63.2 | 3 |
| mark:webview2.startCalled | - | - | 66.2 | 67.5 | 67.5 | 3 |
| mark:paint.first | - | - | 384 | 385 | 385 | 3 |
| mark:webview2.controller | - | - | 398 | 402 | 402 | 3 |
| mark:webview2.ready | - | - | 424 | 434 | 434 | 3 |
| mark:js.load ai-presets.js | - | - | 427 | 436 | 436 | 3 |
| mark:js.load c-family.js | - | - | 433 | 441 | 441 | 3 |
| mark:js.load grep.js | - | - | 434 | 445 | 445 | 3 |
| mark:js.load markdown.js | - | - | 438 | 449 | 449 | 3 |
| mark:js.load project-types.js | - | - | 440 | 451 | 451 | 3 |
| mark:js.loaded | - | - | 440 | 451 | 451 | 3 |
| mark:assistant | - | - | 440 | 451 | 451 | 3 |
| mark:remote | - | - | 443 | 454 | 454 | 3 |
| mark:startupFiles | - | - | 443 | 455 | 455 | 3 |
| mark:ready | - | - | 444 | 455 | 455 | 3 |
| mark:paint.firstAfterStartup | - | - | 488 | 492 | 492 | 3 |
| span:draw.createDevice | - | - | 284 | 295 | 295 | 3 |
| span:js.eval | - | - | 61.9 | 77.2 | 77.2 | 3 |
| span:draw.present | - | - | 46.7 | 49.7 | 49.7 | 3 |
| span:draw.flush | - | - | 18.0 | 20.1 | 20.1 | 3 |
| span:icu.graphemeBoundaries | - | - | 8.33 | 8.45 | 8.45 | 3 |
| span:draw.record | - | - | 8.01 | 9.11 | 9.11 | 3 |
| span:js.host | - | - | 2.94 | 3.12 | 3.12 | 3 |
| span:init.fonts | - | - | 1.53 | 1.71 | 1.71 | 3 |

#### P3.longline.100k — 長い 1 行（100000 字の .txt）を指定して起動

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.1% / 中 7% / 後 0.8%、**画面が隠れた描画 6 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.61 | 0.62 | 0.62 | 3 |
| spawnToReadySeenOutside | - | - | 431 | 431 | 431 | 3 |
| open.findFile | - | - | 2.91 | 3.97 | 3.97 | 3 |
| open.toFirstDrawn | - | - | 43.4 | 44.6 | 44.6 | 3 |
| mark:wWinMain | - | - | 10.7 | 11.1 | 11.1 | 3 |
| mark:ole | - | - | 14.6 | 15.3 | 15.3 | 3 |
| mark:appUserModelId | - | - | 14.6 | 15.3 | 15.3 | 3 |
| mark:editor | - | - | 23.9 | 25.0 | 25.0 | 3 |
| mark:theme | - | - | 34.7 | 35.4 | 35.4 | 3 |
| mark:renderer | - | - | 36.3 | 37.1 | 37.1 | 3 |
| mark:window | - | - | 39.2 | 40.2 | 40.2 | 3 |
| mark:showWindow | - | - | 45.3 | 46.3 | 46.3 | 3 |
| mark:tsf | - | - | 50.2 | 51.5 | 51.5 | 3 |
| mark:beforeWebView2 | - | - | 54.1 | 55.6 | 55.6 | 3 |
| mark:webview2.environment | - | - | 59.4 | 62.1 | 62.1 | 3 |
| mark:webview2.startCalled | - | - | 63.3 | 65.9 | 65.9 | 3 |
| mark:paint.first | - | - | 358 | 364 | 364 | 3 |
| mark:webview2.controller | - | - | 371 | 376 | 376 | 3 |
| mark:webview2.ready | - | - | 406 | 409 | 409 | 3 |
| mark:js.load ai-presets.js | - | - | 409 | 411 | 411 | 3 |
| mark:js.load c-family.js | - | - | 413 | 415 | 415 | 3 |
| mark:js.load grep.js | - | - | 415 | 417 | 417 | 3 |
| mark:js.load markdown.js | - | - | 421 | 422 | 422 | 3 |
| mark:js.load project-types.js | - | - | 422 | 423 | 423 | 3 |
| mark:js.loaded | - | - | 423 | 423 | 423 | 3 |
| mark:assistant | - | - | 423 | 424 | 424 | 3 |
| mark:remote | - | - | 426 | 427 | 427 | 3 |
| mark:startupFiles | - | - | 428 | 429 | 429 | 3 |
| mark:ready | - | - | 428 | 429 | 429 | 3 |
| mark:paint.firstAfterStartup | - | - | 467 | 469 | 469 | 3 |
| span:draw.createDevice | - | - | 269 | 272 | 272 | 3 |
| span:js.eval | - | - | 56.8 | 62.0 | 62.0 | 3 |
| span:draw.present | - | - | 40.7 | 41.7 | 41.7 | 3 |
| span:draw.flush | - | - | 16.9 | 17.5 | 17.5 | 3 |
| span:icu.graphemeBoundaries | - | - | 10.1 | 11.4 | 11.4 | 3 |
| span:draw.record | - | - | 7.40 | 7.50 | 7.50 | 3 |
| span:js.host | - | - | 3.21 | 3.42 | 3.42 | 3 |
| span:init.fonts | - | - | 1.51 | 1.58 | 1.58 | 3 |

#### P3.longline.1m — 長い 1 行（1000000 字の .txt）を指定して起動

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.4% / 中 9% / 後 1.4%、**画面が隠れた描画 6 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.57 | 0.57 | 0.57 | 3 |
| spawnToReadySeenOutside | - | - | 475 | 480 | 480 | 3 |
| open.findFile | - | - | 33.8 | 35.4 | 35.4 | 3 |
| open.toFirstDrawn | - | - | 77.8 | 78.9 | 78.9 | 3 |
| mark:wWinMain | - | - | 10.4 | 11.0 | 11.0 | 3 |
| mark:ole | - | - | 14.6 | 15.1 | 15.1 | 3 |
| mark:appUserModelId | - | - | 14.7 | 15.1 | 15.1 | 3 |
| mark:editor | - | - | 24.4 | 24.5 | 24.5 | 3 |
| mark:theme | - | - | 35.1 | 35.2 | 35.2 | 3 |
| mark:renderer | - | - | 36.8 | 37.1 | 37.1 | 3 |
| mark:window | - | - | 39.7 | 40.5 | 40.5 | 3 |
| mark:showWindow | - | - | 46.6 | 46.7 | 46.7 | 3 |
| mark:tsf | - | - | 51.6 | 52.4 | 52.4 | 3 |
| mark:beforeWebView2 | - | - | 56.2 | 56.5 | 56.5 | 3 |
| mark:webview2.environment | - | - | 62.4 | 62.9 | 62.9 | 3 |
| mark:webview2.startCalled | - | - | 66.3 | 68.3 | 68.3 | 3 |
| mark:paint.first | - | - | 362 | 370 | 370 | 3 |
| mark:webview2.controller | - | - | 375 | 383 | 383 | 3 |
| mark:webview2.ready | - | - | 416 | 423 | 423 | 3 |
| mark:js.load ai-presets.js | - | - | 418 | 425 | 425 | 3 |
| mark:js.load c-family.js | - | - | 426 | 433 | 433 | 3 |
| mark:js.load grep.js | - | - | 428 | 435 | 435 | 3 |
| mark:js.load markdown.js | - | - | 433 | 439 | 439 | 3 |
| mark:js.load project-types.js | - | - | 435 | 441 | 441 | 3 |
| mark:js.loaded | - | - | 435 | 442 | 442 | 3 |
| mark:assistant | - | - | 435 | 442 | 442 | 3 |
| mark:remote | - | - | 438 | 445 | 445 | 3 |
| mark:startupFiles | - | - | 473 | 479 | 479 | 3 |
| mark:ready | - | - | 473 | 479 | 479 | 3 |
| mark:paint.firstAfterStartup | - | - | 517 | 523 | 523 | 3 |
| span:draw.createDevice | - | - | 269 | 274 | 274 | 3 |
| span:js.eval | - | - | 68.1 | 69.7 | 69.7 | 3 |
| span:draw.present | - | - | 42.7 | 45.4 | 45.4 | 3 |
| span:icu.graphemeBoundaries | - | - | 38.2 | 38.7 | 38.7 | 3 |
| span:draw.flush | - | - | 17.4 | 17.9 | 17.9 | 3 |
| span:draw.record | - | - | 7.72 | 7.99 | 7.99 | 3 |
| span:file.decode | - | - | 2.89 | 3.20 | 3.20 | 3 |
| span:js.host | - | - | 2.83 | 3.32 | 3.32 | 3 |
| span:init.fonts | - | - | 1.65 | 1.78 | 1.78 | 3 |
| span:buffer.lineCount | - | - | 1.46 | 1.56 | 1.56 | 3 |
| span:startup.findFile | - | - | 1.02 | 1.15 | 1.15 | 3 |
| span:file.read | - | - | 0.61 | 0.75 | 0.75 | 3 |

#### P3.txt.1k — 1000 行の .txt を指定して起動

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 0.7% / 中 9.3% / 後 3.5%、**画面が隠れた描画 6 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.61 | 0.62 | 0.62 | 3 |
| spawnToReadySeenOutside | - | - | 436 | 437 | 437 | 3 |
| open.findFile | - | - | 2.55 | 3.78 | 3.78 | 3 |
| open.toFirstDrawn | - | - | 85.1 | 88.0 | 88.0 | 3 |
| mark:wWinMain | - | - | 10.5 | 10.9 | 10.9 | 3 |
| mark:ole | - | - | 14.2 | 14.9 | 14.9 | 3 |
| mark:appUserModelId | - | - | 14.2 | 14.9 | 14.9 | 3 |
| mark:editor | - | - | 23.6 | 24.5 | 24.5 | 3 |
| mark:theme | - | - | 34.6 | 35.3 | 35.3 | 3 |
| mark:renderer | - | - | 36.5 | 36.9 | 36.9 | 3 |
| mark:window | - | - | 40.2 | 40.4 | 40.4 | 3 |
| mark:showWindow | - | - | 46.4 | 47.8 | 47.8 | 3 |
| mark:tsf | - | - | 51.6 | 52.8 | 52.8 | 3 |
| mark:beforeWebView2 | - | - | 55.6 | 56.6 | 56.6 | 3 |
| mark:webview2.environment | - | - | 60.8 | 62.3 | 62.3 | 3 |
| mark:webview2.startCalled | - | - | 64.6 | 66.7 | 66.7 | 3 |
| mark:paint.first | - | - | 355 | 369 | 369 | 3 |
| mark:webview2.controller | - | - | 371 | 382 | 382 | 3 |
| mark:webview2.ready | - | - | 412 | 413 | 413 | 3 |
| mark:js.load ai-presets.js | - | - | 414 | 416 | 416 | 3 |
| mark:js.load c-family.js | - | - | 419 | 420 | 420 | 3 |
| mark:js.load grep.js | - | - | 420 | 421 | 421 | 3 |
| mark:js.load markdown.js | - | - | 425 | 427 | 427 | 3 |
| mark:js.load project-types.js | - | - | 428 | 429 | 429 | 3 |
| mark:js.loaded | - | - | 428 | 429 | 429 | 3 |
| mark:assistant | - | - | 428 | 429 | 429 | 3 |
| mark:remote | - | - | 431 | 431 | 431 | 3 |
| mark:startupFiles | - | - | 434 | 435 | 435 | 3 |
| mark:ready | - | - | 434 | 435 | 435 | 3 |
| mark:paint.firstAfterStartup | - | - | 516 | 519 | 519 | 3 |
| span:draw.createDevice | - | - | 264 | 275 | 275 | 3 |
| span:js.eval | - | - | 62.8 | 70.7 | 70.7 | 3 |
| span:draw.present | - | - | 46.1 | 46.2 | 46.2 | 3 |
| span:draw.record | - | - | 44.8 | 46.9 | 46.9 | 3 |
| span:draw.flush | - | - | 16.9 | 17.4 | 17.4 | 3 |
| span:icu.graphemeBoundaries | - | - | 10.1 | 10.9 | 10.9 | 3 |
| span:js.host | - | - | 2.70 | 2.77 | 2.77 | 3 |
| span:init.fonts | - | - | 1.53 | 1.73 | 1.73 | 3 |

#### P3.txt.10k — 10000 行の .txt を指定して起動

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.1% / 中 7.9% / 後 2.1%、**画面が隠れた描画 6 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.59 | 0.60 | 0.60 | 3 |
| spawnToReadySeenOutside | - | - | 468 | 474 | 474 | 3 |
| open.findFile | - | - | 32.3 | 33.9 | 33.9 | 3 |
| open.toFirstDrawn | - | - | 108 | 113 | 113 | 3 |
| mark:wWinMain | - | - | 10.4 | 11.1 | 11.1 | 3 |
| mark:ole | - | - | 14.7 | 14.9 | 14.9 | 3 |
| mark:appUserModelId | - | - | 14.7 | 14.9 | 14.9 | 3 |
| mark:editor | - | - | 24.1 | 24.4 | 24.4 | 3 |
| mark:theme | - | - | 34.7 | 35.1 | 35.1 | 3 |
| mark:renderer | - | - | 36.3 | 36.9 | 36.9 | 3 |
| mark:window | - | - | 39.7 | 41.1 | 41.1 | 3 |
| mark:showWindow | - | - | 46.0 | 47.9 | 47.9 | 3 |
| mark:tsf | - | - | 51.1 | 53.9 | 53.9 | 3 |
| mark:beforeWebView2 | - | - | 54.8 | 58.0 | 58.0 | 3 |
| mark:webview2.environment | - | - | 60.4 | 64.4 | 64.4 | 3 |
| mark:webview2.startCalled | - | - | 64.3 | 67.6 | 67.6 | 3 |
| mark:paint.first | - | - | 367 | 371 | 371 | 3 |
| mark:webview2.controller | - | - | 383 | 384 | 384 | 3 |
| mark:webview2.ready | - | - | 417 | 422 | 422 | 3 |
| mark:js.load ai-presets.js | - | - | 419 | 424 | 424 | 3 |
| mark:js.load c-family.js | - | - | 425 | 428 | 428 | 3 |
| mark:js.load grep.js | - | - | 429 | 430 | 430 | 3 |
| mark:js.load markdown.js | - | - | 433 | 434 | 434 | 3 |
| mark:js.load project-types.js | - | - | 435 | 436 | 436 | 3 |
| mark:js.loaded | - | - | 435 | 436 | 436 | 3 |
| mark:assistant | - | - | 436 | 437 | 437 | 3 |
| mark:remote | - | - | 438 | 439 | 439 | 3 |
| mark:startupFiles | - | - | 465 | 473 | 473 | 3 |
| mark:ready | - | - | 465 | 473 | 473 | 3 |
| mark:paint.firstAfterStartup | - | - | 545 | 552 | 552 | 3 |
| span:draw.createDevice | - | - | 275 | 276 | 276 | 3 |
| span:js.eval | - | - | 60.8 | 70.0 | 70.0 | 3 |
| span:draw.record | - | - | 45.2 | 45.3 | 45.3 | 3 |
| span:draw.present | - | - | 41.5 | 46.4 | 46.4 | 3 |
| span:icu.graphemeBoundaries | - | - | 36.6 | 36.8 | 36.8 | 3 |
| span:draw.flush | - | - | 17.4 | 19.0 | 19.0 | 3 |
| span:js.host | - | - | 2.91 | 3.41 | 3.41 | 3 |
| span:file.decode | - | - | 2.89 | 3.18 | 3.18 | 3 |
| span:init.fonts | - | - | 1.74 | 1.75 | 1.75 | 3 |
| span:buffer.lineCount | - | - | 1.45 | 1.46 | 1.46 | 3 |
| span:startup.findFile | - | - | 1.03 | 1.18 | 1.18 | 3 |
| span:file.read | - | - | 0.66 | 0.75 | 0.75 | 3 |

#### P3.txt.100k — 100000 行の .txt を指定して起動

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.4% / 中 6.8% / 後 2%、**画面が隠れた描画 6 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 指標（ms。印はプロセスの開始からの時刻、区間は起動の最初の描画までの合計） | 初回 中央値 | 初回 n | 2 回目以降 中央値 | p95 | 最大 | n |
|---|---:|---:|---:|---:|---:|---:|
| spawnToProcessStart | - | - | 0.60 | 0.62 | 0.62 | 3 |
| spawnToReadySeenOutside | - | - | 741 | 748 | 748 | 3 |
| open.findFile | - | - | 291 | 299 | 299 | 3 |
| open.toFirstDrawn | - | - | 377 | 383 | 383 | 3 |
| mark:wWinMain | - | - | 10.7 | 12.7 | 12.7 | 3 |
| mark:ole | - | - | 15.2 | 16.8 | 16.8 | 3 |
| mark:appUserModelId | - | - | 15.3 | 16.9 | 16.9 | 3 |
| mark:editor | - | - | 25.0 | 26.7 | 26.7 | 3 |
| mark:theme | - | - | 35.9 | 38.2 | 38.2 | 3 |
| mark:renderer | - | - | 37.7 | 40.0 | 40.0 | 3 |
| mark:window | - | - | 41.4 | 44.5 | 44.5 | 3 |
| mark:showWindow | - | - | 50.1 | 51.4 | 51.4 | 3 |
| mark:tsf | - | - | 55.8 | 57.6 | 57.6 | 3 |
| mark:beforeWebView2 | - | - | 60.3 | 61.5 | 61.5 | 3 |
| mark:webview2.environment | - | - | 68.1 | 68.5 | 68.5 | 3 |
| mark:webview2.startCalled | - | - | 72.5 | 72.8 | 72.8 | 3 |
| mark:paint.first | - | - | 369 | 384 | 384 | 3 |
| mark:webview2.controller | - | - | 382 | 399 | 399 | 3 |
| mark:webview2.ready | - | - | 421 | 433 | 433 | 3 |
| mark:js.load ai-presets.js | - | - | 424 | 439 | 439 | 3 |
| mark:js.load c-family.js | - | - | 428 | 445 | 445 | 3 |
| mark:js.load grep.js | - | - | 430 | 447 | 447 | 3 |
| mark:js.load markdown.js | - | - | 436 | 452 | 452 | 3 |
| mark:js.load project-types.js | - | - | 438 | 454 | 454 | 3 |
| mark:js.loaded | - | - | 438 | 454 | 454 | 3 |
| mark:assistant | - | - | 439 | 454 | 454 | 3 |
| mark:remote | - | - | 441 | 457 | 457 | 3 |
| mark:startupFiles | - | - | 740 | 746 | 746 | 3 |
| mark:ready | - | - | 740 | 746 | 746 | 3 |
| mark:paint.firstAfterStartup | - | - | 824 | 831 | 831 | 3 |
| span:draw.createDevice | - | - | 276 | 284 | 284 | 3 |
| span:icu.graphemeBoundaries | - | - | 265 | 268 | 268 | 3 |
| span:js.eval | - | - | 65.7 | 70.8 | 70.8 | 3 |
| span:draw.present | - | - | 41.0 | 42.3 | 42.3 | 3 |
| span:draw.record | - | - | 38.0 | 38.8 | 38.8 | 3 |
| span:file.decode | - | - | 22.7 | 25.3 | 25.3 | 3 |
| span:draw.flush | - | - | 16.8 | 17.6 | 17.6 | 3 |
| span:buffer.lineCount | - | - | 14.4 | 14.8 | 14.8 | 3 |
| span:startup.findFile | - | - | 8.24 | 8.39 | 8.39 | 3 |
| span:file.read | - | - | 5.51 | 6.83 | 6.83 | 3 |
| span:js.host | - | - | 3.15 | 3.79 | 3.79 | 3 |
| span:init.fonts | - | - | 1.69 | 1.73 | 1.73 | 3 |

<!-- perf:end P3 -->

## P4 大きいファイルでの操作

<!-- perf:begin P4 -->

#### P4.js（.js の操作）

| 操作（打鍵→描き始めの中央値 ms。括弧は自分の時間が最も大きい区間） | P4.js.1k | P4.js.10k | P4.js.100k |
|---|---:|---:|---:|
| 挿入@先頭 | 3.14（buffer.lineCount 2.07） | 24.6（buffer.lineCount 19.4） | 247（buffer.lineCount 198） |
| 削除@先頭 | 3.06（buffer.lineCount 2.03） | 24.4（buffer.lineCount 19.4） | 249（buffer.lineCount 201） |
| C-f@先頭 | 2.26（buffer.lineCount 1.89） | 19.3（buffer.lineCount 18.9） | 198（buffer.lineCount 197） |
| C-n@先頭 | 2.30（buffer.lineCount 1.89） | 19.8（buffer.lineCount 19.3） | 206（buffer.lineCount 205） |
| C-v | 2.57（buffer.lineCount 1.90） | 20.3（buffer.lineCount 19.5） | 201（buffer.lineCount 200） |
| M->（初回） | 1.61（highlight 1.01） | 22.9（highlight 18.0） | 240（highlight 191） |
| M-< | 2.24（buffer.lineCount 1.86） | 19.7（buffer.lineCount 19.1） | 196（buffer.lineCount 194） |
| 挿入@末尾 | 0.95 | 8.03（icu.graphemeBoundaries 4.36） | 80.7（icu.graphemeBoundaries 45.2） |
| 削除@末尾 | 0.95 | 10.9（icu.graphemeBoundaries 6.42） | 80.2（icu.graphemeBoundaries 44.9） |
| 挿入@中ほど | 3.23（buffer.lineCount 1.88） | 29.4（buffer.lineCount 19.1） | 301（buffer.lineCount 201） |
| 削除@中ほど | 3.23（buffer.lineCount 1.88） | 29.6（buffer.lineCount 19.3） | 303（buffer.lineCount 202） |
| C-n@中ほど | 2.82（buffer.lineCount 1.91） | 25.3（buffer.lineCount 19.6） | 252（buffer.lineCount 198） |
| C-x u（挿入の取り消し） | 3.03（buffer.lineCount 1.88） | 27.3（buffer.lineCount 18.9） | 270（buffer.lineCount 195） |
| C-s（開始） | 2.28（buffer.lineCount 1.92） | 19.3（buffer.lineCount 18.9） | 198（buffer.lineCount 197） |
| C-s の 1 字（末尾の ZZEND を探す） | 1.01 | 10.4（search.graphemes 4.94） | 93.5（search.graphemes 53.3） |

- P4.js.1k 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.8% / 中 3% / 後 1.9%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 134 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）
- P4.js.10k 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 2.7% / 中 3% / 後 2.3%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 134 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）
- P4.js.100k 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1% / 中 3.7% / 後 1.7%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 108 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

#### P4.longline（長い）

| 操作（打鍵→描き始めの中央値 ms。括弧は自分の時間が最も大きい区間） | P4.longline.10k | P4.longline.100k | P4.longline.1m |
|---|---:|---:|---:|
| 挿入@行頭 | 0.57 | 2.50（icu.graphemeBoundaries 2.04） | 22.6（icu.graphemeBoundaries 19.9） |
| 削除@行頭 | 0.42 | 2.47（icu.graphemeBoundaries 1.93） | 22.8（icu.graphemeBoundaries 20.3） |
| C-f@行頭 | 0.21 | 0.36 | 1.87（buffer.lineCount 1.41） |
| C-e | 0.20 | 0.49 | 2.80（buffer.lineCount 1.38） |
| 挿入@行末 | 0.41 | 2.58（icu.graphemeBoundaries 2.00） | 23.3（icu.graphemeBoundaries 19.8） |
| 削除@行末 | 0.42 | 2.62（icu.graphemeBoundaries 2.00） | 23.2（icu.graphemeBoundaries 19.6） |
| C-b@行末 | 0.22 | 0.53 | 2.87（buffer.lineCount 1.41） |

- P4.longline.10k 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 2.7% / 中 4.9% / 後 1.6%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 47 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）
- P4.longline.100k 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 0.9% / 中 4% / 後 0.9%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 47 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）
- P4.longline.1m 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.1% / 中 4.4% / 後 1.7%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 47 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

#### P4.replace（全置換:）

| 操作（打鍵→描き始めの中央値 ms。括弧は自分の時間が最も大きい区間） | P4.replace.1k-100 | P4.replace.10k-10 | P4.replace.10k-100 | P4.replace.10k-1000 | P4.replace.100k-10 | P4.replace.100k-100 |
|---|---:|---:|---:|---:|---:|---:|
| 全置換（!） | 574（icu.graphemeBoundaries 367） | 684（icu.graphemeBoundaries 404） | 6116（icu.graphemeBoundaries 3834） | 57925（icu.graphemeBoundaries 36448） | 6809（icu.graphemeBoundaries 3966） | 60265（icu.graphemeBoundaries 37151） |
| C-x u（全置換の取り消し） | 382（icu.graphemeBoundaries 377） | 378（icu.graphemeBoundaries 367） | 4153（icu.graphemeBoundaries 4069） | 37709（icu.graphemeBoundaries 36943） | 4025（icu.graphemeBoundaries 3926） | 38026（icu.graphemeBoundaries 37230） |

- P4.replace.1k-100 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.5% / 中 4.9% / 後 0.9%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 2 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）
- P4.replace.10k-10 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 2.2% / 中 4.7% / 後 1.1%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 2 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）
- P4.replace.10k-100 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.8% / 中 4.4% / 後 1.5%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 2 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）
- P4.replace.10k-1000 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.9% / 中 3.9% / 後 3.6%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 2 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）
- P4.replace.100k-10 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 3.8% / 中 4.1% / 後 0.7%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 2 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）
- P4.replace.100k-100 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.4% / 中 3.9% / 後 1.8%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 2 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

#### P4.txt（.txt の操作）

| 操作（打鍵→描き始めの中央値 ms。括弧は自分の時間が最も大きい区間） | P4.txt.1k | P4.txt.10k | P4.txt.100k |
|---|---:|---:|---:|
| 挿入@先頭 | 2.29（icu.graphemeBoundaries 1.81） | 22.9（icu.graphemeBoundaries 20.4） | 209（icu.graphemeBoundaries 188） |
| 削除@先頭 | 2.28（icu.graphemeBoundaries 1.79） | 20.3（icu.graphemeBoundaries 17.9） | 213（icu.graphemeBoundaries 193） |
| C-f@先頭 | 0.37 | 1.72（buffer.lineCount 1.28） | 16.8（buffer.lineCount 13.5） |
| C-n@先頭 | 0.43 | 2.67（buffer.lineCount 2.18） | 25.4（buffer.lineCount 22.3） |
| C-v | 0.51 | 3.13（buffer.lineCount 2.58） | 30.7（buffer.lineCount 27.1） |
| M->（初回） | 0.52 | 4.49（buffer.lineOf 2.53） | 36.6（buffer.lineOf 18.0） |
| M-< | 0.38 | 2.52（buffer.lineCount 1.37） | 21.4（buffer.lineCount 13.4） |
| 挿入@末尾 | 2.17（icu.graphemeBoundaries 1.65） | 22.5（icu.graphemeBoundaries 18.1） | 243（icu.graphemeBoundaries 200） |
| 削除@末尾 | 2.31（icu.graphemeBoundaries 1.67） | 23.0（icu.graphemeBoundaries 18.5） | 256（icu.graphemeBoundaries 213） |
| 挿入@中ほど | 2.13（icu.graphemeBoundaries 1.66） | 21.6（icu.graphemeBoundaries 18.3） | 225（icu.graphemeBoundaries 193） |
| 削除@中ほど | 2.18（icu.graphemeBoundaries 1.65） | 21.9（icu.graphemeBoundaries 18.4） | 224（icu.graphemeBoundaries 189） |
| C-n@中ほど | 0.56 | 3.92（buffer.lineCount 2.13） | 40.7（buffer.lineCount 22.4） |
| C-x u（挿入の取り消し） | 1.40（icu.graphemeBoundaries 0.84） | 12.5（icu.graphemeBoundaries 9.12） | 125（icu.graphemeBoundaries 93.1） |
| C-s（開始） | 0.44 | 2.08（buffer.lineCount 1.40） | 18.9（buffer.lineCount 15.2） |
| C-s の 1 字（末尾の ZZEND を探す） | 2.65（search.graphemes 1.87） | 26.2（search.graphemes 19.9） | 267（search.graphemes 210） |

- P4.txt.1k 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 2.8% / 中 3.1% / 後 2.4%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 134 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）
- P4.txt.10k 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.1% / 中 3.2% / 後 2%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 134 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）
- P4.txt.100k 測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.6% / 中 3.4% / 後 1.6%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 134 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

<!-- perf:end P4 -->

## P5 軽さ

<!-- perf:begin P5 -->

#### P5.empty — 空の起動の後のメモリ・待機中の CPU・JS の往復

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 2.5% / 中 1.8% / 後 0.9%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（0 件）

| 指標 | n | 中央値 | p95 | 最大 | 単位 |
|---|---:|---:|---:|---:|---|
| memory/nem.privateWorkingSet | 1 | 14.0 | 14.0 | 14.0 | MB |
| memory/webview2.privateWorkingSet | 1 | 61.3 | 61.3 | 61.3 | MB |
| memory/total.privateWorkingSet | 1 | 75.3 | 75.3 | 75.3 | MB |
| memory/nem.commit | 1 | 65.1 | 65.1 | 65.1 | MB |
| memory/webview2.commit | 1 | 131 | 131 | 131 | MB |
| memory/total.commit | 1 | 196 | 196 | 196 | MB |
| memory/nem.workingSet | 1 | 61.2 | 61.2 | 61.2 | MB |
| memory/webview2.workingSet | 1 | 279 | 279 | 279 | MB |
| memory/total.workingSet | 1 | 340 | 340 | 340 | MB |
| memory/webview2.processes | 1 | 6.00 | 6.00 | 6.00 | count |
| idle/nem.cpuMsPer10s | 1 | 0.00 | 0.00 | 0.00 | ms |
| idle/webview2.cpuMsPer10s | 1 | 15.6 | 15.6 | 15.6 | ms |
| idle/nem.megaCyclesPer10s | 1 | 21.6 | 21.6 | 21.6 | Mcycles |
| idle/webview2.megaCyclesPer10s | 1 | 44.7 | 44.7 | 44.7 | Mcycles |
| idle/count:msg.0xC39F | 1 | 1.00 | 1.00 | 1.00 | count |
| jsbench/js.hostToV8 | 200 | 0.31 | 0.40 | 2.34 | ms |
| jsbench/js.v8ToHost | 5 | 0.13 | 0.14 | 0.14 | ms |

#### P5.js1k — 1000 行の .js を開いた後（末尾まで送って戻る）のメモリ・待機中の CPU

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.5% / 中 3.7% / 後 3.7%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（0 件）

| 指標 | n | 中央値 | p95 | 最大 | 単位 |
|---|---:|---:|---:|---:|---|
| memory/nem.privateWorkingSet | 1 | 14.9 | 14.9 | 14.9 | MB |
| memory/webview2.privateWorkingSet | 1 | 60.7 | 60.7 | 60.7 | MB |
| memory/total.privateWorkingSet | 1 | 75.6 | 75.6 | 75.6 | MB |
| memory/nem.commit | 1 | 66.0 | 66.0 | 66.0 | MB |
| memory/webview2.commit | 1 | 130 | 130 | 130 | MB |
| memory/total.commit | 1 | 196 | 196 | 196 | MB |
| memory/nem.workingSet | 1 | 62.5 | 62.5 | 62.5 | MB |
| memory/webview2.workingSet | 1 | 276 | 276 | 276 | MB |
| memory/total.workingSet | 1 | 339 | 339 | 339 | MB |
| memory/webview2.processes | 1 | 6.00 | 6.00 | 6.00 | count |
| idle/nem.cpuMsPer10s | 1 | 7.81 | 7.81 | 7.81 | ms |
| idle/webview2.cpuMsPer10s | 1 | 0.00 | 0.00 | 0.00 | ms |
| idle/nem.megaCyclesPer10s | 1 | 22.5 | 22.5 | 22.5 | Mcycles |
| idle/webview2.megaCyclesPer10s | 1 | 52.3 | 52.3 | 52.3 | Mcycles |
| idle/count:msg.0x0219 | 1 | 2.00 | 2.00 | 2.00 | count |
| idle/count:msg.0xC39F | 1 | 1.00 | 1.00 | 1.00 | count |

#### P5.js100k — 10 万行の .js を開いた後（末尾まで送って戻る）のメモリ・待機中の CPU

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1% / 中 2.3% / 後 2.6%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（0 件）

| 指標 | n | 中央値 | p95 | 最大 | 単位 |
|---|---:|---:|---:|---:|---|
| memory/nem.privateWorkingSet | 1 | 52.9 | 52.9 | 52.9 | MB |
| memory/webview2.privateWorkingSet | 1 | 59.9 | 59.9 | 59.9 | MB |
| memory/total.privateWorkingSet | 1 | 113 | 113 | 113 | MB |
| memory/nem.commit | 1 | 104 | 104 | 104 | MB |
| memory/webview2.commit | 1 | 129 | 129 | 129 | MB |
| memory/total.commit | 1 | 234 | 234 | 234 | MB |
| memory/nem.workingSet | 1 | 100 | 100 | 100 | MB |
| memory/webview2.workingSet | 1 | 276 | 276 | 276 | MB |
| memory/total.workingSet | 1 | 376 | 376 | 376 | MB |
| memory/webview2.processes | 1 | 6.00 | 6.00 | 6.00 | count |
| idle/nem.cpuMsPer10s | 1 | 0.00 | 0.00 | 0.00 | ms |
| idle/webview2.cpuMsPer10s | 1 | 7.81 | 7.81 | 7.81 | ms |
| idle/nem.megaCyclesPer10s | 1 | 21.0 | 21.0 | 21.0 | Mcycles |
| idle/webview2.megaCyclesPer10s | 1 | 87.6 | 87.6 | 87.6 | Mcycles |
| idle/count:msg.0xC39F | 1 | 1.00 | 1.00 | 1.00 | count |

#### P5.size — exe と配置物の大きさ

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.5% / 中 40% / 後 1.2%、隠れた描画なし（0 件）

| 指標 | n | 中央値 | p95 | 最大 | 最小 | 単位 |
|---|---:|---:|---:|---:|---:|---|
| size/nem.exe | 1 | 2726 | 2726 | 2726 | 2726 | KB |
| size/nem-mcp.exe | 1 | 91.5 | 91.5 | 91.5 | 91.5 | KB |
| size/nem-agent.exe | 1 | 2053 | 2053 | 2053 | 2053 | KB |
| size/nem-resources(modes) | 1 | 36.5 | 36.5 | 36.5 | 36.5 | KB |
| size/installedTotal | 1 | 4906 | 4906 | 4906 | 4906 | KB |

#### P5.txt100k — 10 万行の .txt を開いた後（末尾まで送って戻る）のメモリ・待機中の CPU

測定: 2026-11-30 17:30、commit 9878311、Release、CPU 前 1.3% / 中 2.5% / 後 2.8%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、隠れた描画なし（0 件）

| 指標 | n | 中央値 | p95 | 最大 | 単位 |
|---|---:|---:|---:|---:|---|
| memory/nem.privateWorkingSet | 1 | 123 | 123 | 123 | MB |
| memory/webview2.privateWorkingSet | 1 | 61.0 | 61.0 | 61.0 | MB |
| memory/total.privateWorkingSet | 1 | 184 | 184 | 184 | MB |
| memory/nem.commit | 1 | 173 | 173 | 173 | MB |
| memory/webview2.commit | 1 | 129 | 129 | 129 | MB |
| memory/total.commit | 1 | 303 | 303 | 303 | MB |
| memory/nem.workingSet | 1 | 170 | 170 | 170 | MB |
| memory/webview2.workingSet | 1 | 277 | 277 | 277 | MB |
| memory/total.workingSet | 1 | 447 | 447 | 447 | MB |
| memory/webview2.processes | 1 | 6.00 | 6.00 | 6.00 | count |
| idle/nem.cpuMsPer10s | 1 | 7.81 | 7.81 | 7.81 | ms |
| idle/webview2.cpuMsPer10s | 1 | 15.6 | 15.6 | 15.6 | ms |
| idle/nem.megaCyclesPer10s | 1 | 21.9 | 21.9 | 21.9 | Mcycles |
| idle/webview2.megaCyclesPer10s | 1 | 52.5 | 52.5 | 52.5 | Mcycles |
| idle/count:msg.0x0219 | 1 | 3.00 | 3.00 | 3.00 | count |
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

測定: 2026-11-30 17:17、commit 20c2958、Release、CPU 前 3.2% / 中 3.2% / 後 1%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 180 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| C-f | 60 | 0.08 | 50.3 | 50.3 | 50.4 | - | - | - | perf.testDelay 50.0 |
| type | 60 | 0.48 | 50.6 | 50.9 | 50.9 | - | - | - | perf.testDelay 50.0、icu.graphemeBoundaries 0.42 |
| C-n | 60 | 0.09 | 50.3 | 50.4 | 50.5 | - | - | - | perf.testDelay 50.0 |

#### P6.noflush — 計測のときだけ足している Flush を外す（NEM_PERF_NO_FLUSH=1。描き終わりの時間が変わらないかを見る）

測定: 2026-11-30 17:17、commit 20c2958、Release、CPU 前 1.5% / 中 3.1% / 後 1.5%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 180 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| C-f | 60 | 0.07 | 0.22 | 0.30 | 0.38 | - | - | - |  |
| type | 60 | 0.40 | 0.56 | 0.82 | 0.87 | - | - | - | icu.graphemeBoundaries 0.34 |
| C-n | 60 | 0.09 | 0.25 | 0.33 | 0.34 | - | - | - |  |

#### P6.overhead — 計測の有効（on）と無効（off）を外の時計で比べる（2000 行の .js、C-f 1000 打の束）

測定: 2026-11-30 17:17、commit 20c2958、Release、CPU 前 0.9% / 中 7.1% / 後 1.5%、隠れた描画なし（0 件）

| 指標 | n | 中央値 | p95 | 最大 | 最小 | 単位 |
|---|---:|---:|---:|---:|---:|---|
| off/spawnToReadySeenOutside | 7 | 446 | 459 | 459 | 435 | ms |
| off/burstToWindowClosed | 7 | 134 | 147 | 147 | 123 | ms |
| on/spawnToReadySeenOutside | 7 | 445 | 462 | 462 | 437 | ms |
| on/burstToWindowClosed | 7 | 132 | 163 | 163 | 126 | ms |

#### P6.repeatA — 同じ場面の 1 回目（200 行の .txt）

測定: 2026-11-30 17:17、commit 20c2958、Release、CPU 前 1.1% / 中 3.1% / 後 3%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 180 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| C-f | 60 | 0.08 | 0.26 | 0.32 | 0.51 | - | - | - |  |
| type | 60 | 0.40 | 0.57 | 0.83 | 0.93 | - | - | - | icu.graphemeBoundaries 0.34 |
| C-n | 60 | 0.10 | 0.26 | 0.34 | 0.35 | - | - | - |  |

#### P6.repeatB — 同じ場面の 2 回目（ばらつきを見る）

測定: 2026-11-30 17:17、commit 20c2958、Release、CPU 前 1.9% / 中 3.5% / 後 1.6%、窓 100x32 cells, 944x601px, dpi 96, monitor 1080x1920 60Hz、**画面が隠れた描画 180 件**（見えた描画 0 件。隠れた分は描き終わりの時間と draw.* に入れない）

| 手順（ms） | n | 処理 中央値 | →描き始め 中央値 | p95 | 最大 | →描き終わり 中央値 | p95 | 最大 | 主な区間（自分の時間の中央値） |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| C-f | 60 | 0.08 | 0.25 | 0.35 | 0.67 | - | - | - |  |
| type | 60 | 0.41 | 0.58 | 0.85 | 0.88 | - | - | - | icu.graphemeBoundaries 0.34 |
| C-n | 60 | 0.09 | 0.24 | 0.35 | 0.43 | - | - | - |  |

<!-- perf:end P6 -->
