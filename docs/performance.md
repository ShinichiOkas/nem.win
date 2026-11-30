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
| P1 | 起動: プロセスの開始 → 窓が最初に描かれるまで／打鍵を受け付けるまで。内訳。空の起動とファイル指定の起動。初回と 2 回目以降 | 未着手 |
| P2 | 打鍵から描画まで: 文字の入力・C-f・C-n・C-e・M-x の開始・補完の TAB。中央値・p95・最大と内訳 | 未着手 |
| P3 | 大きいファイルを開いて最初に描くまで（行数を変える・日本語を含む・長い 1 行） | 未着手 |
| P4 | 大きいファイルでの操作（挿入と削除・C-n・M->・M-<・C-v・C-s・M-%・C-x u）。大きさに比例して遅くなる箇所の特定 | 未着手 |
| P5 | 軽さ: メモリ（nem と WebView2 の子プロセス）・待機中の CPU・exe と配置物の大きさ・JS の往復 | 未着手 |

状態の値: 未着手／着手中／済（測って記録した）／未確認（理由を備考に書く）。

## 前回との比較

<!-- perf:begin compare -->
<!-- perf:end compare -->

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
