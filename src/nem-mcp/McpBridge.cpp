// nem-mcp: JSON-RPC（MCP の stdio）1 メッセージを nem の口へ取り次ぐ実装（remote-mcp.md §3）。
// 状態は持たない（ツール名の対応表を除く）。ソケットへは要求ごとに新しくつなぎ、1 件送って 1 件受けて閉じる。
#include "McpBridge.h"

#include "../features/remote/RemoteServer.h"
#include "nem/Base.h"
#include "nem_version.h"

#include <map>
#include <string>

namespace nem_mcp {

namespace {

// §3.2 の英文。nem.win では on macOS を on Windows に変える（固有）。
const wchar_t* kInstructions =
    L"These tools are the commands of \"nem\", an Emacs-like editor the user has open on Windows. "
    L"They act on the user's live editor state (buffers, windows). Read large buffers partially with "
    L"buffer-lines {start, count, buffer} and search-lines {regexp, buffer}; buffer-list shows open buffers. "
    L"Write commands appear only when the user allowed them (M-x set-option remote-allow-write t in nem).";

// MCP での名前 → nem のコマンド名（tools/list のたびに作り直す。ぶつかれば後から来た方が上書き）
std::map<std::wstring, std::wstring> g_toolNames;

nem::Value rpcBase(const nem::Value& id) {
    nem::Value o = nem::Value::obj();
    o.set(L"jsonrpc", nem::Value::string(L"2.0"));
    o.set(L"id", id);
    return o;
}

nem::Value rpcError(const nem::Value& id, long long code, const std::wstring& message) {
    nem::Value o = rpcBase(id);
    nem::Value e = nem::Value::obj();
    e.set(L"code", nem::Value::integer(code));
    e.set(L"message", nem::Value::string(message));
    o.set(L"error", e);
    return o;
}

// tools/call の結果。誤りも JSON-RPC の error ではなく isError: true の結果で返す（LLM に見せるため）。
nem::Value toolResult(const nem::Value& id, const std::wstring& text, bool isError) {
    nem::Value o = rpcBase(id);
    nem::Value c = nem::Value::obj();
    c.set(L"type", nem::Value::string(L"text"));
    c.set(L"text", nem::Value::string(text));
    nem::Value r = nem::Value::obj();
    r.set(L"content", nem::Value::array({c}));
    r.set(L"isError", nem::Value::boolean(isError));
    o.set(L"result", r);
    return o;
}

std::string out(const nem::Value& o) {
    const nem::Value* id = o.get(L"id");
    return nem::wideToUtf8(id ? nem::RemoteServer::restoreId(o.jsonString(), *id) : o.jsonString());
}

} // namespace

void resetToolNames() { g_toolNames.clear(); }

std::string handleMessage(const std::wstring& socketPath, const std::string& lineUtf8) {
    nem::Value msg;
    try {
        // 整数でない数を含む行も読む（捨てると相手が答えを待ち続ける）。拒むのは口の側（args が読めません）
        msg = nem::Value::parseJson(nem::RemoteServer::neutralizeNonIntegerNumbers(nem::utf8ToWide(lineUtf8)));
    } catch (const nem::NemError&) {
        return ""; // JSON として読めない行は飛ばす
    }
    if (!msg.isObject()) return "";
    const nem::Value* idp = msg.get(L"id");
    if (!idp) return ""; // 通知（notifications/initialized など）には答えない
    const nem::Value id = *idp;
    std::wstring method;
    if (const nem::Value* m = msg.get(L"method")) if (m->isString()) method = m->s;
    nem::Value params = nem::Value::obj();
    if (const nem::Value* p = msg.get(L"params")) if (p->isObject()) params = *p;

    // §3.2 initialize: protocolVersion はそのまま返す（版の交渉はしない）
    if (method == L"initialize") {
        std::wstring ver = L"2025-06-18";
        if (const nem::Value* v = params.get(L"protocolVersion")) if (v->isString()) ver = v->s;
        nem::Value o = rpcBase(id);
        nem::Value r = nem::Value::obj();
        r.set(L"protocolVersion", nem::Value::string(ver));
        nem::Value tools = nem::Value::obj();
        tools.set(L"listChanged", nem::Value::boolean(false));
        nem::Value caps = nem::Value::obj();
        caps.set(L"tools", tools);
        r.set(L"capabilities", caps);
        nem::Value info = nem::Value::obj();
        info.set(L"name", nem::Value::string(L"nem"));
        info.set(L"version", nem::Value::string(L"" NEM_VERSION "+spec." NEM_SPEC_VERSION));
        r.set(L"serverInfo", info);
        r.set(L"instructions", nem::Value::string(kInstructions));
        o.set(L"result", r);
        return out(o);
    }
    if (method == L"ping") {
        nem::Value o = rpcBase(id);
        o.set(L"result", nem::Value::obj());
        return out(o);
    }
    // §3.3 tools/list: ソケットに {"id":1,"method":"tools"} を送り、宣言を MCP のツールに写す
    if (method == L"tools/list") {
        nem::Value req = nem::Value::obj();
        req.set(L"id", nem::Value::integer(1));
        req.set(L"method", nem::Value::string(L"tools"));
        try {
            nem::Value r = nem::remote_client::ask(socketPath, req);
            g_toolNames.clear();
            nem::Value tools = nem::Value::array();
            if (const nem::Value* list = r.get(L"result")) {
                if (list->isList()) {
                    for (const auto& t : list->list) {
                        std::wstring n;
                        if (const nem::Value* nv = t.get(L"name")) if (nv->isString()) n = nv->s;
                        std::wstring m = nem::mcpToolName(n);
                        g_toolNames[m] = n;
                        nem::Value tool = nem::Value::obj();
                        tool.set(L"name", nem::Value::string(m));
                        const nem::Value* d = t.get(L"description");
                        tool.set(L"description", d ? *d : nem::Value::string(L""));
                        if (const nem::Value* s = t.get(L"input_schema")) {
                            tool.set(L"inputSchema", *s);
                        } else {
                            nem::Value so = nem::Value::obj();
                            so.set(L"type", nem::Value::string(L"object"));
                            tool.set(L"inputSchema", so);
                        }
                        tools.list.push_back(tool);
                    }
                }
            }
            nem::Value o = rpcBase(id);
            nem::Value res = nem::Value::obj();
            res.set(L"tools", tools);
            o.set(L"result", res);
            return out(o);
        } catch (const nem::NemError& e) {
            return out(rpcError(id, -32000, e.message));
        }
    }
    // §3.5 tools/call: 名前を逆変換してソケットへ送り、応答を結果の文字列に写す
    if (method == L"tools/call") {
        std::wstring mcpName;
        if (const nem::Value* n = params.get(L"name")) if (n->isString()) mcpName = n->s;
        auto it = g_toolNames.find(mcpName);
        const std::wstring name = it != g_toolNames.end() ? it->second : mcpName;
        nem::Value args = nem::Value::obj();
        if (const nem::Value* a = params.get(L"arguments")) if (a->isObject()) args = *a;
        nem::Value req = nem::Value::obj();
        req.set(L"id", nem::Value::integer(1));
        req.set(L"command", nem::Value::string(name));
        req.set(L"args", args);
        try {
            nem::Value r = nem::remote_client::ask(socketPath, req);
            bool ok = false;
            if (const nem::Value* okv = r.get(L"ok")) ok = okv->isBool() && okv->b;
            if (ok) {
                const nem::Value* res = r.get(L"result");
                return out(toolResult(id, nem::remoteResultText(res ? *res : nem::Value::null()), false));
            }
            std::wstring err = L"失敗しました";
            if (const nem::Value* e = r.get(L"error")) if (e->isString()) err = e->s;
            return out(toolResult(id, err, true));
        } catch (const nem::NemError& e) {
            return out(toolResult(id, e.message, true));
        }
    }
    return out(rpcError(id, -32601, L"Method not found: " + method));
}

} // namespace nem_mcp
