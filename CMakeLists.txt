# nem.win — Windows 専用・ネイティブの Emacs 系エディタ（W-1: C++20 / Win32 / DirectWrite+Direct2D / MSVC）
cmake_minimum_required(VERSION 3.21)
project(nem LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ツールチェーン（W-1）: 本線は MSVC。clang は AI の確かめ用の代替経路（配布は MSVC）
#   - MSVC（cl.exe）: 本線
#   - clang-cl（CMAKE_CXX_COMPILER_FRONTEND_VARIANT=MSVC）: MSVC 互換のフラグを当てる
#   - llvm-mingw の clang++（GNU フロントエンド）: 静的リンク（libc++.dll を配らない）
#   - それ以外は FATAL_ERROR
set(NEM_CLANG_GNU OFF)
if(MSVC)
  # cl.exe と clang-cl の両方（CMake は clang-cl でも MSVC=TRUE）
  if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    message(STATUS "nem.win: toolchain = clang-cl (alternate; distribution is MSVC)")
  else()
    message(STATUS "nem.win: toolchain = MSVC (main line)")
  endif()
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
  set(NEM_CLANG_GNU ON)
  message(STATUS "nem.win: toolchain = clang++ GNU-style, e.g. llvm-mingw (alternate; distribution is MSVC)")
else()
  message(FATAL_ERROR "nem.win は MSVC（Visual Studio Build Tools）でビルドする（W-1）。代替は clang-cl / llvm-mingw の clang++ のみ。検出: ${CMAKE_CXX_COMPILER_ID}")
endif()

# 共通のコンパイル設定（UNICODE・UTF-8 のソース・警告レベル）
add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
if(NEM_CLANG_GNU)
  # llvm-mingw: ソースは既定で UTF-8。静的リンクで単一 exe（libc++・libunwind の dll を要らなくする）
  #   -municode: wWinMain / wmain をエントリにする（mingw の既定は WinMain / main）
  add_compile_options(-Wall -Wextra -municode)
  add_link_options(-static -municode)
else()
  # MSVC と clang-cl に共通のフラグ
  add_compile_options(/utf-8 /W4 /EHsc /permissive-)
endif()

# ---- NemCore: UI 非依存の中核（Win32 の窓・描画に依存させない） ----
add_library(NemCore STATIC
  src/NemCore/Command.cpp
  src/NemCore/Buffer.cpp
  src/NemCore/SurvivalCommands.cpp
)
target_include_directories(NemCore PUBLIC src)

# ---- QuickJS-ng（W-2・唯一の外部依存）: 次の段で入れる ----
# 置き場: external/quickjs-ng（git submodule）。入れたら src/NemScript/ とともに
#   add_subdirectory(external/quickjs-ng) 相当で静的に結び、NemCore とは分けて NemScript から束ねる。

# ---- nem: Win32 の exe（サブシステム WINDOWS） ----
add_executable(nem WIN32
  src/NemWin/main.cpp
)
target_link_libraries(nem PRIVATE NemCore d2d1 dwrite user32 gdi32)

# ---- nem-selftest: コンソール exe。NemCore を叩く最小の検査 ----
add_executable(nem-selftest
  src/nem-selftest/main.cpp
)
target_link_libraries(nem-selftest PRIVATE NemCore)
