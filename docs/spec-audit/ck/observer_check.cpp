// commands §9.2 の末尾: 記録の口に流れた呼び出しは、記録中（定義中）でなくても観測者に渡る。
// 登録簿だけを組んで直に呼ぶ（マクロの記録の状態は無い = 定義中でない）。keys-os.ps1 -Observer で組んで走らせる。
#include <cstdio>
#include <vector>

#include "nem/core/Command.h"

using namespace nem;
using namespace nem::core;

int main() {
  CommandRegistry reg;
  std::vector<std::wstring> seen;
  reg.invocationObserver = [&](const Invocation& i) { seen.push_back(i.name); };
  reg.define(L"recorded", L"記録するコマンド", {}, L"null", true, [](const CallContext&) { return Value::null(); });
  reg.define(L"not-recorded", L"記録しないコマンド", {}, L"null", false, [](const CallContext&) { return Value::null(); });
  reg.run(L"recorded", std::nullopt, std::nullopt, {});        // 対話 → 渡る
  reg.run(L"not-recorded", std::nullopt, std::nullopt, {});    // 記録しない → 渡らない
  reg.call(L"recorded", Value::obj());                          // call → 渡らない
  reg.callReplaying(L"recorded", Value::obj());                 // 再生 → 渡らない
  const bool ok = seen.size() == 1 && seen[0] == L"recorded";
  std::printf("--- observer: %s（%zu 件）\n", ok ? "pass" : "FAIL", seen.size());
  return ok ? 0 : 1;
}
