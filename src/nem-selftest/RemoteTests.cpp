// nem-selftest: 外部操作の口（RemoteServer）と nem-mcp の取り次ぎの検査（remote-mcp.md・台本 14・17 の面）。
// 口を一時パスで実際に開き、クライアントから 1 行 1 JSON を送って応答を比べる。nem-mcp は取り次ぎの関数を直接呼ぶ。
#include "NemCore/Command.h"
#include "NemCore/RemoteServer.h"
#include "NemCore/Value.h"
#include "nem-mcp/McpBridge.h"

#include <windows.h>

#include <algorithm>
#include <string>

namespace nemtest {

namespace {

using nem::Value;
using CheckFn = void (*)(bool, const wchar_t*);

Value J(const std::wstring& json) { return Value::parseJson(json); }

// 口へ 1 件送る（生の 1 行）。読めなければ null。
Value askRaw(const std::wstring& path, const std::string& line) {
    try {
        return Value::parseJson(nem::utf8ToWide(nem::remote_client::ask(path, line, 10)));
    } catch (const nem::NemError&) {
        return Value::null();
    }
}

Value askJson(const std::wstring& path, const std::wstring& json) {
    return askRaw(path, nem::wideToUtf8(json));
}

// MCP の 1 メッセージを取り次ぎへ渡して応答を Value で受ける。
Value mcp(const std::wstring& path, const std::wstring& json) {
    std::string out = nem_mcp::handleMessage(path, nem::wideToUtf8(json));
    if (out.empty()) return Value::null();
    return Value::parseJson(nem::utf8ToWide(out));
}

std::wstring tempSocketPath() {
    wchar_t tmp[MAX_PATH];
    DWORD n = GetTempPathW(MAX_PATH, tmp);
    return std::wstring(tmp, n) + L"nem-rt-" + std::to_wstring(GetCurrentProcessId()) + L".sock";
}

} // namespace

void runRemoteTests(CheckFn check) {
    using namespace nem;

    // ---- 台本 17 に近い登録簿（読む・書く・never・call-command） ----
    CommandRegistry reg;
    long long pos = 11;
    reg.define(L"point", L"いまの位置", {}, L"integer", false, [&](const CallContext&) { return Value::integer(pos); });
    reg.define(L"buffer-name", L"バッファ名", {}, L"string", false, [](const CallContext&) { return Value::string(L"*scratch*"); });
    reg.define(L"insert", L"文字を挿入する", {Param::requiredString(L"text", L"挿入する文字列")}, L"integer", true,
               [&](const CallContext& c) { pos += static_cast<long long>(c.string(L"text").size()); return Value::integer(pos); });
    reg.define(L"goto-char", L"位置へ移る", {Param::requiredInt(L"position", L"位置")}, L"integer", true,
               [&](const CallContext& c) { pos = c.integer(L"position"); return Value::integer(pos); });
    reg.define(L"save-buffers-kill-terminal", L"終了", {}, L"null", false, [](const CallContext&) { return Value::null(); });
    reg.define(L"c++-mode", L"名前の変換の例", {}, L"null", false, [](const CallContext&) { return Value::null(); });
    reg.define(L"call-command", L"名前でコマンドを呼ぶ", {Param::requiredString(L"name", L"コマンド名")}, L"any", false,
               [&](const CallContext& c) { return reg.call(c.string(L"name"), Value::obj()); });
    reg.define(L"sleep-for", L"待つ", {Param::optional(L"seconds", L"integer", L"秒", Value::integer(1))}, L"null", false,
               [](const CallContext&) { return Value::null(); });
    reg.defineUnimplemented(L"buffer-list", L"未実装の読むコマンド");

    bool write = false;
    RemoteHost host;
    host.exists = [&](const std::wstring& n) { return reg.find(n) != nullptr; };
    host.implemented = [&](const std::wstring& n) { const Command* c = reg.find(n); return c && c->implemented; };
    host.names = [&] { return reg.names(); };
    host.schema = [&](const std::wstring& n) { return reg.commandSchema(*reg.find(n)); };
    host.call = [&](const std::wstring& n, const Value& a) { return reg.call(n, a); };
    host.allowWrite = [&] { return write; };

    const std::wstring path = tempSocketPath();
    RemoteServer server(host, path);

    // ---- 開く ----
    bool started = true;
    std::wstring startError;
    try { server.start(); } catch (const NemError& e) { started = false; startError = e.message; }
    check(started, L"remote: server starts on a temp AF_UNIX path");
    if (!started) {
        std::wprintf(L"     start error: %ls\n", startError.c_str());
        return;
    }
    check(GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES, L"remote: socket file exists while open");
    check(RemoteServer::isListening(path), L"remote: isListening is true for the live socket");

    // 生きている口は奪わない（§2.1 の 2）
    {
        RemoteServer second(host, path);
        std::wstring msg;
        try { second.start(); } catch (const NemError& e) { msg = e.message; }
        check(msg == L"ほかの nem が " + path + L" で受けています", L"remote: second server does not steal a live socket");
    }
    check(RemoteServer::isListening(path), L"remote: live socket still answers after the refused second start");

    // ---- tools（既定は読むだけ。名前の昇順・実装済みだけ） ----
    Value tools = askJson(path, L"{\"id\":2,\"method\":\"tools\"}");
    check(tools.isObject() && tools.get(L"ok") && tools.get(L"ok")->b && tools.get(L"write") && !tools.get(L"write")->b,
          L"remote: method tools -> ok, write=false");
    std::vector<std::wstring> toolNames;
    if (const Value* r = tools.get(L"result")) if (r->isList()) for (const auto& t : r->list) if (const Value* n = t.get(L"name")) toolNames.push_back(n->s);
    auto has = [&](const wchar_t* n) { return std::find(toolNames.begin(), toolNames.end(), n) != toolNames.end(); };
    check(has(L"point") && has(L"buffer-name") && has(L"sleep-for"), L"remote: tools lists the read commands");
    check(!has(L"insert") && !has(L"save-buffers-kill-terminal") && !has(L"buffer-list"),
          L"remote: tools omits write / never / unimplemented commands");
    check(std::is_sorted(toolNames.begin(), toolNames.end()), L"remote: tools are in ascending name order");
    {
        const Value* r = tools.get(L"result");
        const Value* first = r && r->isList() && !r->list.empty() ? &r->list[0] : nullptr;
        check(first && first->get(L"name") && first->get(L"description") && first->get(L"input_schema"),
              L"remote: a tool declaration has name / description / input_schema");
    }

    // ---- 台本 17 の応答 ----
    check(askJson(path, L"{\"id\":\"s\",\"command\":\"point\"}") == J(L"{\"id\":\"s\",\"ok\":true,\"result\":11}"),
          L"remote(17): point -> {id:s, ok, result:11}");
    check(askJson(path, L"{\"id\":2,\"command\":\"insert\",\"args\":{\"text\":\"x\"}}") ==
              J(L"{\"error\":\"insert は外からは呼べません（読むだけのコマンドに限っています。書き換えを許すなら nem で M-x set-option remote-allow-write t）\",\"id\":2,\"ok\":false}"),
          L"remote(17): write command is refused by default (exact message)");
    check(askJson(path, L"{\"id\":3,\"command\":\"no-such\"}") ==
              J(L"{\"error\":\"no-such は定義されていません\",\"id\":3,\"ok\":false}"),
          L"remote(17): unknown command");
    check(askJson(path, L"{\"id\":5}") == J(L"{\"error\":\"command が要ります\",\"id\":5,\"ok\":false}"),
          L"remote(17): command is required");
    check(askRaw(path, "this is not json") == J(L"{\"error\":\"JSON が読めません\",\"ok\":false}"),
          L"remote: non-JSON line -> JSON が読めません (no id)");
    check(askRaw(path, "[1,2]") == J(L"{\"error\":\"JSON が読めません\",\"ok\":false}"),
          L"remote: non-object JSON -> JSON が読めません (no id)");
    check(askJson(path, L"{\"id\":8,\"command\":\"save-buffers-kill-terminal\"}") ==
              J(L"{\"error\":\"save-buffers-kill-terminal は外からは呼べません（読むだけのコマンドに限っています。書き換えを許すなら nem で M-x set-option remote-allow-write t）\",\"id\":8,\"ok\":false}"),
          L"remote(17): never command refused while write is off");
    check(askJson(path, L"{\"id\":1,\"command\":\"buffer-list\"}") ==
              J(L"{\"error\":\"buffer-list は外からは呼べません（読むだけのコマンドに限っています。書き換えを許すなら nem で M-x set-option remote-allow-write t）\",\"id\":1,\"ok\":false}"),
          L"remote: unimplemented command is not callable");
    check(askJson(path, L"{\"id\":7,\"command\":\"sleep-for\",\"args\":{\"seconds\":0}}") ==
              J(L"{\"id\":7,\"ok\":true,\"result\":null}"),
          L"remote(2.5): sleep-for answers later with result null");

    // ---- remote-allow-write を t にする（呼ぶたびに判定するのですぐ効く） ----
    write = true;
    check(askJson(path, L"{\"id\":6,\"command\":\"insert\",\"args\":{\"text\":\"x\"}}") ==
              J(L"{\"id\":6,\"ok\":true,\"result\":12}"),
          L"remote(17): insert works once remote-allow-write is t");
    check(askRaw(path, "{\"args\":{\"position\":1.5},\"command\":\"goto-char\",\"id\":10}") ==
              J(L"{\"error\":\"goto-char: args が読めません（オブジェクトで、数は整数だけ）\",\"id\":10,\"ok\":false}"),
          L"remote(17): non-integer number in args is an error (after the permission check)");
    check(askRaw(path, "{\"args\":{\"position\":3.0},\"command\":\"goto-char\",\"id\":11}") ==
              J(L"{\"id\":11,\"ok\":true,\"result\":3}"),
          L"remote: integral 3.0 is accepted as 3");
    check(askJson(path, L"{\"id\":7,\"command\":\"call-command\",\"args\":{\"name\":\"save-buffers-kill-terminal\"}}") ==
              J(L"{\"error\":\"save-buffers-kill-terminal は外からは呼べません\",\"id\":7,\"ok\":false}"),
          L"remote(17): call-command cannot smuggle a never command");
    check(askJson(path, L"{\"id\":8,\"command\":\"save-buffers-kill-terminal\"}") ==
              J(L"{\"error\":\"save-buffers-kill-terminal は外からは呼べません（読むだけのコマンドに限っています。書き換えを許すなら nem で M-x set-option remote-allow-write t）\",\"id\":8,\"ok\":false}"),
          L"remote(17): never command stays closed even with write allowed");
    check(askJson(path, L"{\"id\":9,\"command\":\"call-command\",\"args\":{\"name\":\"buffer-name\"}}") ==
              J(L"{\"id\":9,\"ok\":true,\"result\":\"*scratch*\"}"),
          L"remote(17): call-command of an allowed command works");
    {
        Value t2 = askJson(path, L"{\"id\":2,\"method\":\"tools\"}");
        bool hasInsert = false;
        if (const Value* r = t2.get(L"result")) if (r->isList()) for (const auto& t : r->list) if (const Value* n = t.get(L"name")) if (n->s == L"insert") hasInsert = true;
        check(hasInsert && t2.get(L"write") && t2.get(L"write")->b, L"remote: tools lists insert and write=true after allow-write");
    }

    // ---- 1 つの接続で複数の要求を順に送る ----
    {
        // ask() は要求ごとに接続するので、ここでは別に 2 件を続けて送れることだけ（接続の独立）を見る
        Value a = askJson(path, L"{\"id\":1,\"command\":\"point\"}");
        Value b = askJson(path, L"{\"id\":2,\"command\":\"point\"}");
        check(a.get(L"id") && a.get(L"id")->i == 1 && b.get(L"id") && b.get(L"id")->i == 2, L"remote: independent connections answer independently");
    }

    // ---- nem-mcp の取り次ぎ（§3） ----
    write = false;
    nem_mcp::resetToolNames();
    {
        Value init = mcp(path, L"{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2025-06-18\"}}");
        const Value* res = init.get(L"result");
        const Value* info = res ? res->get(L"serverInfo") : nullptr;
        check(res && res->get(L"protocolVersion") && res->get(L"protocolVersion")->s == L"2025-06-18" &&
                  info && info->get(L"name") && info->get(L"name")->s == L"nem",
              L"mcp: initialize echoes protocolVersion and serverInfo.name=nem");
        const Value* ins = res ? res->get(L"instructions") : nullptr;
        check(ins && ins->s.find(L"open on Windows") != std::wstring::npos, L"mcp: instructions say on Windows");
        const Value* tl = res && res->get(L"capabilities") ? res->get(L"capabilities")->get(L"tools") : nullptr;
        check(tl && tl->get(L"listChanged") && !tl->get(L"listChanged")->b, L"mcp: capabilities.tools.listChanged=false");
        check(mcp(path, L"{\"jsonrpc\":\"2.0\",\"id\":9,\"method\":\"ping\"}") == J(L"{\"id\":9,\"jsonrpc\":\"2.0\",\"result\":{}}"), L"mcp: ping -> {}");
        check(mcp(path, L"{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}").isNull(), L"mcp: notifications get no answer");
        check(nem_mcp::handleMessage(path, "garbage").empty(), L"mcp: unreadable lines are skipped");
        check(mcp(path, L"{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"resources/list\"}") ==
                  J(L"{\"error\":{\"code\":-32601,\"message\":\"Method not found: resources/list\"},\"id\":4,\"jsonrpc\":\"2.0\"}"),
              L"mcp: unknown method -> -32601");
    }
    {
        Value list = mcp(path, L"{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\"}");
        const Value* tools2 = list.get(L"result") ? list.get(L"result")->get(L"tools") : nullptr;
        bool shaped = tools2 && tools2->isList() && !tools2->list.empty();
        if (shaped) for (const auto& t : tools2->list) if (!t.get(L"name") || !t.get(L"description") || !t.get(L"inputSchema")) shaped = false;
        check(shaped, L"mcp: tools/list maps name/description/inputSchema");
        Value call = mcp(path, L"{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"tools/call\",\"params\":{\"name\":\"point\",\"arguments\":{}}}");
        check(call == J(L"{\"id\":5,\"jsonrpc\":\"2.0\",\"result\":{\"content\":[{\"text\":\"3\",\"type\":\"text\"}],\"isError\":false}}"),
              L"mcp: tools/call integer result -> its decimal text");
        Value call2 = mcp(path, L"{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"tools/call\",\"params\":{\"name\":\"buffer-name\"}}");
        check(call2 == J(L"{\"id\":6,\"jsonrpc\":\"2.0\",\"result\":{\"content\":[{\"text\":\"*scratch*\",\"type\":\"text\"}],\"isError\":false}}"),
              L"mcp: tools/call string result -> the string");
        Value call3 = mcp(path, L"{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":\"sleep-for\",\"arguments\":{\"seconds\":0}}}");
        check(call3 == J(L"{\"id\":7,\"jsonrpc\":\"2.0\",\"result\":{\"content\":[{\"text\":\"ok\",\"type\":\"text\"}],\"isError\":false}}"),
              L"mcp: tools/call null result -> ok");
        Value call4 = mcp(path, L"{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"tools/call\",\"params\":{\"name\":\"insert\",\"arguments\":{\"text\":\"y\"}}}");
        check(call4 == J(L"{\"id\":8,\"jsonrpc\":\"2.0\",\"result\":{\"content\":[{\"text\":\"insert は外からは呼べません（読むだけのコマンドに限っています。書き換えを許すなら nem で M-x set-option remote-allow-write t）\",\"type\":\"text\"}],\"isError\":true}}"),
              L"mcp: a refused call is isError:true with the refusal text");
    }

    // ---- 文字列・名前の規則 ----
    check(remoteResultText(Value::null()) == L"ok", L"text: null -> ok");
    check(remoteResultText(Value::string(L"abc")) == L"abc", L"text: string as is");
    check(remoteResultText(Value::boolean(true)) == L"true" && remoteResultText(Value::boolean(false)) == L"false", L"text: booleans -> true/false");
    check(remoteResultText(Value::integer(-5)) == L"-5", L"text: integer -> decimal");
    check(remoteResultText(J(L"{\"b\":1,\"a\":\"/\"}")) == L"{\"a\":\"/\",\"b\":1}", L"text: object -> keys sorted, slash not escaped");
    check(mcpToolName(L"c++-mode") == L"cplusplus-mode" && mcpToolName(L"buffer-lines") == L"buffer-lines", L"name: c++-mode -> cplusplus-mode");
    check(mcpToolName(L"a.b/c d*e") == L"a_b_c_d_e" && mcpToolName(L"日本") == L"__", L"name: other characters -> _");
    check(mcpToolName(std::wstring(100, L'x')).size() == 64, L"name: cut at 64 characters");

    // ---- 閉じる ----
    server.stop();
    check(GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES, L"remote: socket file is removed on stop");
    check(!RemoteServer::isListening(path), L"remote: nothing listens after stop");

    // nem が起動していないとき（§3.7）: initialize・ping には答え、tools/list は -32000、tools/call は isError
    {
        const std::wstring msg = L"nem が起動していないか、外からの口が閉じています（" + path + L"）";
        check(mcp(path, L"{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\"}").get(L"result") != nullptr, L"mcp(not running): initialize still answers");
        Value l = mcp(path, L"{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\"}");
        const Value* e = l.get(L"error");
        check(e && e->get(L"code") && e->get(L"code")->i == -32000 && e->get(L"message") && e->get(L"message")->s == msg,
              L"mcp(not running): tools/list -> -32000 with the not-running text");
        Value c = mcp(path, L"{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"point\"}}");
        // msg には Windows のパス（\）が入る。JSON 文字列として連結するので \ と " をエスケープする
        std::wstring msgJson;
        for (wchar_t ch : msg) {
            if (ch == L'\\' || ch == L'"') msgJson += L'\\';
            msgJson += ch;
        }
        check(c == J(L"{\"id\":3,\"jsonrpc\":\"2.0\",\"result\":{\"content\":[{\"text\":\"" + msgJson + L"\",\"type\":\"text\"}],\"isError\":true}}"),
              L"mcp(not running): tools/call -> isError with the not-running text");
    }
}

} // namespace nemtest
