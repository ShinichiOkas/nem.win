# nem.win の作り直し（ブランチ rewrite）。今の src/ を土台にしない独立のプロジェクト。
# 境目は include/nem/ の 4 つ（Text.h・Snapshot.h・Input.h・JsPort.h）と Base.h。docs/architecture-win.md「境目の固定」。
#
# 部品と依存の向き（左は右だけを見る。逆向きの include・link をしない）:
#   NemBoundary : 境目の型の小さい実装（Inbox・resolveColor・routeRawKey）   → なし
#   NemText     : 本文（行の木・目印・取り消し・検索）                       → なし（OS の icu.dll）
#   NemCore     : 中核のアクター・Commands・Editor・JsPort                   → NemText・NemBoundary（Win32 の窓・描画・WebView2 に依存しない）
#   NemJsHost   : WebView2（窓なし・自分の STA のスレッド）                  → NemBoundary（WebView2 SDK は段 5 で足す）
#   NemShell    : 窓・DirectComposition・DirectWrite・TSF・OS 連携             → NemBoundary だけ（中核の内部を見ない）
#   nem-next    : 部品をつなぐ exe                                           → 全部
# ビルド: VsDevCmd（x64）の下で
#   cmake -S next -B next/build -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build next/build --parallel 8
cmake_minimum_required(VERSION 3.25)
project(nem_next LANGUAGES CXX)

if(NOT MSVC)
  message(FATAL_ERROR "nem.win は MSVC でビルドする（W-1）")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")

add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
add_compile_options(/utf-8 /W4 /EHsc /permissive-)

set(NEM_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/include")

# Inbox.cpp の持ち主は役 A（中核）、ShellRules.cpp の持ち主は役 B（Shell）（docs/architecture-win.md「並列に書く役の分担」）
add_library(NemBoundary STATIC src/boundary/Inbox.cpp src/boundary/ShellRules.cpp src/boundary/Value.cpp)
target_include_directories(NemBoundary PUBLIC "${NEM_INCLUDE}")

add_library(NemText STATIC src/text/Text.cpp src/text/Graphemes.cpp src/text/Search.cpp)
target_include_directories(NemText PUBLIC "${NEM_INCLUDE}")
target_link_libraries(NemText PUBLIC icu)

add_library(NemCore STATIC src/core/Core.cpp src/core/JsPort.cpp
  src/core/Command.cpp src/core/KeyName.cpp src/core/Keymap.cpp src/core/Options.cpp src/core/Hooks.cpp src/core/Modes.cpp
  src/core/Coding.cpp src/core/FileIO.cpp src/core/Persist.cpp)
target_link_libraries(NemCore PUBLIC NemText NemBoundary)

add_library(NemJsHost STATIC src/jshost/WebView2Host.cpp)
target_link_libraries(NemJsHost PUBLIC NemBoundary)

add_library(NemShell STATIC src/shell/Shell.cpp)
target_link_libraries(NemShell PUBLIC NemBoundary)

add_executable(nem-next src/app/main.cpp)
target_link_libraries(nem-next PRIVATE NemCore NemJsHost NemShell)
