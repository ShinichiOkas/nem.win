// nem-mcp: 起動中の nem を MCP のツールとして見せる（AD-3・remote-mcp.md §3）。標準入出力の JSON-RPC（1 行 1 メッセージ）。
// nem が開いている %USERPROFILE%\.nem\nem.sock（NEM_SOCKET で変えられる）につなぎ、nem が許しているコマンドをそのままツールにする。
// 既定は読むだけ。書き換えも許すなら nem で M-x set-option remote-allow-write t。
// 取り次ぎの中身は McpBridge.cpp（nem-selftest が直接呼ぶ）。ここは標準入出力の入口だけ。
#include "McpBridge.h"
#include "../features/os/CommandLine.h"
#include "../features/os/StdOutput.h"
#include "../features/remote/RemoteServer.h"
#include "nem_version.h"

#include <cstdio>
#include <fcntl.h>
#include <io.h>
#include <iostream>
#include <string>
#include <vector>

int wmain(int argc, wchar_t** argv) {
    // --help・--version と誤り（cli.md §8）。引数なしの従来の起動はそのまま MCP を話す
    {
        const nem::os::AttachedLine line = nem::os::parseAttachedLine(nem::os::Program::Mcp, std::vector<std::wstring>(argv + 1, argv + argc));
        using Outcome = nem::os::CommandLine::Outcome;
        if (line.outcome == Outcome::Help) { nem::os::writeStd(nem::os::StdStream::Out, nem::os::usageText(nem::os::Program::Mcp)); return 0; }
        if (line.outcome == Outcome::Version) { nem::os::writeStd(nem::os::StdStream::Out, L"nem-mcp " NEM_VERSION "+spec." NEM_SPEC_VERSION "\n"); return 0; }
        if (line.outcome == Outcome::Error) { nem::os::writeStd(nem::os::StdStream::Err, line.message + L"\n"); return 2; }
    }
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
