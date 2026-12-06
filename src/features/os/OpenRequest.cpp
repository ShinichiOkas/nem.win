// 外から届く「開く」（files-state.md §4）。
#include "OpenRequest.h"

#include <algorithm>
#include <cwctype>

#include "nem/core/Editor.h"

namespace nem::os {

namespace {

std::wstring lower(std::wstring s) {
  for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
  return s;
}

std::optional<long long> parseNumber(const std::wstring& s) {
  if (s.empty() || s.size() > 18) return std::nullopt;
  long long v = 0;
  for (wchar_t c : s) {
    if (c < L'0' || c > L'9') return std::nullopt;
    v = v * 10 + (c - L'0');
  }
  return v;
}

// URL の line・column は 10 進の整数（負も読む。0 以下は 1 行目・files-state §4.1。ExternalOpen.swift の Int.init）
std::optional<long long> parseInteger(const std::wstring& s) {
  if (!s.empty() && (s[0] == L'-' || s[0] == L'+')) {
    const auto n = parseNumber(s.substr(1));
    if (!n) return std::nullopt;
    return s[0] == L'-' ? -*n : *n;
  }
  return parseNumber(s);
}

int hexValue(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// パーセント符号化を解く（UTF-8 のバイト単位。`+` は空白にしない）
std::wstring percentDecode(const std::wstring& s) {
  const std::string in = wideToUtf8(s);
  std::string out;
  for (std::size_t i = 0; i < in.size(); ++i) {
    if (in[i] == '%' && i + 2 < in.size()) {
      const int hi = hexValue(in[i + 1]), lo = hexValue(in[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out += static_cast<char>(hi * 16 + lo);
        i += 2;
        continue;
      }
    }
    out += in[i];
  }
  return utf8ToWide(out);
}

// ドライブ文字か UNC で始まる（files-state.md §4.3 の Windows の案）
bool isWindowsAbsolute(const std::wstring& p) {
  if (p.size() >= 3 && std::iswalpha(p[0]) && p[1] == L':' && (p[2] == L'\\' || p[2] == L'/')) return true;
  return p.size() >= 3 && (p[0] == L'\\' || p[0] == L'/') && p[1] == p[0];
}

}  // namespace

std::optional<OpenRequest> parseUrl(const std::wstring& url) {
  const std::wstring head = lower(url.substr(0, 6));
  if (head.rfind(L"file:", 0) == 0) {
    std::wstring rest = url.substr(5);
    if (rest.rfind(L"//", 0) == 0) rest = rest.substr(2);
    const std::size_t slash = rest.find(L'/');
    const std::wstring host = slash == std::wstring::npos ? rest : rest.substr(0, slash);
    std::wstring path = percentDecode(slash == std::wstring::npos ? std::wstring() : rest.substr(slash));
    if (host.empty() || lower(host) == L"localhost") {
      if (path.size() >= 3 && path[0] == L'/' && path[2] == L':') path.erase(0, 1);
    } else {
      path = L"\\\\" + host + path;
    }
    if (!isWindowsAbsolute(path)) return std::nullopt;
    return OpenRequest{core::absolutePath(path, L""), std::nullopt, std::nullopt};
  }
  if (head != L"nemac:") return std::nullopt;
  std::wstring rest = url.substr(6);
  if (rest.rfind(L"//", 0) == 0) rest = rest.substr(2);
  const std::size_t q = rest.find(L'?');
  if (q == std::wstring::npos) return std::nullopt;
  std::wstring host = lower(rest.substr(0, q));
  if (!host.empty() && host.back() == L'/') host.pop_back();
  if (host != L"open") return std::nullopt;  // 受けるのは「開く」だけ（必須）
  std::wstring query = rest.substr(q + 1);
  query = query.substr(0, query.find(L'#'));
  OpenRequest r;
  for (std::size_t pos = 0; pos <= query.size();) {
    std::size_t amp = query.find(L'&', pos);
    if (amp == std::wstring::npos) amp = query.size();
    const std::wstring kv = query.substr(pos, amp - pos);
    pos = amp + 1;
    const std::size_t eq = kv.find(L'=');
    if (eq == std::wstring::npos) continue;
    const std::wstring key = lower(kv.substr(0, eq)), value = percentDecode(kv.substr(eq + 1));
    if (key == L"path") r.path = value;
    else if (key == L"line") r.line = parseInteger(value);
    else if (key == L"column") r.column = parseInteger(value);
  }
  if (!isWindowsAbsolute(r.path)) return std::nullopt;
  // ネットワーク上の場所（UNC）と装置の名前（\\?\ など）は、リンクからは開かない（開くだけで Windows の認証の情報が相手に送られうる）。
  // 調べるのは字面だけで、ファイルシステムには触れない
  if (r.path[1] != L':') {
    r.refused = L"nemac: のリンクからは、ネットワーク上の場所（\\\\ で始まるパス）を開きません: " + r.path;
    return r;
  }
  r.path = core::absolutePath(r.path, L"");
  return r;
}

std::vector<LaunchRequest> resolveLaunchRequests(const std::vector<LaunchAction>& actions, const std::wstring& base) {
  std::vector<LaunchRequest> out;
  for (const auto& a : actions) {
    LaunchRequest q;
    switch (a.kind) {
      case LaunchAction::Kind::Load:
        q.kind = LaunchRequest::Kind::Load;
        q.text = core::absolutePath(a.text, base);
        out.push_back(std::move(q));
        continue;
      case LaunchAction::Kind::Funcall:
        q.kind = LaunchRequest::Kind::Funcall;
        q.text = a.text;
        out.push_back(std::move(q));
        continue;
      case LaunchAction::Kind::Eval:
        q.kind = LaunchRequest::Kind::Eval;
        q.text = a.text;
        out.push_back(std::move(q));
        continue;
      case LaunchAction::Kind::Open: break;
    }
    const std::wstring head = lower(a.text.substr(0, 6));
    if (head == L"nemac:" || head.rfind(L"file:", 0) == 0) {
      if (auto r = parseUrl(a.text)) {
        if (a.line && !r->line) r->line = a.line;
        if (a.column && !r->column) r->column = a.column;
        q.open = *r;
        out.push_back(std::move(q));
      }
    } else {
      q.open = OpenRequest{core::absolutePath(a.text, base), a.line, a.column};
      out.push_back(std::move(q));
    }
  }
  return out;
}

std::string encodeRequests(const std::vector<LaunchRequest>& requests) {
  std::string out;
  for (const auto& q : requests) {
    Value a = Value::obj();
    switch (q.kind) {
      case LaunchRequest::Kind::Open: {
        const OpenRequest& r = q.open;
        a.set(L"path", Value::string(r.path));
        if (r.line) a.set(L"line", Value::integer(*r.line));
        if (r.column) a.set(L"column", Value::integer(*r.column));
        if (!r.refused.empty()) a.set(L"refused", Value::string(r.refused));
        break;
      }
      case LaunchRequest::Kind::Load:
        a.set(L"kind", Value::string(L"load"));
        a.set(L"path", Value::string(q.text));
        break;
      case LaunchRequest::Kind::Funcall:
        a.set(L"kind", Value::string(L"funcall"));
        a.set(L"command", Value::string(q.text));
        break;
      case LaunchRequest::Kind::Eval:
        a.set(L"kind", Value::string(L"eval"));
        a.set(L"code", Value::string(q.text));
        break;
    }
    out += wideToUtf8(a.jsonString()) + "\n";
  }
  return out;
}

std::vector<LaunchRequest> decodeRequests(const std::string& payload) {
  std::vector<LaunchRequest> out;
  for (std::size_t pos = 0; pos < payload.size();) {
    std::size_t nl = payload.find('\n', pos);
    if (nl == std::string::npos) nl = payload.size();
    const std::string row = payload.substr(pos, nl - pos);
    pos = nl + 1;
    if (row.empty()) continue;
    try {
      const Value v = Value::parseJson(utf8ToWide(row));
      LaunchRequest q;
      const Value* kind = v.get(L"kind");
      const std::wstring k = kind && kind->isString() ? kind->s : std::wstring();
      auto str = [&v](const wchar_t* key) -> const Value* {
        const Value* s = v.get(key);
        return s && s->isString() ? s : nullptr;
      };
      if (k == L"load") {
        const Value* p = str(L"path");
        if (!p || !isWindowsAbsolute(p->s)) continue;
        q.kind = LaunchRequest::Kind::Load;
        q.text = p->s;
      } else if (k == L"funcall") {
        const Value* c = str(L"command");
        if (!c) continue;
        q.kind = LaunchRequest::Kind::Funcall;
        q.text = c->s;
      } else if (k == L"eval") {
        const Value* c = str(L"code");
        if (!c) continue;
        q.kind = LaunchRequest::Kind::Eval;
        q.text = c->s;
      } else {
        const Value* p = str(L"path");
        if (!p || !isWindowsAbsolute(p->s)) continue;
        OpenRequest r{p->s, std::nullopt, std::nullopt};
        if (const Value* l = v.get(L"line"); l && l->isInt()) r.line = l->i;
        if (const Value* c = v.get(L"column"); c && c->isInt()) r.column = c->i;
        if (const Value* no = str(L"refused")) r.refused = no->s;
        q.open = std::move(r);
      }
      out.push_back(std::move(q));
    } catch (const NemError&) {
      // 読めない行は捨てる
    }
  }
  return out;
}

void openRequests(core::Editor& ed, const std::vector<OpenRequest>& requests) {
  for (const auto& r : requests) {
    if (!r.refused.empty()) {
      ed.message(r.refused);
      continue;
    }
    try {
      // 開く要求は find-file {path, line, column} を名前で呼ぶだけ（AD-1。行・桁の移動と中央寄せはコマンドが持つ）
      Value args = Value::obj({{L"path", Value::string(r.path)}});
      if (r.line) {
        args.set(L"line", Value::integer(*r.line));
        if (r.column) args.set(L"column", Value::integer(*r.column));
      }
      ed.call(L"find-file", args);
    } catch (const NemError& e) {
      ed.message(e.message);
    }
  }
  ed.dirty = true;
}

void runRequests(core::Editor& ed, const std::vector<LaunchRequest>& requests) {
  for (const auto& q : requests) {
    if (q.kind == LaunchRequest::Kind::Open) {
      openRequests(ed, {q.open});  // 誤りはエコーに出して続ける
      continue;
    }
    try {
      // どれも登録簿の名前付きコマンドを名前で呼ぶだけ（AD-1。cli.md §0・§2）
      if (q.kind == LaunchRequest::Kind::Load) ed.call(L"load-file", Value::obj({{L"path", Value::string(q.text)}}));
      else if (q.kind == LaunchRequest::Kind::Eval) ed.call(L"eval-expression", Value::obj({{L"code", Value::string(q.text)}}));
      else ed.call(q.text, Value::obj());  // -f: 引数なし・非対話。必須の引数があるコマンドは登録簿の検査で誤りになる
    } catch (const NemError& e) {
      ed.message(e.message);
    }
  }
  ed.dirty = true;
}

}  // namespace nem::os
