# iface-diff の結果（nem.win の実機 と 仕様。2026-12-03）

種類: display・minibuffer・macros-registers・help-output。実機: S:\work\develop\nem.win\out\nem\nem.exe。比べるのは nem.win の実機と仕様の二者だけ。

| 種類 | 仕様 | win |
|---|---|---|
| display | 91 | 91 |
| minibuffer | 41 | 42 |
| macros-registers | 29 | 29 |
| help-output | 24 | 24 |

## エラー（検査の不成立・宣言の違反）


## nem.win と仕様の差（全件）

| 判定 | ID | 内容 | 宣言・issue |
|---|---|---|---|
| spec-stale | `win:minibuffer.extra.history:name:package` | win にあって仕様に無い: history:name:package | #5 |

## 仕様が古い物（nem.mac の docs/spec を直す項目。nem.win の合否に入れない）

- `win:minibuffer.extra.history:name:package` #5: win にあって仕様に無い: history:name:package
