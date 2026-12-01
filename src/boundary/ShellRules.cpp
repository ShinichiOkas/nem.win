// UI が使う純粋な規則（色の解決・1 打の振り分け）。持ち主は役 B（Shell）。Win32 に依らない（単体で試せる）。
#include "nem/Input.h"
#include "nem/Snapshot.h"

namespace nem::view {

namespace {
// xterm の 16 色（nem.mac の FrameView.swift の ansi16）。0・7・15 は明暗で切り替える（下）。
constexpr std::uint32_t kAnsi16[16] = {
    0x000000, 0xCC3030, 0x0D9E33, 0xBF9900, 0x2461D9, 0xB338B8, 0x009EAD, 0xCCCCCC,
    0x666666, 0xF24D4D, 0x33CC4D, 0xEDCC33, 0x5C8FFF, 0xE666EB, 0x33D1DB, 0xFFFFFF,
};
constexpr std::uint32_t gray(int v) { return (static_cast<std::uint32_t>(v) << 16) | (v << 8) | v; }
}  // namespace

std::optional<std::uint32_t> resolveColor(const Color& c, bool dark, bool bold) {
  switch (c.kind) {
    case Color::Kind::Rgb:
      return c.rgb;
    case Color::Kind::Indexed: {
      int i = c.index;
      if (bold && i < 8) i += 8;
      if (i < 16) {
        if (i == 0) return dark ? gray(89) : gray(0);
        if (i == 7) return dark ? gray(204) : gray(115);
        if (i == 15) return dark ? gray(255) : gray(64);
        return kAnsi16[i];
      }
      if (i < 232) {
        const int v = i - 16;
        auto level = [](int x) { return x == 0 ? 0u : static_cast<std::uint32_t>(55 + x * 40); };
        return (level(v / 36) << 16) | (level((v / 6) % 6) << 8) | level(v % 6);
      }
      return gray(8 + (i - 232) * 10);
    }
    default:
      return std::nullopt;  // Default と Named は OS の色（Shell が引く）
  }
}

}  // namespace nem::view

namespace nem::input {

namespace {
// 仮想キー（Win32 の値。ここは Win32 に依らないので数で持つ）
constexpr std::uint32_t kBack = 0x08, kTab = 0x09, kReturn = 0x0D, kEscape = 0x1B;
constexpr std::uint32_t kPrior = 0x21, kDown = 0x28;  // PageUp・PageDown・End・Home・矢印（0x21〜0x28）
constexpr std::uint32_t kInsert = 0x2D, kDelete = 0x2E, kHelp = 0x2F, kF1 = 0x70, kF12 = 0x7B;

// 名前を持つキー（keys §1.2 の RET〜<f12>）。SPC は入れない: 修飾の無い空白は IME へ（nem.mac の KeyTranslator）。
bool isNamedKey(std::uint32_t vk) {
  return vk == kBack || vk == kTab || vk == kReturn || vk == kEscape || (vk >= kPrior && vk <= kDown) ||
         vk == kInsert || vk == kDelete || vk == kHelp || (vk >= kF1 && vk <= kF12);
}
// 英字配列で ASCII の字か空白になる物理キー
bool isPrintableKey(std::uint32_t vk) {
  return vk == 0x20 || (vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z') || (vk >= 0x60 && vk <= 0x6F) ||
         (vk >= 0xBA && vk <= 0xC0) || (vk >= 0xDB && vk <= 0xDF) || vk == 0xE2;
}
bool isDigitOrMinusKey(std::uint32_t vk, bool shift) {
  if (vk >= 0x60 && vk <= 0x69) return true;  // テンキーの数字
  if (vk == 0x6D) return true;                // テンキーの -
  if (shift) return false;
  return (vk >= '0' && vk <= '9') || vk == 0xBD /*VK_OEM_MINUS*/;
}
}  // namespace

// 1 打を英字で中核へ回すか IME へ渡すかの判断は、この関数だけで決める（keys §2.1 の 1〜4 の順）。
// 打鍵の保留はしない（Route::Hold は返さない）。lastPushedSeq は今は使わない。
Route routeRawKey(const RawKey& k, const ImeView& v, Seq /*lastPushedSeq*/, bool imeComposing) {
  if (imeComposing) return Route::ToIme;                   // 1. 変換中は全部 IME
  if (k.control || k.alt) return Route::KeyToCore;         // 2. 修飾つき
  if (isNamedKey(k.vk)) return Route::KeyToCore;           // 2. 名前キー
  if (v.keySequencePending && isPrintableKey(k.vk)) return Route::KeyToCore;           // 3. 前置きの後（§7.1）
  if (v.prefixArgPending && isDigitOrMinusKey(k.vk, k.shift)) return Route::KeyToCore;  // 3. C-u の後の数字
  return Route::ToIme;                                     // 4. 普通の文字
}

}  // namespace nem::input
