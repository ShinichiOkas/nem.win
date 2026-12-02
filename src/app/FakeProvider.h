// 台本の実行器の偽の提供元（conformance.md §2 の setup.llm）。127.0.0.1 の空きポートで待つだけの小さな HTTP の口。
// 外へは何も送らない。nem.generate・llm の送り口は NEM_TEST_AI_ENDPOINT（ai/Http.cpp の試験の形）でここへ向く。
#pragma once

#include <memory>
#include <string>

#include "nem/Base.h"

namespace nem::app {

class FakeProvider {
 public:
  FakeProvider();
  ~FakeProvider();
  FakeProvider(const FakeProvider&) = delete;
  FakeProvider& operator=(const FakeProvider&) = delete;

  // 127.0.0.1 の空きポートで待ち始める。できなければ偽。
  bool start();
  // NEM_TEST_AI_ENDPOINT に入れる値（http://127.0.0.1:<ポート>）
  std::wstring endpoint() const;
  // 返事を入れ替える（台本ごと）。llm は {"/<ホスト><パス>": [返事, …]}。null・空なら返事なし（POST は HTTP 500）。
  // 返事 = {"body": {…}, "status": 200, "delay": 秒, "hold": true}
  void setReplies(const Value& llm);
  void stop();

  struct State;  // 接続の処理（FakeProvider.cpp）が使う

 private:
  std::shared_ptr<State> state_;
};

}  // namespace nem::app
