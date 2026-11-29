# nem.win — Windows 専用・ネイティブの Emacs 系エディタ（W-1: C++20 / Win32 / DirectWrite+Direct2D / MSVC）
cmake_minimum_required(VERSION 3.21)
project(nem LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT MSVC)
  message(FATAL_ERROR "nem.win は MSVC（Visual Studio Build Tools）でビルドする（W-1）")
endif()

# 共通のコンパイル設定（UNICODE・UTF-8 のソース・警告レベル）
add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
add_compile_options(/utf-8 /W4 /EHsc /permissive-)

# ---- NemCore: UI 非依存の中核（Win32 の窓・描画に依存させない） ----
add_library(NemCore STATIC
  src/NemCore/Command.cpp
  src/NemCore/Buffer.cpp
  src/NemCore/SurvivalCommands.cpp
  src/NemCore/Coding.cpp
  src/NemCore/FileIO.cpp
  src/NemCore/Persist.cpp
  src/NemCore/KeyName.cpp
  src/NemCore/Keymap.cpp
)
target_include_directories(NemCore PUBLIC src)
# FileIO のごみ箱（IFileOperation）と SHCreateItemFromParsingName、Persist の ACL（SDDL の変換）
target_link_libraries(NemCore PUBLIC ole32 shell32 advapi32)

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
