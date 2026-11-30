// NemCore: 外部ツール（外部の実行ファイル・外部の仕組み）の状態（W-28。nem.mac への提案は docs/proposal-external-tools.md）。
// 行の一覧と並びはここが持つ。中身の調べ方（probe）は依存を知っている層が差す:
//   中核（grep・シェル・端末・compile・外からの口）／NemAssist（AI）／NemScript（WebView2）。差されていない行は「未確認」。
// 調べる間も画面を止めない: すぐ分かること（ファイルの有無）は probe がその場で返し、時間のかかること（版の取得・接続）は
//   行の deferred に包んで裏のスレッドで走らせる。Win32 の窓・描画には依存しない。
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace nem {

// 行の状態。表示は [未確認]・[確認中]・[使える]・[一部使えない]・[使えない]。
enum class ToolState { Unchecked, Checking, Ok, Partial, Missing };
std::wstring toolStateText(ToolState s);

// 裏で調べた結果。
struct ToolLater {
    std::wstring value;                 // 行の値を置き換える
    std::optional<ToolState> state;     // 行の持ち主の状態を、これより悪ければこれにする（Missing > Partial > Ok）
    std::vector<std::wstring> fixes;    // 足す「直し方」
};

// 画面の 1 行（`    <label>: <value>`）。option があれば設定項目の行で、RET でその項目の customize を開く。
struct ToolLine {
    std::wstring label;
    std::wstring value;
    std::wstring option;                  // 設定項目の名前（無ければ空）
    std::function<ToolLater()> deferred;  // あれば value は仮の表示。裏で走らせて置き換える。参照を持たず値だけを捕まえる
    bool unusable = false;                // 見つかったが起こせないファイル（壊れている・この PC で動かない形式）
};

struct ToolReport {
    ToolState state = ToolState::Unchecked;
    std::vector<ToolLine> lines;
    std::vector<std::wstring> fixes; // 直し方（`    直し方: …`）

    ToolLine& add(std::wstring label, std::wstring value);
    ToolLine& addOption(std::wstring option, std::wstring value);
};

struct ToolContext {
    std::wstring directory; // 調べる基準のディレクトリ（grep・compile の既定はディレクトリで変わる）
};

using ToolProbe = std::function<ToolReport(const ToolContext&)>;

struct ToolEntry {
    std::wstring id;
    std::wstring title;
    std::wstring commands; // 使うコマンド・機能
    ToolProbe probe;       // 無ければ「未確認」のまま
    ToolReport report;
};

class ExternalTools {
public:
    ExternalTools();
    ~ExternalTools();
    ExternalTools(const ExternalTools&) = delete;
    ExternalTools& operator=(const ExternalTools&) = delete;

    // 行を宣言する（同じ id なら置き換えず題とコマンドだけ直す。並びは宣言の順）。
    void declare(const std::wstring& id, const std::wstring& title, const std::wstring& commands);
    // 行の調べ方を差す（無い id なら末尾に行を足す）。
    void setProbe(const std::wstring& id, ToolProbe probe);

    // 全部を調べ直す。すぐ分かることは戻る前に入り、deferred は裏で走る（post が無ければその場で走らせる）。
    void refresh(const std::wstring& directory);
    // すぐ分かることだけを調べ直す（設定項目を変えた後の作り直し。裏の調べは直前の refresh と同じ内容なら結果を持ち越す）。
    void reevaluate();

    const std::vector<ToolEntry>& entries() const { return entries_; }
    const ToolEntry* find(const std::wstring& id) const;
    const std::wstring& directory() const { return directory_; }
    bool checked() const { return checked_; }
    int pending() const; // 裏で走っている調べの数

    // 裏の結果を主スレッドへ渡す口（Editor が runOnMain を差す）。空の関数を返すなら、その場で走らせる。
    std::function<std::function<void(std::function<void()>)>()> poster;
    // 裏の結果が入った後に主スレッドで呼ぶ（画面の作り直しと描き直し）。
    std::function<void()> onChanged;

private:
    struct Shared;
    void run(bool keepResults);

    std::vector<ToolEntry> entries_;
    std::wstring directory_;
    bool checked_ = false;
    std::shared_ptr<Shared> shared_;
};

} // namespace nem
