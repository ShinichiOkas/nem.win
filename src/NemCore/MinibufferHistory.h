// NemCore: ミニバッファの履歴（M-p / M-n・~/.nem/history.json）。Win32 の窓・描画に依存しない。
// 仕様: features.md §7、files-state.md（history.json）。履歴は入力の種類（command・file・buffer・shell-command・grep・ai・replace …）ごと。
// 中核の Editor・Options が main にまだ無いので、ホストを仮の抽象で切る（接続の段で Editor に合わせる）。
#pragma once

#include "NemCore/Macros.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace nem::history {

using Error = macro::Error;

// 中核への口（仮）。
struct HistoryHost {
    virtual ~HistoryHost() = default;
    // 設定 savehist-mode（既定 true）。false なら書かない。
    virtual bool savehistMode() = 0;
    // ~/.nem/history.json のパス。空なら保存しない（検証の環境）。
    virtual std::wstring historyFile() = 0;
    // いまミニバッファで読んでいる入力の履歴の名前。読んでいなければ nullopt。
    virtual std::optional<std::wstring> currentHistoryName() = 0;
    virtual std::wstring minibufferText() = 0;
    virtual void setMinibufferText(const std::wstring& s) = 0;
    // ミニバッファの末尾に「 [text]」を一瞬出す（Emacs の minibuffer-message）。
    virtual void flash(const std::wstring& text) = 0;
    virtual void message(const std::wstring& s) = 0;
};

class MinibufferHistory {
public:
    static constexpr size_t limit = 100;

    explicit MinibufferHistory(HistoryHost& host) : host_(host) {}

    // 名前の履歴（古い順。最新が末尾）。
    std::vector<std::wstring> history(const std::wstring& name) const;
    const std::map<std::wstring, std::vector<std::wstring>>& all() const { return histories_; }

    // 確定した入力を足す（空は足さない。同じものは前から除いて末尾へ。100 件を超えたら古い方から落とす）。保存する。
    // 中断（C-g）・伏せ字の入力は呼ぶ側が足さない。
    void add(const std::wstring& name, const std::wstring& s);

    // たどる（-1: 古い方へ M-p、+1: 新しい方へ M-n）。
    // 「No history」「Beginning of history; no preceding item」「End of history; no default available」を flash。
    void move(int d);
    // 読み始め・読み終わりで呼ぶ（たどる位置と書きかけの退避を捨てる）。
    void resetCursor();

    // clear-minibuffer-history {name}: 名前を省くと全部（保存した履歴からも）。
    // 「履歴 <name> を消しました」「履歴をすべて消しました」
    void clear(const std::optional<std::wstring>& name);

    // ---- 保存（~/.nem/history.json: {name: ["古い", …, "新しい"]}）----
    // 読む。読めなかったとき false（起動のまとめ「読めなかったもの」用）。
    bool load();
    void save();

    static std::wstring historiesJson(const std::map<std::wstring, std::vector<std::wstring>>& h);
    // 読めない形は Error。配列でない値・文字列でない要素は捨てる。
    static std::map<std::wstring, std::vector<std::wstring>> parseHistoriesJson(const std::wstring& text);

private:
    HistoryHost& host_;
    std::map<std::wstring, std::vector<std::wstring>> histories_;
    std::optional<size_t> index_;  // たどっている位置（末尾＝書きかけ なら nullopt）
    std::wstring stash_;           // たどり始める前の書きかけ
};

} // namespace nem::history
