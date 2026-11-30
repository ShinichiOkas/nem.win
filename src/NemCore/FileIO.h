// NemCore: ファイルの読み書き（files-state.md §3）とパスの表記（W-10）。
// Win32 の窓・描画には依存しない。ファイル系の Win32（CreateFileW・ReplaceFileW・IFileOperation）だけ使う。
// 中核（Editor・Buffer）が本物になるまでは、ここは「バッファのファイルの状態」を FileState として持ち、
// Editor 側はこの関数を呼んでバッファの本文と結び付ける（接続の口は末尾の「中核に要る API」）。
#pragma once

#include "NemCore/Buffer.h"
#include "NemCore/Coding.h"
#include "NemCore/Value.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace nem {

// ---- パス（W-10: 中も外も OS の表記。`\` 区切り・ドライブ文字は大文字。`~` は `~/`＋残り） ----

// %USERPROFILE%（末尾の区切りなし）。無ければ空。
std::wstring homeDirectory();

// `~`・`~/x`・`~\x` を %USERPROFILE% で展開する。ほかはそのまま。
std::wstring expandTilde(const std::wstring& path);

// ドライブ文字（`C:\`・`C:/`）か UNC（`\\server\share`・`//server/share`）で始まるか。
bool isAbsolutePath(const std::wstring& path);

// 絶対パスにする: `~` を展開し、相対なら baseDir から、`.`・`..` を解き、`/` を `\` に、ドライブ文字を大文字に。
// 末尾の区切りは取る（ルート `C:\` は残す）。実在は問わない。
std::wstring absolutePath(const std::wstring& path, const std::wstring& baseDir);

// 表示用: ホームの下なら `~/` ＋ 残り（残りの区切りは OS の `\`）。ほかは絶対パスのまま。
std::wstring displayPath(const std::wstring& absPath);

// ミニバッファで打ったファイル名: 区切りの後ろに「ドライブ文字の指定」「~」「\\ で始まる UNC」が現れたら、そこから後ろを採る。
//   入力欄の初期値（いまのディレクトリ）を消さずに絶対パスを打ち足せる。Windows のパスの途中に `C:` は現れないので曖昧にならない。
std::wstring substituteTypedPath(const std::wstring& typed);

// 起動時の *scratch* のディレクトリ（concepts.md §2.8）: プロセスのカレントディレクトリ cwd。空・ドライブや共有のルート・
//   システムの場所（systemRoot の中）ならホーム。末尾の区切りは付けない。
std::wstring startupDirectory(const std::wstring& cwd, const std::wstring& systemRoot);
std::wstring startupDirectory();

// 末尾の名前・親ディレクトリ。
std::wstring fileNameOf(const std::wstring& path);
std::wstring directoryOf(const std::wstring& path);

// 台本の実行器が比べる前に `/` へ揃えるための補助（W-10。中では使わない）。
std::wstring toSlashes(const std::wstring& path);

// ---- OS のファイル ----

bool fileExists(const std::wstring& absPath);
bool isDirectory(const std::wstring& absPath);

// 読む。無ければ nullopt。あるのに読めなければ NemError「Cannot read <パス>: <理由>」。
std::optional<std::vector<unsigned char>> readFileBytes(const std::wstring& absPath);

// 一時ファイルに書いてから置き換える（atomic）。親ディレクトリが無ければ作る。失敗は NemError「<パス> に書けません: <理由>」。
void writeFileAtomic(const std::wstring& absPath, const std::vector<unsigned char>& bytes);

// 最終更新時刻（FILETIME を 64 ビットにしたもの）。無ければ nullopt。
std::optional<unsigned long long> lastWriteTime(const std::wstring& absPath);

// ごみ箱へ（IFileOperation・FOFX_RECYCLEONDELETE。確認の窓は出さない）。失敗は NemError。
//   ごみ箱を使えない場所のものは消さずに失敗する。戻り値はごみ箱の中の実体のパス（分からなければ空）。
std::wstring moveToTrash(const std::wstring& absPath);

// Win32 の誤りコードを日本語でなく OS の文言で（文末の改行は除く）。
std::wstring win32ErrorMessage(unsigned long code);

// ---- バッファのファイルの状態（§3.6 の読む側・保存の側の明示を別に持つ） ----

struct FileState {
    std::optional<std::wstring> path;      // 絶対パス（無ければファイルの無いバッファ）
    FileCoding coding;                     // いまの coding（保存に使う・describe-coding-system が返す）
    std::optional<Encoding> readExplicit;  // revert-buffer-with-coding-system で指定して読んだ文字コード
    std::optional<FileCoding> saveExplicit;// set-buffer-file-coding-system で明示した coding
    unsigned long long lastWrite = 0;      // 読んだ・書いたときのファイルの最終更新時刻（0 は無い）
};

struct LoadResult {
    std::wstring text;    // LF に揃えた本文
    FileCoding coding;    // 読んだ coding
    bool existed = false; // ファイルがあったか（無ければ text は空・coding は既定）
    unsigned long long lastWrite = 0;
};

// §3.2 でファイルを読む。forced があればその文字コードだけ試す。無いファイルは existed=false・空・既定（§3.4 「(New file)」）。
LoadResult loadFile(const std::wstring& absPath, std::optional<Encoding> forced = std::nullopt);

// 外部での変更の検出: 読んだ・書いた時刻とディスクの時刻が違うか（無いファイル・時刻 0 は偽）。
bool modifiedOutside(const FileState& st);

// §3.3 保存の符号化（coding を使う。表せない文字の誤りはそのまま投げる）。
std::vector<unsigned char> encodeForSave(const std::wstring& text, const FileState& st);

// §3.3 保存: 符号化して atomic に書き、lastWrite を更新する。path が無ければ NemError「Buffer has no file（path を与える）」。
void saveToFile(FileState& st, const std::wstring& text);

// §3.6 set-buffer-file-coding-system。coding・eol はどちらも省略可。戻り値はエコーの name。
// coding を与えたとき bom は名前で決まり、eol だけなら bom は変えない。変えた後の全体を saveExplicit に覚える。
std::wstring setBufferFileCodingSystem(FileState& st, const std::optional<std::wstring>& coding, const std::optional<std::wstring>& eol);

// §3.6 revert-buffer-with-coding-system の読み直し。coding を与えればその文字コードで読み readExplicit に覚え saveExplicit を忘れる。
// 省略なら判定し直して readExplicit を忘れ、saveExplicit は保つ。戻り値の coding は「読んだ coding」（エコーの name）。
// st.coding は保存の側の明示があればそれ、無ければ読んだ coding になる。
LoadResult revertWithCoding(FileState& st, const std::optional<std::wstring>& coding);

// §3.6 revert-buffer（ファイルのバッファ）。readExplicit があればそれで、無ければ判定し直す。st.coding の決め方は上と同じ。
LoadResult revertBuffer(FileState& st);

// describe-coding-system の戻り値の材料（Value に組むのは接続側）: coding・eol・bom・name。
struct CodingDescription {
    std::wstring coding;
    std::wstring eol;
    bool bom;
    std::wstring name;
};
CodingDescription describeCoding(const FileCoding& c);

// §3.4 バッファ名: ファイル名が既にあれば `名前<2>`・`名前<3>`…。
std::wstring uniqueBufferName(const std::wstring& base, const std::vector<std::wstring>& existing);

// ---- §4.1 開く要求（起動の口 NemWin/Launch の OpenRequest::toArgs() が作る引数を受ける側） ----

// find-file の構造化引数 {path: string, line?: integer, column?: integer}（registry.json の形）を読んだもの。
struct OpenArgs {
    std::wstring path;                 // 絶対パス（OS の表記・W-10。相対は baseDir から。`\\wsl$\…` の UNC はそのまま・W-27）
    std::optional<long long> line;     // 1 始まり（丸めは positionForLineColumn）
    std::optional<long long> column;   // 1 始まり・文字（書記素）の数
};
// args は Value のオブジェクト。path が無い・文字列でない → NemError「path を与える」。line/column は整数以外なら無視。
// 文字列 1 つ（旧い呼び方）が来たときはそれを path とみなす。
OpenArgs parseOpenArgs(const Value& args, const std::wstring& baseDir);
// §4.1 の 3: 行は 0 以下なら 1 行目・行数を超えれば最終行、桁は行末で切る。line が無ければ 0（先頭）。戻り値は書記素の位置。
long long positionForLineColumn(const Buffer& b, std::optional<long long> line, std::optional<long long> column);

// 開く・保存のたびに外へ知らせる口（ジャンプリストの最近使ったファイル `nem::jumplist::noteRecentFile` などを main.cpp で配線する）。
//   saved は saveToFile が成功のたびに呼ぶ。opened は Editor の find-file が（Dired でなくファイルを）開いたときに notifyFileOpened で呼ぶ。
struct FileEvents {
    std::function<void(const std::wstring& absPath)> opened;
    std::function<void(const std::wstring& absPath)> saved;
};
FileEvents& fileEvents();
void notifyFileOpened(const std::wstring& absPath);

// ---- 中核に要る API（接続のとき Editor から呼ぶ。ここでは宣言だけ） ----
// find-file(args): parseOpenArgs → isDirectory(path) なら Dired（Dired.h は別の役。無ければ「未実装: dired」で落とさない）→
//   既に開いているバッファ（path で比べる）があればそれ → 無ければ loadFile → uniqueBufferName →
//   バッファを作り text を置き、FileState を結び付け、existed=false ならエコー「(New file)」→ モードを決め find-file-hook →
//   positionForLineColumn で窓のポイントを置き recenter → notifyFileOpened(path)。誤りはエコーに出して残りの要求を続ける（§4.1 の 4）。
// save-buffer: 変更なしなら「(No changes need to be saved)」→ saveToFile → 変更の印を外し「Wrote <絶対パス>」→ after-save-hook。
// write-file: path を absolutePath にして FileState.path を替え saveToFile → バッファ名をファイル名に（uniqueBufferName）。
// revert-buffer / revert-buffer-with-coding-system: 上の関数で読み直し、本文を置き換え（取り消しに残さない）、
//   ポイントは末尾で切る → エコー「Reverted <ファイル名> (<name>)」。ファイルの無いバッファは「このバッファは読み直せません」。
// insert-file: loadFile した text をポイントに挿入（coding は変えない）。
// delete-by-moving-to-trash: moveToTrash。

} // namespace nem
