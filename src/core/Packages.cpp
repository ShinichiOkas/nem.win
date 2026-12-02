// パッケージのヘッダの解析と要求の判定（external/nem.mac/docs/spec/packages.md §4・§5・§6.3）。標準ライブラリだけ（Win32 に依存しない）。
#include "nem/core/Packages.h"

#include <algorithm>
#include <cwctype>

namespace nem::core::packages {
namespace {

std::wstring trim(std::wstring_view s) {
  std::size_t a = 0, b = s.size();
  while (a < b && (s[a] == L' ' || s[a] == L'\t' || s[a] == L'\r')) ++a;
  while (b > a && (s[b - 1] == L' ' || s[b - 1] == L'\t' || s[b - 1] == L'\r')) --b;
  return std::wstring(s.substr(a, b - a));
}

std::wstring lower(std::wstring s) {
  for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
  return s;
}

bool isDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }

// 数字と . だけ（"1"・"1.2"・"1.2.3"）
bool validVersion(const std::wstring& v) {
  if (v.empty() || v.front() == L'.' || v.back() == L'.') return false;
  for (std::size_t i = 0; i < v.size(); ++i) {
    if (v[i] == L'.') {
      if (v[i - 1] == L'.') return false;
    } else if (!isDigit(v[i])) {
      return false;
    }
  }
  return true;
}

std::vector<long long> versionParts(const std::wstring& v) {
  std::vector<long long> out(1, 0);
  for (wchar_t c : v) {
    if (c == L'.') out.push_back(0);
    else out.back() = std::min<long long>(out.back() * 10 + (c - L'0'), 1000000000LL);
  }
  return out;
}

// 欠けた桁は 0。a < b なら負
int compareVersions(const std::wstring& a, const std::wstring& b) {
  const auto x = versionParts(a), y = versionParts(b);
  const std::size_t n = std::max(x.size(), y.size());
  for (std::size_t i = 0; i < n; ++i) {
    const long long p = i < x.size() ? x[i] : 0, q = i < y.size() ? y[i] : 0;
    if (p != q) return p < q ? -1 : 1;
  }
  return 0;
}

std::wstring excerpt(const std::wstring& s) {
  const std::size_t kMax = 40;
  return s.size() <= kMax ? s : s.substr(0, kMax) + L"…";
}

bool validName(const std::wstring& n) {
  if (n.empty()) return false;
  for (wchar_t c : n)
    if (!(std::iswalnum(c) || c == L'-' || c == L'_' || c == L'.' || c == L'+')) return false;
  return true;
}

std::vector<std::wstring> splitComma(const std::wstring& s) {
  std::vector<std::wstring> out;
  std::size_t at = 0;
  for (;;) {
    const std::size_t c = s.find(L',', at);
    out.push_back(trim(std::wstring_view(s).substr(at, c == std::wstring::npos ? std::wstring::npos : c - at)));
    if (c == std::wstring::npos) break;
    at = c + 1;
  }
  return out;
}

bool isKnownKey(const std::wstring& k) {
  return k == L"version" || k == L"package-requires" || k == L"keywords" || k == L"url" || k == L"author" || k == L"maintainer";
}

}  // namespace

Header parseHeader(std::wstring_view source) {
  Header h;
  // 鍵 → 値（同じ鍵は最初の物）
  std::vector<std::pair<std::wstring, std::wstring>> keys;
  auto find = [&](const wchar_t* k) -> const std::wstring* {
    for (const auto& p : keys)
      if (p.first == k) return &p.second;
    return nullptr;
  };
  bool firstLine = true;
  std::wstring current;       // 続きの行を足す先の鍵（無ければ空）
  bool currentIsFirst = false;  // current が keys の最初の物（重複は捨てる）
  std::size_t pos = 0;
  while (pos <= source.size()) {
    std::size_t nl = source.find(L'\n', pos);
    std::wstring_view line = source.substr(pos, nl == std::wstring_view::npos ? std::wstring_view::npos : nl - pos);
    pos = nl == std::wstring_view::npos ? source.size() + 1 : nl + 1;
    if (!line.empty() && line.back() == L'\r') line.remove_suffix(1);
    if (line.size() < 2 || line[0] != L'/' || line[1] != L'/') break;  // ヘッダの終わり（空行も終わり）
    const std::wstring_view body = line.substr(2);
    std::size_t spaces = 0;
    while (spaces < body.size() && body[spaces] == L' ') ++spaces;
    const std::wstring_view rest = body.substr(spaces);
    if (firstLine) {
      firstLine = false;
      // "// <名前> --- <説明>"（名前に空白は無い）
      if (spaces == 1 && !rest.empty()) {
        const std::size_t sp = rest.find(L' ');
        if (sp != std::wstring_view::npos && sp > 0) {
          const std::wstring_view after = rest.substr(sp);
          const bool withText = after.size() >= 5 && after.substr(0, 5) == L" --- ";
          if (withText || after == L" ---") {
            h.present = true;
            h.declaredName = std::wstring(rest.substr(0, sp));
            const std::wstring d = after == L" ---" ? L"" : trim(after.substr(5));
            if (!d.empty()) h.description = d;
            current.clear();
            continue;
          }
        }
      }
    }
    if (rest.empty()) {
      current.clear();
      continue;
    }
    if (spaces >= 3) {  // 続きの行
      if (!current.empty() && currentIsFirst) {
        for (auto& p : keys)
          if (p.first == current) {
            p.second += L" " + trim(rest);
            break;
          }
      }
      continue;
    }
    current.clear();
    if (spaces != 1) continue;
    const std::size_t colon = rest.find(L':');
    if (colon == std::wstring_view::npos || colon == 0) continue;
    const std::wstring key = lower(std::wstring(rest.substr(0, colon)));
    bool keyOk = std::iswalpha(key[0]) != 0;
    for (wchar_t c : key)
      if (!(std::iswalnum(c) || c == L'-')) keyOk = false;
    if (!keyOk || !isKnownKey(key)) continue;
    h.present = true;
    if (find(key.c_str())) continue;  // 重複は最初の物
    keys.emplace_back(key, trim(rest.substr(colon + 1)));
    current = key;
    currentIsFirst = true;
  }

  if (const std::wstring* v = find(L"version")) {
    if (validVersion(*v)) h.version = *v;
    else {
      h.versionBroken = true;
      h.versionRaw = *v;
    }
  }
  if (const std::wstring* r = find(L"package-requires")) {
    h.requiresRaw = *r;
    if (!r->empty()) {
      for (const std::wstring& item : splitComma(*r)) {
        const std::size_t sp = item.find_first_of(L" \t");
        bool ok = sp != std::wstring::npos;
        std::wstring name, ver;
        if (ok) {
          name = item.substr(0, sp);
          ver = trim(item.substr(sp));
          ok = validName(name) && validVersion(ver);
        }
        if (!ok) {
          h.requiresBroken = true;
          h.needs.clear();
          break;
        }
        h.needs.push_back({name, ver});
      }
    }
  }
  if (const std::wstring* k = find(L"keywords"))
    for (const std::wstring& w : splitComma(*k))
      if (!w.empty()) h.keywords.push_back(w);
  if (const std::wstring* u = find(L"url"); u && !u->empty()) h.url = *u;
  if (const std::wstring* a = find(L"author"); a && !a->empty()) h.author = *a;
  else if (const std::wstring* m = find(L"maintainer"); m && !m->empty()) h.author = *m;
  return h;
}

const std::vector<std::pair<std::wstring, std::wstring>>& featureTable() {
  static const std::vector<std::pair<std::wstring, std::wstring>> table = {
      {L"buffer", L"1.0"},  {L"command", L"1.0"}, {L"option", L"1.0"},    {L"mode", L"1.1"},
      {L"hook", L"1.0"},    {L"face", L"1.0"},    {L"project", L"1.0"},   {L"timer", L"1.0"},
      {L"ai-preset", L"1.0"}, {L"platform", L"1.0"}, {L"generate", L"1.0"}, {L"package", L"1.0"}};
  return table;
}

std::wstring specVersionOf(std::wstring_view v) {
  const std::size_t a = v.find(L'.');
  if (a == std::wstring_view::npos) return std::wstring(v);
  const std::size_t b = v.find(L'.', a + 1);
  return std::wstring(v.substr(0, b));
}

std::wstring unmetReason(const std::vector<Requirement>& needs, const std::wstring& specVersion,
                         const std::vector<std::pair<std::wstring, std::wstring>>& features) {
  std::wstring out;
  auto add = [&](const std::wstring& s) { out += (out.empty() ? L"" : L"／") + s; };
  for (const Requirement& r : needs) {
    const std::wstring need = r.name + L" " + r.version + L" が要る・";
    if (r.name == L"nem") {
      if (compareVersions(specVersion, r.version) < 0) add(need + L"この nem は " + specVersion);
      continue;
    }
    const auto it = std::find_if(features.begin(), features.end(), [&](const auto& f) { return f.first == r.name; });
    if (it == features.end()) {
      add(need + L"この nem には無い");
      continue;
    }
    const auto have = versionParts(it->second), want = versionParts(r.version);
    if (have.empty() || want.empty() || have[0] != want[0]) add(need + L"この nem は " + it->second + L"（大版が違う）");
    else if (compareVersions(it->second, r.version) < 0) add(need + L"この nem は " + it->second);
  }
  return out;
}

bool loadListAllows(const std::vector<std::wstring>& list, const std::wstring& name, std::wstring& reason) {
  bool all = false, named = false, excluded = false;
  for (const std::wstring& e : list) {
    if (e == L"all") all = true;
    else if (e == name) named = true;
    else if (e.size() > 1 && e[0] == L'!' && e.compare(1, std::wstring::npos, name) == 0) excluded = true;
  }
  if (excluded) {
    reason = L"package-load-list で除外されている";
    return false;
  }
  if (all || named) return true;
  reason = L"package-load-list に無い";
  return false;
}

void fillFromHeader(PackageEntry& e, const Header& h) {
  e.version = h.version;
  e.description = h.description;
  e.needs = h.needs;
  e.keywords = h.keywords;
  e.url = h.url;
  e.author = h.author;
  e.notes.clear();
  if (!h.declaredName.empty() && h.declaredName != e.name) e.notes.push_back(L"ヘッダの名前 " + h.declaredName + L" はファイル名と違う（名前はファイル名で決まる）");
  if (h.versionBroken) e.notes.push_back(L"Version の形が読めない（版は不明として読む）: " + excerpt(h.versionRaw));
  if (h.requiresBroken) e.notes.push_back(L"Package-Requires の形が読めない: " + excerpt(h.requiresRaw));
}

}  // namespace nem::core::packages
