# conformance.md の Windows 差分（nem.win）

この文書は nem.win が Windows で選んだ具体である。共通仕様の `conformance.md`（nem.mac の `docs/spec/`）に対応する。**Windows の差分だけ**を書く。

## §2 台本の実行器

- パス: Windows のパスの区切りは `\`。台本の実行器だけが、比べる前にパスの区切りを `/` にそろえてから `{tmp}` に置き換える（パスの正規化と外へ出す表記は W-10。`osdepend/platform.md` §4）。
- 台本は nem.win の実行器（`scripts/conformance.ps1` から走る）で通す。`registry.json` の `implementation` の値は `"nem.win"`。
- 偽の提供元（`setup.llm`）の規則は `tests/generate/fake/fake_provider.py`。
- 資格情報は資格情報マネージャーを見ず、`setup.llmKeys` のものだけを使う。環境変数は台本の始まりで消す。

## §3 画面の確かめ

- 撮影: `scripts/launch-check.ps1`。画面の外の窓を撮影する。窓は前面とキー入力を取らない。
- 撮影の台本の JS は仕様のとおり `nem.*` の API で書き、同じものを流せることを目標にする。

## CI

- ビルドと試験は `scripts/lock.ps1` を通す。registry.json の突き合わせ（`scripts/iface-diff.ps1` の registry 系）と台本の実行（`scripts/conformance.ps1`）は、どちらも `scripts/regress.ps1` から回す。比べるのは nem.win と `docs/spec/` の二者だけ。
