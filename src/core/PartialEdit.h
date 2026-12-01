// NemCore: 部分編集（concepts.md §13.2・features.md §21。台本 08・15）。
// buffer-lines・search-lines・replace-text・apply-patch。状態を持たず、毎回引数で「どこを読む／どう変える」を渡す。
// 引数 `buffer`（名前）の解決は Editor 側（無い名前は NemError「No such buffer: <名前>」）。ここは Buffer& を受ける。
// 文言は台本と一字一句同じ。Win32 の窓・描画には依存しない。
#pragma once

#include "nem/core/Editor.h"

#include <optional>
#include <string>
#include <vector>

namespace nem::core {

// buffer-lines {start, count}: start は 1 始まり（1 未満は 1）、count は 1〜2000 に丸める（既定 200）。
//   `<名前>: <s>-<last> 行目 / 全 <total> 行` ＋ `<行番号>| <本文>` の行（行番号は最後の行番号の桁数に右詰め）。
//   start が行数を超えれば `（<名前> は全 <total> 行。<start> 行目はありません）`。
std::wstring bufferLines(const Buffer& b, long long start = 1, long long count = 200);

// search-lines {regexp, limit}: 行ごとに照合し `<行番号>| <本文>`（詰めない）を limit 件まで（既定 100、1 未満は 1）。
//   超えたら `…ほか N 件`、最後に `（N 件 / 全 M 行）`。0 件は `（合う行はありません。全 M 行）`。
//   正規表現は OS 同梱の ICU（icu.h）。読めなければ NemError「正規表現が読めません: <regexp>」。小文字だけなら大小を区別しない。
std::wstring searchLines(const Buffer& b, const std::wstring& regexp, long long limit = 100);

// replace-text {old, new, all}: 完全一致（書記素の列として）を頭から重ならないように数える。
//   0 か所・複数（all でない）・空の old は NemError（文言は §13.2）。読み取り専用は「Buffer is read-only: <名前>」。
//   戻り値 `ok: N か所（3 行目・…）`（行は置き換えた後のバッファでの各置き換えの頭の行。10 個まで）。1 回の取り消しで戻る。
std::wstring replaceText(Buffer& b, const std::wstring& oldText, const std::wstring& newText, bool all = false);

// apply-patch {patch}: unified diff を当てる（読み方・照合・当て方は concepts.md §13.2）。
//   戻り値 `ok: <行> 行目: -<n> +<m>, …（全 N 行）`。echo に「パッチを当てました: …」の文言を入れる（塊の説明を「、」でつなぐ）。
std::wstring applyPatch(Buffer& b, const std::wstring& patch, std::wstring* echo = nullptr);

// ---- 内部の形（検査から確かめるために公開） ----

struct PatchOp {
    wchar_t kind = L' ';   // ' ' 文脈・'-' 削除・'+' 追加
    std::wstring text;
};

struct PatchHunk {
    long long oldStart = 1;                 // @@ の旧の頭（1 始まり・目安）
    long long newStart = 1;
    std::optional<long long> oldCount;      // @@ に書かれた数（読めなければ無し）
    std::optional<long long> newCount;
    std::vector<std::wstring> oldLines;     // 文脈＋消す行
    std::vector<std::wstring> newLines;     // 文脈＋足す行
    std::vector<PatchOp> ops;               // 行の順（文脈はバッファの元の行を残して当てる）
};

// パッチの文字列を塊に読む（誤りの文言は §13.2）。
std::vector<PatchHunk> parseUnifiedDiff(const std::wstring& patch);

// 塊の当たる行（0 始まり）を探す: 目安に近い順（上下交互）に、まず完全一致、だめなら行末の空白・タブを無視して。無ければ nullopt。
std::optional<long long> locateHunk(const PatchHunk& h, const std::vector<std::wstring>& lines, long long hint);

// 本文を行に割る（末尾の改行の後ろの空の行も 1 行として数える。§3.3 の数え方）。
std::vector<std::wstring> splitLines(const std::wstring& text);

} // namespace nem::core
