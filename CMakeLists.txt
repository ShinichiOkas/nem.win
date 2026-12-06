# nem.win — Windows 専用・ネイティブの Emacs 系エディタ（W-1: C++20 / Win32 / DirectWrite+Direct2D / MSVC）。
# 境目は include/nem/ の 4 つ（Text.h・Snapshot.h・Input.h・JsPort.h）と Base.h。docs/architecture-win.md「境目の固定」。
#
# 部品と依存の向き（左は右だけを見る。逆向きの include・link をしない）:
#   NemBoundary : 境目の型の小さい実装（Inbox・resolveColor・routeRawKey）   → なし
#   NemText     : 本文（行の木・目印・取り消し・検索）                       → なし（OS の icu.dll）
#   NemCore     : 中核のアクター・Commands・Editor・JsPort                   → NemText・NemBoundary（Win32 の窓・描画・WebView2 に依存しない）
#   NemJsHost   : WebView2（窓なし・自分の STA のスレッド）                  → NemBoundary（WebView2 SDK は段 5 で足す）
#   NemShell    : 窓・DirectComposition・DirectWrite・TSF・OS 連携             → NemBoundary だけ（中核の内部を見ない）
#   nem    : 部品をつなぐ exe                                           → 全部
# ビルド: VsDevCmd（x64）の下で
#   cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build build --parallel 8
# 普段は build.ps1（VsDevCmd・順番待ちの scripts\lock.ps1・並列数を自分で扱う）
cmake_minimum_required(VERSION 3.25)
project(nem LANGUAGES CXX)

if(NOT MSVC)
  message(FATAL_ERROR "nem.win は MSVC でビルドする（W-1）")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX WINRT_NO_SOURCE_LOCATION)  # C++/WinRT が check_hresult に source_location（ソースの絶対パス）を焼かない
add_compile_options(/utf-8 /W4 /EHsc /permissive-)
# exe にソースの絶対パス（__FILE__・source_location・PDB の道。置き場に利用者名や PC の道が入りうる）を焼かない。配布するバイナリ
# （dist\）に個人・PC の情報が入らないため。ソースの根を固定の名前に写す（scripts\make-package.ps1 が焼かれていないことを検査する）
file(TO_NATIVE_PATH "${CMAKE_CURRENT_SOURCE_DIR}" nem_src_native)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/experimental:deterministic>" "$<$<COMPILE_LANGUAGE:CXX>:/pathmap:${nem_src_native}=nem.win>")  # /pathmap は /experimental:deterministic が要る

set(NEM_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/include")

# 版の番号の置き場は根の version.txt の 1 つだけ。大.小は対応している共通仕様の版、3 つ目は同じ仕様の版の中の修正番号
# （修正版を配るたびに上げる。nem.mac とは別に数え、仕様の版が上がったら 0 に戻す）。commit と日時は毎回のビルドで入る（cmake/build-info.cmake）
set(nem_version_file "${CMAKE_CURRENT_SOURCE_DIR}/version.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${nem_version_file}")
file(STRINGS "${nem_version_file}" NEM_VERSION_TEXT LIMIT_COUNT 1)
if(NOT NEM_VERSION_TEXT MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)$")
  message(FATAL_ERROR "version.txt は 大.小.修正 の 1 行にする: '${NEM_VERSION_TEXT}'")
endif()
set(nem_version_commas "${CMAKE_MATCH_1},${CMAKE_MATCH_2},${CMAKE_MATCH_3},0")
# 準拠している共通仕様の版（docs/spec/VERSION が正。手書き定数にしない。features.md §22・sync-spec.md 0.1.1）。M-x version・nem.specVersion・
# nem-mcp の serverInfo.version・exe の版の情報に同じ値を入れる
set(nem_spec_file "${CMAKE_CURRENT_SOURCE_DIR}/docs/spec/VERSION")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${nem_spec_file}")
file(STRINGS "${nem_spec_file}" NEM_SPEC_VERSION_TEXT LIMIT_COUNT 1)
if(NOT NEM_SPEC_VERSION_TEXT MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
  message(FATAL_ERROR "docs/spec/VERSION は 大.小.改訂 の 1 行にする: '${NEM_SPEC_VERSION_TEXT}'")
endif()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/nem_version.h" CONTENT
"#define NEM_VERSION \"@NEM_VERSION_TEXT@\"
#define NEM_VERSION_COMMAS @nem_version_commas@
#define NEM_VERSION_FOUR \"@NEM_VERSION_TEXT@.0\"
#define NEM_SPEC_VERSION \"@NEM_SPEC_VERSION_TEXT@\"
" @ONLY)

# Inbox.cpp の持ち主は役 A（中核）、ShellRules.cpp の持ち主は役 B（Shell）（docs/architecture-win.md「並列に書く役の分担」）
# 画面の桁の計算（nem/Cells.h）は中核と Shell（IME の未確定・ミニバッファ）の両方が使う
add_library(NemBoundary STATIC src/boundary/Inbox.cpp src/boundary/ShellRules.cpp src/boundary/Value.cpp src/boundary/Cells.cpp src/boundary/BoxDrawing.cpp)
target_include_directories(NemBoundary PUBLIC "${NEM_INCLUDE}")
target_link_libraries(NemBoundary PUBLIC icu)  # 端末の格子の桁（結合文字の判定）

add_library(NemText STATIC src/text/Text.cpp src/text/Graphemes.cpp src/text/Search.cpp src/text/Highlight.cpp)
target_include_directories(NemText PUBLIC "${NEM_INCLUDE}")
target_link_libraries(NemText PUBLIC icu)

add_library(NemCore STATIC src/core/Core.cpp src/core/JsPort.cpp
  src/core/Command.cpp src/core/KeyName.cpp src/core/Keymap.cpp src/core/Options.cpp src/core/Hooks.cpp src/core/Modes.cpp
  src/core/Coding.cpp src/core/FileIO.cpp src/core/Persist.cpp
  src/core/Editor.cpp src/core/Run.cpp src/core/View.cpp src/core/Commands.cpp src/core/Registry.cpp src/core/Declarations.cpp src/core/Features.cpp src/core/Startup.cpp src/core/Display.cpp src/core/Tables.cpp
  src/core/RegistryDump.cpp src/core/Packages.cpp
  src/core/Help.cpp src/core/NemApi.cpp src/core/SearchCommands.cpp src/core/CharFold.cpp src/core/QueryReplace.cpp src/core/KeyStateCommands.cpp src/core/CoreCommands.cpp src/core/PartialEdit.cpp
  src/text/CoreHighlighter.cpp)  # 色付けの本体を中核の口につなぐ（役 C）
target_link_libraries(NemCore PUBLIC NemText NemBoundary PRIVATE shell32 ole32 uuid advapi32 user32 shlwapi)
# 機能を載せ替える役のソース（置けば入る。登録は src/core/Features.cpp）
file(GLOB_RECURSE nem_feature_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/features/*.cpp")
list(FILTER nem_feature_sources EXCLUDE REGEX "/features/preview/window/")  # 窓は下の NemPreview（役 J）
if(nem_feature_sources)
  target_sources(NemCore PRIVATE ${nem_feature_sources})
endif()
# AI と外部操作の口（役 G）: LLM・M-x ai・外の口（AF_UNIX）と、MCP の中継 nem-mcp
target_link_libraries(NemCore PRIVATE ws2_32 winhttp)
target_link_libraries(NemCore PRIVATE version)  # 状態の画面の実行ファイルの版（役 N）
add_executable(nem-mcp src/nem-mcp/main.cpp src/nem-mcp/McpBridge.cpp)
target_link_libraries(nem-mcp PRIVATE NemCore)
target_include_directories(nem-mcp PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_executable(nem-agent src/nem-agent/main.cpp)
target_link_libraries(nem-agent PRIVATE NemCore NemJsHost)

# コマンドと設定項目の宣言は実装が持つ（src/core/Declarations.cpp）。共通仕様の registry.json はビルドに埋め込まない（#74）。
# 一致は scripts/iface-diff.ps1 が、実行ファイルが出す登録簿（--dump-registry）と仕様の写しを比べて確かめる
target_include_directories(NemCore PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

add_library(NemJsHost STATIC src/jshost/WebView2Host.cpp)
target_link_libraries(NemJsHost PUBLIC NemBoundary)
# WebView2 SDK（install.bat の [3/5] が external/webview2-sdk に取る。別の場所は -DNEM_WEBVIEW2_SDK=<dir>）
# 既定は上のディレクトリへたどって最初に在る external/webview2-sdk（.claude/worktrees の下の作業ツリーは元の checkout の物を使う）
set(nem_sdk_default "${CMAKE_CURRENT_SOURCE_DIR}/external/webview2-sdk")
set(nem_up "${CMAKE_CURRENT_SOURCE_DIR}/.")
foreach(nem_i RANGE 1 6)
  get_filename_component(nem_up "${nem_up}" DIRECTORY)
  if(EXISTS "${nem_up}/external/webview2-sdk/build/native/include/WebView2.h")
    set(nem_sdk_default "${nem_up}/external/webview2-sdk")
    break()
  endif()
endforeach()
set(NEM_WEBVIEW2_SDK "${nem_sdk_default}" CACHE PATH "WebView2 SDK (NuGet Microsoft.Web.WebView2)")
if(EXISTS "${NEM_WEBVIEW2_SDK}/build/native/include/WebView2.h")
  set(NEM_JS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/js")
  set(NEM_JS_GEN "${CMAKE_CURRENT_BINARY_DIR}/generated")
  add_custom_command(OUTPUT "${NEM_JS_GEN}/js_embed.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${NEM_JS_GEN}"
    COMMAND ${CMAKE_COMMAND} "-DIN_DIR=${NEM_JS_DIR}" "-DOUT=${NEM_JS_GEN}/js_embed.h" -P "${NEM_JS_DIR}/embed.cmake"
    DEPENDS "${NEM_JS_DIR}/worker.js" "${NEM_JS_DIR}/relay.js" "${NEM_JS_DIR}/embed.cmake"
    VERBATIM)
  target_sources(NemJsHost PRIVATE "${NEM_JS_GEN}/js_embed.h")
  target_include_directories(NemJsHost PRIVATE "${NEM_JS_GEN}")
  target_include_directories(NemJsHost SYSTEM PRIVATE "${NEM_WEBVIEW2_SDK}/build/native/include")
  target_compile_definitions(NemJsHost PRIVATE NEM_HAVE_WEBVIEW2=1)
  target_link_libraries(NemJsHost PUBLIC "${NEM_WEBVIEW2_SDK}/build/native/x64/WebView2LoaderStatic.lib" ole32 shlwapi version advapi32 user32)
else()
  message(WARNING "WebView2 SDK が無い（${NEM_WEBVIEW2_SDK}）。JsHost は「JavaScript は動きません」を返す代わりになる。install.bat [3/5] で取る")
endif()

add_library(NemShell STATIC src/shell/Shell.cpp src/shell/ShellKeys.cpp src/shell/ShellIme.cpp src/shell/InputMethods.cpp src/shell/ShellRender.cpp src/shell/ShellText.cpp
  src/shell/ShellClipboard.cpp src/shell/ShellLaunch.cpp src/shell/ShellPlacement.cpp
  src/shell/ShellDrop.cpp src/shell/ShellWinRt.cpp src/shell/ShellMenuDark.cpp)
target_link_libraries(NemShell PUBLIC NemBoundary
  PRIVATE user32 gdi32 ole32 oleaut32 uuid shell32 advapi32 dwmapi d3d11 dxgi dcomp d2d1 dwrite
          runtimeobject)
target_include_directories(NemShell PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")

# プレビューの別の窓（役 J。自分の STA のスレッドと WebView2。描画の写しだけを見る）
add_library(NemPreview STATIC src/features/preview/window/PreviewWindow.cpp)
target_link_libraries(NemPreview PUBLIC NemBoundary PRIVATE user32 gdi32 ole32 shell32 shlwapi dwmapi)
if(EXISTS "${NEM_WEBVIEW2_SDK}/build/native/include/WebView2.h")
  target_include_directories(NemPreview SYSTEM PRIVATE "${NEM_WEBVIEW2_SDK}/build/native/include")
  target_compile_definitions(NemPreview PRIVATE NEM_HAVE_WEBVIEW2=1)
  target_link_libraries(NemPreview PRIVATE "${NEM_WEBVIEW2_SDK}/build/native/x64/WebView2LoaderStatic.lib" version advapi32)
endif()

add_executable(nem WIN32 src/app/main.cpp src/app/Drive.cpp src/app/Conformance.cpp src/app/FakeProvider.cpp)
target_link_libraries(nem PRIVATE NemCore NemJsHost NemShell NemPreview)

# ビルドの版（commit・日時）。毎回のビルドで generated/build_info.h を書き直し、M-x version（NemCore）と
# exe の版の情報（src/app/version.rc）に同じ値を入れる。値が変わるので、毎回その 2 つを作り直してリンクする
set(nem_build_info "${CMAKE_CURRENT_BINARY_DIR}/generated/build_info.h")
add_custom_target(nem-build-info
  COMMAND ${CMAKE_COMMAND} "-DNEM_REPO=${CMAKE_CURRENT_SOURCE_DIR}" "-DNEM_OUT=${nem_build_info}" "-DNEM_VERSION=${NEM_VERSION_TEXT}" "-DNEM_SPEC=${NEM_SPEC_VERSION_TEXT}"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/build-info.cmake"
  BYPRODUCTS "${nem_build_info}"
  VERBATIM)
add_dependencies(NemCore nem-build-info)
add_dependencies(nem nem-build-info)
enable_language(RC)
target_sources(nem PRIVATE src/app/version.rc)
set_source_files_properties(src/app/version.rc PROPERTIES OBJECT_DEPENDS "${nem_build_info}")
target_include_directories(nem PRIVATE "$<$<COMPILE_LANGUAGE:RC>:${CMAKE_CURRENT_BINARY_DIR}/generated>")

# アプリのアイコン（役 B）。静的ライブラリの .rc は exe に入らないので exe に直接足す。.ico は scripts/make-ico.ps1 で作る。
set(NEM_ICON_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/external/nem.mac/Resources/AppIcon.png")
if(EXISTS "${NEM_ICON_SOURCE}")
  set(NEM_ICON "${CMAKE_CURRENT_BINARY_DIR}/nem.ico")
  set(NEM_ICON_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/scripts/make-ico.ps1")
  add_custom_command(OUTPUT "${NEM_ICON}"
    COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File "${NEM_ICON_SCRIPT}" -Source "${NEM_ICON_SOURCE}" -Output "${NEM_ICON}"
    DEPENDS "${NEM_ICON_SOURCE}" "${NEM_ICON_SCRIPT}" VERBATIM)
  add_custom_target(nem-icon DEPENDS "${NEM_ICON}")
  target_sources(nem PRIVATE src/shell/nem.rc)
  set_source_files_properties(src/shell/nem.rc PROPERTIES OBJECT_DEPENDS "${NEM_ICON}")
  target_include_directories(nem PRIVATE "$<$<COMPILE_LANGUAGE:RC>:${CMAKE_CURRENT_BINARY_DIR}>")
  add_dependencies(nem nem-icon)
else()
  message(WARNING "nem.mac の AppIcon.png が無い（git submodule update --init）。アイコン無しで作る")
endif()

# 端末エミュレータの文字の幅の単体の確かめ（プロセスも ConPTY も起こさない）。build.ps1 -Target nem-term-test の時だけ作る
add_executable(nem-term-test EXCLUDE_FROM_ALL tests/term-width/main.cpp src/features/terminal/TerminalEmulator.cpp)
target_link_libraries(nem-term-test PRIVATE NemBoundary icu)

# 端末の仕様（terminal.md）の必須の単体の確かめ（解析器・キー・セッション。子は起こさない）。build.ps1 -Target nem-term-spec の時だけ作る
add_executable(nem-term-spec EXCLUDE_FROM_ALL tests/term-spec/main.cpp src/features/terminal/TerminalEmulator.cpp
  src/features/terminal/TerminalKeys.cpp src/features/terminal/TerminalSession.cpp src/features/terminal/ConPtyProcess.cpp)
target_link_libraries(nem-term-spec PRIVATE NemBoundary icu)

# パッケージのヘッダの解析・要求の判定・package-load-list の単体の確かめ（Win32 も窓も JS も要らない）。build.ps1 -Target nem-package-test の時だけ作る
add_executable(nem-package-test EXCLUDE_FROM_ALL tests/packages/main.cpp src/core/Packages.cpp)
target_include_directories(nem-package-test PRIVATE "${NEM_INCLUDE}")

# 起動の引数の解釈（cli.md §1〜§3・§6・§8）の単体の確かめ（Win32 も窓も要らない）。build.ps1 -Target nem-cli-test の時だけ作る
add_executable(nem-cli-test EXCLUDE_FROM_ALL tests/cli/main.cpp src/features/os/CommandLine.cpp)

# 罫線（display.md §11・§11.2）の線の位置の観測（矩形だけを見る。窓も描画も要らない）。build.ps1 -Target nem-box-test の時だけ作る
add_executable(nem-box-test EXCLUDE_FROM_ALL tests/box/main.cpp)
target_link_libraries(nem-box-test PRIVATE NemBoundary)

# IME（TSF）の検証用の台座: 本物の Ime 層を隠れた窓につなぎ、偽の TIP で TSF の合成を起こす（tests/ime）。出荷しない。build.ps1 -Target nem-ime-harness の時だけ作る
add_executable(nem-ime-harness EXCLUDE_FROM_ALL tests/ime/main.cpp src/shell/ShellIme.cpp)
target_link_libraries(nem-ime-harness PRIVATE ole32 uuid user32 oleaut32)

# ヘッダーの依存が取れない状態（configure と build でコンソールのコードページが違う）でコンパイルしない。cmake/check-deps-prefix.cmake
if(CMAKE_GENERATOR MATCHES "Ninja")
  add_custom_target(nem-deps-check
    COMMAND ${CMAKE_COMMAND} "-DNEM_BUILD_DIR=${CMAKE_BINARY_DIR}" "-DNEM_CL=${CMAKE_CXX_COMPILER}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/check-deps-prefix.cmake"
    VERBATIM)
  get_property(nem_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
  foreach(nem_target IN LISTS nem_targets)
    get_target_property(nem_type ${nem_target} TYPE)
    if(NOT nem_type STREQUAL "UTILITY")
      add_dependencies(${nem_target} nem-deps-check)
    endif()
  endforeach()
endif()
