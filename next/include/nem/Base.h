// 境目の共通の型（docs/architecture-win.md「境目の固定」）。4 つの境目のヘッダーがこれを使う。
// Win32・描画・WebView2 に依存しない。
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nem {

// 位置は書記素（拡張書記素クラスタ）の数・0 始まり（concepts §3.1・js-api §3.0）。UTF-16 の単位ではない。
using Pos = std::int64_t;
// 行の番号は 0 始まり（外に見せるときだけ 1 始まり・concepts §3.3）。
using LineNo = std::int64_t;
// UTF-16 の単位の位置（OS・ICU・DirectWrite との受け渡しだけに使う）。
using U16 = std::int64_t;
// 版の番号。書き換えのたびに増える。本文を写して比べず、この番号で比べる。
using Version = std::uint64_t;

struct BufferId { std::uint32_t v = 0; friend bool operator==(BufferId, BufferId) = default; };
struct WindowId { std::uint32_t v = 0; friend bool operator==(WindowId, WindowId) = default; };
struct FrameId  { std::uint32_t v = 0; friend bool operator==(FrameId, FrameId) = default; };

// 結果の形。中身の無い実装は Status::unimplemented(名前) を返す（「未実装: 名前」・作業の約束）。
enum class Code : std::uint8_t { Ok, Unimplemented, Error };

struct Status {
  Code code = Code::Ok;
  std::wstring message;  // nem の文言そのもの（JS へは new Error(message)・js-api §2.1）
  static Status ok() { return {}; }
  static Status unimplemented(std::wstring_view name) { return {Code::Unimplemented, L"未実装: " + std::wstring(name)}; }
  static Status error(std::wstring msg) { return {Code::Error, std::move(msg)}; }
  bool isOk() const { return code == Code::Ok; }
};

template <class T>
struct Result {
  Status status;
  T value{};
  static Result unimplemented(std::wstring_view name) { return {Status::unimplemented(name), T{}}; }
};

// nem の値（JSON と同じ 6 種: null・真偽・整数・文字列・配列・オブジェクト。js-api §3.0.1）。小数は無い。
// Function は JsPort の境目だけで使う 7 つ目の種類: JS が nem.* に渡した関数（defineCommand・defineMajorMode の indent／preview・
// defineMinorMode の toggled・addHook・setTimeout・defineProjectType の command・defineAIPreset の system）の札（js::FnRef の番号）。
// コマンドの引数・戻り値・設定の値・外部の口・マクロの記録には出ない（出そうとしたら JS → nem の変換で「関数 → {}」・js-api §3.0.1）。
struct Value {
  enum class Kind : std::uint8_t { Null, Bool, Int, String, List, Object, Function };
  Kind kind = Kind::Null;
  bool b = false;
  std::int64_t i = 0;       // Int の値。Function では関数の札の番号

  std::wstring s;
  std::vector<Value> list;
  std::vector<std::pair<std::wstring, Value>> object;  // 鍵の順は問わない（台本の比べ方）
};

}  // namespace nem
