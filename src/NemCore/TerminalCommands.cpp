// NemCore: 端末コマンド（terminal.md §7〜§9・registry.json）。TerminalHost を登録簿につなぐ。
//   terminal / shell / terminal-char-mode / terminal-copy-mode / terminal-interrupt / terminal-mouse / terminal-paste /
//   terminal-screen / terminal-send-key / terminal-send-string（10 件。名前・引数・既定値・戻り値は registry.json と同じ）。
//   送信系はいま選んでいるバッファに作用し、端末でなければ NemError「端末のバッファではありません: <バッファ名>」。
#include "NemCore/TerminalSession.h"

#include "NemCore/Buffer.h"
#include "NemCore/Editor.h"
#include "NemCore/ProcessRunner.h"

#include <sstream>

namespace nem {

namespace {

// いまのバッファの端末。端末でなければ誤り（§7.1）。
TerminalBuffer& requireTerminal(TerminalHost& host) {
    Buffer& b = host.editor().currentBuffer();
    TerminalBuffer* t = host.find(&b);
    if (!t) throw NemError(L"端末のバッファではありません: " + b.name());
    return *t;
}

// handleKey が渡した引数（takePendingArgs）と、対話で集まった引数を合わせて進める（§6.1 の collect）。
// run は引数を渡せないので、送信系はこの collect を持つ。call（外の口・JS）は collect を通らない。
std::function<void(const std::optional<long long>&, Value, const std::function<void(Value)>&)> pendingCollect(TerminalHost& host) {
    return [&host](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
        Value pending = host.takePendingArgs();
        if (pending.isObject()) {
            for (auto& kv : pending.object) {
                if (!args.get(kv.first)) args.set(kv.first, kv.second);
            }
        }
        proceed(std::move(args));
    };
}

Command base(std::wstring name, std::wstring doc, std::vector<Param> params, std::wstring returnType, bool recordable,
             std::wstring remote, std::function<Value(const CallContext&)> body) {
    Command c;
    c.name = std::move(name);
    c.doc = std::move(doc);
    c.params = std::move(params);
    c.returnType = std::move(returnType);
    c.recordable = recordable;
    c.remote = std::move(remote);
    c.implemented = true;
    c.interactive = false;
    c.modifying = false; // 端末のバッファは読み取り専用だが、送信系は本文を変えないので拒まない
    c.body = std::move(body);
    return c;
}

std::optional<TermMouseEvent::Type> mouseType(const std::wstring& s) {
    if (s == L"press") return TermMouseEvent::Press;
    if (s == L"release") return TermMouseEvent::Release;
    if (s == L"drag") return TermMouseEvent::Drag;
    if (s == L"move") return TermMouseEvent::Move;
    if (s == L"wheel-up") return TermMouseEvent::WheelUp;
    if (s == L"wheel-down") return TermMouseEvent::WheelDown;
    return std::nullopt;
}

} // namespace

void registerTerminalCommands(Editor& ed, TerminalHost& host) {
    CommandRegistry& reg = ed.registry;

    // ---- terminal（§2・§7.2） ----
    {
        Command c = base(L"terminal", L"バッファの中で端末を開く（command を省くとログインシェル）",
                         {Param::optional(L"command", L"string", L"実行するコマンド（例: claude）")}, L"string", true, L"write",
                         [&host](const CallContext& cx) {
                             std::wstring cmd = cx.string(L"command");
                             std::wstring baseName = cmd.empty() ? L"*terminal*" : L"*" + cmd + L"*";
                             return Value::string(host.open(baseName, cmd));
                         });
        c.interactive = true; // registry.json: int 列。対話では command を省いてシェルを開く
        c.returns = L"バッファ名";
        c.collect = [](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) { proceed(std::move(args)); };
        reg.define(std::move(c));
    }

    // ---- shell（行単位の shell-mode は保留。M-x terminal と同じ） ----
    {
        Command c = base(L"shell", L"バッファの中でシェルを開く（M-x terminal と同じ。行単位の shell-mode は保留）", {}, L"string", true, L"write",
                         [&host](const CallContext&) { return Value::string(host.open(L"*shell*", L"")); });
        c.returns = L"バッファ名";
        reg.define(std::move(c));
    }

    // ---- モードの切り替え（§6） ----
    reg.define(base(L"terminal-char-mode", L"キーを端末へ送る状態に戻す", {}, L"null", true, L"write", [&host](const CallContext&) {
        requireTerminal(host).setCharMode(); // 終了後は「プロセスは終了しています」
        return Value::null();
    }));
    reg.define(base(L"terminal-copy-mode", L"エディタ操作の状態にする（読み取り専用で移動・検索・コピー。C-c C-k で戻る）", {}, L"null", true, L"write",
                    [&host](const CallContext&) {
                        requireTerminal(host).setCopyMode();
                        return Value::null();
                    }));

    // ---- 送信系（§7.4。終了後は黙って何もしない） ----
    reg.define(base(L"terminal-interrupt", L"端末へ C-c を送る（C-c C-c）", {}, L"null", true, L"write", [&host](const CallContext&) {
        requireTerminal(host).session().interrupt();
        return Value::null();
    }));

    {
        Command c = base(L"terminal-send-key", L"端末へキーを送る（Emacs の表記: RET、C-c、<up>、M-f など）",
                         {Param::requiredString(L"key", L"キー")}, L"null", true, L"write", [&host](const CallContext& cx) {
                             TerminalBuffer& t = requireTerminal(host);
                             std::wstring k = cx.string(L"key");
                             if (!t.session().sendKey(k)) throw NemError(L"端末へ送れないキー: " + k);
                             return Value::null();
                         });
        c.collect = pendingCollect(host);
        reg.define(std::move(c));
    }

    {
        Command c = base(L"terminal-send-string", L"端末へ文字列をそのまま送る（打鍵と同じ）",
                         {Param::requiredString(L"text", L"送る文字列")}, L"null", true, L"write", [&host](const CallContext& cx) {
                             requireTerminal(host).session().sendString(cx.string(L"text"));
                             return Value::null();
                         });
        c.collect = pendingCollect(host);
        reg.define(std::move(c));
    }

    {
        // §7.5: text を省けば OS のクリップボード → kill ring の最新。どちらも無ければ「貼る文字列がありません」。
        //   CRLF・LF → CR と bracketed paste の囲みは TerminalSession::paste（terminalPasteBytes）が行う。
        Command c = base(L"terminal-paste", L"端末へ貼り付ける（相手が対応していれば bracketed paste で囲む）",
                         {Param::optional(L"text", L"string", L"貼る文字列（省略でクリップボード）")}, L"null", true, L"write",
                         [&host, &ed](const CallContext& cx) {
                             TerminalBuffer& t = requireTerminal(host);
                             std::optional<std::wstring> text;
                             if (cx.has(L"text")) text = cx.string(L"text");
                             if (!text && ed.clipboardRead) text = ed.clipboardRead();
                             if (!text || text->empty()) text = ed.killRingEntry(0);
                             if (!text || text->empty()) throw NemError(L"貼る文字列がありません");
                             t.session().paste(*text);
                             return Value::null();
                         });
        c.collect = pendingCollect(host);
        reg.define(std::move(c));
    }

    // ---- マウス（§8.2） ----
    {
        Command c = base(L"terminal-mouse", L"端末の中のアプリへマウスの事象を送る（アプリがマウスを求めているときだけ。求めていなければ false）",
                         {Param::requiredString(L"event", L"press・release・drag・move・wheel-up・wheel-down"),
                          Param::requiredInt(L"col", L"桁（0 始まり）"),
                          Param::requiredInt(L"row", L"画面の行（0 始まり）"),
                          Param::optional(L"button", L"integer", L"0 左・1 中・2 右", Value::integer(0)),
                          Param::optional(L"modifiers", L"string", L"shift・meta・control を空白で区切って", Value::string(L""))},
                         L"boolean", false, L"write", [&host](const CallContext& cx) {
                             TerminalBuffer& t = requireTerminal(host);
                             std::wstring ev = cx.string(L"event");
                             std::optional<TermMouseEvent::Type> type = mouseType(ev);
                             if (!type) throw NemError(L"event が読めません: " + ev);
                             TermMouseEvent e;
                             e.type = *type;
                             e.col = static_cast<int>(cx.integer(L"col"));
                             e.row = static_cast<int>(cx.integer(L"row"));
                             e.button = static_cast<int>(cx.integer(L"button", 0));
                             std::wistringstream mods(cx.string(L"modifiers"));
                             std::wstring m;
                             while (mods >> m) {
                                 if (m == L"shift") e.shift = true;
                                 else if (m == L"meta") e.meta = true;
                                 else if (m == L"control") e.control = true;
                             }
                             return Value::boolean(t.session().sendMouse(e));
                         });
        c.returns = L"送ったか";
        reg.define(std::move(c));
    }

    // ---- 画面を読む（§9。マクロに記録しない・remote read） ----
    {
        Command c = base(L"terminal-screen", L"端末の画面を読む", {}, L"object", false, L"read", [&host](const CallContext&) {
            TerminalBuffer& t = requireTerminal(host);
            TerminalSession& s = t.session();
            TerminalScreenSnapshot snap = s.snapshot();
            Value lines = Value::array();
            for (const std::wstring& l : s.screenLines()) lines.list.push_back(Value::string(l)); // 末尾の使っていないセルは落とす（カーソル行も）
            Value cursor = Value::obj({{L"row", Value::integer(snap.cursorRow)}, {L"col", Value::integer(snap.cursorCol)}});
            return Value::obj({{L"lines", std::move(lines)},
                               {L"cursor", std::move(cursor)},
                               {L"rows", Value::integer(s.rows())},
                               {L"cols", Value::integer(s.cols())},
                               {L"title", Value::string(s.title())},
                               {L"alt_screen", Value::boolean(snap.altScreen)},
                               {L"running", Value::boolean(s.running())}});
        });
        c.returns = L"{lines, cursor: {row, col}, rows, cols, title, alt_screen, running}";
        reg.define(std::move(c));
    }

    // ---- shell-command … & の口（ShellCommand.cpp: *Async Shell Command*）を host.open へ結ぶ ----
    ed.host.startTerminal = [&host](const std::wstring& bufferName, const std::wstring& command) -> std::optional<std::wstring> {
        try {
            // `&` は M-! と同じシェル（cmd.exe /d /s /c。W-11）で走らせる。echo などのシェルの組み込みも動く
            return host.open(bufferName, command, buildCmdLine(command));
        } catch (const NemError&) {
            return std::nullopt;
        }
    };
}

} // namespace nem
