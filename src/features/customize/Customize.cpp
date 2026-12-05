// customize（*Customize* バッファ）・顔の custom.json（@faces）・設定のコマンドの尋ね方。
// 仕様: features.md §17・options-modes.md §1.6・§1.7・§3.6、files-state.md §1.4。main の src/NemCore/Customize.cpp の載せ替え。
// 値の正は OptionRegistry（全体の値）と Editor の顔の表。ここは写しを持たず、変えたら画面にすぐ効く。
#include <algorithm>
#include <cwchar>
#include <set>

#include "nem/Cells.h"
#include "nem/core/Editor.h"
#include "nem/core/FileIO.h"

namespace nem::core {
namespace {

// ---------------------------------------------------------------- 顔の見た目（文字表記と custom.json の形）
struct FaceSpec {
  std::wstring fg, bg;  // 空は指定なし。`0`〜`255`・`#rrggbb`・`@名前`
  bool bold = false, italic = false, underline = false, strike = false;
  bool operator==(const FaceSpec&) const = default;

  std::wstring text() const {
    std::wstring t;
    auto add = [&](const std::wstring& w) { t += (t.empty() ? L"" : L" ") + w; };
    if (!fg.empty()) add(L"fg=" + fg);
    if (!bg.empty()) add(L"bg=" + bg);
    if (bold) add(L"bold");
    if (italic) add(L"italic");
    if (underline) add(L"underline");
    if (strike) add(L"strike");
    return t.empty() ? L"default" : t;
  }
};

// 色の語を読んで正規の形（番号・小文字の #rrggbb・@名前）にする。読めなければ nullopt。
std::optional<std::wstring> colorWord(const std::wstring& w) {
  if (!w.empty() && w.size() <= 3 && std::all_of(w.begin(), w.end(), [](wchar_t c) { return c >= L'0' && c <= L'9'; })) {
    const int n = std::stoi(w);
    if (n > 255) return std::nullopt;
    return std::to_wstring(n);
  }
  if (w.size() == 7 && w[0] == L'#' && std::all_of(w.begin() + 1, w.end(), [](wchar_t c) { return iswxdigit(c) != 0; })) {
    std::wstring l = w;
    for (auto& c : l) c = static_cast<wchar_t>(towlower(c));
    return l;
  }
  if (w.size() >= 2 && w[0] == L'@') return w;
  return std::nullopt;
}

FaceSpec parseFaceText(const std::wstring& text) {
  FaceSpec f;
  std::size_t i = 0;
  while (i < text.size()) {
    if (iswspace(text[i])) {
      ++i;
      continue;
    }
    std::size_t j = i;
    while (j < text.size() && !iswspace(text[j])) ++j;
    const std::wstring word = text.substr(i, j - i);
    i = j;
    if (word == L"default") f = {};
    else if (word == L"bold") f.bold = true;
    else if (word == L"italic") f.italic = true;
    else if (word == L"underline") f.underline = true;
    else if (word == L"strike") f.strike = true;
    else {
      const bool isBg = word.rfind(L"bg=", 0) == 0;
      const std::wstring body = (isBg || word.rfind(L"fg=", 0) == 0) ? word.substr(3) : word;
      const auto color = colorWord(body);
      if (!color) throw NemError(L"色が読めません: " + word + L"（0〜255・#rrggbb・@link などのシステムの色）");
      (isBg ? f.bg : f.fg) = *color;
    }
  }
  return f;
}

// custom.json の @faces の 1 件。読めなければ nullopt。
std::optional<FaceSpec> faceFromValue(const Value& v) {
  if (!v.isObject()) return std::nullopt;
  FaceSpec f;
  auto color = [&](const wchar_t* key, std::wstring& out) {
    const Value* x = v.get(key);
    if (!x || x->isNull()) return true;
    std::optional<std::wstring> w;
    if (x->isInt() && x->i >= 0 && x->i <= 255) w = std::to_wstring(x->i);
    else if (x->isString()) w = colorWord(x->s);
    if (!w) return false;
    out = *w;
    return true;
  };
  if (!color(L"fg", f.fg) || !color(L"bg", f.bg)) return std::nullopt;
  auto flag = [&](const wchar_t* key) {
    const Value* x = v.get(key);
    return x && x->isBool() && x->b;
  };
  f.bold = flag(L"bold");
  f.italic = flag(L"italic");
  f.underline = flag(L"underline");
  f.strike = flag(L"strike");
  return f;
}

void putFaceKeys(Value& o, const FaceSpec& f) {
  auto color = [&](const wchar_t* key, const std::wstring& w) {
    if (w.empty()) return;
    o.set(key, w[0] == L'#' || w[0] == L'@' ? Value::string(w) : Value::integer(std::stoi(w)));
  };
  color(L"fg", f.fg);
  color(L"bg", f.bg);
  if (f.bold) o.set(L"bold", Value::boolean(true));
  if (f.italic) o.set(L"italic", Value::boolean(true));
  if (f.underline) o.set(L"underline", Value::boolean(true));
  if (f.strike) o.set(L"strike", Value::boolean(true));
}

std::wstring colorText(const view::Color& c) {
  switch (c.kind) {
    case view::Color::Kind::Indexed: return std::to_wstring(c.index);
    case view::Color::Kind::Rgb: {
      wchar_t buf[8];
      swprintf(buf, 8, L"#%06x", c.rgb & 0xFFFFFF);
      return buf;
    }
    case view::Color::Kind::Named: return c.name.rfind(L"@", 0) == 0 ? c.name : L"@" + c.name;
    default: return L"";
  }
}

view::Color colorOfWord(const std::wstring& w) {
  view::Color c;
  if (w.empty()) return c;
  if (w[0] == L'@') {
    c.kind = view::Color::Kind::Named;
    c.name = w.substr(1);
  } else if (w[0] == L'#') {
    c.kind = view::Color::Kind::Rgb;
    c.rgb = static_cast<std::uint32_t>(std::wcstoul(w.c_str() + 1, nullptr, 16));
  } else {
    c.kind = view::Color::Kind::Indexed;
    c.index = static_cast<std::uint8_t>(std::stoi(w));
  }
  return c;
}

// 値の表示: 文字列は JSON の引用付き、ほかは t／nil／数／JSON
std::wstring valueText(const Value& v) {
  if (v.isBool()) return v.b ? L"t" : L"nil";
  if (v.isInt()) return std::to_wstring(v.i);
  if (v.isNull()) return L"nil";
  return v.jsonString();
}

// 表示の桁数（display.md §1。表は Cells.cpp の 1 か所）
long long displayWidth(const std::wstring& s) { return s.empty() ? 0 : gridCells(s); }

// ---------------------------------------------------------------- 画面と状態
struct Item {
  bool face = false;
  std::wstring name;
  LineNo line = 0;  // 項目の行（0 始まり）。項目は次の行（説明）も
};
struct View {
  std::wstring group, option;
  std::vector<Item> items;
};

class Customize {
 public:
  explicit Customize(Editor& ed) : ed_(ed) {}

  // 組み込みの顔（同梱の faces.js の宣言を読んだ直後の表）を控え、その前に届いた custom.json の @faces を当てる（顔の既定の宣言が先・
  // 利用者の保存値が後。ad1-commands §5.5・js-api §5）。起動の順の 1 度だけ
  void faceDefaultsDeclared() {
    declared_ = true;
    for (const auto& f : ed_.faces()) builtin_[f.name] = current(f.name);
    for (const auto& [name, f] : pending_) {
      applyFace(name, f);
      savedFaces_[name] = f;
    }
    pending_.clear();
  }

  // ---- 顔
  FaceSpec current(const std::wstring& name) const {
    FaceSpec f;
    if (const view::FaceStyle* s = ed_.findFace(name)) {
      f.fg = colorText(s->fg);
      f.bg = colorText(s->bg);
      f.bold = s->bold;
      f.italic = s->italic;
      f.underline = s->underline;
      f.strike = s->strike;
    }
    return f;
  }
  // 内部で作る顔（色付けの重ね合わせ「中の顔+code-block」と、端末の出力の色「term:…」）。一覧にも @faces にも出さない
  static bool layered(const std::wstring& name) { return name.find(L'+') != std::wstring::npos || name.starts_with(L"term:"); }
  FaceSpec builtin(const std::wstring& name) const {
    const auto it = builtin_.find(name);
    return it == builtin_.end() ? FaceSpec{} : it->second;
  }
  void applyFace(const std::wstring& name, const FaceSpec& f) {
    view::FaceStyle s;
    if (const view::FaceStyle* old = ed_.findFace(name)) s = *old;
    s.name = name;
    s.fg = colorOfWord(f.fg);
    s.bg = colorOfWord(f.bg);
    s.bold = f.bold;
    s.italic = f.italic;
    s.underline = f.underline;
    s.strike = f.strike;
    ed_.setFace(s);
    for (Buffer* b : ed_.bufferList()) ed_.rehighlight(b->id);
  }
  std::vector<std::wstring> loadFaces(const Value& faces) {
    std::vector<std::wstring> bad;
    if (!faces.isObject()) return bad;
    for (const auto& [name, v] : faces.object) {
      const auto f = faceFromValue(v);
      if (!f) {
        bad_.insert(name);
        bad.push_back(L"@faces." + name);
        continue;
      }
      if (declared_) {
        applyFace(name, *f);
        savedFaces_[name] = *f;
      } else {
        pending_[name] = *f;  // 読めるかだけ今確かめ（上の bad）、当てるのは顔の既定の宣言の後
      }
    }
    return bad;
  }
  // ディスクの @faces を土台にする: 違う顔は書き換え、この起動で利用者が既定に戻した顔だけ消す。ほかは残す
  Value facesForSave(const Value& disk) const {
    Value out = disk.isObject() ? disk : Value::obj();
    for (const auto& face : ed_.faces()) {
      const std::wstring& name = face.name;
      if (layered(name)) continue;
      const FaceSpec cur = current(name);
      if (!(cur == builtin(name))) {
        Value entry = Value::obj();
        if (const Value* old = out.get(name); old && old->isObject())
          for (const auto& [k, v] : old->object)
            if (k != L"fg" && k != L"bg" && k != L"bold" && k != L"italic" && k != L"underline" && k != L"strike") entry.set(k, v);
        putFaceKeys(entry, cur);
        out.set(name, std::move(entry));
      } else if (touched_.count(name)) {
        std::erase_if(out.object, [&](const auto& p) { return p.first == name; });
      }
    }
    // 読むときに飛ばした顔は保存で消える（nem.mac は顔の表の違いだけを書く）
    std::erase_if(out.object, [&](const auto& p) {
      if (!bad_.count(p.first) || touched_.count(p.first)) return false;
      const view::FaceStyle* face = ed_.findFace(p.first);
      return !face || current(p.first) == builtin(p.first);
    });
    return out;
  }

  std::wstring save() {
    const std::wstring path = ed_.options().saveOptions();
    savedFaces_.clear();
    for (const auto& face : ed_.faces()) {
      const FaceSpec cur = current(face.name);
      if (!layered(face.name) && !(cur == builtin(face.name))) savedFaces_[face.name] = cur;
    }
    refreshAll();
    return path;
  }

  // ---- 画面
  std::vector<std::wstring> faceNames() const {
    std::set<std::wstring> names;
    for (const auto& f : ed_.faces())
      if (!layered(f.name) && (builtin_.count(f.name) || !(current(f.name) == FaceSpec{}))) names.insert(f.name);
    return {names.begin(), names.end()};
  }
  std::vector<std::wstring> groupNames() const {
    std::set<std::wstring> groups;
    for (const auto& n : ed_.options().names()) groups.insert(ed_.options().find(n)->group);
    groups.insert(L"faces");
    return {groups.begin(), groups.end()};
  }

  std::wstring optionStatus(const OptionDecl& d, const Value& cur) const {
    const auto& saved = ed_.options().savedValues();
    const auto s = saved.find(d.name);
    if (s != saved.end()) return s->second == cur ? L"[保存済み]" : L"[変更（未保存）]";
    return cur == d.def ? L"[既定]" : L"[変更（未保存）]";
  }
  std::wstring faceStatus(const std::wstring& name) const {
    const FaceSpec cur = current(name);
    const auto s = savedFaces_.find(name);
    if (s != savedFaces_.end()) return s->second == cur ? L"[保存済み]" : L"[変更（未保存）]";
    return cur == builtin(name) ? L"[既定]" : L"[変更（未保存）]";
  }

  std::wstring render(View& v, FixedFaces& faces) {
    v.items.clear();
    faces.lines.clear();
    std::wstring out;
    LineNo line = 0;
    std::vector<HighlightSpan> spans;  // いまの行の色
    Pos column = 0;
    std::wstring current_line;
    // 行へ 1 切れ足す（face が空なら地の色）
    auto piece = [&](const std::wstring& s, const std::wstring& face = {}) {
      const Pos n = text::graphemeCount(s);
      if (!face.empty() && n > 0) spans.push_back({column, column + n, face});
      column += n;
      current_line += s;
    };
    auto end = [&] {
      out += current_line + L"\n";
      faces.lines.push_back(std::move(spans));
      spans.clear();
      current_line.clear();
      column = 0;
      ++line;
    };
    auto put = [&](const std::wstring& s, const std::wstring& face = {}) {
      piece(s, face);
      end();
    };
    // 状態の列は 48 桁にそろえる
    auto withStatus = [&](const std::wstring& status) {
      const long long w = displayWidth(current_line);
      piece(std::wstring(static_cast<std::size_t>(w < 48 ? 48 - w : 2), L' '));
      put(status, status == L"[既定]" ? L"comment" : status == L"[保存済み]" ? L"string" : L"warning");
    };
    piece(L"Customize", L"keyword");
    put(L"  RET 変える（t/nil は切り替え）・C-c C-c 保存・r 既定に戻す・n/p 次・前・g 読み直し・q 閉じる", L"comment");
    std::wstring where = L"（なし）";
    if (ed_.options().customFilePath) {
      where = *ed_.options().customFilePath;
      const std::wstring home = homeDirectory();
      if (!home.empty() && where.rfind(home + L"\\", 0) == 0) {
        where = L"~" + where.substr(home.size());
        std::replace(where.begin(), where.end(), L'\\', L'/');
      }
    }
    put(L"保存先: " + where, L"comment");
    // 3 行目は外部ツールの状態の画面への入口（項目ではない。RET は features/externaltools が受ける・役 N）
    if (v.group.empty() && v.option.empty()) put(L"外部ツールの状態（grep・compile・端末・AI など）: この行で RET か M-x customize-external-tools", L"link");
    if (v.group != L"faces") {
      std::map<std::wstring, std::vector<std::wstring>> groups;  // 群は名前の順、中は項目名の順
      for (const auto& n : ed_.options().names()) {
        const OptionDecl* d = ed_.options().find(n);
        if ((!v.option.empty() && n != v.option) || (!v.group.empty() && d->group != v.group)) continue;
        groups[d->group].push_back(n);
      }
      for (const auto& [group, names] : groups) {
        put(L"");
        put(L"■ " + group, L"keyword");
        for (const auto& n : names) {
          const OptionDecl* d = ed_.options().find(n);
          const Value cur = ed_.options().globalValue(n).value_or(d->def);
          v.items.push_back({false, n, line});
          piece(L"  " + n + L": ", L"function-name");
          piece(valueText(cur));
          withStatus(optionStatus(*d, cur));
          put(L"      " + d->doc + L"（" + d->type + (d->scope == OptionScope::Buffer ? L"・バッファごとに上書きできる" : L"") + L"）", L"comment");
        }
      }
    }
    if (v.option.empty() && (v.group.empty() || v.group == L"faces")) {
      put(L"");
      put(L"■ faces（顔: 色付けの色。例: fg=#c03030 bold・4 italic・default）", L"keyword");
      for (const auto& n : faceNames()) {
        v.items.push_back({true, n, line});
        piece(L"  " + n + L": ", L"function-name");
        piece(L"サンプル Sample 123", n);  // 見本はその顔そのもので
        piece(L"  " + current(n).text());
        withStatus(faceStatus(n));
      }
    }
    return out;
  }

  // 本文を作り直し、keep（無ければ最初の項目）の行の 3 桁目にポイントを置く
  Buffer& show(const std::wstring& name, View& v, std::optional<LineNo> keep) {
    auto faces = std::make_shared<FixedFaces>();
    const std::wstring body = render(v, *faces);
    Buffer& b = ed_.getOrCreate(name);
    b.setContent(body);
    b.data[L"fixed-faces"] = faces;
    // g（special-mode の revert-buffer）はこの画面では読み直し。呼ばれている最中に置き換えないよう、無い時だけ置く
    if (!b.get<std::function<void()>>(L"revert")) b.ensure<std::function<void()>>(L"revert") = [this] { refreshAll(); };
    const BufferModeState* state = ed_.modes().findState(b.id);
    if (!state || state->major != L"customize-mode") ed_.setMajorMode(b, L"customize-mode");
    const LineNo line = keep ? *keep : (v.items.empty() ? 0 : v.items.front().line);
    place(b, line);
    return b;
  }
  void place(Buffer& b, LineNo line) {
    const Pos start = b.text.lineStart(line);
    const Pos p = std::min<Pos>(start + 2, b.text.lineEnd(line));
    b.setPoint(p);
    if (Window* w = ed_.windowShowing(b.id)) ed_.setWindowPoint(*w, p);
    ed_.dirty = true;
  }
  void open(const std::wstring& name, const std::wstring& group, const std::wstring& option) {
    View& v = views_[name];
    v.group = group;
    v.option = option;
    Buffer& b = show(name, v, std::nullopt);
    ed_.switchToBuffer(b);
    place(b, v.items.empty() ? 0 : v.items.front().line);
  }
  void refreshAll() {
    for (auto it = views_.begin(); it != views_.end();) {
      Buffer* b = ed_.findBuffer(it->first);
      if (!b) {
        it = views_.erase(it);
        continue;
      }
      const LineNo line = b->currentLine();
      show(it->first, it->second, line);
      ++it;
    }
  }

  View& currentView() {
    const auto it = views_.find(ed_.working().name);
    if (it == views_.end()) throw NemError(L"*Customize* のバッファではありません");
    return it->second;
  }
  Item itemAtPoint() {
    View& v = currentView();
    const LineNo line = ed_.working().currentLine();
    for (const Item& i : v.items)
      if (line == i.line || (!i.face && line == i.line + 1)) return i;
    throw NemError(L"項目の行で使います");
  }

  void ask(const std::wstring& prompt, const std::wstring& initial, std::function<void(const std::wstring&)> done) {
    MinibufferRequest r;
    r.prompt = prompt;
    r.initial = initial;
    Editor* e = &ed_;
    r.done = [e, done](const std::wstring& input) {
      try {
        done(input);
      } catch (const NemError& err) {
        e->message(err.message);
        e->beep();
      }
    };
    ed_.read(std::move(r));
  }

  void set() {
    const Item item = itemAtPoint();
    if (item.face) {
      ask(L"Face " + item.name + L" (例: fg=#c03030 bold・4 italic・default): ", current(item.name).text(),
          [this, name = item.name](const std::wstring& input) {
            const FaceSpec f = parseFaceText(input);
            touched_.insert(name);
            applyFace(name, f);
            refreshAll();
            ed_.message(name + L" を変えました（C-c C-c で保存）");
          });
      return;
    }
    const OptionDecl* d = ed_.options().find(item.name);
    if (!d) throw NemError(L"設定項目がありません: " + item.name);
    const Value cur = ed_.options().globalValue(item.name).value_or(d->def);
    if (d->type == L"boolean") {
      ed_.options().setOption(item.name, Value::boolean(!(cur.isBool() && cur.b)), false, ed_.working().id);
      ed_.message(item.name + L" を変えました（C-c C-c で保存）");
      return;
    }
    if (item.name == L"window-theme") {
      MinibufferRequest r;
      r.prompt = L"Set window-theme (system/light/dark): ";
      r.initial = cur.isString() ? cur.s : L"system";
      r.history = L"minibuffer";
      r.complete = Editor::listCompleter({L"dark", L"light", L"system"});
      r.requireMatch = true;
      r.asciiOnly = true;
      Editor* e = &ed_;
      r.done = [this, e](const std::wstring& input) {
        try {
          const Value v = Value::string(input);
          ed_.options().setOption(L"window-theme", v, false, ed_.working().id);
          ed_.message(L"window-theme = " + v.description() + L"（C-c C-c で保存）");
        } catch (const NemError& err) {
          e->message(err.message);
          e->beep();
        }
      };
      ed_.read(std::move(r));
      return;
    }
    ask(L"Set " + item.name + L" (" + d->type + L"): ", cur.isString() ? cur.s : valueText(cur),
        [this, name = item.name](const std::wstring& input) {
          const OptionDecl* decl = ed_.options().find(name);
          if (!decl) throw NemError(L"設定項目がありません: " + name);
          const Value v = ed_.options().parseInput(*decl, input);
          ed_.options().setOption(name, v, false, ed_.working().id);
          ed_.message(name + L" = " + v.description() + L"（C-c C-c で保存）");
        });
  }

  void reset() {
    const Item item = itemAtPoint();
    if (item.face) {
      touched_.insert(item.name);
      applyFace(item.name, builtin(item.name));
      refreshAll();
    } else {
      ed_.options().resetGlobal(item.name);
      refreshAll();
    }
    ed_.message(L"既定に戻しました（C-c C-c で保存）");
  }

  void move(long long count) {
    for (long long n = 0; n < (count < 0 ? -count : count); ++n) {
      View& v = currentView();
      Buffer& b = ed_.working();
      const LineNo line = b.currentLine();
      std::optional<LineNo> target;
      for (const Item& i : v.items) {
        if (count > 0 && i.line > line) {
          target = i.line;
          break;
        }
        if (count < 0 && i.line < line) target = i.line;
      }
      if (!target) throw NemError(count > 0 ? L"最後の項目です" : L"最初の項目です");
      place(b, *target);
    }
  }

 private:
  Editor& ed_;
  std::map<std::wstring, View> views_;
  std::map<std::wstring, FaceSpec> builtin_, savedFaces_;
  std::map<std::wstring, FaceSpec> pending_;  // 顔の既定の宣言より前に読んだ custom.json の @faces
  bool declared_ = false;                     // 顔の既定の宣言（faces.js）を読み終えたか
  std::set<std::wstring> bad_;      // custom.json で読めなかった顔（ディスクのまま残す）
  std::set<std::wstring> touched_;  // この起動で利用者が customize で触った顔
};

// set-option の問いとエコーの値の書き方: 文字列は引用符を付けない（nem.mac の Value.description）
std::wstring plainText(const Value& v) { return v.isString() ? v.s : valueText(v); }

}  // namespace

void registerCustomizeFeature(Editor& ed) {
  Editor* e = &ed;
  auto c = std::make_shared<Customize>(ed);

  ed.options().facesForSave = [c](const Value& disk) { return c->facesForSave(disk); };
  ed.options().loadFaces = [c](const Value& faces) { return c->loadFaces(faces); };
  ed.onFaceDefaultsDeclared.push_back([c] { c->faceDefaultsDeclared(); });
  // 値が変わったらすぐ画面に効かせ、開いている *Customize* を描き直す
  const auto before = ed.options().onChanged;
  ed.options().onChanged = [e, c, before](const std::wstring& name) {
    if (before) before(name);
    e->dirty = true;
    c->refreshAll();
  };

  auto command = [e](const std::wstring& name, std::function<Value(const CallContext&)> body) -> Command& {
    return e->implement(name, std::move(body));
  };
  command(L"customize", [c](const CallContext&) {
    c->open(L"*Customize*", L"", L"");
    return Value::null();
  });
  Command& group = command(L"customize-group", [c](const CallContext& x) {
    const std::wstring g = x.string(L"group");
    c->open(L"*Customize Group: " + g + L"*", g, L"");
    return Value::null();
  });
  group.collect = ed.askString(L"group", [c] {
    MinibufferRequest r;
    r.prompt = L"Customize group: ";
    r.complete = Editor::listCompleter(c->groupNames());
    r.requireMatch = true;
    return r;
  });
  auto optionRequest = [e](const std::wstring& prompt) {
    MinibufferRequest r;
    r.prompt = prompt;
    r.history = L"option";
    r.asciiOnly = r.spaceCompletes = r.requireMatch = true;
    r.complete = Editor::listCompleter(e->options().names());
    return r;
  };
  Command& one = command(L"customize-option", [e, c](const CallContext& x) {
    const std::wstring n = x.string(L"name");
    if (!e->options().find(n)) throw NemError(L"設定項目がありません: " + n);
    c->open(L"*Customize Option: " + n + L"*", L"", n);
    return Value::null();
  });
  one.collect = ed.askString(L"name", [optionRequest] { return optionRequest(L"Customize option: "); });
  command(L"customize-set", [c](const CallContext&) {
    c->set();
    return Value::null();
  });
  command(L"customize-reset", [c](const CallContext&) {
    c->reset();
    return Value::null();
  });
  command(L"customize-save", [e, c](const CallContext&) {
    const std::wstring path = c->save();
    e->message(L"Wrote " + path);
    return Value::null();
  });
  command(L"save-options", [e, c](const CallContext& x) {
    const std::wstring path = c->save();
    if (x.calledInteractively) e->message(L"Wrote " + path);
    return Value::string(path);
  });
  command(L"customize-next", [c](const CallContext&) {
    c->move(1);
    return Value::null();
  });
  command(L"customize-previous", [c](const CallContext&) {
    c->move(-1);
    return Value::null();
  });
  command(L"customize-refresh", [c](const CallContext&) {
    c->refreshAll();
    return Value::null();
  });

  // M-x set-option: 名前 → 値の順に尋ねる（C-u ならこのバッファだけ）
  if (Command* so = ed.commands().findMutable(L"set-option")) {
    // 終わるとエコーに `<name> = <値>`（options-modes.md §1.7）
    so->body = [e, set = so->body](const CallContext& x) {
      Value result = set(x);
      const std::wstring n = x.string(L"name");
      e->message(n + L" = " + plainText(e->option(n)));
      return result;
    };
    so->collect = [e, optionRequest](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
      auto askValue = [e, prefix, proceed](Value a) {
        if (a.get(L"value")) {
          proceed(std::move(a));
          return;
        }
        const Value* n = a.get(L"name");
        const OptionDecl* d = n ? e->options().find(n->s) : nullptr;
        if (!d) throw NemError(L"設定項目がありません: " + (n ? n->s : std::wstring()));
        MinibufferRequest r;
        // 今の値は問いの文に出し、入力は空で始める（options-modes.md §1.7。入っていると打った字が後ろに足される）
        r.prompt = L"Set " + d->name + L" to (" + d->type + L", now " + plainText(e->option(d->name)) + L"): ";
        r.done = [e, a, prefix, proceed, name = d->name](const std::wstring& input) mutable {
          try {
            const OptionDecl* decl = e->options().find(name);
            if (!decl) return;
            a.set(L"value", e->options().parseInput(*decl, input));
            if (prefix) a.set(L"local", Value::boolean(true));
            proceed(a);
          } catch (const NemError& err) {
            e->message(err.message);
            e->beep();
          }
        };
        e->read(std::move(r));
      };
      if (args.get(L"name")) {
        askValue(std::move(args));
        return;
      }
      MinibufferRequest r = optionRequest(L"Set option: ");
      r.done = [e, args, askValue](const std::wstring& input) mutable {
        try {
          args.set(L"name", Value::string(input));
          askValue(args);
        } catch (const NemError& err) {
          e->message(err.message);
          e->beep();
        }
      };
      e->read(std::move(r));
    };
  }
}

}  // namespace nem::core
