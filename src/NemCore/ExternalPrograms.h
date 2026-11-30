// NemCore: 外部の実行ファイルの見つけ方・版・「何が足りないか」（W-28）。Win32 の窓・描画に依存しない。
//   見つけ方は子の起こし方（cmd.exe /d /s /c。W-11）に合わせる: 走らせるディレクトリ → PATH、拡張子は PATHEXT。
#pragma once

#include "NemCore/ExternalTools.h"

#include <optional>
#include <string>

namespace nem {

// cmd.exe が name を起こすときに選ぶファイル。directory が空なら PATH だけを探す。PATH の相対の項目は見ない。
std::optional<std::wstring> findProgram(const std::wstring& name, const std::wstring& directory = L"");

// コマンド行の先頭の語（引用 "…" は外す。先頭の @ と ( は飛ばす）。
std::wstring firstCommandWord(const std::wstring& commandLine);

// コマンド行の先頭の語が、cmd の内部コマンドでもなく、directory と PATH のどこにも無ければ、その語。
//   分からないもの（%変数% を含むなど）は nullopt。調べるのは先頭の語だけ（&& の後ろは見ない）。
std::optional<std::wstring> missingProgram(const std::wstring& commandLine, const std::wstring& directory);

// 上の語を使った「何が足りないか」の文言: `<語> が見つかりません（PATH）`。エコーは 1 行で右が切れるので短くする。
std::wstring missingProgramText(const std::wstring& program);

// directory が git の作業ツリーの中か（上へ .git を辿る。worktree では .git はファイル）。git と同じく GIT_CEILING_DIRECTORIES で止まり、
//   GIT_DIR があれば真。git は起こさない。
bool insideGitWorkTree(const std::wstring& directory);

// 実行ファイルの版の情報（版のリソース）。無ければ空。プロセスは起こさない。
std::wstring fileVersion(const std::wstring& path);

// 見つかったプログラムが起こせる形か。.exe・.com はファイルの頭を読んで確かめる（起こさない）。アプリの実行エイリアスと、
//   ほかの拡張子（.cmd・.bat など）は起こせるとみなす。
bool runnableProgram(const std::wstring& path);

// 見つかった実行ファイルの 1 行（`<label>: <場所>（版 …）`）。起こせない .exe は「壊れている／この PC で動かない」と書いて
//   unusable を立てる（起こさない）。版のリソースが無く、版を尋ねても外へ出ないと分かっている道具の .exe だけは、
//   裏で `--version` をシェルを経由せず直接走らせる（runProgram。5 秒で止める）。ほか（.cmd・.bat・知らないプログラム・
//   実行エイリアス）は起こさない。
ToolLine programLine(const std::wstring& label, const std::wstring& path);

} // namespace nem
