# nem.win の実装仕様を決めて骨格を作る

- 受けた時刻: 2026-11-30 01:05 JST
- 原文: 「このプロジェクトは../nem.mac/と同じコンセプトですが、windows native版の開発です。mac版とコンセプトや基本仕様は同じですが、徹底してwindowsネイティブ実装にするところが異なります。まずはそこを理解してWindows版の実装仕様を決めてゆきましょう」
- 追加の決定（原文）: 「W-1は基本的に賛成。W-2について、あえてJSじゃない言語もありうるとしたら何が良い？」→「ではJSで行きましょう。あとは推奨通りですが、完全決定とせず実装、測定して確定してゆきましょう」
- 種類: 作る（仕様の決定＋最初の骨格）
- 完了の定義（師匠の言葉から）: W-1・W-2 が確定し、W-3〜W-23 が「仮」として docs/decisions.md に載り、実装・測定で確定していける骨格（install.bat・ビルド・M-x で「未実装」と答える exe）が main にある
- 状態: 確認待ち（MSVC 経路は確認済み。検収待ち）
- MSVC 確認欄: 2026-11-30 10:37 install.bat だけで最後まで通る（VS 18 Community・cmake 4.3.3・WebView2 SDK 1.0.4370.26）。nem-selftest 1024/1024（WebView2 の JS 検査を含む。ollama の往復だけ接続先なしで skip）。scripts/snapshot.ps1 で M-x find-file を送り、ミニバッファに『Find file: 』が出ることを out/snapshot.png で確認。直したもの: MSVC のコンパイル・リンクエラー群、CommandRegistry::run の dangling 参照によるクラッシュ、M-x の x が入力に混ざる件。コミット 6b4712f・7377c91・560d80f。未確認: find-file の RET 後（ファイルを開く）の撮影、snapshot.ps1 の既定の期待文言（『未実装: find-file』）が古い点
- 確認欄: 2026-11-30 01:55 clang（llvm-mingw・検証用・リポジトリ外）でビルドした nem.exe を scripts/snapshot.ps1 で起こし、Alt+x → find-file → RET で ミニバッファに『未実装: find-file』が出ることを out/snapshot.png で確認。nem-selftest 9/9。MSVC+CMake の本線経路は、この PC に Build Tools・cmake が無く install.bat が [3/4] で終了コード 1（設計どおり）のため未確認
- 報告した時刻: 2026-11-30 01:56 JST
