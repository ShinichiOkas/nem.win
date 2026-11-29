// nem-spec: コンソール exe。registry.json（nem-registry/1）の出力と、共通仕様の台本（conformance）の実行器。
//   --registry                 正規形の JSON を標準出力へ（external/nem.mac/scripts/spec-diff.py で nem.mac と比べる）
//   --conformance <台本.json…>  台本を順に流し、落ちた段を `FAIL <台本> #<段> : …` で出す。1 本でも落ちれば終了コード 1
// NemCore だけに依存する（Win32 の窓・描画・WebView2 は使わない）。
#include "NemCore/Editor.h"

#include <fcntl.h>
#include <io.h>
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace nem;
namespace fs = std::filesystem;

namespace {

void out(const std::wstring& s) {
    std::string u = wideToUtf8(s);
    fwrite(u.data(), 1, u.size(), stdout);
}
void outln(const std::wstring& s) { out(s); out(L"\n"); }

std::optional<std::wstring> readUtf8File(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string bytes = ss.str();
    if (bytes.size() >= 3 && (unsigned char)bytes[0] == 0xEF && (unsigned char)bytes[1] == 0xBB && (unsigned char)bytes[2] == 0xBF) bytes.erase(0, 3);
    return utf8ToWide(bytes);
}

std::wstring base64(const std::string& bytes) {
    static const wchar_t* tbl = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::wstring r;
    size_t i = 0;
    while (i + 2 < bytes.size()) {
        unsigned v = ((unsigned char)bytes[i] << 16) | ((unsigned char)bytes[i + 1] << 8) | (unsigned char)bytes[i + 2];
        r += tbl[(v >> 18) & 63]; r += tbl[(v >> 12) & 63]; r += tbl[(v >> 6) & 63]; r += tbl[v & 63];
        i += 3;
    }
    if (i + 1 == bytes.size()) {
        unsigned v = (unsigned char)bytes[i] << 16;
        r += tbl[(v >> 18) & 63]; r += tbl[(v >> 12) & 63]; r += L"==";
    } else if (i + 2 == bytes.size()) {
        unsigned v = ((unsigned char)bytes[i] << 16) | ((unsigned char)bytes[i + 1] << 8);
        r += tbl[(v >> 18) & 63]; r += tbl[(v >> 12) & 63]; r += tbl[(v >> 6) & 63]; r += L"=";
    }
    return r;
}

std::wstring replaceAll(std::wstring s, const std::wstring& from, const std::wstring& to) {
    if (from.empty()) return s;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::wstring::npos) { s.replace(pos, from.size(), to); pos += to.size(); }
    return s;
}

// 値の中の文字列に置き換えを施す（{tmp} ⇄ 一時ディレクトリ）。
Value mapStrings(const Value& v, const std::function<std::wstring(const std::wstring&)>& f) {
    if (v.isString()) return Value::string(f(v.s));
    if (v.isList()) { Value r = Value::array(); for (const auto& e : v.list) r.list.push_back(mapStrings(e, f)); return r; }
    if (v.isObject()) { Value r = Value::obj(); for (const auto& kv : v.object) r.set(kv.first, mapStrings(kv.second, f)); return r; }
    return v;
}

// ---- --registry ----

Value keymapEntries(const Keymap& k) {
    Value arr = Value::array();
    for (const auto& b : k.bindings()) {
        Value e = Value::obj();
        e.set(L"key", Value::string(b.first));
        e.set(L"command", Value::string(b.second));
        arr.list.push_back(e);
    }
    return arr;
}

Value buildRegistry(Editor& ed) {
    Value root = Value::obj();
    root.set(L"format", Value::string(L"nem-registry/1"));
    root.set(L"implementation", Value::string(L"nem.win"));
    root.set(L"commands", ed.registry.registryCommands());
    Value km = Value::obj();
    km.set(L"global", keymapEntries(ed.keymaps.global));
    km.set(L"minibuffer", keymapEntries(ed.keymaps.minibuffer));
    km.set(L"terminal", keymapEntries(ed.keymaps.terminal));
    root.set(L"keymaps", km);
    Value read = Value::array(), never = Value::array();
    for (const auto& n : ed.registry.names()) {
        const Command* c = ed.registry.find(n);
        if (!c) continue;
        if (c->remote == L"read") read.list.push_back(Value::string(n));
        else if (c->remote == L"never") never.list.push_back(Value::string(n));
    }
    Value remote = Value::obj();
    remote.set(L"read", read);
    remote.set(L"never", never);
    root.set(L"remote", remote);
    // 設定項目（options-modes.md §1）
    Value options = Value::array();
    for (const auto& n : ed.options.names()) {
        const OptionDecl* d = ed.options.find(n);
        if (!d) continue;
        Value o = Value::obj();
        o.set(L"name", Value::string(d->name));
        o.set(L"type", Value::string(d->type));
        o.set(L"default", d->def);
        o.set(L"doc", Value::string(d->doc));
        o.set(L"scope", Value::string(OptionDecl::scopeName(d->scope)));
        o.set(L"group", Value::string(d->group));
        options.list.push_back(o);
    }
    root.set(L"options", options);
    // メジャーモード（§2.1）。electricChars・indent・preview・syntax は JS の宣言の項（コアの表には無い）: 空・false で出す。
    auto keymapOf = [](const std::vector<std::pair<std::wstring, std::wstring>>& keys) {
        Value arr = Value::array();
        for (const auto& kv : keys) {
            Value e = Value::obj();
            e.set(L"key", Value::string(kv.first));
            e.set(L"command", Value::string(kv.second));
            arr.list.push_back(e);
        }
        return arr;
    };
    Value majors = Value::array();
    for (const auto& n : ed.modes.majorNames()) {
        const MajorModeDecl* d = ed.modes.findMajor(n);
        if (!d) continue;
        Value m = Value::obj();
        m.set(L"name", Value::string(d->name));
        m.set(L"parent", Value::string(d->parent));
        m.set(L"lighter", Value::string(d->lighter));
        m.set(L"doc", Value::string(d->doc));
        m.set(L"readOnly", Value::boolean(d->readOnly));
        Value pats = Value::array();
        for (const auto& p : d->filePatterns) pats.list.push_back(Value::string(p));
        m.set(L"filePatterns", pats);
        m.set(L"optionDefaults", Value::obj(d->optionDefaults));
        m.set(L"keymap", keymapOf(d->keys));
        m.set(L"electricChars", Value::array());
        m.set(L"indent", Value::boolean(false));
        m.set(L"preview", Value::boolean(false));
        m.set(L"syntax", Value::boolean(false));
        majors.list.push_back(m);
    }
    root.set(L"majorModes", majors);
    // マイナーモード（§2.7）
    Value minors = Value::array();
    for (const auto& n : ed.modes.minorNames()) {
        const MinorModeDecl* d = ed.modes.findMinor(n);
        if (!d) continue;
        Value m = Value::obj();
        m.set(L"name", Value::string(d->name));
        m.set(L"lighter", Value::string(d->lighter));
        m.set(L"doc", Value::string(d->doc));
        m.set(L"global", Value::boolean(d->global));
        m.set(L"derived", Value::boolean(static_cast<bool>(d->isEnabled)));
        m.set(L"keymap", keymapOf(d->keys));
        minors.list.push_back(m);
    }
    root.set(L"minorModes", minors);
    // 顔（§3.6）
    Value faces = Value::array();
    for (const auto& n : ed.faces.names()) {
        Value f = Value::obj();
        f.set(L"name", Value::string(n));
        f.set(L"style", faceToValue(ed.faces.style(n)));
        faces.list.push_back(f);
    }
    root.set(L"faces", faces);
    // フック（§2.5）: 名前の配列
    Value hooks = Value::array();
    for (const auto& n : ed.hooks.declaredNames()) hooks.list.push_back(Value::string(n));
    root.set(L"hooks", hooks);
    return root;
}

// ---- --conformance ----

struct Isolation {
    fs::path tmp;
    std::wstring tmpStr; // `/` 区切り
};

Isolation makeIsolation(const std::wstring& scriptName) {
    wchar_t buf[MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, buf);
    fs::path base = (n > 0) ? fs::path(std::wstring(buf, n)) : fs::temp_directory_path();
    fs::path tmp = base / L"nem-spec" / scriptName; // 最後の名前は台本の名前（conformance.md の 3）
    std::error_code ec;
    fs::remove_all(tmp, ec);
    fs::create_directories(tmp, ec);
    Isolation iso;
    iso.tmp = tmp;
    iso.tmpStr = replaceAll(tmp.wstring(), L"\\", L"/");
    return iso;
}

void clearAiEnvironment() {
    for (const wchar_t* v : {L"ANTHROPIC_API_KEY", L"OPENAI_API_KEY", L"GEMINI_API_KEY", L"GOOGLE_API_KEY", L"XAI_API_KEY",
                             L"GROK_API_KEY", L"OLLAMA_HOST", L"NEM_SOCKET"}) {
        SetEnvironmentVariableW(v, nullptr);
    }
}

std::wstring normalizeSlashes(const std::wstring& s) { return replaceAll(s, L"\\", L"/"); }

int runScript(const fs::path& scriptPath, int& failures) {
    auto text = readUtf8File(scriptPath);
    if (!text) { outln(L"FAIL " + scriptPath.wstring() + L" : 読めません"); ++failures; return 1; }
    Value script;
    try { script = Value::parseJson(*text); } catch (const NemError& e) {
        outln(L"FAIL " + scriptPath.wstring() + L" : JSON が読めません: " + e.message); ++failures; return 1;
    }
    std::wstring name = scriptPath.stem().wstring();
    if (const Value* n = script.get(L"name")) if (n->isString()) name = n->s;

    // 1. 隔離: 新しい Editor（*scratch* 空・ポイント 0）、状態ディレクトリ無し、クリップボードは kill ring だけ、AI の鍵の環境変数を消す。
    clearAiEnvironment();
    Editor ed;
    Isolation iso = makeIsolation(name);
    if (const Value* setup = script.get(L"setup")) {
        if (const Value* files = setup->get(L"files")) if (files->isObject()) {
            for (const auto& kv : files->object) {
                fs::path p = iso.tmp / kv.first;
                std::error_code ec;
                fs::create_directories(p.parent_path(), ec);
                std::ofstream o(p, std::ios::binary);
                std::string bytes = wideToUtf8(kv.second.isString() ? kv.second.s : kv.second.jsonString());
                o.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
            }
        }
    }
    SetCurrentDirectoryW(iso.tmp.c_str());
    ed.currentBuffer().setDefaultDirectory(iso.tmpStr + L"/");

    auto toTmp = [&](const std::wstring& s) { return replaceAll(s, L"{tmp}", iso.tmpStr); };
    auto fromTmp = [&](const std::wstring& s) {
        std::wstring r = replaceAll(s, iso.tmpStr, L"{tmp}");
        r = replaceAll(r, iso.tmp.wstring(), L"{tmp}"); // `\` 区切りで返ったパスも
        return r;
    };

    int before = failures;
    const Value* steps = script.get(L"steps");
    if (!steps || !steps->isList()) { outln(L"FAIL " + name + L" : steps がありません"); ++failures; return 1; }

    for (size_t i = 0; i < steps->list.size(); ++i) {
        const Value& step = steps->list[i];
        const std::wstring tag = L"FAIL " + name + L" #" + std::to_wstring(i + 1) + L": ";
        auto fail = [&](const std::wstring& why) { outln(tag + why); ++failures; };
        const bool expectError = step.get(L"error") && step.get(L"error")->isBool() && step.get(L"error")->b;
        const Value* expect = step.get(L"expect");

        if (const Value* t = step.get(L"type")) {
            ed.insertText(t->isString() ? t->s : t->description());
            continue;
        }
        if (const Value* k = step.get(L"keys")) {
            ed.feedKeys(k->isString() ? k->s : L"");
            continue;
        }
        if (const Value* rf = step.get(L"readFile")) {
            fs::path p = iso.tmp / (rf->isString() ? rf->s : L"");
            std::ifstream in(p, std::ios::binary);
            if (!in) { fail(L"readFile: 読めません " + p.wstring()); continue; }
            std::ostringstream ss; ss << in.rdbuf();
            Value got = Value::string(base64(ss.str()));
            if (expect && *expect != got) fail(L"readFile: 期待 " + expect->jsonString() + L" / 実際 " + got.jsonString());
            continue;
        }
        if (const Value* rq = step.get(L"remote")) {
            // 外部操作の口の 1 行を、ソケットを通さず口の処理（RemoteServer::handle）へ直接渡す（conformance.md の 4）。開かない。
            RemoteServer server(ed.remoteHost(), L"");
            std::string replyUtf8 = server.handle(wideToUtf8(rq->jsonString()));
            Value got;
            try { got = Value::parseJson(utf8ToWide(replyUtf8)); } catch (const NemError& e) {
                fail(L"remote: 応答が JSON でない: " + e.message); continue;
            }
            got = mapStrings(got, [&](const std::wstring& s) { return fromTmp(normalizeSlashes(s)); });
            if (expect && *expect != got) fail(L"remote: 期待 " + expect->jsonString() + L" / 実際 " + got.jsonString());
            continue;
        }
        const Value* call = step.get(L"call");
        if (!call || !call->isString()) { fail(L"段の種類が分かりません: " + step.jsonString()); continue; }
        const std::wstring cmd = call->s;
        Value args = Value::obj();
        if (const Value* a = step.get(L"args")) if (a->isObject()) args = mapStrings(*a, toTmp);

        Value result;
        bool errored = false;
        std::wstring errMessage;
        try {
            result = ed.registry.call(cmd, args);
        } catch (const NemError& e) {
            errored = true;
            errMessage = e.message;
        }
        if (expectError) {
            if (!errored) fail(cmd + L": 誤りになるはずが、戻り値 " + result.jsonString());
            continue;
        }
        if (errored) { fail(cmd + L": " + errMessage); continue; }

        // 戻り値の型（registry の returnType）に合わなければ FAIL（expect の有無によらない）
        if (const Command* c = ed.registry.find(cmd)) {
            if (!result.matchesType(c->returnType)) {
                fail(cmd + L": 戻り値 " + result.jsonString() + L" が returnType " + c->returnType + L" に合わない");
                continue;
            }
        }
        if (expect) {
            Value got = mapStrings(result, [&](const std::wstring& s) { return fromTmp(normalizeSlashes(s)); });
            if (*expect != got) fail(cmd + L": 期待 " + expect->jsonString() + L" / 実際 " + got.jsonString());
        }
    }
    return failures == before ? 0 : 1;
}

int usage() {
    outln(L"usage: nem-spec --registry | --conformance <台本.json> ...");
    return 2;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    _setmode(_fileno(stdout), _O_BINARY); // UTF-8 のバイト列をそのまま（CRLF 変換なし）
    if (argc < 2) return usage();
    std::wstring mode = argv[1];
    if (mode == L"--registry") {
        Editor ed;
        outln(buildRegistry(ed).jsonString());
        return 0;
    }
    if (mode == L"--conformance") {
        if (argc < 3) return usage();
        int failures = 0;
        int passed = 0, total = 0;
        fs::path startDir = fs::current_path();
        for (int i = 2; i < argc; ++i) {
            fs::path p = fs::absolute(startDir / argv[i]);
            ++total;
            if (runScript(p, failures) == 0) { ++passed; outln(L"PASS " + p.stem().wstring()); }
            SetCurrentDirectoryW(startDir.c_str());
        }
        outln(std::to_wstring(passed) + L"/" + std::to_wstring(total) + L" 台本が通った。落ちた段 " + std::to_wstring(failures));
        return failures == 0 ? 0 : 1;
    }
    return usage();
}
