// nem-mcp: 起動中の nem を MCP のツールとして見せる（AD-3・remote-mcp.md §3）。標準入出力の JSON-RPC（1 行 1 メッセージ）。
// nem が開いている %USERPROFILE%\.nem\nem.sock（NEM_SOCKET で変えられる）につなぎ、nem が許しているコマンドをそのままツールにする。
// 既定は読むだけ。書き換えも許すなら nem で M-x set-option remote-allow-write t。
// 取り次ぎの中身は McpBridge.cpp（nem-selftest が直接呼ぶ）。ここは標準入出力の入口だけ。
#include "McpBridge.h"
#include "../features/remote/RemoteServer.h"

#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <iostream>
#include <string>

int main() {
    // 標準入出力はバイナリ（UTF-8 のまま。CRLF の変換をしない）
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    // つなぎ先は本体と同じ規則（§6.3）: NEM_SOCKET があればそれ、無ければ %USERPROFILE%\.nem\nem.sock
    const std::wstring socketPath = nem::RemoteServer::resolveSocketPath();
    std::string line;
    while (std::getline(std::cin, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string out = nem_mcp::handleMessage(socketPath, line);
        if (out.empty()) continue; // 通知・読めない行には答えない
        out += '\n';
        std::fwrite(out.data(), 1, out.size(), stdout);
        std::fflush(stdout);
    }
    // 標準入力が閉じたら終わる
    return 0;
}
