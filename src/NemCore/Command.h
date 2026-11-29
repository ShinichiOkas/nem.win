// NemCore: Command の登録簿（最小）。Win32 の窓・描画に依存しない。
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace nem {

// コマンド 1 件。名前・doc・実装の有無。
struct Command {
    std::wstring name;
    std::wstring doc;
    bool implemented = false;
    // 呼ぶと結果の文字列（ミニバッファに出すもの）を返す。
    std::function<std::wstring()> run;
};

// 登録簿。名前で引く。
class CommandRegistry {
public:
    // 実装つきで登録する。
    void define(const std::wstring& name, const std::wstring& doc, std::function<std::wstring()> run);

    // 未実装として登録する（UI ファースト）。呼ぶと「未実装: <name>」を返す。
    void defineUnimplemented(const std::wstring& name, const std::wstring& doc = L"");

    // 名前で探す。無ければ nullptr。
    const Command* find(const std::wstring& name) const;

    // 名前で呼ぶ。無ければ nullopt。
    std::optional<std::wstring> call(const std::wstring& name) const;

    // 登録された名前（辞書順）。
    std::vector<std::wstring> names() const;

    size_t size() const { return commands_.size(); }

private:
    std::map<std::wstring, Command> commands_;
};

// Survival Card の基本コマンドを全部 defineUnimplemented で登録する（中身は作らない）。
void registerSurvivalCommands(CommandRegistry& reg);

} // namespace nem
