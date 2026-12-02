// nem.generate（js-api §3.11・external/nem.mac/docs/spec/generate.md）: JS から LLM を 1 回呼ぶ。持ち主は役 G。
//   検査の 1〜5（鍵の順・型・messages の形）は js/worker.js。ここは 6 以降（設定・提供元・上限・鍵・送信）と、取り消し・記録・応答の持ち帰り。
//   通信・鍵・提供元ごとの形はコア（AD-5）。JS は鍵を読めないまま使える。ツールは実行しない（往復のループは JS が書く）。
//   応答は別スレッドの HTTP から「完了の列」を通して中核のスレッドへ届け、JS の入口（Entry::Generate）で Promise を解決・棄却する。
//   完了の列は sleep-for の待ちの間にも空にする（Editor::idlePollers。js-api §3.8 の「sleep-for の間もタイマーは走る」と同じ扱い）。
#include <windows.h>

#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "../remote/RemoteServer.h"
#include "GenerateFormat.h"
#include "nem/core/Editor.h"

namespace nem::core {
namespace {

namespace ai = nem::assist;

constexpr std::size_t kMaxConcurrent = 4;  // 同時に走らせる数（エディタ全体。M-x ai とは別。external/nem.mac/docs/spec/generate.md §2.6 の推奨（決定））

// 別のスレッド（HTTP）から中核へ渡す列。中核が終わり始めたら何も渡さない
struct Queue {
  std::mutex m;
  std::deque<std::function<void()>> ready;
  Editor* editor = nullptr;
};

void drain(const std::shared_ptr<Queue>& q) {
  for (;;) {
    std::function<void()> f;
    Editor* ed = nullptr;
    {
      std::lock_guard<std::mutex> g(q->m);
      if (q->ready.empty() || !q->editor) return;
      f = std::move(q->ready.front());
      q->ready.pop_front();
      ed = q->editor;
    }
    try {
      f();
    } catch (const NemError& e) {
      ed->message(e.message);
    } catch (const std::exception& e) {
      ed->message(nem::utf8ToWide(e.what()));
    }
    ed->dirty = true;
  }
}

void enqueue(const std::shared_ptr<Queue>& q, std::function<void()> f) {
  Editor* ed = nullptr;
  {
    std::lock_guard<std::mutex> g(q->m);
    if (!q->editor) return;
    q->ready.push_back(std::move(f));
    ed = q->editor;
  }
  ed->post([q] { drain(q); });
}

std::wstring nowText() {
  SYSTEMTIME t;
  GetLocalTime(&t);
  wchar_t buf[16];
  swprintf_s(buf, L"%02u:%02u:%02u", t.wHour, t.wMinute, t.wSecond);
  return buf;
}

// Unicode のコードポイントの数（UTF-8 の先頭バイトの数。両版で同じ数になる・external/nem.mac/docs/spec/generate.md §5.4 の 1）
std::int64_t codePoints(const std::string& u8) {
  std::int64_t n = 0;
  for (unsigned char c : u8)
    if ((c & 0xC0) != 0x80) ++n;
  return n;
}

bool isLocalHost(const std::wstring& h) { return h == L"localhost" || h == L"127.0.0.1" || h == L"::1" || h == L"[::1]"; }

struct Job {
  std::uint64_t id = 0;
  ai::Provider provider = ai::Provider::Ollama;
  std::wstring model;
  std::wstring label;
  std::optional<std::wstring> tag;
  js::FnRef fn;
  std::shared_ptr<ai::Http> http;
  bool active = true;
  std::string system;
  ai::Json messages;
  std::vector<ai::Json> tools;
  std::optional<long long> maxTokens;
};

class Generate : public std::enable_shared_from_this<Generate> {
 public:
  explicit Generate(Editor& ed) : ed_(ed), q_(std::make_shared<Queue>()) {
    q_->editor = &ed;
    Editor* e = &ed;
    settings_.defaultModelFor = [e](ai::Provider p) {
      const Value v = e->option(L"llm-default-models");
      const Value* m = v.get(ai::providerName(p));
      return m && m->isString() ? m->s : std::wstring();
    };
  }

  void shutdown() {
    std::vector<std::shared_ptr<Job>> jobs;
    {
      std::lock_guard<std::mutex> g(q_->m);
      q_->editor = nullptr;
      q_->ready.clear();
    }
    for (auto& [id, j] : active_) j->http->cancelAll();
    active_.clear();
  }

  void poll() { drain(q_); }

  // ---------------------------------------------------------------- 検査の 6〜10 と送信（11）
  void start(const std::wstring& requestJson, const Value& done) {
    bool ok = false;
    ai::Json req = ai::Json::parse(nem::wideToUtf8(requestJson), &ok);
    if (!ok || !req.isObject() || !done.isFunction()) throw NemError(L"generate: 引数はオブジェクトで渡す");

    // 6. 設定
    if (!ed_.optionBool(L"js-generate", true)) throw NemError(L"generate: 設定 js-generate が nil です（M-x set-option js-generate t）");

    // 7. 提供元
    settings_.load();
    ai::Provider p = settings_.provider();
    if (const std::string name = req.str("provider"); !name.empty()) {
      auto pp = ai::providerFromName(nem::utf8ToWide(name));
      if (!pp) throw NemError(nem::utf8ToWide(name) + L": 知らない提供元");
      p = *pp;
    }
    const ai::Json* messages = req.get("messages");
    const ai::Json* toolNames = req.get("tools");
    bool toolsInvolved = toolNames && toolNames->isArray() && !toolNames->array.empty();
    if (messages)
      for (const ai::Json& m : messages->array) {
        if (m.str("role") == "tool") toolsInvolved = true;
        if (const ai::Json* c = m.get("toolCalls"); c && c->isArray() && !c->array.empty()) toolsInvolved = true;
      }

    // 8. 提供元の制限（gemini・apple）
    if (!ai::supportsToolCalls(p) && toolsInvolved)
      throw NemError(L"未実装: " + ai::providerName(p) + L" のツールコール（M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ）");
    if (p == ai::Provider::Apple) {
      if (!messages || messages->array.size() != 1 || messages->array[0].str("role") != "user")
        throw NemError(L"Siri: apple は 1 回きりの文章の生成だけです（messages は user の発言 1 つ）");
      throw NemError(L"Siri: Apple Intelligence が使えません（Windows には端末内モデルの口がありません。M-x llm-select-provider で提供元を選んでください）");
    }

    std::wstring model = nem::utf8ToWide(req.str("model"));
    if (model.empty()) model = settings_.model(p);
    const std::wstring label = labelOf(p, model);

    // 9. 同時の上限（待たせず棄却する）
    if (active_.size() >= kMaxConcurrent)
      throw NemError(label + L": 同時に走らせられる生成は " + std::to_wstring(kMaxConcurrent) + L" 件までです");

    // 10. 鍵 → モデル
    if (ai::needsKey(p) && !secrets_.apiKey(ai::providerName(p), ai::envKeyNames(p)))
      throw NemError(label + L": " + ai::LLMClient::missingKeyMessage(p));
    if (model.empty() && p != ai::Provider::Ollama)
      throw NemError(label + L": モデルが決まっていません: " + ai::providerName(p) + L"（M-x llm-set-model、または設定項目 llm-default-models）");

    auto job = std::make_shared<Job>();
    job->id = ++nextId_;
    job->provider = p;
    job->model = model;
    job->label = label;
    if (const ai::Json* t = req.get("tag"); t && t->isString()) job->tag = nem::utf8ToWide(t->s);
    job->fn = js::FnRef{static_cast<std::uint32_t>(done.i)};
    job->http = std::make_shared<ai::Http>([q = q_](std::function<void()> f) { enqueue(q, std::move(f)); });
    job->system = req.str("system");
    job->messages = messages ? *messages : ai::Json::arr();
    if (const ai::Json* mt = req.get("maxTokens"); mt && mt->isInt()) job->maxTokens = mt->i;
    job->tools = toolDefinitions(p, toolNames);
    active_[job->id] = job;

    // 11. 送る（呼び出しの中で。ollama でモデルが空のときだけ /api/tags を先に問い合わせる）
    if (p == ai::Provider::Ollama && model.empty()) {
      ai::LLMConfig c;
      c.provider = p;
      c.ollamaHost = settings_.ollamaHost();
      auto self = shared_from_this();
      job->http->sendAsync(ai::buildListModelsRequest(c), [self, job](ai::HttpResult r) { self->onModels(job, ai::toJsonResult(r)); });
      return;
    }
    send(job);
  }

  // ---------------------------------------------------------------- 取り消し
  std::int64_t cancel(const std::optional<std::wstring>& tag) {
    std::vector<std::shared_ptr<Job>> hit;
    for (auto& [id, j] : active_)
      if (j->active && (!tag || (j->tag && *j->tag == *tag))) hit.push_back(j);
    for (auto& j : hit) {
      j->active = false;
      active_.erase(j->id);
      j->http->cancelAll();  // 止めたあとのコールバックは呼ばれない。棄却は自分で作る（入口の中から呼ばれるので列に積む）
      auto self = shared_from_this();
      enqueue(q_, [self, j] { self->finish(j, false, L"取り消されました", true); });
    }
    return static_cast<std::int64_t>(hit.size());
  }

 private:
  static std::wstring labelOf(ai::Provider p, const std::wstring& model) {
    return model.empty() ? ai::providerName(p) : ai::providerLabel(p, model);
  }

  // tools（コマンド名）: 登録簿にあって実装済みで never でないものだけ。無い名前は黙って落とす（ai.md §5.1 手順 8）
  std::vector<ai::Json> toolDefinitions(ai::Provider p, const ai::Json* names) {
    std::vector<ai::Json> out;
    if (!names || !names->isArray()) return out;
    std::set<std::wstring> seen;
    for (const ai::Json& n : names->array) {
      if (!n.isString()) continue;
      const std::wstring name = nem::utf8ToWide(n.s);
      if (seen.count(name) || nem::RemoteServer::neverCommands().count(name)) continue;
      const Command* c = ed_.commands().find(name);
      if (!c || !c->implemented) continue;
      seen.insert(name);
      out.push_back(ai::toolDefinition(p, ai::toJson(ed_.commands().commandSchema(*c))));
    }
    return out;
  }

  void onModels(const std::shared_ptr<Job>& job, const ai::JsonResult& jr) {
    if (!job->active) return;
    if (!jr.ok) {
      finish(job, false, job->label + L": " + nem::utf8ToWide(jr.error), false);
      return;
    }
    const auto models = ai::parseModelList(job->provider, jr.value);
    if (models.empty()) {
      finish(job, false, job->label + L": Ollama にモデルがありません（ollama pull で入れる）", false);
      return;
    }
    job->model = models[0];
    job->label = labelOf(job->provider, job->model);
    send(job);
  }

  void send(const std::shared_ptr<Job>& job) {
    if (!job->active) return;
    const ai::Json body = ai::buildGenerateBody(job->provider, nem::wideToUtf8(job->model), job->system, job->messages, job->tools, job->maxTokens);
    ai::LLMConfig c;
    c.provider = job->provider;
    c.model = job->model;
    if (ai::needsKey(job->provider)) c.apiKey = secrets_.apiKey(ai::providerName(job->provider), ai::envKeyNames(job->provider));
    c.ollamaHost = settings_.ollamaHost();
    const ai::HttpRequest req = ai::buildGenerateRequest(c, body);

    std::int64_t chars = codePoints(job->system);
    for (const ai::Json& m : job->messages.array) chars += codePoints(m.str("content"));
    ed_.message(L"generate: " + job->label + L" に送信（" + std::to_wstring(chars) + L" 文字）");  // 送るたびに必ず見せる（呼び出しの中で）
    std::wstring line = nowText() + L" " + job->label + L" 送信 " + std::to_wstring(chars) + L" 文字";
    if (job->tag) line += L" [tag=" + *job->tag + L"]";
    if (job->provider == ai::Provider::Ollama) {
      ai::UrlParts u;
      if (ai::parseUrl(c.ollamaHost, u) && !isLocalHost(u.host)) line += L" 宛先=" + u.host;  // 外へ出る ollama だけ接続先のホスト名を添える
    }
    appendLog(line + L"\n");

    auto self = shared_from_this();
    job->http->sendAsync(req, [self, job](ai::HttpResult r) { self->onResponse(job, ai::toJsonResult(r)); });
  }

  void onResponse(const std::shared_ptr<Job>& job, const ai::JsonResult& jr) {
    if (!job->active) return;  // 取り消し済み（棄却は取り消しの側が作った）
    if (!jr.ok) {
      finish(job, false, job->label + L": " + nem::utf8ToWide(jr.error), false);
      return;
    }
    const ai::GenerateResult g = ai::parseGenerateResponse(job->provider, jr.value, nem::wideToUtf8(job->model), ++serial_);
    if (!g.ok) {
      finish(job, false, job->label + L": " + nem::utf8ToWide(g.error), false);
      return;
    }
    job->active = false;
    active_.erase(job->id);
    std::wstring usage = L"in=- out=-";
    if (const ai::Json* u = g.response.get("usage"))
      usage = L"in=" + std::to_wstring(u->get("inputTokens") ? u->get("inputTokens")->i : 0) + L" out=" + std::to_wstring(u->get("outputTokens") ? u->get("outputTokens")->i : 0);
    appendLog(nowText() + L" " + job->label + L" 完了 " + usage + L"\n");
    deliver(job, true, g.response);
  }

  // 失敗・取り消しの終わり（記録と棄却）
  void finish(const std::shared_ptr<Job>& job, bool ok, const std::wstring& message, bool cancelled) {
    if (job->active) {
      job->active = false;
      active_.erase(job->id);
    }
    appendLog(nowText() + L" " + job->label + (cancelled ? std::wstring(L" 取り消し") : L" 失敗: " + message) + L"\n");
    ai::Json payload = ai::Json::obj({{"message", ai::Json::string(nem::wideToUtf8(cancelled ? job->label + L": " + message : message))}});
    if (cancelled) payload.set("cancelled", ai::Json::boolean(true));
    deliver(job, ok, payload);
  }

  // JS の入口（Entry::Generate）で Promise を解決・棄却する。引数は ok と応答の JSON の文字列（小数をそのまま通すため）
  void deliver(const std::shared_ptr<Job>& job, bool ok, const ai::Json& payload) {
    if (!ed_.js || !ed_.js->unusableReason().empty()) return;
    js::EntryCall call;
    call.entry = js::Entry::Generate;
    call.fn = job->fn;
    call.args = {Value::boolean(ok), Value::string(nem::utf8ToWide(payload.dump()))};
    ed_.js->enter(call);  // 入口の誤りは JsPort がエコーに出す
    ed_.dirty = true;
  }

  // ---------------------------------------------------------------- *Generate*（送信の記録。読み取り専用）
  void appendLog(const std::wstring& text) {
    Buffer* b = ed_.findBuffer(L"*Generate*");
    if (!b) {
      b = &ed_.getOrCreate(L"*Generate*");
      ed_.setReadOnly(*b, true);
    }
    const Pos end = b->size();
    std::vector<Window*> followers;
    for (Frame* f : ed_.frameList())
      for (auto& w : f->windows)
        if (w->buffer == b->id && ed_.windowPoint(*w) >= end) followers.push_back(w.get());
    b->appendOutput(text);
    for (Window* w : followers) {
      ed_.setWindowPoint(*w, b->size());
      w->followCursor = true;
    }
    b->setModified(false);
    ed_.dirty = true;
  }

  Editor& ed_;
  std::shared_ptr<Queue> q_;
  ai::LLMSettings settings_;
  ai::Secrets secrets_;
  std::map<std::uint64_t, std::shared_ptr<Job>> active_;
  std::uint64_t nextId_ = 0;
  long long serial_ = 0;  // 応答の通し番号（ollama の id call_<n>_<i> の n）
};

}  // namespace

void registerGenerate(Editor& ed) {
  auto g = std::make_shared<Generate>(ed);
  ed.onShutdown.push_back([g] { g->shutdown(); });
  ed.generateStart = [g](const std::wstring& requestJson, const Value& done) { g->start(requestJson, done); };
  ed.generateCancel = [g](const std::wstring& tag) { return g->cancel(tag); };
  ed.generateCancelAll = [g] { g->cancel(std::nullopt); };
  ed.idlePollers.push_back([g] { g->poll(); });

  // C-g（keyboard-quit）は走っている nem.generate をすべて取り消す（ai-stop と同じ向き）。生成の最中でないときは何も止まらない
  if (Command* kq = ed.commands().findMutable(L"keyboard-quit"); kq && kq->body) {
    auto orig = kq->body;
    kq->body = [g, orig](const CallContext& ctx) {
      g->cancel(std::nullopt);
      return orig(ctx);
    };
  }
}

}  // namespace nem::core
