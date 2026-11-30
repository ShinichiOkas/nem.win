// NemCore: customize（*Customize* バッファ）。features.md §17・options-modes.md §1.6/§1.7。
#include "NemCore/Customize.h"
#include "NemCore/Buffer.h"
#include "NemCore/ExternalTools.h"
#include "NemCore/Persist.h"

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

// *Customize*（群・項目の指定が無い画面）の「外部ツールの状態」の行（1 始まり。見出し・保存先の次）。
constexpr long long kToolsLinkLine = 3;
const wchar_t* const kToolsBufferName = L"*Customize External Tools*";

// ホーム（%USERPROFILE%）を ~ に縮める。
std::wstring shortenHome(std::wstring path) {
    wchar_t buf[MAX_PATH * 2];
    const DWORD n = GetEnvironmentVariableW(L"USERPROFILE", buf, static_cast<DWORD>(std::size(buf)));
    if (n > 0 && n < std::size(buf) && path.size() > n && path.compare(0, n, buf, n) == 0 && path[n] == L'\\') path = L"~" + path.substr(n);
    return path;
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

Value faceSpecToValue(const FaceSpec& f) {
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

std::vector<std::wstring> wrapColumns(const std::wstring& text, long long columns, const std::wstring& indent) {
    std::vector<std::wstring> out;
    std::wstring rest = text;
    std::wstring head; // 2 行目以降の頭
    for (;;) {
        if (displayWidth(head + rest) <= columns) {
            out.push_back(head + rest);
            return out;
        }
        long long width = displayWidth(head);
        size_t fit = 0, good = 0; // fit: 入る長さ。good: その中で切ってよい所
        for (size_t i = 0; i < rest.size();) {
            const size_t next = i + ((rest[i] >= 0xD800 && rest[i] <= 0xDBFF && i + 1 < rest.size()) ? 2 : 1);
            width += displayWidth(rest.substr(i, next - i));
            if (width > columns) break;
            fit = next;
            const wchar_t c = rest[i];
            if (std::wstring(L" 。、）・\\：: ").find(c) != std::wstring::npos) good = next;
            if (next < rest.size() && rest[next] == L'（') good = next;
            i = next;
        }
        // 切ってよい所が手前すぎる（幅の半分より前）なら、文字の境目で切る
        size_t cut = good && displayWidth(rest.substr(0, good)) * 2 >= columns - displayWidth(head) ? good : fit;
        if (cut == 0) cut = 1;
        out.push_back(head + rest.substr(0, cut));
        rest.erase(0, cut);
        while (!rest.empty() && rest.front() == L' ') rest.erase(0, 1);
        if (rest.empty()) return out;
        head = indent;
    }
}

std::wstring customizeStatusText(CustomizeStatus s) {
    switch (s) {
    case CustomizeStatus::Default: return L"[既定]";
    case CustomizeStatus::Saved: return L"[保存済み]";
    default: return L"[変更（未保存）]";
    }
}

// ---- CustomizeEngine ----

CustomizeEngine::CustomizeEngine(EditorHost& host, OptionRegistry& options, Faces& faces) : host_(host), opts_(options), faceTable_(faces) {
    // 顔は組み込みと違うものを custom.json の @faces に書く（OptionRegistry が保存のときに呼ぶ）。別の役が差していれば残す。
    if (!opts_.facesForSave) opts_.facesForSave = [this]() { return facesCustomValue(); };
}

// 全体の値（無ければ既定値）。customize はバッファごとの値を扱わない。未登録は null。
Value CustomizeEngine::optionValue(const std::wstring& name) const { return opts_.value(name, nullptr); }

void CustomizeEngine::setOptionValue(const std::wstring& name, const Value& v) { opts_.setOption(name, v, false, nullptr); }

void CustomizeEngine::resetOption(const std::wstring& name) { opts_.resetGlobal(name); }

namespace {

FaceSpec specOf(const FaceStyle& st) {
    const std::optional<FaceSpec> f = faceFromValue(faceToValue(st));
    return f ? *f : FaceSpec{};
}

FaceStyle builtinStyle(const std::wstring& name) {
    auto it = Faces::builtin().find(name);
    return it == Faces::builtin().end() ? FaceStyle{} : it->second;
}

} // namespace

FaceSpec CustomizeEngine::faceValue(const std::wstring& name) const { return specOf(faceTable_.style(name)); }

void CustomizeEngine::setFaceValue(const std::wstring& name, const FaceSpec& f) {
    faceTable_.setFromValue(name, faceSpecToValue(f), true);
}

void CustomizeEngine::resetFace(const std::wstring& name) { faceTable_.set(name, builtinStyle(name)); }

std::wstring CustomizeEngine::stateDir() const {
    if (host_.stateDirectory) return host_.stateDirectory();
    return nemDirectory(); // ~/.nem は必ずここを通す（NEM_HOME。Persist.h）
}

std::wstring CustomizeEngine::customJsonPath() const {
    if (opts_.customFilePath) return *opts_.customFilePath;
    return stateDir() + L"\\custom.json";
}

Value CustomizeEngine::facesCustomValue() const { return faceTable_.toCustomValue(); }

std::wstring CustomizeEngine::saveOptions() {
    if (!persist_) throw NemError(L"custom ファイルの場所が決まっていません");
    if (!opts_.customFilePath) opts_.customFilePath = customJsonPath(); // 既定の置き場（~/.nem/custom.json）
    std::wstring path = opts_.saveOptions();                           // 書けなければ NemError
    // 書いた中身を [保存済み] の判定に取っておく（全体の値のうち既定と違うもの）。
    saved_.clear();
    for (const auto& name : opts_.names()) {
        auto g = opts_.globalValue(name);
        const OptionDecl* d = opts_.find(name);
        if (g && d && !(d->def == *g)) saved_[name] = *g;
    }
    savedFaces_.clear();
    const Value faces = faceTable_.toCustomValue();
    for (const auto& kv : faces.object) savedFaces_[kv.first] = faceValue(kv.first);
    return path;
}

std::vector<std::wstring> CustomizeEngine::loadCustomJson() {
    std::vector<std::wstring> out;
    if (!persist_) return out;
    std::wstring text = readFileUtf8(customJsonPath());
    if (text.empty()) return out;
    Value root;
    try { root = Value::parseJson(text); } catch (...) { return out; }
    if (!root.isObject()) return out;
    // 項目は OptionRegistry が読む（型の合わないものは飛ばす・未登録は取っておく）。
    out = opts_.loadCustomJsonText(text);
    std::vector<std::wstring> skippedFaces;
    for (const auto& kv : root.object) {
        if (kv.first == L"@faces") {
            if (!kv.second.isObject()) continue;
            skippedFaces = faceTable_.loadCustomValue(kv.second);
            for (const auto& f : kv.second.object) {
                if (std::find(skippedFaces.begin(), skippedFaces.end(), L"@faces." + f.first) == skippedFaces.end())
                    savedFaces_[f.first] = faceValue(f.first);
            }
            continue;
        }
        if (!kv.first.empty() && kv.first[0] == L'@') continue;
        const OptionDecl* d = findOption(kv.first);
        if (d && !kv.second.matchesType(d->type)) continue; // 型が合わないものは飛ばされている
        saved_[kv.first] = kv.second;                        // 未登録の項目は、statusOf が宣言後に型を検める
    }
    if (!skippedFaces.empty()) {
        std::wstring m = L"custom.json: 型の合わない値を飛ばしました: ";
        for (size_t i = 0; i < skippedFaces.size(); ++i) { if (i) m += L", "; m += skippedFaces[i]; }
        out.push_back(m);
    }
    return out;
}

CustomizeStatus CustomizeEngine::statusOf(const std::wstring& name) const {
    Value cur = optionValue(name);
    const OptionDecl* d = findOption(name);
    auto s = saved_.find(name);
    if (s != saved_.end() && d && !s->second.matchesType(d->type)) s = saved_.end(); // 後から宣言されて型が合わない記録は無かったことに
    if (s != saved_.end()) return s->second == cur ? CustomizeStatus::Saved : CustomizeStatus::Modified;
    if (d && d->def == cur) return CustomizeStatus::Default;
    return CustomizeStatus::Modified;
}

CustomizeStatus CustomizeEngine::faceStatusOf(const std::wstring& name) const {
    FaceSpec cur = faceValue(name);
    auto s = savedFaces_.find(name);
    if (s != savedFaces_.end()) return s->second == cur ? CustomizeStatus::Saved : CustomizeStatus::Modified;
    return specOf(builtinStyle(name)) == cur ? CustomizeStatus::Default : CustomizeStatus::Modified;
}

std::wstring CustomizeEngine::render(const std::wstring& group, const std::wstring& option, std::vector<CustomizeItem>* items,
                                     std::vector<TextFaceSpan>* spans) const {
    std::wstring out;
    long long line = 0;
    long long column = 0; // 行の中の書記素の位置（顔の区間に使う）
    auto put = [&](const std::wstring& s, const FaceStyle& style) {
        const long long length = static_cast<long long>(graphemeCount(s));
        if (spans && length > 0 && style != FaceStyle{}) spans->push_back(TextFaceSpan{line, column, length, style});
        out += s;
        column += length;
    };
    auto face = [&](const wchar_t* name) { return faceTable_.style(name); };
    auto plain = [&](const std::wstring& s) { put(s, FaceStyle{}); };
    auto nl = [&]() { out += L"\n"; ++line; column = 0; };
    // 状態の列は 48 桁にそろえる。状態の顔は nem.mac と同じ（既定は comment・保存済みは string・未保存は warning）。
    auto putStatus = [&](long long headWidth, CustomizeStatus status) {
        plain(headWidth < 48 ? std::wstring(static_cast<size_t>(48 - headWidth), L' ') : std::wstring(L"  "));
        put(customizeStatusText(status),
            face(status == CustomizeStatus::Default ? L"comment" : status == CustomizeStatus::Saved ? L"string" : L"warning"));
    };

    put(L"Customize", face(L"keyword"));
    put(L"  RET 変える（t/nil は切り替え）・C-c C-c 保存・r 既定に戻す・n/p 次・前・g 読み直し・q 閉じる", face(L"comment"));
    nl();
    {
        put(L"保存先: " + shortenHome(persist_ ? customJsonPath() : std::wstring(L"（なし）")), face(L"comment"));
        nl();
    }
    if (tools_ && group.empty() && option.empty()) { // 3 行目（kToolsLinkLine）。項目ではないので n/p では止まらない
        put(L"外部ツールの状態（grep・compile・端末・AI など）: この行で RET か M-x customize-external-tools", face(L"link"));
        nl();
    }
    nl();

    const bool facesOnly = group == L"faces";
    if (!facesOnly) {
        std::vector<const OptionDecl*> decls;
        for (const auto& n : opts_.names()) {
            const OptionDecl* o = opts_.find(n);
            if (!o) continue;
            if (!option.empty() && o->name != option) continue;
            if (!group.empty() && o->group != group) continue;
            decls.push_back(o);
        }
        std::sort(decls.begin(), decls.end(), [](const OptionDecl* a, const OptionDecl* b) {
            if (a->group != b->group) return a->group < b->group;
            return a->name < b->name;
        });
        std::wstring curGroup;
        bool first = true;
        for (const OptionDecl* d : decls) {
            if (d->group != curGroup) {
                if (!first) nl();
                put(L"■ " + d->group, face(L"keyword"));
                nl();
                curGroup = d->group;
                first = false;
            }
            if (items) items->push_back(CustomizeItem{false, d->name, line + 1});
            const std::wstring head = L"  " + d->name + L": ";
            const std::wstring value = customizeValueText(optionValue(d->name));
            put(head, face(L"function-name"));
            plain(value);
            putStatus(displayWidth(head + value), statusOf(d->name));
            nl();
            put(L"      " + d->doc + L"（" + d->type + (d->scope == OptionScope::Buffer ? L"・バッファごとに上書きできる" : L"") + L"）",
                face(L"comment"));
            nl();
        }
    }
    if (option.empty() && (group.empty() || facesOnly)) {
        std::vector<std::wstring> names = faceTable_.names(); // 名前の順
        if (!names.empty()) {
            if (!facesOnly && opts_.size() > 0) nl();
            put(L"■ faces（顔: 色付けの色。例: fg=#c03030 bold・4 italic・default）", face(L"keyword"));
            nl();
            for (const auto& n : names) {
                if (items) items->push_back(CustomizeItem{true, n, line + 1});
                const std::wstring head = L"  " + n + L": ";
                const std::wstring sample = L"サンプル Sample 123";
                const std::wstring spec = L"  " + faceValue(n).text();
                put(head, face(L"function-name"));
                put(sample, faceTable_.style(n)); // 見本はその顔そのもので
                plain(spec);
                putStatus(displayWidth(head + sample + spec), faceStatusOf(n));
                nl();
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
    if (!host_.currentLine) return nullptr;
    const long long line = host_.currentLine();
    for (const auto& it : v.items) {
        if (line == it.line || (!it.isFace && !it.isTool && line == it.line + 1)) return &it; // 説明の行も項目の行として扱う
        if (it.isTool && line > it.line && line <= it.line + it.wrapped) return &it;           // 折り返した続き
    }
    return nullptr;
}

void CustomizeEngine::show(View& v, std::optional<long long> keepLine) {
    v.items.clear();
    std::vector<TextFaceSpan> spans;
    std::wstring text = v.tools ? renderExternalTools(&v.items, &spans) : render(v.group, v.option, &v.items, &spans);
    if (host_.setBufferText) host_.setBufferText(v.bufferName, text, L"customize-mode");
    if (host_.setBufferFaces) host_.setBufferFaces(v.bufferName, spans);
    const long long line = keepLine ? *keepLine : (v.items.empty() ? 1 : v.items.front().line);
    if (host_.moveBufferPoint) host_.moveBufferPoint(v.bufferName, line, 2);
}

// 開いている *Customize* 系を全部作り直す。各バッファの行は保ち、いまのバッファは変えない。閉じたバッファは忘れる（作り直さない）。
void CustomizeEngine::refreshAll() {
    // 状態の画面があれば、すぐ分かることは調べ直す（設定項目を変えた直後に古い値を出さない）
    if (tools_) for (const auto& kv : views_) if (kv.second.tools) { tools_->reevaluate(); break; }
    for (auto it = views_.begin(); it != views_.end();) {
        std::optional<long long> line = host_.bufferLine ? host_.bufferLine(it->first) : std::nullopt;
        if (host_.bufferLine && !line) { it = views_.erase(it); continue; }
        show(it->second, line);
        ++it;
    }
}

Value CustomizeEngine::customize() {
    rememberOrigin();
    View& v = views_[L"*Customize*"];
    v.bufferName = L"*Customize*"; v.group.clear(); v.option.clear();
    show(v, std::nullopt);
    if (host_.switchToBuffer) host_.switchToBuffer(v.bufferName);
    return Value::null();
}

Value CustomizeEngine::customizeGroup(const std::wstring& group) {
    std::wstring name = L"*Customize Group: " + group + L"*";
    View& v = views_[name];
    v.bufferName = name; v.group = group; v.option.clear();
    show(v, std::nullopt);
    if (host_.switchToBuffer) host_.switchToBuffer(v.bufferName);
    return Value::null();
}

Value CustomizeEngine::customizeOption(const std::wstring& option) {
    if (!findOption(option)) throw NemError(L"設定項目がありません: " + option);
    std::wstring name = L"*Customize Option: " + option + L"*";
    View& v = views_[name];
    v.bufferName = name; v.group.clear(); v.option = option;
    show(v, std::nullopt);
    if (host_.switchToBuffer) host_.switchToBuffer(v.bufferName);
    return Value::null();
}

void CustomizeEngine::rememberOrigin() {
    const std::wstring name = host_.currentBufferName ? host_.currentBufferName() : L"";
    if (views_.count(name)) return;
    if (host_.currentDirectory) origin_ = host_.currentDirectory();
}

bool CustomizeEngine::onToolsLink(const View& v) const {
    return tools_ && !v.tools && v.group.empty() && v.option.empty() && host_.currentLine && host_.currentLine() == kToolsLinkLine;
}

std::wstring CustomizeEngine::renderExternalTools(std::vector<CustomizeItem>* items, std::vector<TextFaceSpan>* spans) const {
    std::wstring out;
    long long line = 0;
    long long column = 0;
    auto put = [&](const std::wstring& s, const FaceStyle& style) {
        std::wstring flat = s;
        for (auto& ch : flat) if (ch == L'\n' || ch == L'\r' || ch == L'\t') ch = L' '; // 1 行に収める（項目の行の番号がずれない）
        const long long length = static_cast<long long>(graphemeCount(flat));
        if (spans && length > 0 && style != FaceStyle{}) spans->push_back(TextFaceSpan{line, column, length, style});
        out += flat;
        column += length;
    };
    auto face = [&](const wchar_t* name) { return faceTable_.style(name); };
    auto plain = [&](const std::wstring& s) { put(s, FaceStyle{}); };
    auto nl = [&]() { out += L"\n"; ++line; column = 0; };
    auto stateFace = [&](ToolState s) {
        return face(s == ToolState::Ok ? L"string" : s == ToolState::Missing || s == ToolState::Partial ? L"warning" : L"comment");
    };
    // 1 つの内容を折り返して書き、改行で終える。戻り値は続きの行の数
    auto block = [&](const std::wstring& s, const FaceStyle& style) -> long long {
        std::wstring flat = s;
        for (auto& ch : flat) if (ch == L'\n' || ch == L'\r' || ch == L'\t') ch = L' ';
        const std::vector<std::wstring> rows = wrapColumns(flat, kToolsWrapColumns, L"        ");
        for (const std::wstring& row : rows) {
            put(row, style);
            nl();
        }
        return static_cast<long long>(rows.size()) - 1;
    };

    put(L"Customize", face(L"keyword"));
    put(L"  外部ツールの状態  g 調べ直す・n/p 次・前・RET 設定の行の項目を開く・q 閉じる", face(L"comment"));
    nl();
    if (!tools_) return out;
    for (const std::wstring& row : wrapColumns(L"調べた場所: " + shortenHome(tools_->directory()) + L"（grep と compile の既定は場所で変わる）",
                                               kToolsWrapColumns, L"        ")) {
        put(row, face(L"comment"));
        nl();
    }
    nl();
    for (const ToolEntry& e : tools_->entries()) {
        if (items) items->push_back(CustomizeItem{false, L"", line + 1, true});
        put(L"■ " + e.title, face(L"keyword"));
        plain(L"  ");
        put(toolStateText(e.report.state), stateFace(e.report.state));
        nl();
        if (!e.commands.empty()) block(L"    使うコマンド: " + e.commands, face(L"comment"));
        for (const ToolLine& l : e.report.lines) {
            if (!l.option.empty()) {
                // 設定の行は名前に顔を付ける。値と説明の長い分は続きの行へ
                const std::wstring head = L"    設定 " + l.option;
                std::wstring tail = L": " + l.value;
                for (auto& ch : tail) if (ch == L'\n' || ch == L'\r' || ch == L'\t') ch = L' ';
                const std::vector<std::wstring> rows = wrapColumns(head + tail, kToolsWrapColumns, L"        ");
                if (items) items->push_back(CustomizeItem{false, l.option, line + 1, true, static_cast<long long>(rows.size()) - 1});
                plain(L"    設定 ");
                put(l.option, face(L"function-name"));
                plain(rows.front().size() > head.size() ? rows.front().substr(head.size()) : std::wstring());
                nl();
                for (size_t i = 1; i < rows.size(); ++i) {
                    plain(rows[i]);
                    nl();
                }
            } else {
                block(L"    " + l.label + L": " + l.value, FaceStyle{});
            }
        }
        // 直し方はいちばん読んでほしい行なので本文は地の色（warning は明るいテーマの白地で読みにくい）。見出しの語だけ色を付ける
        for (const std::wstring& f : e.report.fixes) {
            const std::wstring head = L"    直し方: ";
            std::wstring flat = head + f;
            for (auto& ch : flat) if (ch == L'\n' || ch == L'\r' || ch == L'\t') ch = L' ';
            const std::vector<std::wstring> rows = wrapColumns(flat, kToolsWrapColumns, L"        ");
            put(rows.front().substr(0, head.size()), face(L"keyword"));
            plain(rows.front().size() > head.size() ? rows.front().substr(head.size()) : std::wstring());
            nl();
            for (size_t i = 1; i < rows.size(); ++i) {
                plain(rows[i]);
                nl();
            }
        }
        nl();
    }
    return out;
}

Value CustomizeEngine::customizeExternalTools() {
    if (!tools_) throw NemError(L"外部ツールの状態は調べられません");
    rememberOrigin();
    if (origin_.empty() && host_.currentDirectory) origin_ = host_.currentDirectory();
    // 先に調べる（その場で調べる経路は途中で画面の作り直しを呼ぶので、画面の記録を持つ前に済ませる）
    tools_->refresh(origin_);
    View& v = views_[kToolsBufferName];
    v.bufferName = kToolsBufferName;
    v.group.clear();
    v.option.clear();
    v.tools = true;
    show(v, std::nullopt);
    if (host_.switchToBuffer) host_.switchToBuffer(v.bufferName);
    return Value::null();
}

void CustomizeEngine::refreshToolsView() {
    auto found = views_.find(kToolsBufferName);
    if (found == views_.end()) return;
    View& v = found->second;
    const std::optional<long long> line = host_.bufferLine ? host_.bufferLine(v.bufferName) : std::nullopt;
    if (host_.bufferLine && !line) { views_.erase(found); return; }
    // ポイントは「何番目の項目の何行下か」で覚える（直し方が足されて下の行がずれても、同じ項目に残る）
    size_t index = 0;
    long long offset = 0;
    bool anchored = false;
    for (size_t i = 0; line && i < v.items.size(); ++i) {
        if (v.items[i].line > *line) break;
        index = i;
        offset = *line - v.items[i].line;
        anchored = true;
    }
    v.items.clear();
    std::vector<TextFaceSpan> spans;
    const std::wstring text = renderExternalTools(&v.items, &spans);
    if (host_.setBufferText) host_.setBufferText(v.bufferName, text, L"customize-mode");
    if (host_.setBufferFaces) host_.setBufferFaces(v.bufferName, spans);
    const long long target = anchored && index < v.items.size() ? v.items[index].line + offset : (line ? *line : 1);
    if (host_.moveBufferPoint) host_.moveBufferPoint(v.bufferName, target, 2);
}

Value CustomizeEngine::customizeSet(const std::optional<std::wstring>& input) {
    View* v = currentView();
    if (!v) throw NemError(L"*Customize* のバッファではありません");
    if (onToolsLink(*v)) return customizeExternalTools();
    if (v->tools) {
        const CustomizeItem* row = itemAtPoint(*v);
        if (!row || row->name.empty()) throw NemError(L"設定の行で使います");
        const std::wstring option = row->name;
        return customizeOption(option);
    }
    const CustomizeItem* found = itemAtPoint(*v);
    if (!found) throw NemError(L"項目の行で使います");
    const CustomizeItem it = *found; // refreshAll が items を作り直す
    // input が無ければ問いを返す: {prompt, initial}（nem.mac Customize.swift の readString と同じ文言。現在値は initial）。
    auto ask = [](const std::wstring& prompt, const std::wstring& initial) {
        Value q = Value::obj();
        q.set(L"prompt", Value::string(prompt));
        q.set(L"initial", Value::string(initial));
        return q;
    };
    if (it.isFace) {
        if (!input) return ask(L"Face " + it.name + L" (例: fg=#c03030 bold・4 italic・default): ", faceValue(it.name).text());
        setFaceValue(it.name, FaceSpec::parse(*input));
        refreshAll();
        if (host_.echo) host_.echo(it.name + L" を変えました（C-c C-c で保存）");
        return Value::null();
    }
    const OptionDecl* d = findOption(it.name);
    if (!d) throw NemError(L"設定項目がありません: " + it.name);
    Value cur = optionValue(d->name);
    if (d->type == L"boolean") {
        setOptionValue(d->name, Value::boolean(!(cur.isBool() && cur.b))); // 真偽値は切り替え
        refreshAll();
        return Value::null();
    }
    if (!input) return ask(L"Set " + d->name + L" (" + d->type + L"): ", cur.isString() ? cur.s : customizeValueText(cur));
    Value nv = parseOptionInput(d->type, *input);
    if (!nv.matchesType(d->type)) throw NemError(L"型が合いません: " + d->name + L" は " + d->type);
    const std::wstring name = d->name;
    setOptionValue(name, nv);
    refreshAll();
    if (host_.echo) host_.echo(name + L" = " + optionValue(name).description() + L"（C-c C-c で保存）");
    return Value::null();
}

Value CustomizeEngine::customizeSave() {
    std::wstring path = saveOptions();
    refreshAll();
    if (host_.echo) host_.echo(L"Wrote " + path);
    return Value::string(path);
}

Value CustomizeEngine::customizeReset() {
    View* v = currentView();
    if (!v) throw NemError(L"*Customize* のバッファではありません");
    if (v->tools) throw NemError(L"設定の行で RET を押すと項目の画面が開きます（既定に戻すのはそこで r）");
    const CustomizeItem* found = itemAtPoint(*v);
    if (!found) throw NemError(L"項目の行で使います");
    const CustomizeItem it = *found;
    if (it.isFace) resetFace(it.name); else resetOption(it.name);
    refreshAll();
    if (host_.echo) host_.echo(L"既定に戻しました（C-c C-c で保存）");
    return Value::null();
}

// direction が正なら後ろの最初の項目へ、負なら前の最後の項目へ。ポイントは項目の行の頭 + 2。
Value CustomizeEngine::moveToItem(long long direction) {
    View* v = currentView();
    if (!v) throw NemError(L"*Customize* のバッファではありません");
    const long long line = host_.currentLine ? host_.currentLine() : 1;
    std::optional<long long> target;
    for (const auto& it : v->items) {
        if (direction > 0 && it.line > line) { target = it.line; break; }
        if (direction < 0 && it.line < line) target = it.line;
    }
    if (!target) throw NemError(direction > 0 ? L"最後の項目です" : L"最初の項目です");
    if (host_.moveBufferPoint) host_.moveBufferPoint(v->bufferName, *target, 2);
    return Value::integer(*target);
}

Value CustomizeEngine::customizeNext(long long count) {
    Value r = Value::null();
    for (long long i = 0; i < (count < 0 ? -count : count); ++i) r = moveToItem(count < 0 ? -1 : 1);
    return r;
}

Value CustomizeEngine::customizeRefresh() {
    // 状態の画面の g は、版や接続まで全部を調べ直す
    View* v = currentView();
    if (tools_ && v && v->tools) tools_->refresh(origin_);
    refreshAll();
    return Value::null();
}

void CustomizeEngine::registerCommands(CommandRegistry& reg) {
    auto wrap = [](std::function<Value()> f) {
        return [f]() -> std::wstring { try { return f().description(); } catch (const NemError& e) { return e.message; } };
    };
    reg.define(L"customize", L"設定項目と顔を *Customize* に並べて変える", wrap([this] { return customize(); }));
    // customize-group・customize-option（引数あり）は FeatureCommands.cpp が Param/Value 版で登録する（registry.json の params・returnType に一致）。
    reg.define(L"save-options", L"既定と違う全体の値を custom.json に書く", wrap([this] { return Value::string(saveOptions()); }));
    reg.define(L"customize-set", L"ポイントの項目の値を変える（真偽値は切り替え）", wrap([this] { return customizeSet(std::nullopt); }));
    reg.define(L"customize-save", L"save-options を呼んで表示を作り直す", wrap([this] { return customizeSave(); }));
    reg.define(L"customize-reset", L"ポイントの項目を既定に戻す", wrap([this] { return customizeReset(); }));
    reg.define(L"customize-next", L"次の項目へ", wrap([this] { return customizeNext(1); }));
    reg.define(L"customize-previous", L"前の項目へ", wrap([this] { return customizePrevious(1); }));
    reg.define(L"customize-refresh", L"作り直す", wrap([this] { return customizeRefresh(); }));
}

} // namespace nem
