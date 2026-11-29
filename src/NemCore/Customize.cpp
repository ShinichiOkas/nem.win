// NemCore: customize（*Customize* バッファ）。features.md §17・options-modes.md §1.6/§1.7。
#include "NemCore/Customize.h"

#include <windows.h>

#include <algorithm>
#include <fstream>

namespace nem {

namespace {

std::wstring trimWs(const std::wstring& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == L' ' || s[b] == L'\t')) ++b;
    while (e > b && (s[e - 1] == L' ' || s[e - 1] == L'\t')) --e;
    return s.substr(b, e - b);
}

std::vector<std::wstring> splitWords(const std::wstring& s) {
    std::vector<std::wstring> out;
    std::wstring cur;
    for (wchar_t c : s) {
        if (c == L' ' || c == L'\t') { if (!cur.empty()) { out.push_back(cur); cur.clear(); } }
        else cur += c;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

std::wstring readFileUtf8(const std::wstring& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return L"";
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF && static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF) s.erase(0, 3);
    return utf8ToWide(s);
}

bool writeFileUtf8(const std::wstring& path, const std::wstring& text) {
    size_t pos = path.find_last_of(L"\\/");
    if (pos != std::wstring::npos) CreateDirectoryW(path.substr(0, pos).c_str(), nullptr);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    std::string u = wideToUtf8(text);
    f.write(u.data(), static_cast<std::streamsize>(u.size()));
    return static_cast<bool>(f);
}

bool isHexColor(const std::wstring& w) {
    if (w.size() != 7 || w[0] != L'#') return false;
    for (size_t i = 1; i < 7; ++i) if (!iswxdigit(w[i])) return false;
    return true;
}

bool isColorNumber(const std::wstring& w) {
    if (w.empty() || w.size() > 3) return false;
    for (wchar_t c : w) if (!iswdigit(c)) return false;
    int n = std::stoi(w);
    return n >= 0 && n <= 255;
}

std::wstring lower(const std::wstring& s) {
    std::wstring r = s;
    for (auto& c : r) c = static_cast<wchar_t>(towlower(c));
    return r;
}

// Value → FaceSpec（custom.json の @faces）。読めなければ nullopt。
std::optional<FaceSpec> faceFromValue(const Value& v) {
    if (!v.isObject()) return std::nullopt;
    FaceSpec f;
    auto color = [](const Value* c) -> std::optional<std::optional<std::wstring>> {
        if (!c || c->isNull()) return std::optional<std::wstring>{};
        if (c->isInt()) { if (c->i < 0 || c->i > 255) return std::nullopt; return std::optional<std::wstring>(std::to_wstring(c->i)); }
        if (c->isString()) { if (!FaceSpec::colorOk(c->s)) return std::nullopt; return std::optional<std::wstring>(c->s); }
        return std::nullopt;
    };
    auto fg = color(v.get(L"fg")); if (!fg) return std::nullopt; f.fg = *fg;
    auto bg = color(v.get(L"bg")); if (!bg) return std::nullopt; f.bg = *bg;
    auto flag = [&](const wchar_t* k) { const Value* b = v.get(k); return b && b->isBool() && b->b; };
    f.bold = flag(L"bold"); f.italic = flag(L"italic"); f.underline = flag(L"underline"); f.strike = flag(L"strike");
    return f;
}

Value faceToValue(const FaceSpec& f) {
    Value v = Value::obj();
    auto color = [](const std::wstring& s) { return isColorNumber(s) ? Value::integer(std::stoll(s)) : Value::string(s); };
    if (f.fg) v.set(L"fg", color(*f.fg));
    if (f.bg) v.set(L"bg", color(*f.bg));
    if (f.bold) v.set(L"bold", Value::boolean(true));
    if (f.italic) v.set(L"italic", Value::boolean(true));
    if (f.underline) v.set(L"underline", Value::boolean(true));
    if (f.strike) v.set(L"strike", Value::boolean(true));
    return v;
}

} // namespace

// ---- FaceSpec ----

bool FaceSpec::colorOk(const std::wstring& w) {
    return isColorNumber(w) || isHexColor(w) || (w.size() >= 2 && w[0] == L'@');
}

std::wstring FaceSpec::text() const {
    std::wstring t;
    auto add = [&](const std::wstring& s) { if (!t.empty()) t += L" "; t += s; };
    if (fg) add(L"fg=" + *fg);
    if (bg) add(L"bg=" + *bg);
    if (bold) add(L"bold");
    if (italic) add(L"italic");
    if (underline) add(L"underline");
    if (strike) add(L"strike");
    return t.empty() ? L"default" : t;
}

FaceSpec FaceSpec::parse(const std::wstring& text) {
    FaceSpec f;
    for (const auto& w : splitWords(text)) {
        std::wstring lw = lower(w);
        if (lw == L"default") continue;
        if (lw == L"bold") { f.bold = true; continue; }
        if (lw == L"italic") { f.italic = true; continue; }
        if (lw == L"underline") { f.underline = true; continue; }
        if (lw == L"strike") { f.strike = true; continue; }
        std::wstring color = w;
        bool isBg = false;
        if (lw.rfind(L"fg=", 0) == 0) color = w.substr(3);
        else if (lw.rfind(L"bg=", 0) == 0) { color = w.substr(3); isBg = true; }
        if (!colorOk(color)) throw NemError(L"色が読めません: " + w + L"（0〜255・#rrggbb・@link などのシステムの色）");
        if (isBg) f.bg = color; else f.fg = color;
    }
    return f;
}

// ---- 共通の書式 ----

std::wstring customizeValueText(const Value& v) {
    if (v.isString()) return v.jsonString();
    if (v.isBool()) return v.b ? L"t" : L"nil";
    if (v.isNull()) return L"nil";
    return v.jsonString();
}

Value parseOptionInput(const std::wstring& type, const std::wstring& inputIn) {
    std::wstring input = trimWs(inputIn);
    if (type == L"integer") {
        try { size_t used = 0; long long n = std::stoll(input, &used); if (used == input.size()) return Value::integer(n); } catch (...) {}
        throw NemError(L"整数が読めません: " + input);
    }
    if (type == L"boolean") {
        std::wstring l = lower(input);
        if (l == L"t" || l == L"true" || l == L"yes" || l == L"on" || l == L"1") return Value::boolean(true);
        if (l == L"nil" || l == L"false" || l == L"no" || l == L"off" || l == L"0") return Value::boolean(false);
        throw NemError(L"真偽値が読めません: " + input);
    }
    if (type == L"string") return Value::string(inputIn);
    return Value::parseJson(input);
}

long long displayWidth(const std::wstring& s) {
    long long w = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        wchar_t c = s[i];
        if (c >= 0xD800 && c <= 0xDBFF) { w += 2; ++i; continue; } // サロゲート対: 全角とみなす
        w += c >= 0x1100 ? 2 : 1;
    }
    return w;
}

std::wstring customizeStatusText(CustomizeStatus s) {
    switch (s) {
    case CustomizeStatus::Default: return L"[既定]";
    case CustomizeStatus::Saved: return L"[保存済み]";
    default: return L"[変更（未保存）]";
    }
}

// ---- CustomizeEngine ----

CustomizeEngine::CustomizeEngine(EditorHost& host) : host_(host) {}

void CustomizeEngine::declareOption(const OptionDecl& d) {
    for (auto& o : options_) if (o.name == d.name) { o = d; return; }
    options_.push_back(d);
}

void CustomizeEngine::declareFace(const std::wstring& name, const FaceSpec& builtin) { builtinFaces_[name] = builtin; }

const OptionDecl* CustomizeEngine::findOption(const std::wstring& name) const {
    for (const auto& o : options_) if (o.name == name) return &o;
    return nullptr;
}

Value CustomizeEngine::optionValue(const std::wstring& name) const {
    if (host_.getOption) { auto v = host_.getOption(name); if (v) return *v; }
    auto it = values_.find(name);
    if (it != values_.end()) return it->second;
    const OptionDecl* d = findOption(name);
    return d ? d->def : Value::null();
}

void CustomizeEngine::setOptionValue(const std::wstring& name, const Value& v) {
    const OptionDecl* d = findOption(name);
    if (d && d->def == v) values_.erase(name); else values_[name] = v;
    if (host_.setOption) host_.setOption(name, v);
}

void CustomizeEngine::resetOption(const std::wstring& name) {
    values_.erase(name);
    const OptionDecl* d = findOption(name);
    if (d && host_.setOption) host_.setOption(name, d->def);
}

FaceSpec CustomizeEngine::faceValue(const std::wstring& name) const {
    auto it = faces_.find(name);
    if (it != faces_.end()) return it->second;
    auto b = builtinFaces_.find(name);
    return b != builtinFaces_.end() ? b->second : FaceSpec{};
}

void CustomizeEngine::setFaceValue(const std::wstring& name, const FaceSpec& f) {
    auto b = builtinFaces_.find(name);
    if (b != builtinFaces_.end() && b->second == f) faces_.erase(name); else faces_[name] = f;
}

void CustomizeEngine::resetFace(const std::wstring& name) { faces_.erase(name); }

std::wstring CustomizeEngine::stateDir() const {
    if (host_.stateDirectory) return host_.stateDirectory();
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", buf, MAX_PATH);
    return (n ? std::wstring(buf, n) : L".") + L"\\.nem";
}

std::wstring CustomizeEngine::customJsonPath() const { return stateDir() + L"\\custom.json"; }

std::wstring CustomizeEngine::saveOptions() {
    Value root = Value::obj();
    saved_.clear();
    for (const auto& kv : values_) {
        const OptionDecl* d = findOption(kv.first);
        if (d && d->def == kv.second) continue;
        root.set(kv.first, kv.second);
        saved_[kv.first] = kv.second;
    }
    savedFaces_.clear();
    if (!faces_.empty()) {
        Value fv = Value::obj();
        for (const auto& kv : faces_) {
            auto b = builtinFaces_.find(kv.first);
            if (b != builtinFaces_.end() && b->second == kv.second) continue;
            fv.set(kv.first, faceToValue(kv.second));
            savedFaces_[kv.first] = kv.second;
        }
        if (!fv.object.empty()) root.set(L"@faces", fv);
    }
    std::wstring path = customJsonPath();
    writeFileUtf8(path, root.jsonString());
    return path;
}

void CustomizeEngine::loadCustomJson() {
    std::wstring text = readFileUtf8(customJsonPath());
    if (text.empty()) return;
    Value root;
    try { root = Value::parseJson(text); } catch (...) { return; }
    if (!root.isObject()) return;
    for (const auto& kv : root.object) {
        if (kv.first == L"@faces") {
            if (!kv.second.isObject()) continue;
            for (const auto& f : kv.second.object) {
                auto spec = faceFromValue(f.second);
                if (!spec) continue;
                faces_[f.first] = *spec;
                savedFaces_[f.first] = *spec;
            }
            continue;
        }
        if (!kv.first.empty() && kv.first[0] == L'@') continue;
        const OptionDecl* d = findOption(kv.first);
        if (d && !kv.second.matchesType(d->type)) continue; // 型が合わないものは飛ばす
        values_[kv.first] = kv.second;
        saved_[kv.first] = kv.second;
        if (d && host_.setOption) host_.setOption(kv.first, kv.second);
    }
}

CustomizeStatus CustomizeEngine::statusOf(const std::wstring& name) const {
    Value cur = optionValue(name);
    const OptionDecl* d = findOption(name);
    auto s = saved_.find(name);
    if (s != saved_.end()) return s->second == cur ? CustomizeStatus::Saved : CustomizeStatus::Modified;
    if (d && d->def == cur) return CustomizeStatus::Default;
    return CustomizeStatus::Modified;
}

CustomizeStatus CustomizeEngine::faceStatusOf(const std::wstring& name) const {
    FaceSpec cur = faceValue(name);
    auto s = savedFaces_.find(name);
    if (s != savedFaces_.end()) return s->second == cur ? CustomizeStatus::Saved : CustomizeStatus::Modified;
    auto b = builtinFaces_.find(name);
    if (b != builtinFaces_.end() && b->second == cur) return CustomizeStatus::Default;
    return CustomizeStatus::Modified;
}

std::wstring CustomizeEngine::render(const std::wstring& group, const std::wstring& option, std::vector<CustomizeItem>* items) const {
    std::wstring out;
    long long line = 0;
    auto emit = [&](const std::wstring& s) { out += s + L"\n"; ++line; };
    emit(L"Customize  RET 変える（t/nil は切り替え）・C-c C-c 保存・r 既定に戻す・n/p 次・前・g 読み直し・q 閉じる");
    emit(L"保存先: ~/.nem/custom.json");
    emit(L"");

    auto padStatus = [](const std::wstring& head, const std::wstring& status) {
        std::wstring s = head;
        long long w = displayWidth(s);
        if (w < 48) s += std::wstring(static_cast<size_t>(48 - w), L' '); else s += L"  ";
        return s + status;
    };

    const bool facesOnly = group == L"faces";
    if (!facesOnly) {
        std::vector<const OptionDecl*> decls;
        for (const auto& o : options_) {
            if (!option.empty() && o.name != option) continue;
            if (!group.empty() && o.group != group) continue;
            decls.push_back(&o);
        }
        std::sort(decls.begin(), decls.end(), [](const OptionDecl* a, const OptionDecl* b) {
            if (a->group != b->group) return a->group < b->group;
            return a->name < b->name;
        });
        std::wstring curGroup;
        bool first = true;
        for (const OptionDecl* d : decls) {
            if (d->group != curGroup) {
                if (!first) emit(L"");
                emit(L"■ " + d->group);
                curGroup = d->group;
                first = false;
            }
            if (items) items->push_back(CustomizeItem{false, d->name, line + 1});
            emit(padStatus(L"  " + d->name + L": " + customizeValueText(optionValue(d->name)), customizeStatusText(statusOf(d->name))));
            emit(L"      " + d->doc + L"（" + d->type + (d->scope == OptionScope::Buffer ? L"・バッファごとに上書きできる" : L"") + L"）");
        }
    }
    if (option.empty() && (group.empty() || facesOnly)) {
        std::vector<std::wstring> names;
        for (const auto& kv : builtinFaces_) names.push_back(kv.first);
        for (const auto& kv : faces_) if (!builtinFaces_.count(kv.first)) names.push_back(kv.first);
        std::sort(names.begin(), names.end());
        if (!names.empty()) {
            if (!facesOnly && !options_.empty()) emit(L"");
            emit(L"■ faces（顔: 色付けの色。例: fg=#c03030 bold・4 italic・default）");
            for (const auto& n : names) {
                if (items) items->push_back(CustomizeItem{true, n, line + 1});
                emit(padStatus(L"  " + n + L": サンプル Sample 123  " + faceValue(n).text(), customizeStatusText(faceStatusOf(n))));
            }
        }
    }
    return out;
}

CustomizeEngine::View* CustomizeEngine::currentView() {
    std::wstring name = host_.currentBufferName ? host_.currentBufferName() : L"";
    auto it = views_.find(name);
    return it == views_.end() ? nullptr : &it->second;
}

const CustomizeItem* CustomizeEngine::itemAtPoint(View& v) const {
    long long line = host_.currentLine ? host_.currentLine() : v.pointLine;
    for (const auto& it : v.items) {
        if (line == it.line || (!it.isFace && line == it.line + 1)) return &it; // 説明の行も項目の行として扱う
    }
    return nullptr;
}

void CustomizeEngine::show(View& v) {
    v.items.clear();
    std::wstring text = render(v.group, v.option, &v.items);
    if (host_.setBufferText) host_.setBufferText(v.bufferName, text, L"customize-mode");
    if (host_.switchToBuffer) host_.switchToBuffer(v.bufferName);
}

void CustomizeEngine::refreshAll() { for (auto& kv : views_) show(kv.second); }

Value CustomizeEngine::customize() {
    View& v = views_[L"*Customize*"];
    v.bufferName = L"*Customize*"; v.group.clear(); v.option.clear();
    show(v);
    return Value::null();
}

Value CustomizeEngine::customizeGroup(const std::wstring& group) {
    std::wstring name = L"*Customize Group: " + group + L"*";
    View& v = views_[name];
    v.bufferName = name; v.group = group; v.option.clear();
    show(v);
    return Value::null();
}

Value CustomizeEngine::customizeOption(const std::wstring& option) {
    if (!findOption(option)) throw NemError(L"設定項目がありません: " + option);
    std::wstring name = L"*Customize Option: " + option + L"*";
    View& v = views_[name];
    v.bufferName = name; v.group.clear(); v.option = option;
    show(v);
    return Value::null();
}

Value CustomizeEngine::customizeSet(const std::optional<std::wstring>& input) {
    View* v = currentView();
    if (!v) throw NemError(L"項目の行で使います");
    const CustomizeItem* it = itemAtPoint(*v);
    if (!it) throw NemError(L"項目の行で使います");
    if (it->isFace) {
        if (!input) return Value::string(L"Face " + it->name + L": " + faceValue(it->name).text());
        setFaceValue(it->name, FaceSpec::parse(*input));
        refreshAll();
        return Value::null();
    }
    const OptionDecl* d = findOption(it->name);
    if (!d) throw NemError(L"設定項目がありません: " + it->name);
    Value cur = optionValue(d->name);
    if (d->type == L"boolean") {
        setOptionValue(d->name, Value::boolean(!(cur.isBool() && cur.b))); // 真偽値は切り替え
        refreshAll();
        return Value::null();
    }
    if (!input) return Value::string(L"Set " + d->name + L": " + (cur.isString() ? cur.s : customizeValueText(cur)));
    Value nv = parseOptionInput(d->type, *input);
    if (!nv.matchesType(d->type)) throw NemError(L"型が合いません: " + d->name + L" は " + d->type);
    setOptionValue(d->name, nv);
    refreshAll();
    return Value::null();
}

Value CustomizeEngine::customizeSave() {
    std::wstring path = saveOptions();
    refreshAll();
    if (host_.echo) host_.echo(L"Saved to " + path);
    return Value::string(path);
}

Value CustomizeEngine::customizeReset() {
    View* v = currentView();
    if (!v) throw NemError(L"項目の行で使います");
    const CustomizeItem* it = itemAtPoint(*v);
    if (!it) throw NemError(L"項目の行で使います");
    if (it->isFace) resetFace(it->name); else resetOption(it->name);
    refreshAll();
    return Value::null();
}

Value CustomizeEngine::customizeNext(long long count) {
    View* v = currentView();
    if (!v) throw NemError(L"項目の行で使います");
    if (v->items.empty()) throw NemError(count > 0 ? L"最後の項目です" : L"最初の項目です");
    long long line = host_.currentLine ? host_.currentLine() : v->pointLine;
    long long idx = -1;
    for (size_t i = 0; i < v->items.size(); ++i) {
        if (v->items[i].line <= line) idx = static_cast<long long>(i);
    }
    long long target = idx + count;
    if (count > 0 && idx >= 0 && v->items[static_cast<size_t>(idx)].line < line) target = idx + count; // 説明の行から次へ
    if (target >= static_cast<long long>(v->items.size())) throw NemError(L"最後の項目です");
    if (target < 0) throw NemError(L"最初の項目です");
    v->pointLine = v->items[static_cast<size_t>(target)].line;
    return Value::integer(v->pointLine);
}

Value CustomizeEngine::customizeRefresh() {
    View* v = currentView();
    if (v) show(*v); else refreshAll();
    return Value::null();
}

void CustomizeEngine::registerCommands(CommandRegistry& reg) {
    auto wrap = [](std::function<Value()> f) {
        return [f]() -> std::wstring { try { return f().description(); } catch (const NemError& e) { return e.message; } };
    };
    reg.define(L"customize", L"設定項目と顔を *Customize* に並べて変える", wrap([this] { return customize(); }));
    reg.define(L"customize-group", L"群の設定項目だけを並べる", [this]() -> std::wstring { (void)this; return L"Customize group: "; });
    reg.define(L"customize-option", L"1 つの設定項目だけを出す", [this]() -> std::wstring { (void)this; return L"Customize option: "; });
    reg.define(L"save-options", L"既定と違う全体の値を custom.json に書く", wrap([this] { return Value::string(saveOptions()); }));
    reg.define(L"customize-set", L"ポイントの項目の値を変える（真偽値は切り替え）", wrap([this] { return customizeSet(std::nullopt); }));
    reg.define(L"customize-save", L"save-options を呼んで表示を作り直す", wrap([this] { return customizeSave(); }));
    reg.define(L"customize-reset", L"ポイントの項目を既定に戻す", wrap([this] { return customizeReset(); }));
    reg.define(L"customize-next", L"次の項目へ", wrap([this] { return customizeNext(1); }));
    reg.define(L"customize-previous", L"前の項目へ", wrap([this] { return customizePrevious(1); }));
    reg.define(L"customize-refresh", L"作り直す", wrap([this] { return customizeRefresh(); }));
}

} // namespace nem
