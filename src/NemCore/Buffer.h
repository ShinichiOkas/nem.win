// NemCore: Buffer の最小。UTF-16 文字列を 1 本持つだけ（編集・取り消し・マークは次の段）。
#pragma once

#include <string>

namespace nem {

class Buffer {
public:
    explicit Buffer(std::wstring name = L"*scratch*") : name_(std::move(name)) {}

    const std::wstring& name() const { return name_; }
    const std::wstring& text() const { return text_; }

    // 本文を置き換える（W-20: setBufferText は取り消しに残さない。取り消し自体はまだ無い）。
    void setText(std::wstring text) { text_ = std::move(text); }

    // 末尾に足す（骨格の確かめ用）。
    void append(const std::wstring& s) { text_ += s; }

    size_t length() const { return text_.size(); } // UTF-16 の単位

private:
    std::wstring name_;
    std::wstring text_;
};

} // namespace nem
