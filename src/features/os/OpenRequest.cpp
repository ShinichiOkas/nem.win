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

std::vector<OpenRequest> parseArguments(const std::vector<std::wstring>& args, const std::wstring& cwd) {
  std::vector<OpenRequest> out;
  std::optional<long long> line;
  const bool fromLink = !args.empty() && lower(args.front().substr(0, 6)) == L"nemac:";
  for (const auto& a : args) {
    if (fromLink && &a != &args.front()) break;
    if (a.empty()) continue;
    if (a[0] == L'+') {
      if (auto n = parseNumber(a.substr(1))) {
        line = n;
        continue;
      }
    }
    if (a[0] == L'-') continue;
    const std::wstring head = lower(a.substr(0, 6));
    if (head == L"nemac:" || head.rfind(L"file:", 0) == 0) {
      if (auto r = parseUrl(a)) {
        if (line && !r->line) r->line = line;
        out.push_back(*r);
      }
    } else {
      out.push_back(OpenRequest{core::absolutePath(a, cwd), line, std::nullopt});
    }
    line.reset();
  }
  return out;  // 末尾の `+N` だけなら捨てる
}

std::string encodeRequests(const std::vector<OpenRequest>& requests) {
  std::string out;
  for (const auto& r : requests) {
    Value a = Value::obj();
    a.set(L"path", Value::string(r.path));
    if (r.line) a.set(L"line", Value::integer(*r.line));
    if (r.column) a.set(L"column", Value::integer(*r.column));
    if (!r.refused.empty()) a.set(L"refused", Value::string(r.refused));
    out += wideToUtf8(a.jsonString()) + "\n";
  }
  return out;
}

std::vector<OpenRequest> decodeRequests(const std::string& payload) {
  std::vector<OpenRequest> out;
  for (std::size_t pos = 0; pos < payload.size();) {
    std::size_t nl = payload.find('\n', pos);
    if (nl == std::string::npos) nl = payload.size();
    const std::string row = payload.substr(pos, nl - pos);
    pos = nl + 1;
    if (row.empty()) continue;
    try {
      const Value v = Value::parseJson(utf8ToWide(row));
      const Value* p = v.get(L"path");
      if (!p || !p->isString() || !isWindowsAbsolute(p->s)) continue;
      OpenRequest r{p->s, std::nullopt, std::nullopt};
      if (const Value* l = v.get(L"line"); l && l->isInt()) r.line = l->i;
      if (const Value* c = v.get(L"column"); c && c->isInt()) r.column = c->i;
      if (const Value* no = v.get(L"refused"); no && no->isString()) r.refused = no->s;
      out.push_back(std::move(r));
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
      core::Buffer& b = ed.findFile(r.path);
      if (!r.line) continue;
      const LineNo last = std::max<LineNo>(0, b.text.lineCount() - 1);
      const LineNo line = std::clamp<LineNo>(*r.line - 1, 0, last);
      const Pos start = b.text.lineStart(line);
      const Pos column = std::max<long long>(0, r.column.value_or(1) - 1);
      b.setPoint(std::min<Pos>(start + column, b.text.lineEnd(line)));
      core::Window& w = ed.selectedWindow();
      w.recenter = true;  // その行を窓の中央に
      w.recenterOnFirstSize = !ed.currentFrame().sized;  // 起動の時は窓の大きさがまだ届いていないことがある
    } catch (const NemError& e) {
      ed.message(e.message);
    }
  }
  ed.dirty = true;
}

}  // namespace nem::os
