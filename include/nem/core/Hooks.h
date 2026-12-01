// NemCore: フック（options-modes.md §2.5・AD-5 界面 4）。名前ごとの (id, 関数) の並び。
// Win32 の窓・描画に依存しない。関数の引数はバッファの名前（文字列）だけ。
//
// 事象の一覧（registry.json の hooks。全部同期: 事象を起こした処理の中で、その場で順に走らせる）:
//   after-change-major-mode-hook  メジャーモードを変えるたび、<mode>-hook の後（同期）
//   after-save-hook               保存して「Wrote …」を出した後（同期）
//   find-file-hook                find-file で新しくバッファを作り、窓に出し、モードを決めた後（同期）
//   <mode>-hook                   そのモード（またはその子孫）に入ったとき。列の根 → 子の順（同期）
//   <minor>-hook                  マイナーモードを入れた・切ったとき（toggled の後。両方で走る）（同期）
// 非同期の事象（LLM の応答・compile の終わり・端末の出力）はフックではなく、それぞれの仕組みの口で受ける。
#pragma once

#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace nem::core {

class HookRegistry {
public:
    using Fn = std::function<void(const std::wstring& bufferName)>;

    // 名前を宣言する（一覧に載せる。走らせるときの必須条件ではない）。
    void declare(const std::wstring& hook);
    std::vector<std::wstring> declaredNames() const; // 辞書順

    // 足す。同じ名前・同じ id なら置き換える（並びの位置はそのまま）。
    void add(const std::wstring& hook, const std::wstring& id, Fn fn);
    // 外す。無ければ何もしない。
    void remove(const std::wstring& hook, const std::wstring& id);
    bool has(const std::wstring& hook, const std::wstring& id) const;
    size_t count(const std::wstring& hook) const;
    std::vector<std::wstring> ids(const std::wstring& hook) const; // 並びの順

    // 走らせる。誤り（NemError・std::exception）を出した関数はその場で外し、
    // 「<フック> のフック <id> を外しました: <誤り>」を message に出す（無ければ返り値だけ）。残りは続ける。
    // 返り値は出した文言の並び。
    std::vector<std::wstring> run(const std::wstring& hook, const std::wstring& bufferName);

    // エコーの口（表示側が入れる）。
    std::function<void(const std::wstring&)> message;

private:
    std::map<std::wstring, std::vector<std::pair<std::wstring, Fn>>> hooks_;
    std::map<std::wstring, bool> declared_;
};

// registry.json の hooks（22 件）を宣言する。
void declareCoreHooks(HookRegistry& hooks);

} // namespace nem::core
