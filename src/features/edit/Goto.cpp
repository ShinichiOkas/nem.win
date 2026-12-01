// goto-line・goto-char（commands §6.1・§11.2）。前置引数があればそれを、無ければ数を尋ねる。
#include <algorithm>
#include <cwchar>

#include "EditCommon.h"

namespace nem::core {
namespace {

Editor::Collect prefixOrAsk(Editor* e, const std::wstring& param, const std::wstring& prompt) {
  return [e, param, prompt](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
    if (!args.get(param) && prefix) args.set(param, Value::integer(*prefix));
    if (args.get(param)) {
      proceed(std::move(args));
      return;
    }
    MinibufferRequest r;
    r.prompt = prompt;
    r.history = L"minibuffer";  // nem.mac の履歴の名前（files-state §1.7）
    auto cont = proceed;
    r.done = [e, param, args, cont](const std::wstring& input) mutable {
      wchar_t* end = nullptr;
      const long long n = std::wcstoll(input.c_str(), &end, 10);
      if (input.empty() || !end || *end != L'\0') {
        e->message(L"数ではありません: " + input);
        e->beep();
        return;
      }
      args.set(param, Value::integer(n));
      cont(args);
    };
    e->read(std::move(r));
  };
}

}  // namespace

void registerGotoCommands(Editor& ed) {
  Editor* e = &ed;
  Command& line = ed.implement(L"goto-line", [e](const CallContext& c) {
    Buffer& b = e->working();
    const LineNo l = std::clamp<LineNo>(c.integer(L"line", 1) - 1, 0, b.text.lineCount() - 1);
    b.setPoint(b.text.lineStart(l));
    return Value::integer(b.point());
  });
  line.collect = prefixOrAsk(e, L"line", L"Goto line: ");
  Command& pos = ed.implement(L"goto-char", [e](const CallContext& c) {
    Buffer& b = e->working();
    b.setPoint(c.integer(L"position"));
    return Value::integer(b.point());
  });
  pos.collect = prefixOrAsk(e, L"position", L"Goto char: ");
}

}  // namespace nem::core
