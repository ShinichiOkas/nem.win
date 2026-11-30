# nem.win — Windows 専用・ネイティブの Emacs 系エディタ（W-1: C++20 / Win32 / DirectWrite+Direct2D / MSVC）
cmake_minimum_required(VERSION 3.21)
project(nem LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT MSVC)
  message(FATAL_ERROR "nem.win は MSVC（Visual Studio Build Tools）でビルドする（W-1）")
endif()

# 共通のコンパイル設定（UNICODE・UTF-8 のソース・警告レベル）
add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
# C++ だけに渡す（nem.rc の rc.exe はこれらの指定を受け付けない）
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4;/EHsc;/permissive-;/Zi>")
# 落ちた位置を関数名に引けるように PDB と MAP を出す（Release でも最適化は保つ: /OPT:REF /OPT:ICF）
add_link_options(/DEBUG /MAP /OPT:REF /OPT:ICF)

# ---- NemCore: UI 非依存の中核（Win32 の窓・描画に依存させない） ----
add_library(NemCore STATIC
  src/NemCore/Value.cpp
  # 速度の計測点（docs/performance.md。NEM_PERF_LOG があるときだけ働く）
  src/NemCore/Perf.cpp
  src/NemCore/Command.cpp
  src/NemCore/Buffer.cpp
  # 中核（concepts.md・commands.md）: エディタの状態（バッファの集合・kill ring・前置引数・キーの処理）と台本 01〜06 の本実装
  src/NemCore/Editor.cpp
  src/NemCore/Builtins.cpp
  src/NemCore/FileCommands.cpp
  src/NemCore/SurvivalCommands.cpp
  src/NemCore/Coding.cpp
  src/NemCore/FileIO.cpp
  src/NemCore/Persist.cpp
  src/NemCore/PartialEdit.cpp
  src/NemCore/Window.cpp
  src/NemCore/Frames.cpp
  src/NemCore/KeyName.cpp
  src/NemCore/Keymap.cpp
  src/NemCore/Options.cpp
  src/NemCore/Hooks.cpp
  src/NemCore/Modes.cpp
  src/NemCore/StyleTable.cpp
  src/NemCore/Faces.cpp
  src/NemCore/Highlight.cpp
  src/NemCore/AIPresets.cpp
  src/NemCore/RemoteServer.cpp
  src/NemCore/TerminalEmulator.cpp
  src/NemCore/TerminalKeys.cpp
  src/NemCore/ConPtyProcess.cpp
  # 端末のバッファ（AD-4・terminal.md）: エミュレータ + ConPTY を Buffer につなぐ・端末コマンド 10 件
  src/NemCore/TerminalSession.cpp
  src/NemCore/TerminalCommands.cpp
  # 機能群（features.md）: 子プロセス（W-11）・shell-command・compile・grep（W-5）・Dired（W-19）・customize・help
  src/NemCore/ProcessRunner.cpp
  src/NemCore/ShellCommand.cpp
  src/NemCore/Compile.cpp
  src/NemCore/Grep.cpp
  src/NemCore/Dired.cpp
  src/NemCore/Customize.cpp
  # 外部ツールの状態（W-28）: 行の登録簿と、中核が知る依存の調べ方
  src/NemCore/ExternalTools.cpp
  src/NemCore/ExternalToolProbes.cpp
  src/NemCore/ExternalPrograms.cpp
  src/NemCore/Help.cpp
  # <f1> t の操作一覧（features.md §16）
  src/NemCore/SurvivalCard.cpp
  # 検索と置換（文字列・正規表現〈OS の ICU: uregex_*〉・isearch・query-replace）・キーボードマクロ（AD-2）・レジスタ・ミニバッファ履歴。台本 07/12/13/20/21
  src/NemCore/RegexSearch.cpp
  src/NemCore/QueryReplace.cpp
  src/NemCore/Macros.cpp
  src/NemCore/Registers.cpp
  src/NemCore/MinibufferHistory.cpp
  # 上の 5 つを Editor（中核）の登録簿に載せる接続層（registry.json の名前・引数・型）
  src/NemCore/SearchMacroCommands.cpp
  # Editor の統合点: 窓とフレームのコマンド（台本 10）・部分編集／読み直し／文字コード／set-option の 2 段の対話（台本 08/15）・機能群 40 件の Param/Value 版
  src/NemCore/FrameCommands.cpp
  src/NemCore/PartialEditCommands.cpp
  src/NemCore/FeatureCommands.cpp
  # quit-window・fill-paragraph・dabbrev-expand
  src/NemCore/EditingCommands.cpp
  # 対話の引数収集（nem.mac の interactive に当たる collect）と cd・pwd（役E）
  src/NemCore/InteractiveCommands.cpp
  # ミニバッファの補完のコマンド・completing-read-candidates・exit-minibuffer（役E）
  src/NemCore/MinibufferCompletion.cpp
  # ミニバッファの本体（専用のバッファと窓。concepts.md §9.1）
  src/NemCore/Minibuffer.cpp
  # マウスの操作が中核でする事（nem.mac FrameView.swift の mouseDown・scrollWheel）
  src/NemCore/MouseInput.cpp
)
target_include_directories(NemCore PUBLIC src)
# FileIO のごみ箱（IFileOperation）と SHCreateItemFromParsingName、Persist の ACL（SDDL の変換）
# RemoteServer の AF_UNIX ソケット（Winsock2: ws2_32）とソケットファイルの ACL（advapi32）
# TerminalEmulator の文字種（OS の ICU・icu.dll・W-13: icu.lib）
# Dired の自然順（shlwapi: StrCmpLogicalW・W-19）とごみ箱（IFileOperation: ole32・shell32・uuid）
# ExternalPrograms の実行ファイルの版（version: GetFileVersionInfoW）
target_link_libraries(NemCore PUBLIC ole32 shell32 advapi32 ws2_32 icu shlwapi uuid version)

# ---- WebView2 SDK（W-2: JS エンジンは Windows 標準の WebView2 ランタイム。同梱・自前のエンジンは置かない） ----
# ヘッダ WebView2.h と静的 loader WebView2LoaderStatic.lib は Microsoft が NuGet で配る（Microsoft.Web.WebView2）。
# Windows SDK（最新）には同梱されていない（2026-11-30 確認: Windows Kits 配下に WebView2.h は無い）ので
# install.bat が nuget.org から .nupkg（zip）を取って external/webview2-sdk/ に展開する（.gitignore 済み。DLL は配布しない）。
# 置き先は -DNEM_WEBVIEW2_SDK=<dir> で差し替えられる。
set(NEM_WEBVIEW2_SDK "${CMAKE_SOURCE_DIR}/external/webview2-sdk" CACHE PATH "WebView2 SDK (NuGet Microsoft.Web.WebView2 の展開先)")
set(NEM_WEBVIEW2_INCLUDE "${NEM_WEBVIEW2_SDK}/build/native/include")
set(NEM_WEBVIEW2_LIB "${NEM_WEBVIEW2_SDK}/build/native/x64/WebView2LoaderStatic.lib")
# SDK が無いときは WebView2 に依存する NemScript と nem（exe）だけを作らず、NemCore・nem-spec・nem-selftest・nem-mcp は作る
# （Build Tools のある PC で SDK の取得に失敗しても台本・selftest を先に流せるようにする。WebView2 を任意扱いにするのではない。本体 nem には必須のまま）。
if(NOT EXISTS "${NEM_WEBVIEW2_INCLUDE}/WebView2.h" OR NOT EXISTS "${NEM_WEBVIEW2_LIB}")
  set(NEM_HAVE_WEBVIEW2 OFF)
  message(WARNING "WebView2 SDK が見つかりません（${NEM_WEBVIEW2_SDK}）。NemScript と nem は作りません。install.bat の [3/5] で取得してください（nuget.org から Microsoft.Web.WebView2 を取る）")
else()
  set(NEM_HAVE_WEBVIEW2 ON)
endif()

# ---- NemScript: 非表示の WebView2（Edge の V8）に nem.* を束ねる。NemCore はこれに依存しない ----
if(NEM_HAVE_WEBVIEW2)
add_library(NemScript STATIC
  src/NemScript/ScriptHost.cpp
  # nem.* の受け皿（js-api.md §3）: invoke(kind,a,b) をコアの登録簿へ振り分ける。Bootstrap.js.h は ScriptHost.cpp が含む
  src/NemScript/Bindings.cpp
  # 起動時の JS の読み込み（同梱 Resources/modes/*.js → ~/.nem/init.js。js-api.md §5・W-9）
  src/NemScript/Loader.cpp
  # 外部ツールの状態の WebView2 の行と、JavaScript を起こせないときのコマンドの応答（W-28）
  src/NemScript/RuntimeStatus.cpp
)
target_include_directories(NemScript PUBLIC src)
target_include_directories(NemScript SYSTEM PUBLIC "${NEM_WEBVIEW2_INCLUDE}")
# WebView2LoaderStatic.lib は version.lib・shlwapi.lib に依存する。HostBridge（IDispatch）は oleaut32。
target_link_libraries(NemScript PUBLIC NemCore "${NEM_WEBVIEW2_LIB}" ole32 oleaut32 version shlwapi user32)
endif()

# ---- NemAssist: LLM の仕組み（ai.md）。WinHTTP（SSE・NDJSON）・資格情報マネージャー（CredWriteW/CredReadW）・提供元の要求の形・エージェントの往復 ----
# NemCore と同じく Win32 の窓・描画・WebView2 に依存させない（nem-agent・nem-selftest がコンソールから使う）。
add_library(NemAssist STATIC
  src/NemAssist/Json.cpp
  src/NemAssist/Secrets.cpp
  src/NemAssist/Http.cpp
  src/NemAssist/LLM.cpp
  src/NemAssist/Agent.cpp
  # 外部ツールの状態の AI の 3 行（W-28）と、提供元の誤りに足す直し方
  src/NemAssist/ExternalAI.cpp
)
target_include_directories(NemAssist PUBLIC src)
# Http は WinHTTP（winhttp）、Secrets は資格情報マネージャー（advapi32: CredReadW/CredWriteW/CredDeleteW）
target_link_libraries(NemAssist PUBLIC NemCore winhttp advapi32)

# ---- nem: Win32 の exe（サブシステム WINDOWS） ----
if(NEM_HAVE_WEBVIEW2)
add_executable(nem WIN32
  src/NemWin/main.cpp
  # 速度の計測の道具（scripts/perf.ps1）との口。NEM_PERF_LOG があるときだけ働く
  src/NemWin/PerfProbe.cpp
  src/NemWin/Renderer.cpp
  src/NemWin/ViewModel.cpp
  # マウスのメッセージ（ホイール・クリック）を中核の操作にする
  src/NemWin/Mouse.cpp
  src/NemWin/Theme.cpp
  src/NemWin/Tsf.cpp
  src/NemWin/Clipboard.cpp
  src/NemWin/Dpi.cpp
  src/NemWin/KeyTranslate.cpp
  # 起動の口と OS 連携（W-23〜W-25・W-27）: 引数と単一インスタンス・関連付け（HKCU）・ジャンプリスト・D&D
  src/NemWin/Launch.cpp
  src/NemWin/FileAssoc.cpp
  src/NemWin/JumpList.cpp
  src/NemWin/DropTarget.cpp
  # 導入した nem の自己検査（build.ps1 が置き先の nem.exe を NEM_INSTALL_CHECK で起こす。窓は作らない）
  src/NemWin/InstallCheck.cpp
)
# Theme は C++/WinRT の UISettings（windowsapp）と DwmSetWindowAttribute（dwmapi）。Tsf は TSF（msctf.lib は不要・COM のみ）。
# JumpList の InitPropVariantFromString は propsys。shell32（CommandLineToArgvW・SHAddToRecentDocs・DragQueryFileW）・
# advapi32（FileAssoc のレジストリ）・ole32（RegisterDragDrop）は NemCore から PUBLIC で来る。
target_link_libraries(nem PRIVATE NemCore NemAssist NemScript d2d1 dwrite dwmapi windowscodecs windowsapp ole32 oleaut32 uuid user32 gdi32 shell32 advapi32 propsys)
endif()

# ---- nem-agent: コンソール exe。M-x ai を 1 回走らせる（ai.md §7）。窓・WebView2 は持たない ----
add_executable(nem-agent
  src/nem-agent/main.cpp
)
target_link_libraries(nem-agent PRIVATE NemAssist NemCore)

# ---- nem-mcp: コンソール exe。標準入出力の MCP サーバー（nem の口 nem.sock へ取り次ぐ。AD-3・remote-mcp.md §3） ----
add_executable(nem-mcp
  src/nem-mcp/main.cpp
  src/nem-mcp/McpBridge.cpp
)
target_link_libraries(nem-mcp PRIVATE NemCore)

# ---- nem-spec: コンソール exe。registry.json（nem-registry/1）の出力と共通仕様の台本（conformance）の実行器（CLAUDE.md「正はどこか」） ----
add_executable(nem-spec
  src/nem-spec/main.cpp
)
target_link_libraries(nem-spec PRIVATE NemAssist NemCore)
# --registry は SDK があるときだけ NemScript（WebView2）で同梱の JS を読み、electricChars・indent・preview・syntax を宣言から出す（nem.mac の nem-spec と同じ）。
#   無ければ空のまま出し、標準エラーにその旨を書く（main.cpp の NEM_HAVE_WEBVIEW2）。
if(NEM_HAVE_WEBVIEW2)
  target_link_libraries(nem-spec PRIVATE NemScript)
  target_compile_definitions(nem-spec PRIVATE NEM_HAVE_WEBVIEW2=1)
endif()

# ---- nem-selftest: コンソール exe。NemCore を叩く最小の検査 ----
# ScriptTests.cpp（ScriptHost・WebView2）は SDK があるときだけ入れる（無ければ空）
if(NEM_HAVE_WEBVIEW2)
  set(NEM_SELFTEST_SCRIPT_SOURCES src/nem-selftest/ScriptTests.cpp src/nem-selftest/JsApiTests.cpp)
else()
  set(NEM_SELFTEST_SCRIPT_SOURCES)
endif()
add_executable(nem-selftest
  src/nem-selftest/main.cpp
  src/nem-selftest/RemoteTests.cpp
  ${NEM_SELFTEST_SCRIPT_SOURCES}
  src/nem-selftest/TerminalTests.cpp
  # 端末のバッファ（TerminalSession・TerminalBuffer・TerminalHost・端末コマンド。窓なし・ConPTY なし）
  src/nem-selftest/TerminalSessionTests.cpp
  src/nem-selftest/RenderTests.cpp
  src/nem-selftest/FeaturesTests.cpp
  # Dired（キー列・対話の口を通す）・quit-window・fill-paragraph・revert-buffer・dabbrev-expand（survival-todo T034〜T049）
  src/nem-selftest/DiredMiscTests.cpp
  src/nem-selftest/HighlightTests.cpp
  src/nem-selftest/FilesWindowsTests.cpp
  src/nem-selftest/LaunchTests.cpp
  src/nem-selftest/KeymapTests.cpp
  src/nem-selftest/OptionsModesTests.cpp
  # 中核（Value/JSON・引数の検査・書記素の位置・kill ring・取り消し・前置引数・mark/領域。台本 01〜06 の要点）
  src/nem-selftest/CoreTests.cpp
  # 字下げ・electric・プレビューの解決子（TAB・RET・electric・preview-buffer が ModeRegistry の口を呼ぶ／空なら既定。options-modes.md §2.9・features.md §18）
  src/nem-selftest/IndentTests.cpp
  # 検索・置換・マクロ・レジスタ・ミニバッファ履歴（台本 07/12/13/20/21）
  src/nem-selftest/SearchMacroTests.cpp
  # LLM の仕組み（NemAssist: 要求の形・SSE・ツールの往復・資格情報・*AI* の書式・ai の開始検査。ai.md。実 API は呼ばない）
  src/nem-selftest/AssistTests.cpp
  # Editor の統合点（Frames・部分編集・set-option の 2 段の対話・機能群の宣言と registry.json の突き合わせ。台本 08/10/15）
  src/nem-selftest/EditorIntegrationTests.cpp
  # キーボードマクロ・customize・ヘルプ（docs/survival-todo.md の T069〜T086。キー列と偽のミニバッファ）
  src/nem-selftest/MacroHelpCustomizeTests.cpp
  # 外部ツールの状態の画面と、依存が足りないときの失敗の表示（W-28）
  src/nem-selftest/ExternalToolsTests.cpp
  # 中核のミニバッファ（専用のバッファと窓。編集キー・補完の窓・入れ子・伏せ字）
  src/nem-selftest/MinibufferTests.cpp
  # 窓の閉じるボタンと終了の確かめ（Editor::requestCloseFrame）
  src/nem-selftest/CloseTests.cpp
  # マウス（点 → 窓・位置の計算と、中核の操作。実際のマウスは動かさない）
  src/nem-selftest/MouseTests.cpp
  # 対話の引数収集と履歴（全コマンドの洗い出し・nem.mac の interactive との突き合わせ・M-p の履歴。役E）
  src/nem-selftest/InteractiveTests.cpp
  src/nem-mcp/McpBridge.cpp
  # RenderTests が引く NemWin の純粋な計算（格子・配置・顔・Theme の色表・クリップボードの行末）。窓は作らない。
  src/NemWin/Renderer.cpp
  src/NemWin/ViewModel.cpp
  src/NemWin/Theme.cpp
  src/NemWin/Clipboard.cpp
  src/NemWin/KeyTranslate.cpp
  # LaunchTests が引く起動の口（引数・URL・WM_COPYDATA のペイロード）・FileAssoc（dryRun だけ。書かない）・DropTarget（pathsFromHDrop）
  src/NemWin/Launch.cpp
  src/NemWin/FileAssoc.cpp
  src/NemWin/DropTarget.cpp
)
# Renderer/Theme のリンクに要る物（d2d1・dwrite・dwmapi・windowsapp）。selftest は窓を作らないが、シンボルの解決に要る。
# Launch/FileAssoc/DropTarget: shell32（CommandLineToArgvW・DragQueryFileW）・advapi32（レジストリ）・ole32（RegisterDragDrop）
target_link_libraries(nem-selftest PRIVATE NemCore NemAssist d2d1 dwrite dwmapi windowscodecs windowsapp ole32 user32 shell32 advapi32)
# NemScript（WebView2）は SDK があるときだけリンクし、main.cpp の runScriptTests の宣言・呼び出しを NEM_HAVE_WEBVIEW2 で有効にする
if(NEM_HAVE_WEBVIEW2)
  target_link_libraries(nem-selftest PRIVATE NemScript)
  target_compile_definitions(nem-selftest PRIVATE NEM_HAVE_WEBVIEW2=1)
endif()

# ---- nem.exe のアイコン: nem.mac と同じ絵（external/nem.mac/Resources/AppIcon.png）から .ico をビルドの場所に作る（W-9: 複製をリポジトリに置かない） ----
#   nem-mcp.exe・nem-agent.exe は nem.mac と同じく素のコマンドで、アイコンを付けない。
if(NEM_HAVE_WEBVIEW2)
  set(NEM_ICON_SOURCE "${CMAKE_SOURCE_DIR}/external/nem.mac/Resources/AppIcon.png")
  set(NEM_ICON_SCRIPT "${CMAKE_SOURCE_DIR}/scripts/make-ico.ps1")
  set(NEM_ICON "${CMAKE_BINARY_DIR}/icon/nem.ico")
  add_custom_command(OUTPUT "${NEM_ICON}"
    COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${NEM_ICON_SCRIPT}" -Source "${NEM_ICON_SOURCE}" -Output "${NEM_ICON}"
    DEPENDS "${NEM_ICON_SOURCE}" "${NEM_ICON_SCRIPT}"
    VERBATIM)
  target_sources(nem PRIVATE src/NemWin/nem.rc "${NEM_ICON}")
  set_source_files_properties(src/NemWin/nem.rc PROPERTIES OBJECT_DEPENDS "${NEM_ICON}")
  target_include_directories(nem PRIVATE "${CMAKE_BINARY_DIR}/icon")
endif()
