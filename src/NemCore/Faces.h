// NemCore: 顔（face）の登録簿（options-modes.md §3.6・§7、files-state.md §1.4 `@faces`）。
// 顔の名前 → 見た目（FaceStyle）。見た目の番号は StyleTable が振る。Win32 の窓・描画に依存しない。
// `named` 色（@link など）を実際の色に割り当てるのは NemWin の仕事。ここは名前の集合と番号だけを持つ。
#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "NemCore/StyleTable.h"
#include "NemCore/Value.h"

namespace nem {

// システムの色の名前（§3.6）。"@" を除いた名前。知らない名前は既定の前景で描く（表示側）。
const std::vector<std::wstring>& namedColorNames();
bool isNamedColor(const std::wstring& name);

// 16 色の番号の意味（0 black 1 red 2 green 3 yellow 4 blue 5 purple 6 teal 7 white/gray、8〜15 は明るい版）。
// 表示側が明暗の外観に合わせて実際の色を決めるときの名前。16〜231 は 6x6x6 の立方体、232〜255 は灰色の階段。
std::wstring sixteenColorName(std::uint8_t index);

// 色の文字列・JSON の値を読む（setFace と custom.json の両方で使う）。
// 受けるもの: 整数 0〜255・"#rrggbb"・"@名前"・null／省略（なし）。
// acceptDigitString: "4" のような数字だけの文字列も番号として受ける（custom.json・customize の記法。setFace では受けない）。
std::optional<Color> parseColor(const Value& v, bool acceptDigitString);

// 色を JSON の値にする（custom.json・describe の形）: Indexed → 整数、Rgb → "#rrggbb"（小文字）、Named → "@名前"、Default → null。
Value colorToValue(const Color& c);

// 顔の見た目を JSON の形 {fg,bg,bold,italic,underline,strike} に（真のものだけ・既定の色は省く）。
Value faceToValue(const FaceStyle& s);

class Faces {
public:
    // 組み込みの顔（registry.json の faces）を入れた登録簿。
    Faces();

    // 組み込みの顔の表（名前の順）。
    static const std::map<std::wstring, FaceStyle>& builtin();

    // 名前の見た目。登録の無い名前は既定の見た目（plain）。
    FaceStyle style(const std::wstring& name) const;
    bool has(const std::wstring& name) const;

    // 名前 → 見た目の番号（StyleTable）。登録の無い名前は 0。
    StyleId id(const std::wstring& name);

    // 顔を置き換える（混ぜない。§3.6 setFace）。変えたら onChange を呼ぶ（全バッファの付け直しは Highlight 側）。
    void set(const std::wstring& name, const FaceStyle& s);

    // JS/JSON の形 {fg,bg,bold,italic,underline,strike} から置き換える。
    // fg/bg が読めなければ NemError `setFace: <fg|bg> は 0〜255 の整数・"#rrggbb"・"@名前" のどれか（<JSON>）` で顔は変えない。
    // acceptDigitString は parseColor と同じ（setFace は false、custom.json は true）。
    void setFromValue(const std::wstring& name, const Value& spec, bool acceptDigitString = false);

    // 名前の一覧（名前の順）。
    std::vector<std::wstring> names() const;

    // 見た目から名前を引く（nem.highlight の <span class="f-名前">）。同じ見た目の顔が複数なら名前の順で最初の物。
    std::optional<std::wstring> nameOf(const FaceStyle& s) const;

    // custom.json の `"@faces"`: 組み込みの既定と違う顔だけ（§1.4）。
    Value toCustomValue() const;
    // custom.json の `"@faces"` を読む。読めない顔は `@faces.<name>` の形で返す（読めた物は適用する）。
    std::vector<std::wstring> loadCustomValue(const Value& faces);

    // 顔が変わったときに呼ばれる（引数は顔の名前）。
    void onChange(std::function<void(const std::wstring&)> f) { onChange_ = std::move(f); }

    StyleTable& styles() { return styles_; }
    const StyleTable& styles() const { return styles_; }

private:
    std::map<std::wstring, FaceStyle> table_;
    StyleTable styles_;
    std::function<void(const std::wstring&)> onChange_;
};

} // namespace nem
