// NemCore: 設定項目（options-modes.md §1）の実装。
#include "nem/core/Options.h"
#include "nem/core/FileIO.h"
#include "nem/core/Persist.h"



#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace nem::core {

namespace {

std::wstring trim(const std::wstring& s) {
    size_t b = 0, e = s.size();
    while (b < e && std::iswspace(s[b])) ++b;
    while (e > b && std::iswspace(s[e - 1])) --e;
    return s.substr(b, e - b);
}

std::wstring lower(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(std::towlower(c));
    return s;
}

bool isKnownType(const std::wstring& t) {
    return t == L"integer" || t == L"string" || t == L"boolean" || t == L"array" || t == L"object" || t == L"any";
}

} // namespace

// ------------------------------------------------------------
// 宣言
// ------------------------------------------------------------
void OptionRegistry::define(OptionDecl d) {
    if (!d.def.matchesType(d.type)) {
        throw NemError(d.name + L": 既定値 " + d.def.jsonString() + L" は " + d.type + L" ではありません");
    }
    const std::wstring name = d.name;
    decls_[name] = std::move(d);
    // 宣言より前に入っていた値（custom.json の未宣言の項目・型を変えて宣言し直した項目）は、ここで型を検める
    // （§1.6・js-api §3.3・Options.swift defineOption）。合わなければ全体の値・保存済みの記録・バッファごとの値から捨てる
    const OptionDecl& decl = decls_[name];
    auto drop = [&](const Value& v) {
        const std::wstring note = name + L"（" + v.jsonString() + L" は " + decl.type + L" ではない）";
        dropped_.push_back(note);
        saved_.erase(name);
        if (onDropped) onDropped(note);
    };
    if (auto it = pendingCustom_.find(name); it != pendingCustom_.end()) {
        const Value v = it->second;
        pendingCustom_.erase(it);
        if (v.matchesType(decl.type)) global_[name] = v;
        else drop(v);
    } else if (auto gi = global_.find(name); gi != global_.end() && !gi->second.matchesType(decl.type)) {
        const Value v = gi->second;
        global_.erase(gi);
        drop(v);
    }
    for (auto& [buffer, values] : local_) {
        auto vi = values.find(name);
        if (vi != values.end() && !vi->second.matchesType(decl.type)) values.erase(vi);
    }
}

const OptionDecl* OptionRegistry::find(const std::wstring& name) const {
    auto it = decls_.find(name);
    return it == decls_.end() ? nullptr : &it->second;
}

std::vector<std::wstring> OptionRegistry::names() const {
    std::vector<std::wstring> v;
    for (const auto& [k, _] : decls_) v.push_back(k);
    return v; // std::map なので辞書順
}

// ------------------------------------------------------------
// 引く
// ------------------------------------------------------------
Value OptionRegistry::value(const std::wstring& name, BufferId buffer) const {
    const OptionDecl* d = find(name);
    if (!d) return Value::null();
    if (d->scope == OptionScope::Buffer && buffer) {
        auto bi = local_.find(buffer);
        if (bi != local_.end()) {
            auto vi = bi->second.find(name);
            if (vi != bi->second.end()) return vi->second;
        }
    }
    auto gi = global_.find(name);
    if (gi != global_.end()) return gi->second;
    return d->def;
}

bool OptionRegistry::hasLocal(const std::wstring& name, BufferId buffer) const {
    if (!buffer) return false;
    auto bi = local_.find(buffer);
    return bi != local_.end() && bi->second.count(name) > 0;
}

std::optional<Value> OptionRegistry::globalValue(const std::wstring& name) const {
    auto gi = global_.find(name);
    if (gi == global_.end()) return std::nullopt;
    return gi->second;
}

// ------------------------------------------------------------
// 設定
// ------------------------------------------------------------
void OptionRegistry::setOption(const std::wstring& name, const Value& v, bool local, BufferId buffer) {
    const OptionDecl* d = find(name);
    if (!d) throw NemError(L"設定項目がありません: " + name);
    if (!v.matchesType(d->type)) throw NemError(name + L" は " + d->type + L" です（" + v.jsonString() + L"）");
    if (name == L"window-theme" && v.isString() && v.s != L"system" && v.s != L"light" && v.s != L"dark") {
        throw NemError(L"window-theme は \"system\"・\"light\"・\"dark\" のいずれかです: " + v.s);
    }
    if (local) {
        if (d->scope != OptionScope::Buffer) throw NemError(name + L" はバッファごとに設定できません");
        if (buffer) local_[buffer][name] = v;
    } else {
        global_[name] = v; // バッファごとの値は消さない
    }
    if (onChanged) onChanged(name);
}

Value OptionRegistry::getOption(const std::wstring& name, BufferId buffer) const {
    if (!find(name)) throw NemError(L"設定項目がありません: " + name);
    return value(name, buffer);
}

void OptionRegistry::clearBufferValues(BufferId buffer) { local_.erase(buffer); }

void OptionRegistry::clearLocal(const std::wstring& name, BufferId buffer) {
    auto bi = local_.find(buffer);
    if (bi == local_.end()) return;
    bi->second.erase(name);
    if (bi->second.empty()) local_.erase(bi);
}

void OptionRegistry::resetGlobal(const std::wstring& name) {
    if (global_.erase(name) && onChanged) onChanged(name);
}

// ------------------------------------------------------------
// 対話の入力の読み方（§1.4）
// ------------------------------------------------------------
Value OptionRegistry::parseInput(const OptionDecl& d, const std::wstring& input) const {
    if (d.type == L"integer") {
        std::wstring t = trim(input);
        try {
            size_t used = 0;
            long long v = std::stoll(t, &used, 10);
            if (!t.empty() && used == t.size()) return Value::integer(v);
        } catch (...) {}
        throw NemError(d.name + L" は整数です: " + t);
    }
    if (d.type == L"boolean") {
        std::wstring t = lower(trim(input));
        if (t == L"t" || t == L"true" || t == L"yes" || t == L"on" || t == L"1") return Value::boolean(true);
        if (t == L"nil" || t == L"false" || t == L"no" || t == L"off" || t == L"0") return Value::boolean(false);
        throw NemError(d.name + L" は真偽値です（t / nil）: " + trim(input));
    }
    if (d.type == L"string") return Value::string(input);
    // array・object・any: 空白を除いて JSON として読む
    try {
        return Value::parseJson(trim(input));
    } catch (const NemError&) {
        throw NemError(d.name + L" は JSON で書きます: " + trim(input));
    }
}

// ------------------------------------------------------------
// コマンドの中身
// ------------------------------------------------------------
Value OptionRegistry::listOptions(BufferId buffer) const {
    Value arr = Value::array();
    for (const auto& [name, d] : decls_) {
        Value o = Value::obj();
        o.set(L"name", Value::string(name));
        o.set(L"type", Value::string(d.type));
        o.set(L"value", value(name, buffer));
        o.set(L"default", d.def);
        o.set(L"doc", Value::string(d.doc));
        o.set(L"scope", Value::string(OptionDecl::scopeName(d.scope)));
        o.set(L"group", Value::string(d.group));
        o.set(L"local", Value::boolean(hasLocal(name, buffer)));
        arr.list.push_back(std::move(o));
    }
    return arr;
}

std::wstring OptionRegistry::describeOption(const std::wstring& name, BufferId buffer) const {
    const OptionDecl* d = find(name);
    if (!d) throw NemError(L"設定項目がありません: " + name);
    // 名前（型・範囲・群）／値（このバッファだけの値ならその旨）／既定値／説明／変え方（features.md §15・options-modes.md §1.4）。
    // 文は nem.mac の Options.swift `describe-option` と一字一句同じ（行は \n でつなぎ、末尾に改行を付けない）。
    std::wstring out;
    out += name + L"  (" + d->type + L"・" + (d->scope == OptionScope::Buffer ? L"バッファごと" : L"全体") + L"・" + d->group + L")\n";
    out += L"\n";
    out += L"値: " + value(name, buffer).description() + (hasLocal(name, buffer) ? L"（このバッファだけの値）" : L"") + L"\n";
    out += L"既定値: " + d->def.description() + L"\n";
    out += L"\n" + d->doc + L"\n\n";
    out += std::wstring(d->scope == OptionScope::Buffer ? L"M-x set-option で変える（C-u をつけるとこのバッファだけ）。" : L"M-x set-option で変える。");
    return out;
}

// ------------------------------------------------------------
// custom.json（§1.6）
// ------------------------------------------------------------
namespace {

// UTF-8（BOM は読み飛ばす W-20）の JSON のオブジェクトとして読む。空白だけは空のオブジェクト。それ以外で読めなければ nullopt。
std::optional<Value> parseCustom(const std::vector<unsigned char>& raw) {
    std::string bytes(raw.begin(), raw.end());
    if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF && static_cast<unsigned char>(bytes[1]) == 0xBB &&
        static_cast<unsigned char>(bytes[2]) == 0xBF) bytes.erase(0, 3);
    if (bytes.find_first_not_of(" \t\r\n") == std::string::npos) return Value::obj();
    try {
        Value v = Value::parseJson(utf8ToWide(bytes));
        if (v.isObject()) return v;
    } catch (const NemError&) {
    }
    return std::nullopt;
}

Value customRoot(const std::map<std::wstring, OptionDecl>& decls, const std::map<std::wstring, Value>& global,
                 const std::map<std::wstring, Value>& pending) {
    Value root = Value::obj();
    // 既定値と違う全体の値
    for (const auto& [name, v] : global) {
        auto di = decls.find(name);
        if (di != decls.end() && v == di->second.def) continue;
        root.set(name, v);
    }
    // まだ登録されていない項目の値も残す
    for (const auto& [name, v] : pending) root.set(name, v);
    return root;
}

} // namespace

std::wstring OptionRegistry::customJsonText() const {
    Value root = customRoot(decls_, global_, pendingCustom_);
    if (facesForSave) {
        Value faces = facesForSave(Value::obj());
        if (faces.isObject() && !faces.object.empty()) root.set(L"@faces", std::move(faces));
    }
    return root.jsonString();
}

std::vector<std::wstring> OptionRegistry::loadCustomJsonText(const std::wstring& text) {
    std::vector<std::wstring> out;
    Value root;
    try {
        root = Value::parseJson(text);
    } catch (const NemError&) {
        return out; // JSON でなければ何もしない
    }
    if (!root.isObject()) return out;
    std::vector<std::wstring> skipped;
    for (const auto& [k, v] : root.object) {
        if (!k.empty() && k.front() == L'@') {
            if (k == L"@faces" && loadFaces)
                for (auto& bad : loadFaces(v)) skipped.push_back(std::move(bad));
            continue;
        }
        auto di = decls_.find(k);
        if (di == decls_.end()) {
            pendingCustom_[k] = v; // 後で宣言された時点で型を検める
            saved_[k] = v;
            continue;
        }
        if (!v.matchesType(di->second.type)) { skipped.push_back(k); continue; }
        global_[k] = v;
        saved_[k] = v;
    }
    if (!skipped.empty()) {
        std::wstring m = L"custom.json: 型の合わない値を飛ばしました: ";
        for (size_t i = 0; i < skipped.size(); ++i) { if (i) m += L", "; m += skipped[i]; }
        out.push_back(m);
    }
    return out;
}

std::vector<std::wstring> OptionRegistry::loadCustomJsonFile() {
    if (!customFilePath || isSnapshotLaunch()) return {};
    std::optional<std::vector<unsigned char>> raw;
    try {
        raw = readFileBytes(*customFilePath);
    } catch (const NemError&) {
        customBroken_ = true;
        return {L"読めなかったもの: custom.json"};
    }
    if (!raw) return {}; // ファイルが無ければ何もしない
    const std::optional<Value> root = parseCustom(*raw);
    if (!root) {
        customBroken_ = true;
        return {L"読めなかったもの: custom.json"};
    }
    return loadCustomJsonText(root->jsonString());
}

std::wstring OptionRegistry::saveOptions() {
    if (!customFileRefusal.empty()) throw NemError(customFileRefusal);
    if (!customFilePath) throw NemError(L"custom ファイルの場所が決まっていません");
    if (isSnapshotLaunch()) return *customFilePath;
    if (customBroken_) throw NemError(L"custom.json に書けません: 起動のときに読めなかったので上書きしません（直して nem を起動し直す）");
    Value disk = Value::obj();
    if (const auto raw = readFileBytes(*customFilePath)) {
        const std::optional<Value> v = parseCustom(*raw);
        if (!v) throw NemError(L"custom.json に書けません: いまのファイルが読めないので上書きしません");
        disk = *v;
    }
    Value root = customRoot(decls_, global_, pendingCustom_);
    // ディスクにあって、この nem が知らない物は残す（~/.nem は入れてある nem と同じ場所）
    Value diskFaces = Value::obj();
    for (const auto& [k, v] : disk.object) {
        if (k == L"@faces") {
            diskFaces = v;
            continue;
        }
        if (root.get(k)) continue;
        if (!k.empty() && k.front() == L'@') {
            root.set(k, v);
            continue;
        }
        // 登録されていない名前の値は残す。登録済みの項目の型の合わない値は残さない（読むときに飛ばした値・
        // 宣言の時点で捨てた値は保存で消える。options-modes §1.6・Options.swift saveCustomOptions）
        if (!decls_.count(k)) root.set(k, v);
    }
    if (facesForSave) {
        Value faces = facesForSave(diskFaces);
        if (!faces.isObject() || !faces.object.empty()) root.set(L"@faces", std::move(faces));
    } else if (disk.get(L"@faces")) {
        root.set(L"@faces", std::move(diskFaces));
    }
    const std::string bytes = wideToUtf8(root.jsonString());
    try {
        if (*customFilePath == stateFilePath(StateFile::CustomJson)) ensureNemDirectory();
        writeFileAtomic(*customFilePath, std::vector<unsigned char>(bytes.begin(), bytes.end()));
    } catch (const NemError& e) {
        throw NemError(L"custom.json に書けません: " + e.message);
    }
    saved_.clear();
    for (const auto& [k, v] : root.object)
        if (k.empty() || k.front() != L'@') saved_[k] = v;
    return *customFilePath;
}

// ------------------------------------------------------------
// コマンド登録
// ------------------------------------------------------------
void OptionRegistry::registerCommands(CommandRegistry& reg, std::function<BufferId()> currentBuffer) {
    auto cur = [currentBuffer]() -> BufferId { return currentBuffer ? currentBuffer() : BufferId{}; };

    reg.define(L"set-option", L"設定項目に値を入れる（local: t でいまのバッファだけ）",
               {Param::requiredString(L"name", L"設定項目の名前"),
                Param{L"value", L"any", L"値（項目の型に合うもの）", std::nullopt},
                Param::optional(L"local", L"boolean", L"いまのバッファだけに設定する（scope: buffer の項目だけ）", Value::boolean(false))},
               L"null", true,
               [this, cur](const CallContext& c) -> Value {
                   const Value* v = c.arg(L"value");
                   setOption(c.string(L"name"), v ? *v : Value::null(), c.boolean(L"local"), cur());
                   return Value::null();
               });
    reg.define(L"get-option", L"設定項目の値を返す（いまのバッファでの値）",
               {Param::requiredString(L"name", L"設定項目の名前")}, L"any", false,
               [this, cur](const CallContext& c) -> Value { return getOption(c.string(L"name"), cur()); });
    reg.setRemote(L"get-option", L"read");
    reg.define(L"list-options", L"設定項目の一覧を返す", {}, L"array", false,
               [this, cur](const CallContext&) -> Value { return listOptions(cur()); });
    reg.setRemote(L"list-options", L"read");
    // describe-option の登録は FeatureCommands.cpp（本文はこの describeOption。*Help* に出して null を返す）。
    reg.define(L"save-options", L"既定値と違う設定と顔を custom.json に書く", {}, L"string", false,
               [this](const CallContext&) -> Value { return Value::string(saveOptions()); });
}

// ------------------------------------------------------------
// 宣言の一覧（registry.json の options）
// ------------------------------------------------------------
void registerCoreOptions(OptionRegistry& o) {
    using S = OptionScope;
    o.define({L"ai-max-steps", L"integer", Value::integer(40), L"M-x ai が LLM と往復する回数の上限", S::Global, L"ai"});
    o.define({L"js-generate", L"boolean", Value::boolean(true),
              L"JS の nem.generate（LLM を 1 回呼ぶ）を許す。nil なら棄却する。送るたびにエコーと *Generate* に出る", S::Global, L"ai"});
    o.define({L"ai-preset", L"string", Value::string(L"default"),
              L"M-x ai の組（指示とツール。nem.defineAIPreset で定義。built-in は ai-presets.js）", S::Global, L"ai"});
    o.define({L"delete-by-moving-to-trash", L"boolean", Value::boolean(true),
              L"Dired の x で消すとき、ゴミ箱へ移す（nil ならすぐ消す）", S::Global, L"dired"});
    o.define({L"fill-column", L"integer", Value::integer(70), L"M-q で詰め直す幅（桁数）", S::Buffer, L"editing"});
    o.define({L"font-family", L"string", Value::string(L""),
              L"フォントの名前（空ならシステムの等幅フォント。例: Menlo、Osaka-Mono）", S::Global, L"display"});
    o.define({L"font-size", L"integer", Value::integer(13), L"文字の大きさ（ポイント）", S::Global, L"display"});
    // 既定は仕様の既定（features.md §3。nem.mac と同じ）。Windows に標準の grep は無いので、PATH に grep が無ければ nem 自身の grep が走らせる（compile/NativeGrep.h）
    o.define({L"grep-command", L"string", Value::string(L"grep -rnHI --exclude-dir=.git -e"),
              L"M-x grep が走らせるコマンド（後ろに探す語と場所が付く。ripgrep なら rg -n --no-heading --color=never -e）", S::Global, L"grep"});
    o.define({L"indent-tabs-mode", L"boolean", Value::boolean(false), L"字下げにタブ文字を使う（nil なら空白だけ）", S::Buffer, L"editing"});
    // packages §2.4・§5.3（nem.mac には無い追加。群 package）。user package・init.js より前に要るので、効くのは custom.json の値だけ
    o.define({L"user-scripts-directory", L"string", Value::string(L"~/.nem/scripts"),
              L"利用者の JS（user package）を置く場所。直下の *.js を名前順に起動時に読む（変えたら nem を起動し直す。custom.json の値だけが効く）", S::Global, L"package"});
    o.define({L"package-load-list", L"array", Value::array({Value::string(L"all")}),
              L"読む user package。\"all\"（全部）・\"名前\"（その名前を読む）・\"!名前\"（読まない）の文字列の配列（変えたら nem を起動し直す。built-in package には効かない）", S::Global, L"package"});
    o.define({L"remote-allow-write", L"boolean", Value::boolean(false),
              L"外（nem-mcp・Claude Code など）から、バッファを書き換えるコマンドも呼べるようにする（nil なら読むだけ）", S::Global, L"remote"});
    o.define({L"remote-enabled", L"boolean", Value::boolean(true),
              L"起動時に ~/.nem/nem.sock を開いて外からのコマンドを受ける（変えたら nem を起動し直す）", S::Global, L"remote"});
    o.define({L"savehist-mode", L"boolean", Value::boolean(true),
              L"ミニバッファの履歴（M-x・ファイル名・grep・AI の依頼など）を ~/.nem/history.json に残し、次に起動したときも M-p で使えるようにする", S::Global, L"editing"});
    o.define({L"shell-command-timeout", L"integer", Value::integer(30), L"M-! と M-| がコマンドの終わりを待つ秒数（過ぎたら止める）", S::Global, L"shell"});
    o.define({L"tab-width", L"integer", Value::integer(8), L"タブ文字の幅（桁数）", S::Buffer, L"editing"});
    // Windows 固有のテーマ追従設定（docs/osdepend/options-modes.md）。OS の設定選択肢（system / light / dark）に合わせる
    o.define({L"window-theme", L"string", Value::string(L"system"),
              L"画面の明暗テーマ（\"system\"=OS に追従、\"light\"=ライト固定、\"dark\"=ダーク固定。Windows 固有）", S::Global, L"display"});
}

void registerBundledModeOptions(OptionRegistry& o) {
    o.define({L"c-basic-offset", L"integer", Value::integer(4), L"C 系のモードの字下げの幅（桁数）", OptionScope::Buffer, L"c"});
}

} // namespace nem::core
