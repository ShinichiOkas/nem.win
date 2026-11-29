// NemCore: レジスタ（C-x r s / i / SPC / j）。Win32 の窓・描画に依存しない。
// 仕様: features.md §6、台本 13。中身は文字列か位置（バッファの名前＋目印）。数のレジスタは仕様に無い（features.md §6）ので作らない。
// 中核の Editor・Marker が main にまだ無いので、ホストを仮の抽象で切る（接続の段で Editor に合わせる）。
#pragma once

#include "NemCore/RegexSearch.h"

#include <map>
#include <optional>
#include <string>

namespace nem::registers {

using Error = search::Error;
using Range = search::Range;

// 中核への口（仮）。目印は番号で扱う（Marker が main に載ったら置き換える）。
struct RegistersHost {
    virtual ~RegistersHost() = default;
    virtual std::wstring bufferName() = 0;
    virtual std::wstring text() = 0;
    virtual int point() = 0;
    virtual void setPoint(int p) = 0;
    // 領域（マークとポイントの間。マークが無ければ nullopt。有効かどうかは問わない）。
    virtual std::optional<Range> regionRange() = 0;
    virtual void deactivateMark() = 0;
    // p に text を入れる（取り消しに残る普通の挿入）。
    virtual void insertAt(int p, const std::wstring& text) = 0;
    virtual void setMark(int p) = 0;
    // いまのバッファの p に目印を置き、番号を返す（挿入・削除で位置が動く）。
    virtual int makeMarker(int p) = 0;
    // 目印のいまの位置。目印のバッファが無くなっていれば nullopt。
    virtual std::optional<int> markerPosition(const std::wstring& bufferName, int marker) = 0;
    // 名前のバッファがあるか・そこへ切り替える。
    virtual bool hasBuffer(const std::wstring& name) = 0;
    virtual void switchToBuffer(const std::wstring& name) = 0;
    virtual void message(const std::wstring& s) = 0;
};

// レジスタの中身。
struct RegisterValue {
    enum class Kind { Text, Position };
    Kind kind = Kind::Text;
    std::wstring text;
    // 位置: バッファは名前で覚える（W-16「現状」）。
    std::wstring bufferName;
    int marker = -1;

    static RegisterValue ofText(std::wstring t) { RegisterValue v; v.kind = Kind::Text; v.text = std::move(t); return v; }
    static RegisterValue ofPosition(std::wstring buffer, int marker) { RegisterValue v; v.kind = Kind::Position; v.bufferName = std::move(buffer); v.marker = marker; return v; }
};

class Registers {
public:
    explicit Registers(RegistersHost& host) : host_(host) {}

    // copy-to-register {register}: 領域をレジスタに写す。領域が無ければ Error「The mark is not set now, so there is no region」。
    // 「Copied to register r」
    void copyToRegister(const std::wstring& reg);
    // insert-register {register}: レジスタの文字列をポイントに入れる。ポイントは入れた頭、マークは末尾。
    // 文字列でなければ Error「Register does not contain text」
    void insertRegister(const std::wstring& reg);
    // point-to-register {register}: 「Saved position in register r」
    void pointToRegister(const std::wstring& reg);
    // jump-to-register {register}: 位置でなければ「Register doesn't contain a buffer position」、
    // バッファが無ければ「That register's buffer no longer exists」
    void jumpToRegister(const std::wstring& reg);

    const std::optional<RegisterValue> get(const std::wstring& reg) const;
    const std::map<std::wstring, RegisterValue>& all() const { return regs_; }

    // 対話で読んだ 1 文字の検査（「レジスタには 1 文字を使います: <key>」）。構造化の呼び出しはどんな文字列でも受ける。
    static bool isSingleChar(const std::wstring& key);

private:
    RegistersHost& host_;
    std::map<std::wstring, RegisterValue> regs_;
};

} // namespace nem::registers
