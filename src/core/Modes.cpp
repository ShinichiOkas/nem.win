// NemCore: メジャー／マイナーモードの実装（options-modes.md §2）。
#include "nem/core/Modes.h"

#include <icu.h>

#include <algorithm>

namespace nem::core {

namespace {

const wchar_t* const kFundamental = L"fundamental-mode";

bool contains(const std::vector<std::wstring>& v, const std::wstring& s) {
    return std::find(v.begin(), v.end(), s) != v.end();
}

void erase(std::vector<std::wstring>& v, const std::wstring& s) {
    v.erase(std::remove(v.begin(), v.end(), s), v.end());
}

// パスの最後の要素（/ と \ の両方で切る）。
std::wstring lastElement(const std::wstring& path) {
    size_t p = path.find_last_of(L"/\\");
    return p == std::wstring::npos ? path : path.substr(p + 1);
}

// ファイル名の規則は ICU の正規表現・大文字小文字を区別しない（options-modes §2.4・§3.9）。
// 読めなければ nullopt、読めれば「どこかに一致するか」。
std::optional<bool> fileNameMatches(const std::wstring& pattern, const std::wstring& file) {
    UErrorCode st = U_ZERO_ERROR;
    UParseError pe{};
    URegularExpression* re = uregex_open(reinterpret_cast<const UChar*>(pattern.c_str()), static_cast<int32_t>(pattern.size()),
                                         UREGEX_CASE_INSENSITIVE, &pe, &st);
    if (U_FAILURE(st)) {
        if (re) uregex_close(re);
        return std::nullopt;
    }
    uregex_setText(re, reinterpret_cast<const UChar*>(file.c_str()), static_cast<int32_t>(file.size()), &st);
    const bool found = uregex_find(re, 0, &st) != 0 && U_SUCCESS(st);
    uregex_close(re);
    return found;
}

} // namespace

std::optional<bool> regexFinds(const std::wstring& pattern, const std::wstring& text) {
    UErrorCode st = U_ZERO_ERROR;
    UParseError pe{};
    URegularExpression* re =
        uregex_open(reinterpret_cast<const UChar*>(pattern.c_str()), static_cast<int32_t>(pattern.size()), 0, &pe, &st);
    if (U_FAILURE(st)) {
        if (re) uregex_close(re);
        return std::nullopt;
    }
    // 戻り読みが爆発する利用者の式で中核が固まらないように打ち切る（検索の口と同じ。単位は ICU の step）
    uregex_setTimeLimit(re, 5000, &st);
    uregex_setText(re, reinterpret_cast<const UChar*>(text.c_str()), static_cast<int32_t>(text.size()), &st);
    const bool found = uregex_find(re, 0, &st) != 0 && U_SUCCESS(st);
    uregex_close(re);
    return found;
}

ModeRegistry::ModeRegistry(OptionRegistry& options, HookRegistry& hooks, KeymapService& keymaps)
    : options_(options), hooks_(hooks), keymaps_(keymaps) {}

// ------------------------------------------------------------
// メジャーモード
// ------------------------------------------------------------
void ModeRegistry::checkModeOptions(const std::wstring& mode, const std::map<std::wstring, Value>& options) const {
    for (const auto& [name, v] : options) {
        const OptionDecl* d = options_.find(name);
        if (!d) continue; // 未登録は検めない
        if (!v.matchesType(d->type)) {
            throw NemError(mode + L": 設定 " + name + L" の値 " + v.jsonString() + L" は " + d->type + L" ではありません");
        }
        if (d->scope == OptionScope::Global) {
            throw NemError(mode + L": 設定 " + name + L" は全体の項目なので、モードの既定にできません");
        }
    }
}

void ModeRegistry::defineMajorMode(MajorModeDecl d) {
    if (d.name.empty()) throw NemError(L"モードの名前がありません");
    if (d.name != kFundamental) {
        if (d.parent.empty()) d.parent = kFundamental;
        if (!majors_.count(d.parent) || d.parent == d.name) {
            throw NemError(d.name + L": 親のモードがありません: " + d.parent);
        }
    } else {
        d.parent.clear();
    }
    for (const auto& pattern : d.filePatterns)
        if (pattern.empty() || !fileNameMatches(pattern, L""))
            throw NemError(d.name + L": ファイル名の正規表現が読めません: " + pattern);
    checkModeOptions(d.name, d.optionDefaults);

    const std::wstring name = d.name;
    const bool redefine = majors_.count(name) > 0;

    // 古い規則を表から除き、新しい規則を末尾（最も優先）に足す。
    autoModeRules_.erase(std::remove_if(autoModeRules_.begin(), autoModeRules_.end(),
                                        [&](const auto& r) { return r.second == name; }),
                         autoModeRules_.end());
    for (const auto& p : d.filePatterns) autoModeRules_.emplace_back(p, name);

    // キーマップは作り直し。
    auto keymap = std::make_unique<Keymap>();
    for (const auto& [seq, cmd] : d.keys) keymap->bind(seq, cmd);

    MajorEntry& e = majors_[name];
    e.decl = std::move(d);
    e.keymap = std::move(keymap);

    if (commands_) registerMajorCommand(name);

    // 定義し直しなら、そのモードのバッファ全部に当て直す（§2.1）。
    if (redefine) {
        std::vector<BufferId> targets;
        for (const auto& [b, st] : states_) if (st.major == name) targets.push_back(b);
        for (BufferId b : targets) {
            try { applyMode(b, name); } catch (const NemError&) {}
        }
    }
}

const MajorModeDecl* ModeRegistry::findMajor(const std::wstring& name) const {
    auto it = majors_.find(name);
    return it == majors_.end() ? nullptr : &it->second.decl;
}

std::vector<std::wstring> ModeRegistry::majorNames() const {
    std::vector<std::wstring> v;
    for (const auto& [k, _] : majors_) v.push_back(k);
    return v;
}

std::vector<std::wstring> ModeRegistry::chain(const std::wstring& name) const {
    std::vector<std::wstring> rev;
    std::wstring cur = name;
    while (!cur.empty()) {
        auto it = majors_.find(cur);
        if (it == majors_.end()) { if (rev.empty()) return {}; break; }
        rev.push_back(cur);
        if (rev.size() > 64) break; // 環の保険
        cur = it->second.decl.parent;
    }
    std::reverse(rev.begin(), rev.end());
    return rev;
}

Keymap* ModeRegistry::majorKeymap(const std::wstring& name) {
    auto it = majors_.find(name);
    return it == majors_.end() ? nullptr : it->second.keymap.get();
}

const Keymap* ModeRegistry::majorKeymap(const std::wstring& name) const {
    auto it = majors_.find(name);
    return it == majors_.end() ? nullptr : it->second.keymap.get();
}

// ------------------------------------------------------------
// バッファの状態
// ------------------------------------------------------------
BufferModeState& ModeRegistry::state(BufferId buffer) { return states_[buffer]; }

const BufferModeState* ModeRegistry::findState(BufferId buffer) const {
    auto it = states_.find(buffer);
    return it == states_.end() ? nullptr : &it->second;
}

void ModeRegistry::setBufferName(BufferId buffer, const std::wstring& name) { states_[buffer].name = name; }
void ModeRegistry::setTerminal(BufferId buffer, bool terminal) { states_[buffer].terminal = terminal; }

void ModeRegistry::forgetBuffer(BufferId buffer) {
    states_.erase(buffer);
    options_.clearBufferValues(buffer);
}

bool ModeRegistry::isReadOnly(BufferId buffer) const {
    const BufferModeState* st = findState(buffer);
    return st && st->readOnly;
}

void ModeRegistry::setReadOnlyExternally(BufferId buffer, bool ro) { states_[buffer].readOnly = ro; }

// ------------------------------------------------------------
// モードを変える（§2.3）
// ------------------------------------------------------------
void ModeRegistry::setMajorMode(BufferId buffer, const std::wstring& name) {
    if (!majors_.count(name)) throw NemError(L"モードがありません: " + name);
    // 2: 列の options を検める（誤りならバッファは何も変わらない）
    for (const auto& m : chain(name)) checkModeOptions(m, majors_.at(m).decl.optionDefaults);
    applyMode(buffer, name);
}

void ModeRegistry::applyMode(BufferId buffer, const std::wstring& name) {
    const std::vector<std::wstring> ch = chain(name);
    BufferModeState& st = states_[buffer];
    const std::vector<std::wstring> prevChain = chain(st.major);

    // 3: バッファごとの設定値を全部消す
    options_.clearBufferValues(buffer);
    // 4: 列の options を根 → 子の順に、登録済みの項目だけ入れる
    for (const auto& m : ch) {
        for (const auto& [opt, v] : majors_.at(m).decl.optionDefaults) {
            if (options_.find(opt)) options_.setOption(opt, v, true, buffer);
        }
    }
    // 5: メジャーモードを変える
    if (st.major != name) st.lighterSuffix.clear();
    st.major = name;
    // 6: 端末でなければ読み取り専用を決める
    if (!st.terminal) {
        auto anyReadOnly = [&](const std::vector<std::wstring>& c) {
            for (const auto& m : c) if (majors_.at(m).decl.readOnly) return true;
            return false;
        };
        if (anyReadOnly(ch)) {
            st.readOnly = true;
        } else if (anyReadOnly(prevChain) && !st.userReadOnly) {
            st.readOnly = false;
        }
    }
    // 7: 色付けをやり直す印
    if (invalidateHighlight) invalidateHighlight(buffer);
    // 8: フック。列の各 <mode>-hook を根 → 子の順に、最後に after-change-major-mode-hook
    const std::wstring bufName = st.name; // 走らせている間に states_ が増えても安全なように写す
    for (const auto& m : ch) hooks_.run(m + L"-hook", bufName);
    hooks_.run(L"after-change-major-mode-hook", bufName);
}

// ------------------------------------------------------------
// ファイル名からの選択（§2.4）
// ------------------------------------------------------------
std::wstring ModeRegistry::modeForFileName(const std::wstring& path) const {
    const std::wstring file = lastElement(path);
    for (auto it = autoModeRules_.rbegin(); it != autoModeRules_.rend(); ++it) {
        if (fileNameMatches(it->first, file).value_or(false) && majors_.count(it->second)) return it->second;
    }
    return kFundamental;
}

bool ModeRegistry::applyModeForFile(BufferId buffer, const std::wstring& path) {
    BufferModeState& st = states_[buffer];
    if (st.terminal) return false;
    const std::wstring m = modeForFileName(path);
    if (m != st.major || st.major == kFundamental) {
        try {
            setMajorMode(buffer, m);
            return true;
        } catch (const NemError&) {
            return false; // 入れなければモードは変わらない
        }
    }
    return false;
}

std::vector<std::pair<std::wstring, std::wstring>> ModeRegistry::autoModeRules() const { return autoModeRules_; }

// ------------------------------------------------------------
// マイナーモード（§2.7）
// ------------------------------------------------------------
void ModeRegistry::defineMinorMode(MinorModeDecl d) {
    if (d.name.empty()) throw NemError(L"モードの名前がありません");
    auto keymap = std::make_unique<Keymap>();
    for (const auto& [seq, cmd] : d.keys) keymap->bind(seq, cmd);
    const std::wstring name = d.name;
    MinorEntry& e = minors_[name];
    e.decl = std::move(d);
    e.keymap = std::move(keymap);
    if (commands_) registerMinorCommand(name);
}

const MinorModeDecl* ModeRegistry::findMinor(const std::wstring& name) const {
    auto it = minors_.find(name);
    return it == minors_.end() ? nullptr : &it->second.decl;
}

std::vector<std::wstring> ModeRegistry::minorNames() const {
    std::vector<std::wstring> v;
    for (const auto& [k, _] : minors_) v.push_back(k);
    return v;
}

Keymap* ModeRegistry::minorKeymap(const std::wstring& name) {
    auto it = minors_.find(name);
    return it == minors_.end() ? nullptr : it->second.keymap.get();
}

bool ModeRegistry::minorEnabled(const std::wstring& name, BufferId buffer) const {
    auto it = minors_.find(name);
    if (it == minors_.end()) return false;
    const MinorModeDecl& d = it->second.decl;
    if (d.isEnabled) return d.isEnabled(buffer);
    if (d.global) return contains(globalMinor_, name);
    const BufferModeState* st = findState(buffer);
    return st && contains(st->minor, name);
}

std::wstring ModeRegistry::toggleMinorMode(const std::wstring& name, std::optional<long long> arg, BufferId buffer) {
    auto it = minors_.find(name);
    if (it == minors_.end()) throw NemError(L"モードがありません: " + name);
    const MinorModeDecl decl = it->second.decl; // toggled の中で定義し直されても壊れないよう写す
    const bool current = minorEnabled(name, buffer);
    const bool want = arg ? (*arg > 0) : !current;
    const std::wstring defaultEcho = name + (want ? L" enabled" : L" disabled");
    if (want == current) return defaultEcho; // 既に望む状態: 何もしない（フックも走らない）

    const bool derived = static_cast<bool>(decl.isEnabled);
    BufferModeState& st = states_[buffer];
    const std::vector<std::wstring> savedLocal = st.minor;
    const std::vector<std::wstring> savedGlobal = globalMinor_;
    if (!derived) {
        std::vector<std::wstring>& list = decl.global ? globalMinor_ : st.minor;
        if (want) list.push_back(name); else erase(list, name);
    }
    std::optional<std::wstring> echo;
    if (decl.toggled) {
        try {
            echo = decl.toggled(buffer, want);
        } catch (...) {
            // 並びを元に戻し、フックは走らせず、誤りにする
            states_[buffer].minor = savedLocal;
            globalMinor_ = savedGlobal;
            throw;
        }
    }
    hooks_.run(name + L"-hook", states_[buffer].name);
    return echo ? *echo : defaultEcho;
}

std::vector<std::wstring> ModeRegistry::enabledMinorModes(BufferId buffer) const {
    std::vector<std::wstring> v;
    const BufferModeState* st = findState(buffer);
    if (st) for (const auto& n : st->minor) if (minors_.count(n) && !contains(v, n)) v.push_back(n);
    for (const auto& n : globalMinor_) if (minors_.count(n) && !contains(v, n)) v.push_back(n);
    for (const auto& [n, e] : minors_) { // 導出は名前の順（std::map）
        if (e.decl.isEnabled && e.decl.isEnabled(buffer) && !contains(v, n)) v.push_back(n);
    }
    return v;
}

// ------------------------------------------------------------
// 表示
// ------------------------------------------------------------
std::wstring ModeRegistry::modeLineName(BufferId buffer) const {
    const BufferModeState* st = findState(buffer);
    const std::wstring major = st ? st->major : std::wstring(kFundamental);
    std::wstring out;
    if (const MajorModeDecl* d = findMajor(major)) out = d->lighter;
    if (st) out += st->lighterSuffix;
    for (const auto& n : enabledMinorModes(buffer)) {
        const MinorModeDecl* d = findMinor(n);
        if (!d || d->lighter.empty()) continue;
        if (!out.empty()) out += L" ";
        out += d->lighter;
    }
    if (modeLineSuffix) {
        const std::wstring s = modeLineSuffix();
        if (!s.empty()) { if (!out.empty()) out += L" "; out += s; }
    }
    return out;
}

Value ModeRegistry::modeInfo(BufferId buffer) const {
    const BufferModeState* st = findState(buffer);
    Value o = Value::obj();
    o.set(L"major", Value::string(st ? st->major : std::wstring(kFundamental)));
    o.set(L"lighter", Value::string(modeLineName(buffer)));
    Value minor = Value::array();
    for (const auto& n : enabledMinorModes(buffer)) minor.list.push_back(Value::string(n));
    o.set(L"minor", std::move(minor));
    return o;
}

std::wstring ModeRegistry::describeMode(BufferId buffer) const {
    const BufferModeState* st = findState(buffer);
    const std::wstring major = st ? st->major : std::wstring(kFundamental);
    std::wstring out = L"メジャーモード: " + major + L"（" + modeLineName(buffer) + L"）\n";
    std::vector<std::wstring> ch = chain(major);
    std::reverse(ch.begin(), ch.end()); // 子 → 根
    for (const auto& m : ch) {
        const MajorModeDecl& d = majors_.at(m).decl;
        out += L"\n" + m + L": " + d.doc + L"\n";
        auto bindings = majors_.at(m).keymap->bindings();
        std::sort(bindings.begin(), bindings.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
        for (const auto& [k, c] : bindings) {
            std::wstring key = k;
            if (key.size() < 14) key.resize(14, L' ');
            else key.resize(14);
            out += L"  " + key + L" " + c + L"\n";
        }
        if (!d.optionDefaults.empty()) {
            out += L"  設定: ";
            bool first = true;
            for (const auto& [k, v] : d.optionDefaults) {
                out += (first ? L"" : L" ") + k + L"=" + v.description();
                first = false;
            }
            out += L"\n";
        }
    }
    if (st && !st->minor.empty()) {
        out += L"\nマイナーモード: ";
        for (std::size_t i = 0; i < st->minor.size(); ++i) out += (i ? L" " : L"") + st->minor[i];
        out += L"\n";
    }
    return out;
}

KeymapStack ModeRegistry::keymapStack(BufferId buffer, bool minibufferSelected) const {
    KeymapStack s;
    s.minibufferSelected = minibufferSelected;
    s.minibuffer = &keymaps_.minibuffer;
    s.global = &keymaps_.global;
    const BufferModeState* st = findState(buffer);
    if (st && st->terminal) s.terminal = &keymaps_.terminal;
    for (const auto& n : enabledMinorModes(buffer)) {
        auto it = minors_.find(n);
        if (it != minors_.end() && it->second.keymap) s.minor.push_back(it->second.keymap.get());
    }
    std::vector<std::wstring> ch = chain(st ? st->major : std::wstring(kFundamental));
    std::reverse(ch.begin(), ch.end()); // 子 → 親
    for (const auto& m : ch) s.major.push_back(majors_.at(m).keymap.get());
    return s;
}

// ------------------------------------------------------------
// コマンド
// ------------------------------------------------------------
void ModeRegistry::registerMajorCommand(const std::wstring& name) {
    const MajorModeDecl& d = majors_.at(name).decl;
    commands_->define(name, d.lighter + L" モードにする。" + d.doc, {}, L"null", true,
                      [this, name](const CallContext&) -> Value {
                          setMajorMode(current(), name);
                          return Value::null();
                      });
}

void ModeRegistry::registerMinorCommand(const std::wstring& name) {
    const MinorModeDecl& d = minors_.at(name).decl;
    // nem.mac と同じ: 戻り値は null。toggled が何も出さなければ「<name> enabled / disabled」を出す
    commands_->define(name, (d.lighter.empty() ? name : d.lighter) + L" を入り切りする（arg: 1 で入れる、0 で切る、省略で反転）。" + d.doc,
                      {Param::optional(L"arg", L"integer", L"1 で入れる、0 で切る")}, L"null", true,
                      [this, name](const CallContext& c) -> Value {
                          std::optional<long long> arg;
                          if (c.has(L"arg")) arg = c.integer(L"arg");
                          const BufferId b = current();
                          const bool on = arg ? *arg > 0 : !minorEnabled(name, b);
                          if (setEcho) setEcho(L"");
                          const std::wstring said = toggleMinorMode(name, on ? 1 : 0, b);
                          if (echoText && echoText().empty() && setEcho) setEcho(said);
                          return Value::null();
                      });
}

void ModeRegistry::registerCommands(CommandRegistry& reg, std::function<BufferId()> currentBuffer) {
    commands_ = &reg;
    currentBuffer_ = std::move(currentBuffer);
    for (const auto& [n, _] : majors_) registerMajorCommand(n);
    for (const auto& [n, _] : minors_) registerMinorCommand(n);

    reg.define(L"describe-mode", L"いまのモードの説明を *Help* に出す（<f1> m・special-mode の h）", {}, L"string", false,
               [this](const CallContext&) -> Value { return Value::string(describeMode(current())); });
    reg.define(L"mode-info", L"いまのバッファのモードの情報 {major, lighter, minor} を返す", {}, L"object", false,
               [this](const CallContext&) -> Value { return modeInfo(current()); });
    reg.setRemote(L"mode-info", L"read");
}

// ---- 字下げ・electric・プレビューの解決子（§2.9・§4.1。実体は NemScript が差し込む） ----

std::optional<long long> ModeRegistry::indentColumn(BufferId buffer, long long line) const {
    if (!indentOf_) return std::nullopt;
    const BufferModeState* s = findState(buffer);
    return indentOf_(s ? s->major : std::wstring(L"fundamental-mode"), line);
}

bool ModeRegistry::isElectric(BufferId buffer, const std::wstring& ch, const std::function<std::wstring()>& line) const {
    if (!electricOf_ || ch.empty()) return false;
    const BufferModeState* s = findState(buffer);
    return electricOf_(s ? s->major : std::wstring(L"fundamental-mode"), ch, line);
}

std::optional<std::wstring> ModeRegistry::previewHTML(BufferId buffer, const std::wstring& text, const std::wstring& directory) const {
    if (!previewOf_) return std::nullopt;
    const BufferModeState* s = findState(buffer);
    return previewOf_(s ? s->major : std::wstring(L"fundamental-mode"), text, directory);
}

// ------------------------------------------------------------
// コアのモード（registry.json の majorModes のうちコア宣言の 11 件・minorModes 2 件）
// ------------------------------------------------------------
void registerCoreModes(ModeRegistry& modes) {
    using Keys = std::vector<std::pair<std::wstring, std::wstring>>;
    auto major = [&](const wchar_t* name, const wchar_t* parent, const wchar_t* lighter, const wchar_t* doc,
                     bool readOnly, std::vector<std::wstring> patterns, Keys keys) {
        MajorModeDecl d;
        d.name = name;
        d.parent = parent;
        d.lighter = lighter;
        d.doc = doc;
        d.readOnly = readOnly;
        d.filePatterns = std::move(patterns);
        d.keys = std::move(keys);
        modes.defineMajorMode(std::move(d));
    };

    major(L"fundamental-mode", L"", L"Fundamental", L"特別な扱いの無いモード", false, {}, {});
    major(L"special-mode", L"", L"Special", L"読み取り専用の一覧・表示の親。q 閉じる・g 読み直す・SPC / DEL 頁を送る・戻す・< > 先頭・末尾・h モードの説明", true, {},
          {{L"<", L"beginning-of-buffer"}, {L">", L"end-of-buffer"}, {L"DEL", L"scroll-down-command"}, {L"SPC", L"scroll-up-command"},
           {L"g", L"revert-buffer"}, {L"h", L"describe-mode"}, {L"q", L"quit-window"}});
    major(L"text-mode", L"", L"Text", L"文章の編集の親。M-q で段落を詰め直す。auto-fill-mode で打ちながら折り返せる", false,
          {L"\\.txt$", L"\\.text$"}, {});
    major(L"prog-mode", L"", L"Prog", L"プログラム系のモードの親。prog-mode-hook は子のモードでも走る", false, {}, {});
    major(L"help-mode", L"special-mode", L"Help", L"*Help*・*Apropos* など", false, {}, {});
    major(L"completion-list-mode", L"special-mode", L"Completion List", L"*Completions*", false, {}, {});
    major(L"customize-mode", L"special-mode", L"Custom", L"設定項目と顔の一覧。RET 変える・C-c C-c 保存・r 既定に戻す", false, {},
          {{L"<backtab>", L"customize-previous"}, {L"C-c C-c", L"customize-save"}, {L"RET", L"customize-set"}, {L"TAB", L"customize-next"},
           {L"n", L"customize-next"}, {L"p", L"customize-previous"}, {L"r", L"customize-reset"}, {L"s", L"customize-save"}});
    major(L"dired-mode", L"special-mode", L"Dired",
          L"ファイルの一覧。d 消す印・u 印を外す・x 印のものを消す・C 写す・RET/f 開く・^ 上へ・s 並べ替え・g 読み直し・q 閉じる", false, {},
          {{L"<down>", L"dired-next-line"}, {L"<up>", L"dired-previous-line"}, {L"C", L"dired-do-copy"}, {L"C-n", L"dired-next-line"},
           {L"C-p", L"dired-previous-line"}, {L"RET", L"dired-find-file"}, {L"SPC", L"dired-next-line"}, {L"^", L"dired-up-directory"},
           {L"d", L"dired-flag-file-deletion"}, {L"f", L"dired-find-file"}, {L"n", L"dired-next-line"}, {L"p", L"dired-previous-line"},
           {L"s", L"dired-sort-toggle-or-edit"}, {L"u", L"dired-unmark"}, {L"x", L"dired-do-flagged-delete"}});
    major(L"buffer-menu-mode", L"special-mode", L"Buffer Menu", L"C-x C-b のバッファの一覧。RET・f でその行のバッファへ、g 作り直す、q 閉じる", false, {},
          {{L"RET", L"buffer-menu-this-window"}, {L"f", L"buffer-menu-this-window"}});
    major(L"compilation-mode", L"special-mode", L"Compilation", L"M-x compile の出力。RET・C-c C-c でエラーの場所へ、g で再実行、C-c C-k で止める", false, {},
          {{L"C-c C-c", L"compile-goto-error"}, {L"C-c C-k", L"kill-compilation"}, {L"RET", L"compile-goto-error"},
           {L"n", L"compilation-next-error"}, {L"p", L"compilation-previous-error"}});
    major(L"grep-mode", L"compilation-mode", L"Grep", L"M-x grep の結果。RET・C-c C-c で場所へ、n / p で次・前の結果、g でもう一度", false, {}, {});

    // マイナーモード
    {
        MinorModeDecl d;
        d.name = L"auto-fill-mode";
        d.lighter = L"Fill";
        d.doc = L"打ちながら fill-column の幅で行を折り返す（日本語は文字の境で）";
        modes.defineMinorMode(std::move(d));
    }
    {
        MinorModeDecl d;
        d.name = L"read-only-mode";
        d.lighter = L"";
        d.doc = L"バッファを読み取り専用にする・戻す（C-x C-q）";
        d.isEnabled = [&modes](BufferId b) { return modes.isReadOnly(b); };
        d.toggled = [&modes](BufferId b, bool on) -> std::optional<std::wstring> {
            BufferModeState& st = modes.state(b);
            if (st.terminal) throw NemError(L"端末のバッファは C-c C-j / C-c C-k で切り替える");
            st.readOnly = on;
            st.userReadOnly = on;
            return std::wstring(on ? L"Buffer is read-only" : L"Buffer is writable");
        };
        modes.defineMinorMode(std::move(d));
    }
}

// built-in package（nem-resources/scripts/*.js）が宣言するもの。JS の橋が繋がるまでは、registry.json と同じ内容をここで宣言する。
void registerBundledModes(ModeRegistry& modes) {
    auto major = [&](const wchar_t* name, const wchar_t* parent, const wchar_t* lighter, const wchar_t* doc,
                     std::vector<std::wstring> patterns,
                     std::vector<std::pair<std::wstring, std::wstring>> keys,
                     std::map<std::wstring, Value> optionDefaults) {
        MajorModeDecl d;
        d.name = name;
        d.parent = parent;
        d.lighter = lighter;
        d.doc = doc;
        d.filePatterns = std::move(patterns);
        d.keys = std::move(keys);
        d.optionDefaults = std::move(optionDefaults);
        modes.defineMajorMode(std::move(d));
    };

    major(L"markdown-mode", L"text-mode", L"Markdown",
          L"Markdown の編集。見出し・強調・コード（言語ごとに色付け）・リンク・リスト・表を見た目で出す。C-c C-c p でプレビュー",
          {L"\\.md$", L"\\.markdown$", L"\\.mdown$", L"\\.mkd$", L"\\.mdx$"},
          {{L"C-c C-c p", L"preview-buffer"}, {L"C-c C-l", L"markdown-insert-link"}, {L"C-c C-n", L"markdown-next-heading"},
           {L"C-c C-p", L"markdown-previous-heading"}, {L"C-c C-s b", L"markdown-insert-bold"}, {L"C-c C-s c", L"markdown-insert-code"},
           {L"C-c C-s i", L"markdown-insert-italic"}, {L"C-c C-s s", L"markdown-insert-strike"}, {L"C-c C-x", L"markdown-toggle-checkbox"},
           {L"RET", L"markdown-enter"}},
          {});
    major(L"c-mode", L"prog-mode", L"C", L"C 言語の編集。TAB・RET で字下げ、} で字下げし直す。",
          {L"\\.c$", L"\\.h$"}, {{L"C-c C-b", L"c-insert-block"}},
          {{L"indent-tabs-mode", Value::boolean(false)}, {L"tab-width", Value::integer(4)}});
    major(L"c++-mode", L"c-mode", L"C++", L"C++ の編集。", {L"\\.cc$", L"\\.cpp$", L"\\.cxx$", L"\\.hpp$", L"\\.hh$"}, {}, {});
    major(L"java-mode", L"c-mode", L"Java", L"Java の編集。", {L"\\.java$"}, {}, {});
    major(L"js-mode", L"c-mode", L"JavaScript", L"JavaScript・TypeScript の編集。",
          {L"\\.js$", L"\\.mjs$", L"\\.cjs$", L"\\.ts$", L"\\.tsx$", L"\\.jsx$"}, {},
          {{L"c-basic-offset", Value::integer(2)}});
    major(L"swift-mode", L"c-mode", L"Swift", L"Swift の編集。", {L"\\.swift$"}, {}, {});
}

} // namespace nem::core
