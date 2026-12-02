// JsPort（中核の側）: 線の符号・答えの待ち・折り返し・タイマー。役 D。nem.* の意味は NemApi（中核）が持つ。
// 中核のスレッドだけが使う。線の形は js/worker.js の頭の注を見る。守る節: js-api §1.3・§2.2・§3.0.1・§3.8・§5。
#include "nem/JsPort.h"

#include <windows.h>

#include <algorithm>
#include <climits>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "nem/Input.h"
#include "nem/StartupTrace.h"

namespace nem::js {
namespace {

// 1 通の答えを待つ上限。暴走した JS で中核が止まり続けないように（超えたら realm を使えない物として誤りを返す）
constexpr auto kReplyTimeoutDefault = std::chrono::seconds(30);
// 試験用: 環境変数 NEM_JS_TIMEOUT_MS で上限を縮める（台本で時間切れの回復を確かめるため。既定は 30 秒）
std::chrono::milliseconds replyTimeout() {
  static const std::chrono::milliseconds t = [] {
    wchar_t buf[16] = {};
    const DWORD n = GetEnvironmentVariableW(L"NEM_JS_TIMEOUT_MS", buf, 16);
    if (n > 0 && n < 16) {
      const long v = wcstol(buf, nullptr, 10);
      if (v > 0) return std::chrono::milliseconds(v);
    }
    return std::chrono::duration_cast<std::chrono::milliseconds>(kReplyTimeoutDefault);
  }();
  return t;
}
// JS がまだ 1 度も答えていない間（起動の最初の入口）の上限。空の WebView2 利用者データの初回起動は、遅いディスクで 25〜45 秒かかる
// （issue #72）。暴走ではなく初期化なので長く待ち、「インストールの破損」と誤報しない
constexpr auto kFirstReplyTimeout = std::chrono::seconds(180);

// ---- JSON（nem の値 6 種＋関数の札 {"\u0001fn": 番号}）
void writeString(std::wstring& out, const std::wstring& s) {
  out += L'"';
  for (wchar_t c : s) {
    switch (c) {
      case L'"': out += L"\\\""; break;
      case L'\\': out += L"\\\\"; break;
      case L'\n': out += L"\\n"; break;
      case L'\r': out += L"\\r"; break;
      case L'\t': out += L"\\t"; break;
      default:
        if (c < 0x20) {
          wchar_t b[8];
          swprintf_s(b, L"\\u%04x", static_cast<unsigned>(c));
          out += b;
        } else {
          out += c;
        }
    }
  }
  out += L'"';
}

void writeValue(std::wstring& out, const Value& v) {
  switch (v.kind) {
    case Value::Kind::Null: out += L"null"; break;
    case Value::Kind::Bool: out += v.b ? L"true" : L"false"; break;
    case Value::Kind::Int: out += std::to_wstring(v.i); break;
    case Value::Kind::String: writeString(out, v.s); break;
    case Value::Kind::List:
      out += L'[';
      for (size_t i = 0; i < v.list.size(); ++i) {
        if (i) out += L',';
        writeValue(out, v.list[i]);
      }
      out += L']';
      break;
    case Value::Kind::Object:
      out += L'{';
      for (size_t i = 0; i < v.object.size(); ++i) {
        if (i) out += L',';
        writeString(out, v.object[i].first);
        out += L':';
        writeValue(out, v.object[i].second);
      }
      out += L'}';
      break;
    case Value::Kind::Function: out += L"{}"; break;  // JS へは返さない
  }
}

std::wstring toJson(const Value& v) {
  std::wstring s;
  writeValue(s, v);
  return s;
}

class JsonReader {
 public:
  explicit JsonReader(std::wstring_view s) : s_(s) {}
  bool read(Value& out) { return value(out, 0); }

 private:
  void space() {
    while (p_ < s_.size() && (s_[p_] == L' ' || s_[p_] == L'\n' || s_[p_] == L'\r' || s_[p_] == L'\t')) ++p_;
  }
  bool eat(wchar_t c) {
    space();
    if (p_ < s_.size() && s_[p_] == c) { ++p_; return true; }
    return false;
  }
  bool literal(std::wstring_view w) {
    if (s_.substr(p_, w.size()) != w) return false;
    p_ += w.size();
    return true;
  }
  static int hex(wchar_t c) {
    if (c >= L'0' && c <= L'9') return c - L'0';
    if (c >= L'a' && c <= L'f') return c - L'a' + 10;
    if (c >= L'A' && c <= L'F') return c - L'A' + 10;
    return -1;
  }
  bool string(std::wstring& out) {
    if (!eat(L'"')) return false;
    while (p_ < s_.size()) {
      // 逃がしの無い区間はまとめて足す
      size_t q = p_;
      while (q < s_.size() && s_[q] != L'"' && s_[q] != L'\\') ++q;
      out.append(s_.substr(p_, q - p_));
      p_ = q;
      if (p_ >= s_.size()) return false;
      if (s_[p_++] == L'"') return true;
      if (p_ >= s_.size()) return false;
      wchar_t e = s_[p_++];
      switch (e) {
        case L'n': out += L'\n'; break;
        case L'r': out += L'\r'; break;
        case L't': out += L'\t'; break;
        case L'b': out += L'\b'; break;
        case L'f': out += L'\f'; break;
        case L'u': {
          if (p_ + 4 > s_.size()) return false;
          int v = 0;
          for (int i = 0; i < 4; ++i) {
            int h = hex(s_[p_++]);
            if (h < 0) return false;
            v = v * 16 + h;
          }
          out += static_cast<wchar_t>(v);
          break;
        }
        default: out += e; break;
      }
    }
    return false;
  }
  bool value(Value& out, int depth) {
    if (depth > 200) return false;
    space();
    if (p_ >= s_.size()) return false;
    wchar_t c = s_[p_];
    if (c == L'"') {
      out.kind = Value::Kind::String;
      return string(out.s);
    }
    if (c == L'[') {
      ++p_;
      out.kind = Value::Kind::List;
      if (eat(L']')) return true;
      for (;;) {
        Value v;
        if (!value(v, depth + 1)) return false;
        out.list.push_back(std::move(v));
        if (eat(L']')) return true;
        if (!eat(L',')) return false;
      }
    }
    if (c == L'{') {
      ++p_;
      out.kind = Value::Kind::Object;
      if (eat(L'}')) return true;
      for (;;) {
        std::wstring k;
        space();
        if (!string(k) || !eat(L':')) return false;
        Value v;
        if (!value(v, depth + 1)) return false;
        out.object.emplace_back(std::move(k), std::move(v));
        if (eat(L'}')) break;
        if (!eat(L',')) return false;
      }
      if (out.object.size() == 1 && out.object[0].first == L"\x01" L"fn" && out.object[0].second.kind == Value::Kind::Int) {
        std::int64_t id = out.object[0].second.i;
        out = Value{};
        out.kind = Value::Kind::Function;
        out.i = id;
      }
      return true;
    }
    if (literal(L"null")) { out.kind = Value::Kind::Null; return true; }
    if (literal(L"true")) { out.kind = Value::Kind::Bool; out.b = true; return true; }
    if (literal(L"false")) { out.kind = Value::Kind::Bool; out.b = false; return true; }
    size_t q = p_;
    bool real = false;
    while (q < s_.size() && (wcschr(L"+-.eE", s_[q]) || (s_[q] >= L'0' && s_[q] <= L'9'))) {
      if (s_[q] == L'.' || s_[q] == L'e' || s_[q] == L'E') real = true;
      ++q;
    }
    if (q == p_) return false;
    std::wstring num(s_.substr(p_, q - p_));
    p_ = q;
    out.kind = Value::Kind::Int;
    out.i = real ? static_cast<std::int64_t>(wcstod(num.c_str(), nullptr)) : _wcstoi64(num.c_str(), nullptr, 10);
    return true;
  }
  std::wstring_view s_;
  size_t p_ = 0;
};

Value parseJson(std::wstring_view s) {
  Value v;
  JsonReader r(s);
  if (!r.read(v)) return Value{};
  return v;
}

Value stringValue(std::wstring s) {
  Value v;
  v.kind = Value::Kind::String;
  v.s = std::move(s);
  return v;
}
Value intValue(std::int64_t i) {
  Value v;
  v.kind = Value::Kind::Int;
  v.i = i;
  return v;
}

wchar_t kindLetter(Entry e) {
  switch (e) {
    case Entry::Command: return L'c';
    case Entry::Timer: return L't';
    case Entry::Generate: return L't';
    case Entry::Indent: return L'i';
    default: return L'o';
  }
}

}  // namespace

struct JsPort::Impl {
  JsHost& host;
  input::Inbox& inbox;
  NemApi& api;
  const Clock& clock;
  std::uint64_t realm = 1;
  bool awaiting = false;   // worker が nem.* の答えを待っている（この間の enter は折り返しになる）
  bool answered = false;   // この realm の JS が 1 度でも答えた（最初の答えまでは kFirstReplyTimeout）
  std::wstring dead;       // 空でなければこの realm はもう使えない（理由）
  std::function<bool()> pollInterrupt;  // C-g が打たれていれば取り出して真（中核の主ループが入れる。S-28）
  bool timedOut = false;   // dead の理由が時間切れ（S-28。回復の対象）
  bool interrupted = false;  // dead の理由が C-g の中断（S-28。回復の対象）

  struct Timer {
    FnRef fn;
    std::chrono::steady_clock::time_point due;
  };
  std::map<std::uint64_t, Timer> timers;
  std::uint64_t timerSeq = 0;

  Impl(JsHost& h, input::Inbox& i, NemApi& a, const Clock& c) : host(h), inbox(i), api(a), clock(c) {}

  void echo(const std::wstring& text) { api.call(L"message", {stringValue(text)}); }

  static Value blockValue(const LineBlock& b) {
    Value texts, starts;
    texts.kind = starts.kind = Value::Kind::List;
    for (const auto& t : b.texts) texts.list.push_back(stringValue(t));
    for (Pos p : b.starts) starts.list.push_back(intValue(p));
    if (texts.list.size() != starts.list.size()) texts.list.clear();  // 形が合わなければ写しを使わせない
    Value o;
    o.kind = Value::Kind::Object;
    o.object.emplace_back(L"first", intValue(b.first));
    o.object.emplace_back(L"lineCount", intValue(b.lineCount));
    o.object.emplace_back(L"texts", std::move(texts));
    o.object.emplace_back(L"starts", std::move(starts));
    return o;
  }

  std::uint64_t addTimer(FnRef fn, std::int64_t ms) {
    std::uint64_t id = ++timerSeq;
    ms = std::clamp<std::int64_t>(ms, 0, std::int64_t{1} << 40);
    timers[id] = Timer{fn, clock.now() + std::chrono::milliseconds(ms)};
    return id;
  }

  // nem.* 1 回（"Q<op>\x1f<args>"）を処理して答えを返す。中で enter が呼ばれると折り返しになる
  void request(const std::wstring& wire) {
    size_t sep = wire.find(L'\x1f');
    if (sep == std::wstring::npos) return;
    std::wstring op = wire.substr(1, sep - 1);
    Value args = parseJson(std::wstring_view(wire).substr(sep + 1));
    const std::uint64_t mine = realm;
    awaiting = true;
    Result<Value> r;
    if (op == L"setTimeout") {
      if (args.list.size() >= 2 && args.list[0].kind == Value::Kind::Function) {
        r.value = intValue(static_cast<std::int64_t>(
            addTimer(FnRef{static_cast<std::uint32_t>(args.list[0].i)}, args.list[1].i)));
      } else {
        r.value = intValue(static_cast<std::int64_t>(++timerSeq));  // 関数でない物は走らせない
      }
    } else if (op == L"clearTimeout") {
      if (!args.list.empty()) timers.erase(static_cast<std::uint64_t>(args.list[0].i));
    } else if (op == L"clearAllTimers") {
      timers.clear();
    } else if (op == L"__lineBlock") {  // 包みの読み取りの写し（JS の公開の口ではない）
      r.value = blockValue(api.lineBlock(args.list.empty() ? 0 : args.list[0].i));
    } else {
      r = api.call(op, args.list);
    }
    if (mine != realm) return;  // 処理の中で realm を作り直した
    awaiting = false;
    if (r.status.isOk()) host.post(L"AR" + toJson(r.value));
    else host.post(L"AE" + r.status.message);
  }

  EntryOutcome decode(const std::wstring& wire) {
    EntryOutcome o;
    if (wire.size() < 2) {
      o.kind = EntryOutcome::Kind::Error;
      o.error = L"JS error: 線の誤り";
      return o;
    }
    std::wstring body = wire.substr(2);
    switch (wire[1]) {
      case L'R':
        if (!body.empty()) o.value = parseJson(body);
        break;
      case L'E':
        o.kind = EntryOutcome::Kind::Error;
        o.error = body;
        break;
      case L'X':
        o.kind = EntryOutcome::Kind::AsyncError;
        o.error = body;
        break;
      case L'L': {
        o.kind = EntryOutcome::Kind::Error;
        size_t sep = body.rfind(L'\x1e');
        if (sep != std::wstring::npos) {
          std::wstring line = body.substr(sep + 1);
          if (!line.empty()) o.line = _wtoi(line.c_str());
          body.resize(sep);
        }
        o.error = L"JS error: " + body;
        break;
      }
      default:
        o.kind = EntryOutcome::Kind::Error;
        o.error = L"JS error: 線の誤り";
    }
    return o;
  }

  static EntryOutcome broken(const std::wstring& why) {
    EntryOutcome o;
    o.kind = EntryOutcome::Kind::Error;
    o.error = L"JS error: " + why;
    return o;
  }

  EntryOutcome enter(const EntryCall& call) {
    if (!dead.empty()) return broken(dead);
    if (call.entry == Entry::LoadFile) timers.clear();  // 評価の前に全部止める（§3.8）

    std::wstring payload;
    wchar_t type;
    if (call.entry == Entry::LoadStartup || call.entry == Entry::LoadFile) {
      type = L'S';
      payload = call.source;
    } else if (call.entry == Entry::EvalExpression) {
      type = L'V';
      payload = call.source;
    } else {
      type = L'C';
      Value list;
      list.kind = Value::Kind::List;
      list.list = call.args;
      if (call.entry == Entry::Command) {  // 引数は args 1 つ・既定 {}（§3.2）
        if (list.list.empty() || list.list[0].kind != Value::Kind::Object) {
          Value empty;
          empty.kind = Value::Kind::Object;
          list.list.assign(1, empty);
        }
      }
      payload = std::to_wstring(call.fn.id) + L'\x1f' + kindLetter(call.entry) + L'\x1f' + toJson(list);
    }

    const bool turnback = awaiting;
    const std::uint64_t mine = realm;
    awaiting = false;
    host.post((turnback ? std::wstring(L"A") : std::wstring()) + type + payload);

    EntryOutcome result;
    const auto limit = std::chrono::steady_clock::now() + (answered ? replyTimeout() : std::chrono::milliseconds(kFirstReplyTimeout));
    for (;;) {
      // 答えを待つ間、100 ミリ秒ごとに C-g（keyboard-quit）を見る。打たれていれば走っている JS を打ち切る（S-28。Emacs の quit-flag に当たる）
      auto m = inbox.takeJs(std::min(limit, std::chrono::steady_clock::now() + std::chrono::milliseconds(100)));
      if (!m) {
        if (pollInterrupt && pollInterrupt()) {
          dead = L"JavaScript を中断しました（C-g）";
          interrupted = true;
          result = broken(dead);
          break;
        }
        if (std::chrono::steady_clock::now() < limit) continue;
        dead = L"JavaScript の応答がありません（時間切れ）";
        timedOut = true;
        result = broken(dead);
        break;
      }
      if (m->realm < realm || m->wire.empty()) continue;  // 作り直す前の realm の残り
      const wchar_t k = m->wire[0];
      if (k == L'Q' || k == L'T') answered = true;
      if (k == L'Q') {
        request(m->wire);
        if (mine != realm) return broken(L"realm を作り直しました");
      } else if (k == L'T') {
        if (turnback) awaiting = true;  // 折り返しの結果を送った worker は、外の nem.* の答えを待っている
        result = decode(m->wire);
        break;
      } else if (k == L'F') {
        dead = m->wire.substr(1);
        result = broken(dead);
        break;
      }
    }
    // 捕まえられなかった例外は、どの入口でも（どの深さでも）エコーに出す（§2.2）。続きの扱いは呼び手
    if (result.kind == EntryOutcome::Kind::Error) echo(result.error);
    return result;
  }
};

JsPort::JsPort(JsHost& host, input::Inbox& inbox, NemApi& api, const Clock& clock)
    : impl_(std::make_unique<Impl>(host, inbox, api, clock)) {}
JsPort::~JsPort() = default;

EntryOutcome JsPort::enter(const EntryCall& call) { return impl_->enter(call); }

void JsPort::handleOutside(const input::JsInbound& m) {
  if (m.realm < impl_->realm || m.wire.empty()) return;
  if (m.wire[0] == L'Q') impl_->request(m.wire);
  else if (m.wire[0] == L'F') {
    impl_->dead = m.wire.substr(1);
    impl_->echo(L"JS error: " + impl_->dead);
  }
}

std::wstring JsPort::unusableReason() const { return impl_->dead; }
void JsPort::setInterruptPoll(std::function<bool()> poll) { impl_->pollInterrupt = std::move(poll); }
bool JsPort::recoverable() const { return !impl_->dead.empty() && (impl_->timedOut || impl_->interrupted); }

Status JsPort::resetRealm() {
  auto r = impl_->host.newRealm();
  if (!r.status.isOk()) return r.status;
  impl_->realm = r.value;
  impl_->awaiting = false;
  impl_->dead.clear();
  impl_->timedOut = impl_->interrupted = false;
  impl_->timers.clear();
  return Status::ok();
}

JsPort::StartupLoad JsPort::loadStartupSource(const std::wstring& path, const std::wstring& source) {
  EntryCall call;
  call.entry = Entry::LoadStartup;
  call.sourceName = path;
  call.source = source;
  const EntryOutcome o = impl_->enter(call);
  StartupLoad r;
  if (o.kind != EntryOutcome::Kind::Ok) r.error = o.error.rfind(L"JS error: ", 0) == 0 ? o.error.substr(10) : o.error;
  r.dead = !impl_->dead.empty();
  return r;
}

std::uint64_t JsPort::setTimeout(FnRef fn, std::int64_t ms) { return impl_->addTimer(fn, ms); }
void JsPort::clearTimeout(std::uint64_t id) { impl_->timers.erase(id); }
void JsPort::clearAllTimers() { impl_->timers.clear(); }

std::optional<std::chrono::steady_clock::time_point> JsPort::nextDeadline() const {
  std::optional<std::chrono::steady_clock::time_point> next;
  for (const auto& [id, t] : impl_->timers) {
    if (!next || t.due < *next) next = t.due;
  }
  return next;
}

void JsPort::runDueTimers() {
  const auto now = impl_->clock.now();
  std::vector<std::pair<std::chrono::steady_clock::time_point, std::uint64_t>> due;
  for (const auto& [id, t] : impl_->timers) {
    if (t.due <= now) due.emplace_back(t.due, id);
  }
  std::sort(due.begin(), due.end());
  for (const auto& [when, id] : due) {
    auto it = impl_->timers.find(id);
    if (it == impl_->timers.end()) continue;  // 先に走った物が止めた
    EntryCall call;
    call.entry = Entry::Timer;
    call.fn = it->second.fn;
    impl_->timers.erase(it);
    EntryOutcome o = impl_->enter(call);
    if (o.kind == EntryOutcome::Kind::Error) {
      std::wstring why = o.error.rfind(L"JS error: ", 0) == 0 ? o.error.substr(10) : o.error;
      impl_->echo(L"JS error（setTimeout）: " + why);
    } else if (o.kind == EntryOutcome::Kind::AsyncError) {
      impl_->echo(o.error);
    }
  }
}

}  // namespace nem::js
