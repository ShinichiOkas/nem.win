// nem 自身の grep（外部の道具に頼らない。features.md §3）。仕様の既定の道具 `grep -rnHI --exclude-dir=.git -e <語> <場所>` は、
// Windows には標準の grep が無い。M-x grep・pattern つきの grep・compile が走らせる `grep …` の命令が、PATH の grep を見つけられないとき、
// この実装がその命令を読んで ICU の正規表現で走らせる（UTF-8 の日本語も探せる。.gitignore には従わず、仕様の既定と同じ集合を探す）。
// 読めない形（パイプ・知らない選択肢）は受けない（false を返し、呼び出し側が従来どおりシェルへ渡す）。
#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace nem::proc {

struct GrepPlan {
    std::wstring pattern;
    bool extended = false, fixed = false, ignoreCase = false, word = false, lineNumber = false, withName = true;
    bool recursive = false, skipBinary = false;
    std::vector<std::wstring> excludeDirs, includes, excludes, paths;
};

// command が「grep の選択肢と語と場所」だけの命令なら true（plan に読んだ内容）。PATH に grep が在るかは見ない
bool parseGrepCommand(const std::wstring& command, GrepPlan& plan);

// PATH に grep.exe が在るか
bool grepOnPath();

// 走らせる。出た行（末尾の改行なし）を sink へ渡す。cancel が真になったら止める。戻り値は grep の終了コード（0 当たり・1 無し・2 誤り）
int runGrep(const GrepPlan& plan, const std::wstring& directory, const std::function<void(const std::wstring&)>& sink,
            const std::atomic<bool>& cancel);

}  // namespace nem::proc
