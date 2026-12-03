// nem.*（js-api.md §3）の中核の受け皿。JsPort が中核のスレッドで 1 呼び出しずつ渡す。意味はここ（中核）が決める。
// JS が渡した関数は札（Value::Kind::Function）で持ち、呼ぶときは Editor::js（JsPort）の enter。
#include "NemApi.h"

#include <algorithm>
#include <map>
#include <set>

#include "nem/core/Packages.h"
#include "nem/core/Persist.h"
#include "nem_version.h"

#define NEM_WIDE2(s) L##s
#define NEM_WIDE(s) NEM_WIDE2(s)
#define NEM_VERSION_WIDE NEM_WIDE(NEM_VERSION)

namespace nem::core {

std::optional<std::wstring> registryReturnType(const std::wstring& name);  // Registry.cpp

namespace {

const Value& at(const std::vector<Value>& v, std::size_t i) {
  static const Value nul;
  return i < v.size() ? v[i] : nul;
}
std::wstring str(const std::vector<Value>& v, std::size_t i) {
  const Value& x = at(v, i);
  return x.isString() ? x.s : std::wstring();
}
std::int64_t num(const std::vector<Value>& v, std::size_t i) {
  const Value& x = at(v, i);
  return x.isInt() ? x.i : 0;
}
std::wstring strOf(const Value* v, const std::wstring& dflt = L"") { return v && v->isString() ? v->s : dflt; }
bool isFn(const Value* v) { return v && v->isFunction(); }
js::FnRef ref(const Value& v) { return js::FnRef{static_cast<std::uint32_t>(v.i)}; }

std::wstring regexEscape(const std::wstring& s) {
  std::wstring o;
  for (wchar_t c : s) {
    if (std::wstring(L"\\^$.|?*+()[]{}").find(c) != std::wstring::npos) o.push_back(L'\\');
    o.push_back(c);
  }
  return o;
}

// すべて文字列の配列（Scripting.swift の `as? [String]`。1 つでも違えば配列ごと無いのと同じ）
bool isStringList(const Value* v) {
  if (!v || !v->isList()) return false;
  return std::all_of(v->list.begin(), v->list.end(), [](const Value& x) { return x.isString(); });
}

std::vector<std::pair<std::wstring, std::wstring>> modeKeys(const std::wstring& mode, const Value* keys, bool allowPass = false) {
  std::vector<std::pair<std::wstring, std::wstring>> out;
  if (!keys || keys->isNull()) return out;
  if (!keys->isObject()) throw NemError(mode + L": keys はオブジェクト（キー → コマンド名）");
  auto sorted = keys->object;
  std::sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  for (const auto& [k, v] : sorted) {
    if (allowPass && v.isNull()) {  // null = 下位のキーマップへ譲る印（defineKeymap だけ。ad1-commands §5.2・§9 段 4）
      out.emplace_back(k, std::wstring());
      continue;
    }
    if (!v.isString()) throw NemError(mode + L": keys の値はコマンド名（文字列）: " + k + L" = " + v.jsonString());
    out.emplace_back(k, v.s);
  }
  return out;
}

void checkKeywords(const std::wstring& mode, const Value* syntax) {
  if (!syntax || !syntax->isObject()) return;
  const Value* kw = syntax->get(L"keywords");
  if (!kw || !kw->isObject()) return;
  for (const auto& [face, words] : kw->object) {
    if (!words.isList()) throw NemError(mode + L": keywords の値は語（文字列）の配列: " + face);
    for (const Value& w : words.list)
      if (!w.isString()) throw NemError(mode + L": keywords の語は文字列: " + face + L" の " + w.jsonString());
  }
}

view::Color faceColor(const std::wstring& face, const Value* v) {
  view::Color c;
  if (!v || v->isNull()) return c;
  if (v->isInt()) {
    if (v->i < 0 || v->i > 255) throw NemError(face + L": 色の番号は 0〜255: " + std::to_wstring(v->i));
    c.kind = view::Color::Kind::Indexed;
    c.index = static_cast<std::uint8_t>(v->i);
  } else if (v->isString() && !v->s.empty() && v->s[0] == L'#') {
    wchar_t* end = nullptr;
    const unsigned long rgb = std::wcstoul(v->s.c_str() + 1, &end, 16);
    if (v->s.size() != 7 || *end) throw NemError(face + L": 色が読めません: " + v->s);
    c.kind = view::Color::Kind::Rgb;
    c.rgb = static_cast<std::uint32_t>(rgb);
  } else if (v->isString() && !v->s.empty()) {
    c.kind = view::Color::Kind::Named;
    c.name = v->s[0] == L'@' ? v->s.substr(1) : v->s;  // 表示側の色の名前は @ なし
  } else if (const Value* i = v->get(L"indexed")) {
    return faceColor(face, i);
  } else if (const Value* n = v->get(L"named")) {
    return faceColor(face, n);
  } else {
    throw NemError(face + L": 色が読めません: " + v->jsonString());
  }
  return c;
}

// nem.setFace の色の検査（js-api §3.6）。0〜255 の整数・"#rrggbb"・"@名前"。null・省略は「なし」
void checkFaceColor(const wchar_t* key, const Value* v) {
  if (!v || v->isNull()) return;
  if (v->isInt() && v->i >= 0 && v->i <= 255) return;
  if (v->isString() && v->s.size() == 7 && v->s[0] == L'#' && v->s.find_first_not_of(L"0123456789abcdefABCDEF", 1) == std::wstring::npos) return;
  if (v->isString() && v->s.size() > 1 && v->s[0] == L'@') return;
  throw NemError(std::wstring(L"setFace: ") + key + L" は 0〜255 の整数・\"#rrggbb\"・\"@名前\" のどれか（" + v->jsonString() + L"）");
}

// nem.setSurvivalCard の形の検査（js-api §3.6）。どれも前の一覧を変えない
void checkSurvivalCard(const Value& card) {
  auto fail = [](const std::wstring& why) { throw NemError(L"setSurvivalCard: " + why); };
  auto optionalString = [&](const wchar_t* key) {
    const Value* v = card.get(key);
    if (v && !v->isString()) fail(std::wstring(key) + L" は文字列");
  };
  optionalString(L"title");
  optionalString(L"intro");
  const Value* sections = card.get(L"sections");
  if (!sections || !sections->isList()) fail(L"sections は [{title, items}] の配列");
  for (const Value& s : sections->list) {
    if (!s.isObject()) fail(L"sections は [{title, items}] の配列");
    const Value* title = s.get(L"title");
    if (!title || !title->isString()) fail(L"区分には title（文字列）が要ります");
    const std::wstring bad = title->s + L": items の各項目は [コマンド, 説明]（文字列 2 つ）";
    const Value* items = s.get(L"items");
    if (!items || !items->isList()) continue;  // items の無い区分は空（Scripting.swift）
    for (const Value& i : items->list)
      if (!i.isList() || i.list.size() != 2 || !i.list[0].isString() || !i.list[1].isString()) fail(bad);
  }
  const Value* preferred = card.get(L"preferredKeys");
  if (!preferred) return;
  if (!preferred->isObject()) fail(L"preferredKeys はオブジェクト（コマンド → キーの配列）");
  for (const auto& [command, keys] : preferred->object) {
    const std::wstring bad = L"preferredKeys の値はキー（文字列）の配列: " + command;
    if (!keys.isList()) fail(bad);
    for (const Value& k : keys.list)
      if (!k.isString()) fail(bad);
  }
}

Value optionalString(const std::optional<std::wstring>& s) { return s ? Value::string(*s) : Value::null(); }

// nem.packages() の 1 行（packages §3.2。notes はヘッダの注記）
Value packageValue(const packages::PackageEntry& e) {
  Value needs = Value::array();
  for (const auto& r : e.needs) needs.list.push_back(Value::obj({{L"name", Value::string(r.name)}, {L"version", Value::string(r.version)}}));
  Value keywords = Value::array();
  for (const auto& k : e.keywords) keywords.list.push_back(Value::string(k));
  Value notes = Value::array();
  for (const auto& n : e.notes) notes.list.push_back(Value::string(n));
  return Value::obj({{L"name", Value::string(e.name)},
                     {L"file", Value::string(e.file)},
                     {L"origin", Value::string(e.origin)},
                     {L"version", optionalString(e.version)},
                     {L"description", optionalString(e.description)},
                     {L"requires", std::move(needs)},
                     {L"keywords", std::move(keywords)},
                     {L"url", optionalString(e.url)},
                     {L"author", optionalString(e.author)},
                     {L"status", Value::string(e.status)},
                     {L"reason", e.reason.empty() ? Value::null() : Value::string(e.reason)},
                     {L"notes", std::move(notes)}});
}

class NemApiImpl final : public NemApi {
 public:
  NemApiImpl(Editor& ed, SyntaxHighlighter* syntax) : ed_(ed), syntax_(syntax) {
    installModeResolvers();
    ed_.hooks().message = [&ed](const std::wstring& m) { ed.message(m); };  // 誤ったフックを外した知らせ（js-api §2.2）
  }

  Result<Value> call(std::wstring_view op, const std::vector<Value>& a) override {
    Result<Value> r;
    ++stateVersion_;
    try {
      r.value = dispatch(std::wstring(op), a);
    } catch (const NemError& e) {
      r.status = Status::error(e.message);
    } catch (const std::exception& e) {
      r.status = Status::error(utf8ToWide(e.what()));
    }
    ed_.dirty = true;
    return r;
  }

  js::StateStamp stamp() const override {
    js::StateStamp s;
    Buffer& b = ed_.workingBuffer();
    s.workingBuffer = b.id;
    s.textVersion = b.text.version();
    s.stateVersion = stateVersion_;
    return s;
  }

  js::LineBlock lineBlock(LineNo around) const override {
    js::LineBlock r;
    r.stamp = stamp();
    Buffer& b = ed_.workingBuffer();
    r.lineCount = b.text.lineCount();
    r.first = std::clamp<LineNo>(around - 200, 0, std::max<LineNo>(0, r.lineCount - 1));
    const LineNo count = std::min<LineNo>(2000, r.lineCount - r.first);
    b.text.lines(r.first, count, r.texts, r.starts);
    return r;
  }

  void registerJsCommands() override {
    Editor* e = &ed_;
    Command& ev = ed_.implement(L"eval-expression", [e](const CallContext& c) {
      if (!e->js || !e->js->unusableReason().empty())
        throw NemError(L"未実装: eval-expression");  // JavaScript が無いときの文言（commands §8。直し方は起動の知らせと状態の画面）
      js::EntryCall call;
      call.entry = js::Entry::EvalExpression;
      call.source = c.string(L"code");
      const js::EntryOutcome o = e->js->enter(call);
      const std::wstring r = o.kind == js::EntryOutcome::Kind::Ok ? (o.value.isString() ? o.value.s : o.value.description()) : o.error;
      e->message(r);  // 呼び方に依らずエコーにも出す（Builtins.swift eval-expression）
      return Value::string(r);
    });
    ev.collect = ed_.askString(L"code", [] {
      MinibufferRequest r;
      r.prompt = L"Eval (JS): ";
      r.history = L"minibuffer";
      return r;
    });
    Command& lf = ed_.implement(L"load-file", [this, e](const CallContext& c) {
      if (!e->js || !e->js->unusableReason().empty())
        throw NemError(L"未実装: load-file（JavaScript が無い）");
      const std::wstring given = c.string(L"path");
      const std::wstring abs = resolvePath(substituteTypedPath(given));
      std::optional<std::vector<unsigned char>> bytes;
      try {
        bytes = readFileBytes(abs);
      } catch (const NemError&) {
      }
      if (!bytes) throw NemError(L"ファイルがありません: " + abs);  // 解いた後のパス（CommandSystem.swift load-file）
      if (e->generateCancelAll) e->generateCancelAll();  // 読み直した定義に古い往復が混ざらない（js-api §3.11）
      js::EntryCall call;
      call.entry = js::Entry::LoadFile;
      call.source = utf8ToWide(std::string(bytes->begin(), bytes->end()));
      call.sourceName = abs;
      const js::EntryOutcome o = e->js->enter(call);
      if (o.kind != js::EntryOutcome::Kind::Ok) {
        std::wstring why = o.error;
        if (o.line && why.rfind(L"JS error: ", 0) == 0) why = L"JS error（" + std::to_wstring(*o.line) + L" 行目）: " + why.substr(10);
        throw NemError(why);
      }
      e->message(L"Loaded " + displayPath(abs));
      return Value::string(L"ok");
    });
    lf.collect = ed_.askString(L"path", [e] {
      MinibufferRequest r;
      r.prompt = L"Load file: ";
      r.initial = displayPath(e->working().directory) + L"\\";
      r.history = L"file";
      r.complete = e->fileCompleter();
      r.completingFiles = true;
      return r;
    });
  }

 private:
  struct ModeExtra {
    std::optional<js::FnRef> indent, preview, revert;
    std::wstring electric;
    std::map<std::wstring, std::wstring> electricWhen;  // 1 文字 → 打った後の行が合えば字下げする正規表現
    bool syntax = false;
  };

  // JS の関数を呼ぶ。誤りは NemError（接頭辞つき）。
  Value enter(js::Entry entry, js::FnRef fn, std::vector<Value> args, const std::wstring& prefix = L"") {
    if (!ed_.js) throw NemError(L"JavaScript は動きません");
    js::EntryCall call;
    call.entry = entry;
    call.fn = fn;
    call.args = std::move(args);
    const js::EntryOutcome o = ed_.js->enter(call);
    ++stateVersion_;
    if (o.kind != js::EntryOutcome::Kind::Ok) throw NemError(prefix + o.error);
    return o.value;
  }

  // モードの列（子 → 親）で最初に持っている物
  template <class F>
  const ModeExtra* extraOf(const std::wstring& mode, F has) const {
    const std::vector<std::wstring> chain = ed_.modes().chain(mode);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
      auto e = extras_.find(*it);
      if (e != extras_.end() && has(e->second)) return &e->second;
    }
    return nullptr;
  }

  void installModeResolvers() {
    ed_.modeDeclInfo = [this](const std::wstring& mode) -> Value {
      auto it = extras_.find(mode);
      if (it == extras_.end()) return Value::null();
      Value v = Value::obj();
      v.set(L"indent", Value::boolean(it->second.indent.has_value()));
      v.set(L"syntax", Value::boolean(it->second.syntax));
      v.set(L"preview", Value::boolean(it->second.preview.has_value()));
      v.set(L"electric", Value::string(it->second.electric));
      return v;
    };
    ed_.modes().setIndentResolver([this](const std::wstring& mode, long long line) -> std::optional<long long> {
      const ModeExtra* x = extraOf(mode, [](const ModeExtra& m) { return m.indent.has_value(); });
      if (!x) return std::nullopt;
      const Value v = enter(js::Entry::Indent, *x->indent, {Value::integer(line)}, L"indent: ");
      if (v.isInt()) return v.i;
      return std::nullopt;
    });
    // electric と electricWhen は列（親の分も）のどれかが当たれば効く（options-modes §2.9）
    ed_.modes().setElectricResolver([this](const std::wstring& mode, const std::wstring& ch, const std::function<std::wstring()>& line) {
      std::optional<std::wstring> text;
      for (const std::wstring& m : ed_.modes().chain(mode)) {
        const auto e = extras_.find(m);
        if (e == extras_.end()) continue;
        if (e->second.electric.find(ch) != std::wstring::npos) return true;
        const auto when = e->second.electricWhen.find(ch);
        if (when == e->second.electricWhen.end()) continue;
        if (!text) text = line();
        if (regexFinds(when->second, *text).value_or(false)) return true;
      }
      return false;
    });
    ed_.modeRevert = [this](BufferId id) -> bool {
      const BufferModeState* s = ed_.modes().findState(id);
      if (!s) return false;
      const ModeExtra* x = extraOf(s->major, [](const ModeExtra& m) { return m.revert.has_value(); });
      Buffer* b = ed_.buffer(id);
      if (!x || !b) return false;
      enter(js::Entry::Revert, *x->revert, {Value::string(b->name)}, L"revert: ");
      return true;
    };
    ed_.modes().setPreviewResolver(
        [this](const std::wstring& mode, const std::wstring& text, const std::wstring& dir) -> std::optional<std::wstring> {
          const ModeExtra* x = extraOf(mode, [](const ModeExtra& m) { return m.preview.has_value(); });
          if (!x) return std::nullopt;
          const Value v = enter(js::Entry::Preview, *x->preview, {Value::string(text), Value::string(dir)});
          if (!v.isString()) throw NemError(mode + L": preview は文字列（HTML）を返す");
          return v.s;
        });
  }

  std::wstring resolvePath(const std::wstring& path) const {
    std::wstring p = expandTilde(path);
    std::replace(p.begin(), p.end(), L'/', L'\\');
    return absolutePath(p, ed_.workingBuffer().directory);
  }

  // 戻り値の型の宣言（commands §11.0・S-56）: 作者が opts.returnType に書いた型。書かなければ、登録簿に同じ名前があればその型（同梱の JS の
  // 既存の null は変えない）、無ければ any（Lisp の関数と同じく何を返してもよい）
  static std::wstring declaredReturnType(const std::wstring& name, const Value& opts) {
    if (opts.isObject()) {
      const Value* t = opts.get(L"returnType");
      if (t && !t->isNull()) {
        if (!t->isString()) throw NemError(L"defineCommand: returnType は文字列（integer・string・boolean・array・object・any・null を | でつなぐ）");
        static const std::set<std::wstring> kTypes = {L"integer", L"string", L"boolean", L"array", L"object", L"any", L"null"};
        std::wstring rest = t->s;
        while (true) {
          const std::size_t bar = rest.find(L'|');
          const std::wstring one = rest.substr(0, bar);
          if (!kTypes.count(one)) throw NemError(L"defineCommand: returnType の型が違います: " + t->s);
          if (bar == std::wstring::npos) break;
          rest = rest.substr(bar + 1);
        }
        return t->s;
      }
    }
    if (const auto declared = registryReturnType(name)) return *declared;
    return L"any";
  }

  void defineCommand(const std::wstring& name, const Value& fn, const std::wstring& doc, const Value& opts) {
    if (name.empty()) throw NemError(L"defineCommand: name が要ります");
    if (!fn.isFunction()) return;
    Command c;
    c.name = name;
    c.doc = doc;
    c.params = {Param::optional(L"args", L"object", L"コマンドに渡す引数（JS の関数の第 1 引数）", Value::null())};
    c.returnType = declaredReturnType(name, opts);
    c.implemented = true;
    c.recordable = true;
    c.remote = L"write";
    const js::FnRef f = ref(fn);
    c.body = [this, f](const CallContext& ctx) -> Value {
      const Value* a = ctx.arg(L"args");
      return enter(js::Entry::Command, f, {a && a->isObject() ? *a : Value::obj()});
    };
    ed_.commands().define(std::move(c));
  }

  void defineOption(const Value& spec) {
    const std::wstring name = strOf(spec.get(L"name"));
    if (name.empty()) throw NemError(L"defineOption: name が要ります");
    OptionDecl d;
    d.name = name;
    const Value* def = spec.get(L"default");
    d.def = def ? *def : Value::null();
    const Value* type = spec.get(L"type");
    if (type && type->isString()) {
      static const std::set<std::wstring> kTypes = {L"integer", L"string", L"boolean", L"array", L"object", L"any"};
      if (!kTypes.count(type->s)) throw NemError(L"defineOption: type は integer・string・boolean・array・object・any のどれか: " + type->s);
      d.type = type->s;
    } else {
      d.type = d.def.isInt() ? L"integer" : d.def.isBool() ? L"boolean" : d.def.isString() ? L"string" : d.def.isList() ? L"array"
               : d.def.isObject() ? L"object" : L"any";
    }
    d.doc = strOf(spec.get(L"doc"));
    d.scope = strOf(spec.get(L"scope")) == L"buffer" ? OptionScope::Buffer : OptionScope::Global;
    d.group = strOf(spec.get(L"group"), L"user");
    ed_.options().define(std::move(d));
  }

  void rehighlightAll() {
    for (Buffer* b : ed_.bufferList()) ed_.rehighlight(b->id);
  }

  // nem.defineKeymap(name, {parent?, keys}): キーマップを作り、割り当てを足す（同じ名前を後から呼ぶと足す・上書きする）。
  // どれか 1 つでも読めなければ何も変えない（js-api §3.2・ad1-commands §5.5）
  void defineKeymap(const std::wstring& name, const Value& spec) {
    if (name.empty()) throw NemError(L"defineKeymap: name が要ります");
    const Value* parent = spec.get(L"parent");
    if (parent && !parent->isNull() && !parent->isString()) throw NemError(L"defineKeymap: parent はキーマップの名前（文字列）");
    const std::vector<std::pair<std::wstring, std::wstring>> keys = modeKeys(L"defineKeymap " + name, spec.get(L"keys"), true);
    for (const auto& [k, c] : keys)
      if (key::splitSequence(k).empty()) throw NemError(L"defineKeymap " + name + L": キー列が空です");
    KeymapService& svc = ed_.keymaps();
    const bool existed = svc.find(name) != nullptr;
    const Keymap* oldParent = existed ? svc.find(name)->parent() : nullptr;
    try {
      Keymap& m = svc.define(name, parent && parent->isString() ? parent->s : L"");
      for (const auto& [k, c] : keys) {
        if (c.empty()) m.bindPass(key::splitSequence(k), svc.declaringOrigin);
        else m.bind(k, c, L"", svc.declaringOrigin);
      }
    } catch (...) {
      if (existed) svc.find(name)->setParent(oldParent);
      throw;
    }
  }

  void defineMajorMode(const Value& spec) {
    const std::wstring name = strOf(spec.get(L"name"));
    if (name.empty()) throw NemError(L"defineMajorMode: name が要ります");
    MajorModeDecl d;
    d.name = name;
    d.lighter = strOf(spec.get(L"lighter"), name);
    d.parent = strOf(spec.get(L"parent"));
    d.doc = strOf(spec.get(L"doc"));
    if (const Value* fp = spec.get(L"filePatterns"); isStringList(fp))
      for (const Value& x : fp->list) d.filePatterns.push_back(x.s);
    if (const Value* ext = spec.get(L"extensions"); isStringList(ext)) {
      for (const Value& x : ext->list) {
        std::wstring s = x.s;
        if (!s.empty() && s.front() == L'.') s.erase(0, 1);
        d.filePatterns.push_back(L"\\." + regexEscape(s) + L"$");
      }
    }
    // まだ宣言されていない項目も覚えておく（モードに入るときに、登録済みの物だけ入れる・options-modes §2.3）
    if (const Value* o = spec.get(L"options"); o && o->isObject())
      for (const auto& [k, v] : o->object) d.optionDefaults[k] = v;
    d.keys = modeKeys(name, spec.get(L"keys"));
    const Value* syntax = spec.get(L"syntax");
    checkKeywords(name, syntax);
    const Value rules = syntax && syntax->isObject() ? *syntax : Value::null();
    if (syntax_) {
      const Status s = syntax_->check(rules);
      if (!s.isOk()) throw NemError(name + L": " + s.message);
    }
    const Value* preview = spec.get(L"preview");

    // 規則と字下げは、モードを当て直してフックが走る前に入れておく
    ModeExtra x;
    if (isFn(spec.get(L"indent"))) x.indent = ref(*spec.get(L"indent"));
    if (isFn(preview)) x.preview = ref(*preview);
    if (const Value* rv = spec.get(L"revert"); isFn(rv)) x.revert = ref(*rv);   // Emacs の revert-buffer-function（options-modes §2.6）
    x.electric = strOf(spec.get(L"electric"));
    if (const Value* when = spec.get(L"electricWhen"); when && when->isObject()) {
      for (const auto& [key, pattern] : when->object) {
        if (nem::text::graphemeCount(key) != 1 || !pattern.isString() || !regexFinds(pattern.s, L""))
          throw NemError(name + L": electricWhen は {1 文字: 正規表現}（" + key + L"）");
        x.electricWhen[key] = pattern.s;
      }
    }
    x.syntax = rules.isObject();
    std::optional<ModeExtra> old;
    if (auto it = extras_.find(name); it != extras_.end()) old = it->second;
    extras_[name] = x;
    try {
      ed_.modes().defineMajorMode(std::move(d));
    } catch (...) {
      if (old) extras_[name] = *old;
      else extras_.erase(name);
      throw;
    }
    if (syntax_) (void)syntax_->define(name, rules);
    rehighlightAll();
  }

  void defineMinorMode(const Value& spec) {
    const std::wstring name = strOf(spec.get(L"name"));
    if (name.empty()) throw NemError(L"defineMinorMode: name が要ります");
    MinorModeDecl d;
    d.name = name;
    d.lighter = strOf(spec.get(L"lighter"));
    d.doc = strOf(spec.get(L"doc"));
    if (const Value* g = spec.get(L"global"); g && g->isBool()) d.global = g->b;
    d.keys = modeKeys(name, spec.get(L"keys"));
    if (isFn(spec.get(L"toggled"))) {
      const js::FnRef f = ref(*spec.get(L"toggled"));
      // 誤りは入り切りを戻してコマンドの誤り（Modes.swift setMinorMode・options-modes §2.7）。
      // 戻り値は見ない。toggled が自分で nem.message すれば、その文言が残る
      d.toggled = [this, f](BufferId, bool on) -> std::optional<std::wstring> {
        enter(js::Entry::Toggled, f, {Value::boolean(on)});
        return std::nullopt;
      };
    }
    ed_.modes().defineMinorMode(std::move(d));
  }

  void setFace(const std::wstring& name, const Value& spec) {
    checkFaceColor(L"fg", spec.get(L"fg"));
    checkFaceColor(L"bg", spec.get(L"bg"));
    view::FaceStyle s;
    s.name = name;
    s.fg = faceColor(name, spec.get(L"fg"));
    s.bg = faceColor(name, spec.get(L"bg"));
    auto flag = [&](const wchar_t* k) {
      const Value* v = spec.get(k);
      return v && ((v->isBool() && v->b) || (v->isInt() && v->i == 1));  // 1 も真（Scripting.swift の as? Bool）
    };
    s.bold = flag(L"bold");
    s.italic = flag(L"italic");
    s.underline = flag(L"underline");
    s.inverse = flag(L"inverse");
    s.dim = flag(L"dim");
    s.strike = flag(L"strike");
    ed_.setFace(s);
    rehighlightAll();
  }

  // 同じ name の宣言は同じ位置で置き換える
  static void upsert(std::vector<Value>& list, const Value& spec) {
    const std::wstring name = strOf(spec.get(L"name"));
    for (Value& v : list) {
      if (strOf(v.get(L"name")) == name) {
        v = spec;
        return;
      }
    }
    list.push_back(spec);
  }

  // 引数の型の検査（js-api §3.0。型違いは例外。変換しない）。worker（js/worker.js）が先に TypeError にするので、
  // ここに届くのは線の外から呼ばれたときだけ（防御）。型の文字: s 文字列・i 整数・f 関数・o オブジェクト
  static void checkArgTypes(const std::wstring& op, const std::vector<Value>& a) {
    static const std::map<std::wstring, std::wstring> sig = {
        {L"message", L"s"}, {L"insert", L"s"}, {L"gotoChar", L"i"}, {L"lineText", L"i"}, {L"lineStart", L"i"},
        {L"charCount", L"s"}, {L"setBufferText", L"ss"}, {L"findFile", L"s"}, {L"call", L"s"}, {L"runCommand", L"s"},
        {L"keys", L"s"}, {L"bindKey", L"ss"}, {L"defineKeymap", L"so"}, {L"defineCommand", L"s"}, {L"defineOption", L"o"},
        {L"setOption", L"s"}, {L"getOption", L"s"}, {L"defineMajorMode", L"o"}, {L"defineMinorMode", L"o"},
        {L"highlight", L"ss"}, {L"addHook", L"ssf"}, {L"removeHook", L"ss"}, {L"setFace", L"so"}, {L"setModeSyntax", L"s"},
        {L"setSurvivalCard", L"o"}, {L"defineProjectType", L"o"}, {L"fileExists", L"s"}, {L"readFile", L"s"},
        {L"setTimeout", L"fi"}, {L"clearTimeout", L"i"}, {L"defineAIPreset", L"o"}};
    const auto it = sig.find(op);
    if (it == sig.end()) return;
    for (std::size_t i = 0; i < it->second.size(); ++i) {
      const Value& x = at(a, i);
      const wchar_t t = it->second[i];
      const bool ok = t == L's' ? x.isString() : t == L'i' ? x.isInt() : t == L'f' ? x.isFunction() : x.isObject();
      if (!ok) {
        const wchar_t* name = t == L's' ? L"string" : t == L'i' ? L"integer" : t == L'f' ? L"function" : L"object";
        throw NemError(L"nem." + op + L": 引数 " + std::to_wstring(i + 1) + L" は " + name + L" です（" + x.jsonString() + L"）");
      }
    }
  }

  Value dispatch(const std::wstring& op, const std::vector<Value>& a) {
    checkArgTypes(op, a);
    Buffer& cur = ed_.current();
    Buffer& b = ed_.workingBuffer();
    // 操作を行う API は、登録簿のコマンドを名前で呼ぶ（AD-1。ad1-commands §8.1）。直接バッファ・エコーを変えない
    if (op == L"message") {
      ed_.call(L"message", Value::obj({{L"text", Value::string(str(a, 0))}}));
    } else if (op == L"insert") {
      // self-insert-command {text} を対話の経路で（js-api §3.1。electric・auto-fill・前置きの途中・読み取り専用はエコーだけ）
      ed_.insertFromScript(str(a, 0));
    } else if (op == L"point") {
      return Value::integer(cur.point());
    } else if (op == L"gotoChar") {
      // goto-char {position}（範囲の外は丸める）。対象は選ばれている窓のバッファ（js-api §3.0）
      ed_.withBuffer(cur, [&] { ed_.call(L"goto-char", Value::obj({{L"position", Value::integer(num(a, 0))}})); });
    } else if (op == L"bufferString") {
      return Value::string(cur.allText());
    } else if (op == L"bufferName") {
      return Value::string(cur.name);
    } else if (op == L"lineCount") {
      return Value::integer(b.text.lineCount());
    } else if (op == L"currentLine") {
      return Value::integer(b.currentLine());
    } else if (op == L"lineText") {
      return Value::string(b.lineText(std::clamp<LineNo>(num(a, 0), 0, b.text.lineCount() - 1)));
    } else if (op == L"lineStart") {
      return Value::integer(b.text.lineStart(std::clamp<LineNo>(num(a, 0), 0, b.text.lineCount() - 1)));
    } else if (op == L"charCount") {
      return Value::integer(text::graphemeCount(str(a, 0)));
    } else if (op == L"setBufferText") {
      ed_.call(L"set-buffer-text", Value::obj({{L"name", Value::string(str(a, 0))}, {L"text", Value::string(str(a, 1))}}));
    } else if (op == L"findFile") {
      try {
        ed_.call(L"find-file", Value::obj({{L"path", Value::string(str(a, 0))}}));
      } catch (const NemError& e) {
        ed_.message(e.message);
      }
    } else if (op == L"call") {
      const Value& args = at(a, 1);
      return ed_.call(str(a, 0), args.isObject() ? args : Value::obj());
    } else if (op == L"commands") {
      return ed_.commands().commandSchemas();
    } else if (op == L"runCommand") {
      // M-x name と同じ: 打ちかけの前置引数を消費する（js-api §3.2）
      const std::wstring name = str(a, 0);
      ed_.runCommand(name, CommandRegistry::isPrefixCommand(name) ? std::nullopt : ed_.consumePendingPrefix());
    } else if (op == L"keys") {
      const auto parsed = key::parseInputSequence(str(a, 0));  // kbd の書式（"-1" は "-" "1" の 2 打）。1 キーに読めない語は誤り（先頭の打鍵もしない）
      if (!parsed.error.empty()) throw NemError(L"keys: " + parsed.error);
      for (const std::wstring& k : parsed.keys) ed_.handleKey(k);
    } else if (op == L"bindKey") {
      // bindKey(キー列, コマンド名, {keymap?, when?})。keymap の省略は global（js-api §3.2・ad1-commands §5.5）。空のキー列は何もしない
      if (!str(a, 0).empty()) {
        const Value& o = at(a, 2);
        const std::wstring keymap = o.isObject() ? strOf(o.get(L"keymap")) : L"";
        const std::wstring when = o.isObject() ? strOf(o.get(L"when")) : L"";
        const std::wstring bad = ed_.keymaps().bindKey(str(a, 0), str(a, 1), keymap, when);
        if (!bad.empty()) ed_.message(bad);
      }
    } else if (op == L"defineKeymap") {
      defineKeymap(str(a, 0), at(a, 1));
    } else if (op == L"defineCommand") {
      defineCommand(str(a, 0), at(a, 1), str(a, 2), at(a, 3));
    } else if (op == L"defineOption") {
      defineOption(at(a, 0));
    } else if (op == L"setOption") {
      const bool local = at(a, 2).isBool() && at(a, 2).b;
      ed_.options().setOption(str(a, 0), at(a, 1), local, local ? b.id : BufferId{});
    } else if (op == L"getOption") {
      return ed_.options().getOption(str(a, 0), b.id);
    } else if (op == L"defineMajorMode") {
      defineMajorMode(at(a, 0));
    } else if (op == L"defineMinorMode") {
      defineMinorMode(at(a, 0));
    } else if (op == L"highlight") {
      return Value::string(syntax_ ? syntax_->html(ed_, str(a, 0), str(a, 1)) : str(a, 0));
    } else if (op == L"addHook") {
      if (at(a, 2).isFunction()) {
        const js::FnRef f = ref(at(a, 2));
        ed_.hooks().add(str(a, 0), str(a, 1), [this, f](const std::wstring& bufferName) {
          enter(js::Entry::Hook, f, {Value::string(bufferName)});
        });
      }
    } else if (op == L"removeHook") {
      ed_.hooks().remove(str(a, 0), str(a, 1));
    } else if (op == L"setFace") {
      setFace(str(a, 0), at(a, 1));
    } else if (op == L"setModeSyntax") {
      // js-api §3.6: 在るモードの色付けの規則だけを置き換える。誤りは何も変えない
      const std::wstring mode = str(a, 0);
      const std::wstring head = L"setModeSyntax: " + mode + L": ";
      const Value& rules = at(a, 1);
      if (!ed_.modes().findMajor(mode)) throw NemError(head + L"モードがありません: " + mode);
      if (!rules.isObject()) throw NemError(head + L"syntax はオブジェクト");
      if (syntax_) {
        try {
          checkKeywords(mode, &rules);
        } catch (const NemError& e) {
          const std::wstring prefix = mode + L": ";
          throw NemError(head + (e.message.rfind(prefix, 0) == 0 ? e.message.substr(prefix.size()) : e.message));
        }
        const Status s = syntax_->define(mode, rules);
        if (!s.isOk()) throw NemError(head + s.message);
        extras_[mode].syntax = true;
        rehighlightAll();
      }
    } else if (op == L"setSurvivalCard") {
      checkSurvivalCard(at(a, 0));
      ed_.survivalCard = at(a, 0);
    } else if (op == L"defineProjectType") {
      const Value& spec = at(a, 0);
      const Value* markers = spec.get(L"markers");
      if (!spec.get(L"name") || !spec.get(L"name")->isString() || !isStringList(markers) || markers->list.empty())
        throw NemError(L"defineProjectType: name と markers が要ります");
      const Value* c = spec.get(L"command");
      if (!c || !(c->isString() || c->isFunction())) throw NemError(L"defineProjectType: command は文字列か関数");
      upsert(ed_.projectTypes, spec);
    } else if (op == L"defineAIPreset") {
      const Value& spec = at(a, 0);
      const Value* tools = spec.get(L"tools");
      if (!spec.get(L"name") || !spec.get(L"name")->isString() || !isStringList(tools)) throw NemError(L"defineAIPreset: name と tools が要ります");
      const Value* sys = spec.get(L"system");
      if (!sys || !(sys->isString() || sys->isFunction())) throw NemError(L"defineAIPreset: system は文字列か関数");
      upsert(ed_.aiPresets, spec);
    } else if (op == L"generate") {
      // js-api §3.11（決定。docs/spec/generate.md）: 検査の 1〜5 は包みの JS が済ませてある。中核は 6 以降（登録して即戻る。応答は入口で届く）
      if (!ed_.generateStart) throw NemError(L"未実装: nem.generate");
      ed_.generateStart(str(a, 0), at(a, 1));
    } else if (op == L"cancelGenerate") {
      return Value::integer(ed_.generateCancel ? ed_.generateCancel(str(a, 0)) : 0);
    } else if (op == L"packages") {  // packages §3.2（読み込みの記録は本体が持つ。JS は問い合わせるだけ）
      Value list = Value::array();
      for (const packages::PackageEntry& e : ed_.packages) list.list.push_back(packageValue(e));
      return list;
    } else if (op == L"features") {
      Value o = Value::obj();
      for (const auto& [name, version] : packages::featureTable()) o.set(name, Value::string(version));
      return o;
    } else if (op == L"specVersion") {
      return Value::string(packages::specVersionOf(NEM_VERSION_WIDE));
    } else if (op == L"fileExists") {
      return Value::boolean(fileExists(resolvePath(str(a, 0))));
    } else if (op == L"readFile") {
      try {
        auto bytes = readFileBytes(resolvePath(str(a, 0)));
        if (!bytes) return Value::null();
        std::string u8(bytes->begin(), bytes->end());
        if (u8.rfind("\xEF\xBB\xBF", 0) == 0) u8.erase(0, 3);  // BOM は読み飛ばす（nem.mac の String(contentsOfFile:) と同じ）
        const std::wstring w = utf8ToWide(u8);
        if (wideToUtf8(w) != u8) return Value::null();  // UTF-8 でない
        return Value::string(w);
      } catch (const NemError&) {
        return Value::null();
      }
    } else {
      throw NemError(L"未実装: nem." + op);
    }
    return Value::null();
  }

  Editor& ed_;
  SyntaxHighlighter* syntax_;
  std::map<std::wstring, ModeExtra> extras_;
  Version stateVersion_ = 1;
};

}  // namespace

std::unique_ptr<NemApi> makeNemApi(Editor& ed, SyntaxHighlighter* syntax) { return std::make_unique<NemApiImpl>(ed, syntax); }

}  // namespace nem::core
