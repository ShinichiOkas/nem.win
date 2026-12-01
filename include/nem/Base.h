// 境目の共通の型（docs/architecture-win.md「境目の固定」）。4 つの境目のヘッダーがこれを使う。
// Win32・描画・WebView2 に依存しない。
#pragma once
#include <cstdint>
#include <exception>
#include <initializer_list>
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

struct BufferId { std::uint32_t v = 0; friend bool operator==(BufferId, BufferId) = default; friend bool operator<(BufferId a, BufferId b) { return a.v < b.v; } explicit operator bool() const { return v != 0; } };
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

  // ---- 扱いの補助（役 A が追加。意味は変えない）。実装は src/boundary/Value.cpp
  static Value null() { return {}; }
  static Value boolean(bool v) { Value x; x.kind = Kind::Bool; x.b = v; return x; }
  static Value integer(std::int64_t v) { Value x; x.kind = Kind::Int; x.i = v; return x; }
  static Value string(std::wstring v) { Value x; x.kind = Kind::String; x.s = std::move(v); return x; }
  static Value array(std::vector<Value> v = {}) { Value x; x.kind = Kind::List; x.list = std::move(v); return x; }
  static Value obj() { Value x; x.kind = Kind::Object; return x; }
  static Value obj(std::initializer_list<std::pair<std::wstring, Value>> kv) {
    Value x = obj();
    for (const auto& p : kv) x.set(p.first, p.second);
    return x;
  }
  bool isNull() const { return kind == Kind::Null; }
  bool isBool() const { return kind == Kind::Bool; }
  bool isInt() const { return kind == Kind::Int; }
  bool isString() const { return kind == Kind::String; }
  bool isList() const { return kind == Kind::List; }
  bool isObject() const { return kind == Kind::Object; }
  bool isFunction() const { return kind == Kind::Function; }
  const Value* get(std::wstring_view key) const {  // object の鍵を引く。無ければ・object でなければ nullptr
    if (kind != Kind::Object) return nullptr;
    for (const auto& p : object) if (p.first == key) return &p.second;
    return nullptr;
  }
  Value& set(const std::wstring& key, Value v) {  // 同じ鍵は置き換え。object でなければ object にする
    kind = Kind::Object;
    for (auto& p : object) if (p.first == key) { p.second = std::move(v); return p.second; }
    object.emplace_back(key, std::move(v));
    return object.back().second;
  }
  std::wstring typeName() const;                       // boolean・integer・string・array・object・function・null
  bool matchesType(std::wstring_view type) const;      // integer・string・boolean・array・object・any を `|` でつないだもの
  std::wstring jsonString() const;                     // 正規形の JSON（鍵の順・空白なし・commands.md §3.3）
  std::wstring description() const;                    // null は nil、真偽は t／nil、文字列は中身、ほかは JSON
  bool operator==(const Value& o) const;               // JSON の値として比べる（鍵の順は問わない）
  static Value parseJson(std::wstring_view text);      // 読めない・整数でない数は NemError
};

// UTF-8 <-> UTF-16（ファイルと外の口は UTF-8）。実装は src/boundary/Value.cpp
std::wstring utf8ToWide(std::string_view s);
std::string wideToUtf8(std::wstring_view s);

// nem の誤り。文言は仕様の台本と一字一句同じにする。中核の中で投げ、NemApi・外の口の境で Status に直す。
struct NemError : std::exception {
  std::wstring message;
  std::string utf8;
  explicit NemError(std::wstring m) : message(std::move(m)), utf8(wideToUtf8(message)) {}
  const char* what() const noexcept override { return utf8.c_str(); }
};

}  // namespace nem
