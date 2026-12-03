<!-- 記録: 0.1.51（HEAD 1a57aab）で全 21 種類（実機つき・-Static なし）を同じ HEAD・同じ exe で 2 回連続して PASS（宣言なしの差 0・検査の不成立 0・exit 0）。下は最新（0.1.55・HEAD b6dd3f4）の 1 回の測定。連続 2 回の通しは regress の記録（regress-2026-12-03.md）が代える。 -->

# iface-diff の結果（nem.win の実機 と 仕様。2026-12-03）

種類: commands・options・modes・keymaps・faces・hooks・remote・js-api・features・packages・mcp・external-open・ai・terminal・files-state・display・minibuffer・macros-registers・conformance-scripts・cli・help-output。実機: <repo>\out\nem\nem.exe。比べるのは nem.win の実機と仕様の二者だけ。

| 種類 | 仕様 | win |
|---|---|---|
| commands | 356 | 356 |
| options | 28 | 28 |
| modes | 24 | 24 |
| keymaps | 389 | 389 |
| faces | 36 | 36 |
| hooks | 27 | 27 |
| remote | 28 | 28 |
| js-api | 97 | 97 |
| features | 15 | 15 |
| packages | 28 | 28 |
| mcp | 87 | 87 |
| external-open | 48 | 48 |
| ai | 144 | 144 |
| terminal | 318 | 318 |
| files-state | 266 | 266 |
| display | 374 | 374 |
| minibuffer | 55 | 55 |
| macros-registers | 43 | 43 |
| conformance-scripts | 67 | 67 |
| cli | 10 | 50 |
| help-output | 24 | 24 |

## エラー（検査の不成立・宣言の違反）


## nem.win と仕様の差（全件）

| 判定 | ID | 内容 | 宣言・issue |
|---|---|---|---|
| declared | `win:options.attr.grep-command.default` | grep-command の default: 仕様="grep -rnHI --exclude-dir=.git -e" / win="git grep -n" | options-modes.md |
| declared | `win:terminal.attr.msg:[Process killed by signal <番号> (core dumped)].inImpl` | msg:[Process killed by signal <番号> (core dumped)] の inImpl: 仕様=True / win=False | terminal.md |
| declared | `win:terminal.attr.msg:[Process killed by signal <番号>].inImpl` | msg:[Process killed by signal <番号>] の inImpl: 仕様=True / win=False | terminal.md |
| delegated | `win:cli.extra.env/NEM_CONFORMANCE_TRACE` | win にあって仕様に無い: env/NEM_CONFORMANCE_TRACE | platform.md |
| delegated | `win:cli.extra.env/NEM_CONFORMANCE_TRACE_CALLS` | win にあって仕様に無い: env/NEM_CONFORMANCE_TRACE_CALLS | platform.md |
| delegated | `win:cli.extra.env/NEM_DRIVE_FULL_HTML` | win にあって仕様に無い: env/NEM_DRIVE_FULL_HTML | platform.md |
| delegated | `win:cli.extra.env/NEM_JS_TIMEOUT_MS` | win にあって仕様に無い: env/NEM_JS_TIMEOUT_MS | platform.md |
| delegated | `win:cli.extra.env/NEM_NO_ACTIVATE` | win にあって仕様に無い: env/NEM_NO_ACTIVATE | platform.md |
| delegated | `win:cli.extra.env/NEM_NO_CLIPBOARD` | win にあって仕様に無い: env/NEM_NO_CLIPBOARD | platform.md |
| delegated | `win:cli.extra.env/NEM_NO_CREDENTIALS` | win にあって仕様に無い: env/NEM_NO_CREDENTIALS | platform.md |
| delegated | `win:cli.extra.env/NEM_NO_SHELL_REGISTER` | win にあって仕様に無い: env/NEM_NO_SHELL_REGISTER | platform.md |
| delegated | `win:cli.extra.env/NEM_OS_DUMP` | win にあって仕様に無い: env/NEM_OS_DUMP | platform.md |
| delegated | `win:cli.extra.env/NEM_PERF_LOG` | win にあって仕様に無い: env/NEM_PERF_LOG | platform.md |
| delegated | `win:cli.extra.env/NEM_PREVIEW_CLICK` | win にあって仕様に無い: env/NEM_PREVIEW_CLICK | platform.md |
| delegated | `win:cli.extra.env/NEM_PREVIEW_CLOAK` | win にあって仕様に無い: env/NEM_PREVIEW_CLOAK | platform.md |
| delegated | `win:cli.extra.env/NEM_PREVIEW_SNAPSHOT` | win にあって仕様に無い: env/NEM_PREVIEW_SNAPSHOT | platform.md |
| delegated | `win:cli.extra.env/NEM_SHELL_LOG` | win にあって仕様に無い: env/NEM_SHELL_LOG | platform.md |
| delegated | `win:cli.extra.env/NEM_SHELL_OFFSCREEN` | win にあって仕様に無い: env/NEM_SHELL_OFFSCREEN | platform.md |
| delegated | `win:cli.extra.env/NEM_SHELL_REGISTER_DUMP` | win にあって仕様に無い: env/NEM_SHELL_REGISTER_DUMP | platform.md |
| delegated | `win:cli.extra.env/NEM_SHELL_THEME` | win にあって仕様に無い: env/NEM_SHELL_THEME | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_AI_ENDPOINT` | win にあって仕様に無い: env/NEM_TEST_AI_ENDPOINT | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_COMPOSITION` | win にあって仕様に無い: env/NEM_TEST_COMPOSITION | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_COMPOSITION_CARET` | win にあって仕様に無い: env/NEM_TEST_COMPOSITION_CARET | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_COMPOSITION_MS` | win にあって仕様に無い: env/NEM_TEST_COMPOSITION_MS | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_COMPOSITION_TARGET` | win にあって仕様に無い: env/NEM_TEST_COMPOSITION_TARGET | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_DROP` | win にあって仕様に無い: env/NEM_TEST_DROP | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_DROP_FILES` | win にあって仕様に無い: env/NEM_TEST_DROP_FILES | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_DROP_MS` | win にあって仕様に無い: env/NEM_TEST_DROP_MS | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_FAKE_PTY` | win にあって仕様に無い: env/NEM_TEST_FAKE_PTY | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_HANDOFF` | win にあって仕様に無い: env/NEM_TEST_HANDOFF | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_PTY_LOG` | win にあって仕様に無い: env/NEM_TEST_PTY_LOG | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_SCALE` | win にあって仕様に無い: env/NEM_TEST_SCALE | platform.md |
| delegated | `win:cli.extra.env/NEM_TEST_WINDOW_STATE` | win にあって仕様に無い: env/NEM_TEST_WINDOW_STATE | platform.md |
| delegated | `win:cli.extra.flag/--conformance` | win にあって仕様に無い: flag/--conformance | platform.md |
| delegated | `win:cli.extra.flag/--drive` | win にあって仕様に無い: flag/--drive | platform.md |
| delegated | `win:cli.extra.flag/--dump-registry` | win にあって仕様に無い: flag/--dump-registry | platform.md |
| delegated | `win:cli.extra.flag/--unregister-shell` | win にあって仕様に無い: flag/--unregister-shell | platform.md |
| delegated | `win:cli.extra.install.param/-BuildDir` | win にあって仕様に無い: install.param/-BuildDir | platform.md |
| delegated | `win:cli.extra.install.param/-NoBuild` | win にあって仕様に無い: install.param/-NoBuild | platform.md |
| delegated | `win:cli.extra.install.param/-NoShortcut` | win にあって仕様に無い: install.param/-NoShortcut | platform.md |
| delegated | `win:cli.extra.install.param/-SelfTest` | win にあって仕様に無い: install.param/-SelfTest | platform.md |
| delegated | `win:cli.extra.install.param/-StartMenuDir` | win にあって仕様に無い: install.param/-StartMenuDir | platform.md |
| delegated | `win:cli.extra.install.param/-Unregister` | win にあって仕様に無い: install.param/-Unregister | platform.md |

## 仕様が古い物（nem.mac の docs/spec を直す項目。nem.win の合否に入れない）

