// NemCore: レジスタの本体（features.md §6・台本 13）。
#include "NemCore/Registers.h"

namespace nem::registers {

void Registers::copyToRegister(const std::wstring& reg) {
    std::optional<Range> r = host_.regionRange();
    if (!r) throw Error(L"The mark is not set now, so there is no region");
    search::GraphemeText t(host_.text());
    regs_[reg] = RegisterValue::ofText(t.substr(*r));
    host_.deactivateMark();
    host_.message(L"Copied to register " + reg);
}

void Registers::insertRegister(const std::wstring& reg) {
    auto it = regs_.find(reg);
    if (it == regs_.end() || it->second.kind != RegisterValue::Kind::Text) throw Error(L"Register does not contain text");
    const std::wstring& text = it->second.text;
    int p = host_.point();
    host_.insertAt(p, text);
    // ポイントは入れた頭、マークは末尾（Emacs と同じ）
    host_.setMark(p + search::GraphemeText(text).count());
    host_.setPoint(p);
}

void Registers::pointToRegister(const std::wstring& reg) {
    int m = host_.makeMarker(host_.point());
    regs_[reg] = RegisterValue::ofPosition(host_.bufferName(), m);
    host_.message(L"Saved position in register " + reg);
}

void Registers::jumpToRegister(const std::wstring& reg) {
    auto it = regs_.find(reg);
    if (it == regs_.end() || it->second.kind != RegisterValue::Kind::Position) throw Error(L"Register doesn't contain a buffer position");
    const RegisterValue& v = it->second;
    if (!host_.hasBuffer(v.bufferName)) throw Error(L"That register's buffer no longer exists");
    std::optional<int> pos = host_.markerPosition(v.bufferName, v.marker);
    if (!pos) throw Error(L"That register's buffer no longer exists");
    if (host_.bufferName() != v.bufferName) host_.switchToBuffer(v.bufferName);
    host_.setPoint(*pos);
}

const std::optional<RegisterValue> Registers::get(const std::wstring& reg) const {
    auto it = regs_.find(reg);
    if (it == regs_.end()) return std::nullopt;
    return it->second;
}

bool Registers::isSingleChar(const std::wstring& key) {
    return search::GraphemeText(key).count() == 1;
}

} // namespace nem::registers
