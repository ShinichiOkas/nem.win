<!-- 生成物: 各実装の登録簿を出す道具で作る。手で直さない -->

# 設定項目（28 個）

| 名前 | 型 | 既定値 | 範囲 | 群 | 説明 |
|---|---|---|---|---|---|
| `ai-max-steps` | integer | `40` | global | ai | M-x ai が LLM と往復する回数の上限 |
| `ai-preset` | string | `"default"` | global | ai | M-x ai の組（指示とツール。nem.defineAIPreset で定義。同梱は Resources/scripts/ai-presets.js） |
| `c-basic-offset` | integer | `4` | buffer | c | C 系のモードの字下げの幅（桁数） |
| `compilation-error-regexp` | string | `"^(?:\s*-->\s*)?((?:[A-Za-z]:)?[^\s:][^:\n]*?)[:(](\d+)(?:[:,](\d+))?\)?(?::|\s|$)"` | global | compile | *compilation* でエラーの場所の行を見分ける正規表現（ICU）。組 1 ファイル・2 行・3 桁（任意） |
| `delete-by-moving-to-trash` | boolean | `true` | global | dired | Dired の x で消すとき、ゴミ箱へ移す（nil ならすぐ消す） |
| `display-line-numbers` | boolean | `false` | buffer | display | 左の欄に行番号を出す（M-x display-line-numbers-mode はいまのバッファだけを切り替える） |
| `doctor-max-history` | integer | `40` | global | doctor | M-x doctor が覚えておく発言の数の上限（利用者と AI の発言の合計）。超えた古い発言から落とす |
| `doctor-system` | string | `"あなたはテキストエディタ nem の中で会話する聞き役のアシスタントです。日本語で、短く簡潔に、親しみやすく答えてください。"` | global | doctor | M-x doctor が LLM へ渡す指示（system）。空なら渡さない |
| `fill-column` | integer | `70` | buffer | editing | M-q で詰め直す幅（桁数） |
| `font-family` | string | `""` | global | display | フォントの名前（空ならシステムの等幅フォント。例: Menlo、Osaka-Mono） |
| `font-size` | integer | `13` | global | display | 文字の大きさ（ポイント） |
| `grep-command` | string | `"grep -rnHI --exclude-dir=.git -e"` | global | grep | M-x grep が走らせるコマンド（後ろに探す語と場所が付く。ripgrep なら rg -n --no-heading --color=never -e） |
| `grep-result-regexp` | string | `"^(?:\s*-->\s*)?((?:[A-Za-z]:)?[^\s:][^:\n]*?)[:(](\d+)(?:[:,](\d+))?\)?(?::|\s|$)"` | global | grep | *grep* で結果の行を見分ける正規表現（ICU）。組 1 ファイル・2 行・3 桁（任意） |
| `indent-tabs-mode` | boolean | `false` | buffer | editing | 字下げにタブ文字を使う（nil なら空白だけ） |
| `js-generate` | boolean | `true` | global | ai | JS の nem.generate（LLM を 1 回呼ぶ）を許す。nil なら棄却する。送るたびにエコーと *Generate* に出る |
| `line-move-visual` | boolean | `true` | buffer | editing | C-n・C-p を画面の行で動かす（折り返した行の中も動く。nil なら論理行） |
| `llm-default-models` | object | `{"anthropic":"claude-opus-5-5","apple":"system","gemini":"gemini-2.5-pro","grok":"grok-4","ollama":"gemma4:31b-cloud","openai":"gpt-5"}` | global | ai | 提供元ごとの既定のモデル（提供元 → モデル名）。M-x llm-set-model で選んだモデルが優先する。空なら ollama は最初のモデル |
| `llm-instructions` | string | `"あなたはテキストエディタに組み込まれたアシスタントです。利用者が渡したテキストに応答してください。
応答は、エディタ上でそのテキストと置き換えられます。前置き・説明・引用符を付けず、置き換える本文だけを返してください。"` | global | ai | M-x llm（M-x siri）が領域と一緒に渡す指示（system）。応答で領域を置き換える前提で書く |
| `mouse-drag-and-drop-region` | boolean | `false` | global | editing | 選んだ範囲（領域）の文字を、押して引いて Emacs の中で動かす（Emacs の mouse-drag-and-drop-region）。nil なら範囲の中から引いても範囲を選び直す |
| `mouse-drag-and-drop-region-cross-program` | boolean | `false` | global | editing | mouse-drag-and-drop-region が真のとき、範囲を別のプログラムへ引き出せる（OS のドラッグ。Emacs の mouse-drag-and-drop-region-cross-program）。nil なら Emacs の中だけ |
| `package-load-list` | array | `["all"]` | global | package | 読む user package。"all"（全部）・"名前"（その名前を読む）・"!名前"（読まない）の文字列の配列（変えたら nem を起動し直す。built-in package には効かない） |
| `remote-allow-write` | boolean | `false` | global | remote | 外（nem-mcp・Claude Code など）から、バッファを書き換えるコマンドも呼べるようにする（nil なら読むだけ） |
| `remote-enabled` | boolean | `true` | global | remote | 起動時に状態の置き場の nem.sock を開いて外からのコマンドを受ける（変えたら nem を起動し直す） |
| `savehist-mode` | boolean | `true` | global | editing | ミニバッファの履歴（M-x・ファイル名・grep・AI の依頼など）を状態の置き場の history.json に残し、次に起動したときも M-p で使えるようにする |
| `shell-command-timeout` | integer | `30` | global | shell | M-! と M-\| がコマンドの終わりを待つ秒数（過ぎたら止める） |
| `tab-width` | integer | `8` | buffer | editing | タブ文字の幅（桁数） |
| `truncate-lines` | boolean | `false` | buffer | display | 長い行を折り返さず、横にスクロールして見せる（nil なら折り返す。C-x x t で切り替え） |
| `user-scripts-directory` | string | `"~/.nem/scripts"` | global | package | 利用者の JS（user package）を置く場所。直下の *.js を名前順に起動時に読む（変えたら nem を起動し直す。custom.json の値だけが効く） |
