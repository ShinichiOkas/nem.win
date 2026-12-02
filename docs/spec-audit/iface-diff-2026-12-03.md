# iface-diff の結果（nem.win の実機 と 仕様。2026-12-03）

種類: commands・options・modes・keymaps・faces・hooks・remote・js-api。実機: S:\work\develop\nem.win\out\nem\nem.exe。比べるのは nem.win の実機と仕様の二者だけ。

| 種類 | 仕様 | win |
|---|---|---|
| commands | 260 | 264 |
| options | 26 | 26 |
| modes | 23 | 23 |
| keymaps | 222 | 221 |
| faces | 32 | 32 |
| hooks | 26 | 23 |
| remote | 28 | 28 |
| js-api | 96 | 97 |

## エラー（検査の不成立・宣言の違反）


## nem.win と仕様の差（全件）

| 判定 | ID | 内容 | 宣言・issue |
|---|---|---|---|
| declared | `win:options.attr.grep-command.default` | grep-command の default: 仕様="grep -rnHI --exclude-dir=.git -e" / win="git grep -n" | options-modes.md |
| spec-stale | `win:commands.attr.package-menu-execute.implemented` | package-menu-execute の implemented: 仕様=True / win=False | #4 |
| spec-stale | `win:commands.attr.package-menu-execute.param.args` | package-menu-execute の param.args: 仕様=type=object required=False default=null / win=<無> | #4 |
| spec-stale | `win:commands.attr.package-menu-mark-delete.implemented` | package-menu-mark-delete の implemented: 仕様=True / win=False | #4 |
| spec-stale | `win:commands.attr.package-menu-mark-delete.param.args` | package-menu-mark-delete の param.args: 仕様=type=object required=False default=null / win=<無> | #4 |
| spec-stale | `win:commands.attr.package-menu-mark-install.implemented` | package-menu-mark-install の implemented: 仕様=True / win=False | #4 |
| spec-stale | `win:commands.attr.package-menu-mark-install.param.args` | package-menu-mark-install の param.args: 仕様=type=object required=False default=null / win=<無> | #4 |
| spec-stale | `win:commands.attr.package-menu-mark-upgrades.implemented` | package-menu-mark-upgrades の implemented: 仕様=True / win=False | #4 |
| spec-stale | `win:commands.attr.package-menu-mark-upgrades.param.args` | package-menu-mark-upgrades の param.args: 仕様=type=object required=False default=null / win=<無> | #4 |
| spec-stale | `win:commands.attr.package-menu-refresh.implemented` | package-menu-refresh の implemented: 仕様=True / win=False | #4 |
| spec-stale | `win:commands.extra.customize-external-tools` | win にあって仕様に無い: customize-external-tools | #4 |
| spec-stale | `win:commands.extra.global-set-key` | win にあって仕様に無い: global-set-key | #4 |
| spec-stale | `win:commands.extra.local-set-key` | win にあって仕様に無い: local-set-key | #4 |
| spec-stale | `win:commands.extra.package-user-directory` | win にあって仕様に無い: package-user-directory | #4 |
| spec-stale | `win:hooks.missing.doctor-mode-hook` | 仕様にあって win に無い: doctor-mode-hook | #4 |
| spec-stale | `win:hooks.missing.package-menu-mode-hook` | 仕様にあって win に無い: package-menu-mode-hook | #4 |
| spec-stale | `win:hooks.missing.tetris-mode-hook` | 仕様にあって win に無い: tetris-mode-hook | #4 |
| spec-stale | `win:js-api.extra.key:defineMajorMode.revert` | win にあって仕様に無い: key:defineMajorMode.revert | #3 |
| spec-stale | `win:js-api.extra.key:setFace.dim` | win にあって仕様に無い: key:setFace.dim | #3 |
| spec-stale | `win:js-api.extra.key:setFace.inverse` | win にあって仕様に無い: key:setFace.inverse | #3 |
| spec-stale | `win:keymaps.extra.mode:package-menu-mode/r` | win にあって仕様に無い: mode:package-menu-mode/r | #4 |
| spec-stale | `win:keymaps.missing.mode:package-menu-mode/g` | 仕様にあって win に無い: mode:package-menu-mode/g | #4 |
| spec-stale | `win:keymaps.missing.mode:package-menu-mode/q` | 仕様にあって win に無い: mode:package-menu-mode/q | #4 |
| undeclared | `win:js-api.attr.fn:bindKey.arity` | fn:bindKey の arity: 仕様=2 / win=3 |  |

## 仕様が古い物（nem.mac の docs/spec を直す項目。nem.win の合否に入れない）

- `win:commands.attr.package-menu-execute.implemented` #4: package-menu-execute の implemented: 仕様=True / win=False
- `win:commands.attr.package-menu-execute.param.args` #4: package-menu-execute の param.args: 仕様=type=object required=False default=null / win=<無>
- `win:commands.attr.package-menu-mark-delete.implemented` #4: package-menu-mark-delete の implemented: 仕様=True / win=False
- `win:commands.attr.package-menu-mark-delete.param.args` #4: package-menu-mark-delete の param.args: 仕様=type=object required=False default=null / win=<無>
- `win:commands.attr.package-menu-mark-install.implemented` #4: package-menu-mark-install の implemented: 仕様=True / win=False
- `win:commands.attr.package-menu-mark-install.param.args` #4: package-menu-mark-install の param.args: 仕様=type=object required=False default=null / win=<無>
- `win:commands.attr.package-menu-mark-upgrades.implemented` #4: package-menu-mark-upgrades の implemented: 仕様=True / win=False
- `win:commands.attr.package-menu-mark-upgrades.param.args` #4: package-menu-mark-upgrades の param.args: 仕様=type=object required=False default=null / win=<無>
- `win:commands.attr.package-menu-refresh.implemented` #4: package-menu-refresh の implemented: 仕様=True / win=False
- `win:commands.extra.customize-external-tools` #4: win にあって仕様に無い: customize-external-tools
- `win:commands.extra.global-set-key` #4: win にあって仕様に無い: global-set-key
- `win:commands.extra.local-set-key` #4: win にあって仕様に無い: local-set-key
- `win:commands.extra.package-user-directory` #4: win にあって仕様に無い: package-user-directory
- `win:keymaps.missing.mode:package-menu-mode/g` #4: 仕様にあって win に無い: mode:package-menu-mode/g
- `win:keymaps.missing.mode:package-menu-mode/q` #4: 仕様にあって win に無い: mode:package-menu-mode/q
- `win:keymaps.extra.mode:package-menu-mode/r` #4: win にあって仕様に無い: mode:package-menu-mode/r
- `win:hooks.missing.doctor-mode-hook` #4: 仕様にあって win に無い: doctor-mode-hook
- `win:hooks.missing.package-menu-mode-hook` #4: 仕様にあって win に無い: package-menu-mode-hook
- `win:hooks.missing.tetris-mode-hook` #4: 仕様にあって win に無い: tetris-mode-hook
- `win:js-api.extra.key:defineMajorMode.revert` #3: win にあって仕様に無い: key:defineMajorMode.revert
- `win:js-api.extra.key:setFace.dim` #3: win にあって仕様に無い: key:setFace.dim
- `win:js-api.extra.key:setFace.inverse` #3: win にあって仕様に無い: key:setFace.inverse

## 最初の分類（差の種類ごと・Yes＝OS の性能を生かす差／No＝バグ）

| 差 | 件数 | 判定 | 直すもの | 理由（1 行） | 追跡 |
|---|---|---|---|---|---|
| `grep-command` の既定が `git grep -n` | 1 | **Yes** | osdepend に宣言（options-modes.md） | OS に grep が無く、git grep（C 実装・並列）を使う。速さの測定は W-5 の確定前（未） | W-5 |
| `package-menu-*` 4 コマンドの implemented・`args`・`package-menu-refresh`・キー g/q/r・フック 3 つ | 14 | No → 仕様が古い | nem.mac の registry.json（packages.js 1.2 の追従） | packages.md の本文は nem.win と一致。生成物が古い | nem.mac #4・#1 |
| `customize-external-tools`・`global-set-key`・`local-set-key`・`package-user-directory`（登録簿に無い） | 4 | No → 仕様が古い | nem.mac の registry.json | 仕様の本文（external-tools.md・ad1-commands.md・packages.md）にある | nem.mac #4 |
| `defineMajorMode` の `revert`・`setFace` の `inverse`・`dim`（js-api.md の鍵の表に無い） | 3 | No → 仕様が古い | nem.mac の js-api.md | packages.md §6.2・conformance.md の faces には書いてある | nem.mac #3 |
| `bindKey` の引数 3（実機 0.1.12 のみ） | 1 | No → 仕様が古い（段 8a の予定が js-api.md に未反映） | nem.mac の js-api.md | ad1-commands.md §5.5 が予定として書く。main の worker.js はまだ 2 | nem.mac #3 |

nem.win の実装のバグ（宣言も仕様の古さも根拠にならない差）は 0 件。

## 実機と main の食い違い（参考）

`out\nem\nem.exe` は 0.1.12（段 8a のビルド）で、`-Static`（main の `js\worker.js`）とは `bindKey` の引数の数が違う。実機つきの完全な回は、main に入った版を `build.ps1` で置いた後に走らせる。
