// NemCore: Dired。features.md §1。Win32 の窓・描画に依存しない（kernel32・shlwapi の StrCmpLogicalW だけ）。
// 一覧の書式（41 桁目から名前）・並び（自然順・日付順）・印・dired-list の戻り値はここで作る。
// エディタへの口は EditorHost（ShellCommand.h）。
#pragma once

#include "NemCore/Command.h"
#include "NemCore/ShellCommand.h"
#include "NemCore/Value.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace nem {

// 一覧の 1 項目。
struct DiredEntry {
    std::wstring name;        // `..` を含む。ディレクトリでも末尾の `/` は付けない（書式で付ける）
    bool dir = false;         // ディレクトリ（ディレクトリを指すシンボリックリンクを含む）
    bool symlink = false;
    bool readOnly = false;    // W-19: 読み取り専用なら r-xr-xr-x
    unsigned long long size = 0;
    long long modifiedUnix = 0; // 変更時刻（UTC・秒）
    bool flagged = false;     // 消す印 D
};

// 名前の自然順（StrCmpLogicalW。数字を数として比べ、大小を区別しない。W-19）。
int naturalCompare(const std::wstring& a, const std::wstring& b);

// 大きさの表記（1024 未満はそのまま。以上は K/M/G/T、10 未満は小数 1 桁）。
std::wstring formatDiredSize(unsigned long long bytes);

// 変更時刻 `yyyy-MM-dd HH:mm`（地方時）。
std::wstring formatDiredTime(long long unixSeconds);

// ISO 8601（UTC、Z）。dired-list の modified。
std::wstring formatIso8601Utc(long long unixSeconds);

// 項目の行（`<印> <種類><権限>  <大きさ 7 右寄せ>  <時刻>  ` を 41 桁に詰めて名前。ディレクトリは末尾 `/`）。
std::wstring formatDiredLine(const DiredEntry& e);

// 見出しの行（空白 2 つ＋ディレクトリ〈ホームは ~〉＋ `:`）。
std::wstring formatDiredHeader(const std::wstring& directory);

// 名前の桁（0 始まり）。ポイントを置く位置。
constexpr long long kDiredNameColumn = 41;

// ディレクトリを読む（`..` を先頭に、`.` 以外の全部。隠しファイルも）。並べ替えはしない。
std::vector<DiredEntry> readDirectory(const std::wstring& directory);

// 並べ替え（`..` は常に先頭。byDate なら新しい順、ほかは名前の自然順）。
void sortDiredEntries(std::vector<DiredEntry>& entries, bool byDate);

// Dired バッファ 1 つの状態。
struct DiredState {
    std::wstring directory;     // 正規化した絶対パス（末尾の区切りなし。ルートは `C:\`）
    std::wstring bufferName;    // `src/`・`src/<2>`
    std::vector<DiredEntry> entries;
    bool byDate = false;
    bool sortToggled = false;   // s を一度でも押した（モードラインに by date／by name を足す）
    long long pointLine = 2;    // 1 始まり（1 行目は見出し・2 行目は `..`）

    // 作った直後・名前が見つからないときの行: `..` の次の項目（無ければ `..`）。
    long long defaultLine() const { return entries.size() > 1 ? 3 : 2; }

    // 本文（見出し＋項目の行。各行の末尾に \n）。
    std::wstring text() const;
    // ポイントの行の項目（見出しの行なら nullptr）。
    const DiredEntry* entryAtPoint() const;
    DiredEntry* entryAtPoint();
    long long entryCount() const { return static_cast<long long>(entries.size()); }
};

class DiredEngine {
public:
    explicit DiredEngine(EditorHost& host);

    // dired。ディレクトリでなければ誤り「ディレクトリではありません: <パス>」。戻り値はバッファ名。
    // 同じディレクトリの Dired があればそれに切り替える（読み直さない）。
    Value dired(const std::wstring& directory);
    // dired-list（いまの Dired バッファ）。
    Value diredList();
    Value flagFileDeletion(long long count);
    Value unmark(long long count);
    Value doFlaggedDelete(bool confirm);
    // 対話で尋ねるために使う: 印のある名前・delete-by-moving-to-trash・写す元の名前（`..` や見出しの行は誤り）。
    std::vector<std::wstring> flaggedNames();
    bool movesToTrash() const;
    std::wstring copySourceName();
    Value doCopy(const std::wstring& to);
    Value findFile();
    Value upDirectory();
    Value sortToggle();
    Value nextLine(long long count);
    Value previousLine(long long count) { return nextLine(-count); }
    Value revert();

    // バッファが閉じられた（状態を捨てる。同じディレクトリは次の dired で作り直す）。
    void forget(const std::wstring& bufferName) { states_.erase(bufferName); }

    // いまのバッファの Dired の状態（Dired でなければ nullptr）。
    DiredState* current();
    DiredState* stateOf(const std::wstring& bufferName);
    DiredState* stateForDirectory(const std::wstring& directory);

    // バッファ名の決め方（最後の名前＋`/`。重なれば `<2>`）。
    std::wstring bufferNameFor(const std::wstring& directory) const;

    void registerCommands(CommandRegistry& reg);

    // パスを正規化する（絶対パス・末尾の区切りなし・`~` の展開）。
    static std::wstring normalizePath(const std::wstring& path, const std::wstring& base);

private:
    // バッファのポイントの行を pointLine へ取り込む（いまのバッファが st のときだけ。正はバッファのポイント）。
    void syncFromBuffer(DiredState& st);
    // pointLine の行の名前の頭（41 桁目）へバッファのポイント・窓を動かす。
    void gotoPointLine(DiredState& st);
    // いまのバッファの Dired の状態。Dired でなければ誤り。
    DiredState& require();
    void render(DiredState& st, bool create = false);
    void refresh(DiredState& st, bool keepFlags);
    DiredState& open(const std::wstring& directory);
    std::wstring currentBufferName() const;

    EditorHost& host_;
    std::map<std::wstring, DiredState> states_; // バッファ名 → 状態
};

} // namespace nem
