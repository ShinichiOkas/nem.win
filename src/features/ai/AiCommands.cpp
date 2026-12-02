// M-x llm・llm-*・ai・ai-stop・ai-status（ai.md §4〜§6）。持ち主は役 G。
// HTTP と秘密は同じフォルダの Http・Secrets・LLM（WinHTTP・資格情報マネージャー）。応答は Editor::post で中核のスレッドに届く。
// 既定モデル・指示・AI の組は同梱の ai-presets.js が持つ（AD-5）。コアは設定項目と nem.defineAIPreset の受け口から引く。
// siri はコアに無い（ai-presets.js が llm {provider: "apple"} として定義する）。
#include <windows.h>

#include <algorithm>
#include <cwctype>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "../remote/RemoteServer.h"
#include "LLM.h"
#include "nem/core/Editor.h"

namespace nem::core {
namespace {

namespace ai = nem::assist;

std::wstring trimW(const std::wstring& s) {
  std::size_t b = 0, e = s.size();
  while (b < e && std::iswspace(s[b])) ++b;
  while (e > b && std::iswspace(s[e - 1])) --e;
  return s.substr(b, e - b);
}

// 先頭 n 単位で切る（サロゲートの上位で切れたら 1 つ戻す）
// 上限・切り詰めは書記素で数える（concepts §3.1）
std::wstring cut(const std::wstring& s, std::size_t n) {
  if (s.size() <= n) return s;  // UTF-16 の数が上限以下なら書記素の数も以下
  const text::Text t{s};
  return t.substring(0, std::min<Pos>(static_cast<Pos>(n), t.size()));
}
bool longerThan(const std::wstring& s, std::size_t n) { return s.size() > n && text::graphemeCount(s) > static_cast<Pos>(n); }

std::wstring join(const std::vector<std::wstring>& v, const std::wstring& sep) {
  std::wstring out;
  for (std::size_t i = 0; i < v.size(); ++i) out += (i ? sep : L"") + v[i];
  return out;
}

std::wstring quoteLines(const std::wstring& s) {
  std::wstring o = L"> ";
  for (wchar_t c : s) {
    o += c;
    if (c == L'\n') o += L"> ";
  }
  return o;
}

std::wstring nowText() {
  SYSTEMTIME t;
  GetLocalTime(&t);
  wchar_t buf[16];
  swprintf_s(buf, L"%02u:%02u:%02u", t.wHour, t.wMinute, t.wSecond);
  return buf;
}

std::wstring strOf(const Value* v) { return v && v->isString() ? v->s : std::wstring(); }

// 既定の提供元は apple（ai.md §3）だが Windows では使えない。モデルの話しか出ない場面には提供元の選び方を添える。
constexpr const wchar_t* kAppleHint = L"［apple は Windows では使えません。提供元は M-x llm-select-provider で選ぶ］";

// ---- 別のスレッド（HTTP）から中核へ渡す口。中核が終わり始めたら何も渡さない ----
struct Gate {
  std::mutex m;
  Editor* editor = nullptr;
};

// 走っている（または最後に走った）M-x ai
struct Run {
  ai::Provider provider = ai::Provider::Ollama;
  std::wstring model;
  std::wstring system;
  std::vector<ai::Json> messages;
  std::vector<ai::Json> tools;
  std::set<std::wstring> toolNames;
  int steps = 0;
  int toolCalls = 0;
  bool running = true;
  ai::AgentTurn turn;
  std::vector<ai::Json> anthropicResults;
};

struct Preset {
  std::wstring name;
  std::vector<std::wstring> tools;
  Value system;  // 文字列か JS の関数。null なら fallback
};

ai::Dispatcher dispatcher(const std::shared_ptr<Gate>& gate) {
  return [gate](std::function<void()> f) {
    std::lock_guard<std::mutex> g(gate->m);
    if (gate->editor) gate->editor->post(std::move(f));
  };
}

class Assistant : public std::enable_shared_from_this<Assistant> {
 public:
  explicit Assistant(Editor& ed)
      : ed_(ed),
        gate_(std::make_shared<Gate>()),
        http_(dispatcher(gate_)),
        llm_(settings_, secrets_, http_),
        agentHttp_(dispatcher(gate_)),
        agentLlm_(settings_, secrets_, agentHttp_) {
    gate_->editor = &ed;
    Editor* e = &ed;
    settings_.defaultModelFor = [e](ai::Provider p) {
      const Value v = e->option(L"llm-default-models");
      return strOf(v.get(ai::providerName(p)));
    };
  }

  void shutdown() {
    {
      std::lock_guard<std::mutex> g(gate_->m);
      gate_->editor = nullptr;
    }
    http_.cancelAll();
    agentHttp_.cancelAll();
  }

  // ---------------------------------------------------------------- *AI*
  void appendLog(const std::wstring& text) {
    Buffer* b = ed_.findBuffer(L"*AI*");
    if (!b) {
      b = &ed_.getOrCreate(L"*AI*");
      if (ed_.modes().findMajor(L"markdown-mode")) ed_.setMajorMode(*b, L"markdown-mode");
      ed_.setReadOnly(*b, true);
    }
    // 末尾を見ている窓は末尾に追う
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

  // ---------------------------------------------------------------- 組（§6）
  Preset findPreset(const std::wstring& name) {
    std::vector<std::wstring> names;
    for (const Value& spec : ed_.aiPresets) {
      const std::wstring n = strOf(spec.get(L"name"));
      names.push_back(n);
      if (n != name) continue;
      Preset p;
      p.name = n;
      if (const Value* t = spec.get(L"tools"); t && t->isList())
        for (const Value& x : t->list)
          if (x.isString()) p.tools.push_back(x.s);
      if (const Value* s = spec.get(L"system")) p.system = *s;
      return p;
    }
    if (name == L"default") {  // JS が無いときの組（§6.3）
      Preset p;
      p.name = L"default";
      p.tools = {L"find-file",    L"save-buffer", L"buffer-lines", L"search-lines",  L"apply-patch", L"replace-text",
                 L"insert",       L"erase-buffer", L"shell-command", L"load-file",    L"call-command"};
      return p;
    }
    std::sort(names.begin(), names.end());  // 名前の順（AIPresets.swift）
    throw NemError(L"AI の組がありません: " + name + L"（" + join(names, L"・") + L"）");
  }

  std::wstring systemText(const Preset& p) {
    const std::wstring cwd = ed_.workingBuffer().directory;
    const std::wstring buffer = ed_.workingBuffer().name;
    if (p.system.isString()) return p.system.s;
    if (!p.system.isFunction()) {
      return L"You are an agent inside the nem editor. Act only through the tools (editor commands). "
             L"Read files partially with buffer-lines/search-lines and edit with apply-patch or replace-text. "
             L"Current directory: " + cwd + L". Reply with a short Japanese summary when done.";
    }
    if (!ed_.js) throw NemError(L"JavaScript は動きません");
    js::EntryCall call;
    call.entry = js::Entry::AiSystem;
    call.fn = js::FnRef{static_cast<std::uint32_t>(p.system.i)};
    call.args = {Value::obj({{L"cwd", Value::string(cwd)}, {L"buffer", Value::string(buffer)}})};
    const js::EntryOutcome o = ed_.js->enter(call);
    if (o.kind != js::EntryOutcome::Kind::Ok) throw NemError(o.error);  // 呼んだコマンドの誤り "JS error: …"（js-api §2.2）
    if (!o.value.isString()) throw NemError(p.name + L": system は文字列を返す");
    return o.value.s;
  }

  // ---------------------------------------------------------------- M-x ai（§5）
  bool running() const { return run_ && run_->running; }

  Value status() const {
    Value v = Value::obj({{L"running", Value::boolean(running())}});
    if (!run_) return v;
    v.set(L"steps", Value::integer(run_->steps));
    v.set(L"provider", Value::string(ai::providerName(run_->provider)));
    v.set(L"model", Value::string(run_->model));
    return v;
  }

  void start(const std::wstring& task, const std::wstring& provider, const std::wstring& model, const std::wstring& preset) {
    if (running()) throw NemError(L"AI が走っています（M-x ai-stop で止める）");
    if (trimW(task).empty()) throw NemError(L"やってほしいことが空です");
    settings_.load();
    ai::Provider p = settings_.provider();
    if (!provider.empty()) {
      auto pp = ai::providerFromName(provider);
      if (!pp) throw NemError(L"提供元が読めません: " + provider);
      p = *pp;
    }
    if (!ai::supportsToolCalls(p))
      throw NemError(L"未実装: " + ai::providerName(p) +
                     L" のツールコール（M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ）");
    if (ai::needsKey(p) && !llm_.apiKey(p)) throw NemError(L"API キーが未設定です（M-x llm-set-api-key）");
    const std::wstring m = !trimW(model).empty() ? trimW(model) : settings_.model(p);
    if (m.empty())
      throw NemError(L"モデルが決まっていません: " + ai::providerName(p) + L"（M-x llm-set-model、または設定項目 llm-default-models）");
    const Preset pr = findPreset(!preset.empty() ? preset : ed_.optionString(L"ai-preset", L"default"));

    auto run = std::make_shared<Run>();
    run->provider = p;
    run->model = m;
    // 登録簿にあって実装済みのものだけ（never は外す）。sleep-for はここで待つので本体の有無を問わない
    for (const auto& name : pr.tools) {
      if (run->toolNames.count(name) || nem::RemoteServer::neverCommands().count(name)) continue;
      const Command* c = ed_.commands().find(name);
      if (!c || (!c->implemented && name != L"sleep-for")) continue;
      run->toolNames.insert(name);
      run->tools.push_back(ai::toolDefinition(p, ai::toJson(ed_.commands().commandSchema(*c))));
    }
    run->system = systemText(pr);
    run->messages = ai::initialMessages(p, run->system, task);
    run_ = run;

    const std::wstring label = ai::providerName(p) + L":" + m;
    appendLog(L"\n# AI（" + label + L"・組 " + pr.name + L"・ツール " + std::to_wstring(run->toolNames.size()) + L" 個）" +
              nowText() + L"\n\n" + quoteLines(task) + L"\n\n");
    if (Buffer* b = ed_.findBuffer(L"*AI*"); b && !ed_.windowShowing(b->id)) {
      Window& w = ed_.displayBuffer(*b, false);
      ed_.setWindowPoint(w, b->size());
    }
    ed_.message(L"AI: " + label + L" で始めました（C-g で止める）");
    step(run);
  }

  void stop() {
    if (!running()) throw NemError(L"走っている AI はありません");
    agentHttp_.cancelAll();  // 待っている M-x llm・モデルの一覧は止めない
    finish(run_, false, L"止めました");
  }

  // ---------------------------------------------------------------- M-x llm（§4.1）
  void replaceRegion(const std::wstring& providerArg) {
    Buffer& b = ed_.working();
    const auto region = b.region();
    if (!region || region->first == region->second) throw NemError(L"The mark is not set now, so there is no region");
    if (b.readOnly()) throw NemError(L"Buffer is read-only: " + b.name);
    settings_.load();
    ai::Provider p = settings_.provider();
    std::optional<ai::Provider> named;
    if (!providerArg.empty()) named = ai::providerFromName(providerArg);

    const std::wstring text = b.substring(region->first, region->second);
    const text::MarkerId startMark = b.text.addMarker(region->first, text::InsertionType::Stay);
    const text::MarkerId endMark = b.text.addMarker(region->second, text::InsertionType::Advance);  // 終わりは挿入で進む
    b.markActive = false;
    if (!providerArg.empty()) {
      if (!named) {
        b.text.removeMarker(startMark);
        b.text.removeMarker(endMark);
        throw NemError(providerArg + L": 知らない提供元");
      }
      p = *named;
    }
    const std::wstring model = settings_.model(p);
    const std::wstring label = ai::providerLabel(p, model);
    ed_.message(label + L" に問い合わせ中…");

    const BufferId id = b.id;
    auto self = weak_from_this();
    llm_.complete(p, model, ed_.optionString(L"llm-instructions"), text, [self, id, label, startMark, endMark, p](ai::TextResult r) {
      auto a = self.lock();
      if (!a) return;
      Editor& ed = a->ed_;
      Buffer* tb = ed.buffer(id);
      if (!tb) {
        ed.message(label + (r.ok ? L": バッファが閉じられました" : L": " + r.error));
        return;
      }
      const Pos s = tb->text.markerPos(startMark);
      const Pos e = std::max(s, tb->text.markerPos(endMark));
      tb->text.removeMarker(startMark);
      tb->text.removeMarker(endMark);
      ed.dirty = true;
      if (ed.platform.notify) ed.platform.notify(label, r.ok ? L"応答が届きました" : L"応答を取れませんでした");  // 役 R
      if (!r.ok) {
        // ollama に届かないときは直し方も言う（役 N・H-F6。apple の直し方は誤りの文に入っている）
        if (p == ai::Provider::Ollama && r.error.rfind(L"通信できません", 0) == 0)
          ed.message(label + L": " + r.error + L"。ollama が動いているか確かめてください（M-x customize-external-tools）");
        else
          ed.message(label + L": " + r.error);
        ed.beep();
        return;
      }
      if (tb->readOnly()) {
        ed.message(label + L": Buffer is read-only: " + tb->name);
        return;
      }
      const Pos pt = tb->point();
      const bool inside = pt >= s && pt <= e;
      tb->text.undoBoundary();
      tb->replace(s, e, r.text);
      tb->text.undoBoundary();
      if (inside) tb->setPoint(s + text::graphemeCount(r.text));
      ed.message(label + L": 置き換えました（C-/ で元に戻す）");
    });
  }

  // ---------------------------------------------------------------- 設定の操作（§4.2〜§4.5）
  std::wstring noKeyNote(ai::Provider p) const {
    return (ai::needsKey(p) && !llm_.apiKey(p)) ? L"（API キー未設定: M-x llm-set-api-key）" : L"";
  }

  void saveSettings() {
    if (!settings_.save()) ed_.message(L"llm.json に書けません: " + settings_.path());
  }

  std::wstring selectProvider(const std::wstring& name, const std::optional<std::wstring>& model) {
    auto p = ai::providerFromName(trimW(name));
    if (!p) throw NemError(L"知らない提供元: " + name);
    settings_.load();
    settings_.setProvider(*p);
    if (model && !trimW(*model).empty()) settings_.setModel(*p, trimW(*model));  // 省略ならモデルに触れない
    saveSettings();
    const std::wstring label = ai::providerLabel(*p, settings_.model(*p));
    ed_.message(L"LLM: " + label + noKeyNote(*p));
    return label;
  }

  std::wstring setModel(const std::wstring& model) {
    settings_.load();
    const ai::Provider p = settings_.provider();
    settings_.setModel(p, trimW(model));  // 空なら設定を消して既定へ
    saveSettings();
    const std::wstring label = ai::providerLabel(p, settings_.model(p));
    ed_.message(L"LLM: " + label + noKeyNote(p));
    return label;
  }

  void listModelsToBuffer() {
    settings_.load();
    const ai::Provider p = settings_.provider();
    const std::wstring pn = ai::providerName(p);
    if (ai::needsKey(p) && !llm_.apiKey(p)) throw NemError(pn + L": " + ai::LLMClient::missingKeyMessage(p));
    ed_.message(pn + L" のモデルを取得中…");
    auto self = weak_from_this();
    llm_.listModels(p, [self, pn](bool ok, std::vector<std::wstring> models, std::wstring error) {
      auto a = self.lock();
      if (!a) return;
      Editor& ed = a->ed_;
      ed.dirty = true;
      if (!ok) {
        ed.message(pn + L": " + error);
        return;
      }
      std::wstring body = L"# " + pn + L" のモデル（M-x llm-set-model で選ぶ）\n";
      for (const auto& m : models) body += m + L"\n";
      Buffer& b = ed.getOrCreate(L"*LLM Models*");
      b.setContent(body);
      if (!ed.windowShowing(b.id)) ed.displayBuffer(b, false);
      ed.message(std::to_wstring(models.size()) + L" 件" + (pn == L"apple" ? kAppleHint : L""));
    });
  }

  void askProvider(const std::wstring& prompt, std::function<void(ai::Provider)> done) {
    settings_.load();
    const ai::Provider cur = settings_.provider();
    MinibufferRequest r;
    r.prompt = prompt + L" (default " + ai::providerName(cur) + L"): ";
    r.history = L"llm-provider";
    r.complete = Editor::listCompleter(ai::providerNames());
    r.requireMatch = true;  // 一致必須（§4.2。空は今のもの）
    r.done = [e = &ed_, cur, done](const std::wstring& input) {
      const std::wstring t = trimW(input);
      if (t.empty()) {
        done(cur);
        return;
      }
      auto p = ai::providerFromName(t);
      if (!p) {
        e->message(L"知らない提供元: " + t);
        return;
      }
      done(*p);
    };
    ed_.read(std::move(r));
  }

  // 一覧を取ってからモデルを尋ねる。done は打った文字列（空もある）。
  void askModel(ai::Provider p, std::function<void(const std::wstring&)> done) {
    const std::wstring pn = ai::providerName(p);
    const std::wstring cur = settings_.model(p);
    ed_.message(pn + L" のモデルの一覧を取得中…");
    auto self = weak_from_this();
    auto ask = [self, pn, cur, done](bool ok, std::vector<std::wstring> models, std::wstring error) {
      auto a = self.lock();
      if (!a) return;
      Editor& ed = a->ed_;
      ed.dirty = true;
      if (ed.minibufferActive()) return;  // 一覧を待つあいだに別のミニバッファが開いていたら尋ねない
      MinibufferRequest r;
      std::wstring note;
      if (ok && !models.empty()) {
        note = L"・" + std::to_wstring(models.size()) + L" 件から TAB で";
        r.complete = Editor::listCompleter(models);
      }
      r.prompt = L"Model for " + pn + note + L" (default " + (cur.empty() ? std::wstring(L"最初のモデル") : cur) + L")" +
                 (pn == L"apple" ? kAppleHint : L"") + L": ";
      r.history = L"llm-model";
      r.done = [done](const std::wstring& input) { done(trimW(input)); };
      ed.read(std::move(r));
      if (!ok) ed.message(L"一覧を取れません（" + error + L"）。名前を打ってください");
    };
    if (ai::needsKey(p) && !llm_.apiKey(p)) {
      ask(false, {}, ai::LLMClient::missingKeyMessage(p));
      return;
    }
    llm_.listModels(p, ask);
  }

  void askModelForCurrent(std::function<void(const std::wstring&)> done) {
    settings_.load();
    askModel(settings_.provider(), std::move(done));
  }

  void setApiKeyInteractively() {
    auto self = weak_from_this();
    askProvider(L"API key for", [self](ai::Provider p) {
      auto a = self.lock();
      if (!a) return;
      const std::wstring pn = ai::providerName(p);
      if (!ai::needsKey(p)) {
        a->ed_.message(pn + L" に API キーは要りません");
        return;
      }
      MinibufferRequest r;
      r.prompt = L"API key for " + pn + L"（空で削除）: ";
      r.secret = true;
      r.done = [self, pn](const std::wstring& input) {
        auto b = self.lock();
        if (!b) return;
        const std::wstring key = trimW(input);
        const bool ok = key.empty() ? b->secrets_.erase(pn) : b->secrets_.write(pn, nem::wideToUtf8(key));
        b->ed_.message(ok ? pn + L" の API キーを資格情報マネージャーに" + (key.empty() ? L"削除" : L"保存") + L"しました"
                          : std::wstring(L"資格情報マネージャーに保存できませんでした"));
      };
      a->ed_.read(std::move(r));
    });
  }

 private:
  void step(const std::shared_ptr<Run>& run) {
    if (!run->running || run != run_) return;
    const long long max = ed_.optionInt(L"ai-max-steps", 40);
    if (run->steps >= max) {
      finish(run, false, L"手数の上限（ai-max-steps = " + std::to_wstring(max) + L"）に達しました");
      return;
    }
    ++run->steps;
    const ai::Json body = ai::buildAgentBody(run->provider, run->model, run->system, run->messages, run->tools);
    auto self = weak_from_this();
    agentLlm_.agentRequest(run->provider, run->model, body, [self, run](ai::JsonResult r) {
      auto a = self.lock();
      if (!a || !run->running || run != a->run_) return;  // 止めた後の応答は捨てる
      a->ed_.dirty = true;
      if (!r.ok) {
        a->finish(run, false, nem::utf8ToWide(r.error));
        return;
      }
      ai::AgentTurn t = ai::parseAgentResponse(run->provider, r.value, run->steps);
      if (t.refused) {
        a->finish(run, false, L"応答が拒否されました");
        return;
      }
      const std::wstring text = trimW(t.text);
      if (!text.empty()) a->appendLog(text + L"\n\n");
      run->messages.push_back(t.assistantMessage);
      if (t.calls.empty()) {
        a->finish(run, true, L"");
        return;
      }
      run->turn = std::move(t);
      run->anthropicResults.clear();
      a->executeTools(run, 0);
    });
  }

  void deliver(const std::shared_ptr<Run>& run, std::size_t index, bool ok, std::wstring text) {
    if (!run->running || run != run_) return;
    if (longerThan(text, 8000))
      text = cut(text, 8000) + L"…（" + std::to_wstring(text::graphemeCount(text)) + L" 文字のうち 8000 文字）";
    std::wstring shown = longerThan(text, 1200) ? cut(text, 1200) + L"…" : text;
    appendLog(std::wstring(ok ? L"→ " : L"**失敗**: ") + L"\n```\n" + shown + L"\n```\n\n");
    const ai::ToolCall& call = run->turn.calls[index];
    ai::Json m = ai::toolResultMessage(run->provider, call, text, !ok);
    if (run->provider == ai::Provider::Anthropic) run->anthropicResults.push_back(std::move(m));
    else run->messages.push_back(std::move(m));
    // 次のツールは中核の列に積む（打鍵と C-g が間に入れる）
    auto self = weak_from_this();
    ed_.post([self, run, index] {
      if (auto a = self.lock()) a->executeTools(run, index + 1);
    });
  }

  void executeTools(const std::shared_ptr<Run>& run, std::size_t index) {
    if (!run->running || run != run_) return;
    if (index >= run->turn.calls.size()) {
      if (run->provider == ai::Provider::Anthropic) run->messages.push_back(ai::anthropicToolResultsMessage(run->anthropicResults));
      run->anthropicResults.clear();
      step(run);
      return;
    }
    const ai::ToolCall call = run->turn.calls[index];
    const ai::Json argsJson = call.args.isObject() ? call.args : ai::Json::obj();
    ++run->toolCalls;
    std::wstring shownArgs = nem::utf8ToWide(argsJson.dump());
    if (longerThan(shownArgs, 600)) shownArgs = cut(shownArgs, 600) + L"…";
    appendLog(L"### " + std::to_wstring(run->toolCalls) + L". `" + call.name + L"`\n\n```json\n" + shownArgs + L"\n```\n\n");

    const std::wstring& name = call.name;
    const auto& never = nem::RemoteServer::neverCommands();
    std::wstring refused = never.count(name) ? name : L"";
    if (name == L"call-command")
      if (const ai::Json* in = argsJson.get("name"); in && in->isString() && never.count(nem::utf8ToWide(in->s)))
        refused = nem::utf8ToWide(in->s);
    if (!refused.empty()) {
      deliver(run, index, false, L"ERROR: " + refused + L" は AI のツールからは呼べません");
      return;
    }
    if (!run->toolNames.count(name)) {
      deliver(run, index, false, L"ERROR: " + name + L" はツールにありません（call-command で名前を指定して呼べます）");
      return;
    }
    std::optional<Value> args = argsJson.integersOnly() ? ai::toValue(argsJson) : std::nullopt;
    if (!args) {
      deliver(run, index, false, L"ERROR: 引数が読めません（数は整数だけ）: " + nem::utf8ToWide(argsJson.dump()));
      return;
    }
    if (name == L"sleep-for") {  // エディタを止めずに待つ
      long long sec = 1;
      if (const Value* s = args->get(L"seconds"); s && s->isInt()) sec = s->i;
      sec = std::clamp<long long>(sec, 0, 10);
      auto self = weak_from_this();
      ed_.setTimer(std::chrono::milliseconds(sec * 1000), [self, run, index] {
        if (auto a = self.lock()) {
          a->ed_.dirty = true;
          a->deliver(run, index, true, L"ok");
        }
      });
      return;
    }
    bool ok = true;
    bool deferred = false;
    std::wstring text;
    try {
      // 値が後で届くコマンド（pattern つきの grep。S-29）は、打鍵を止めずに終わりを待ち、届いたら次へ進む
      auto self = weak_from_this();
      deferred = ed_.callAsync(name, *args, [self, run, index](bool done_ok, Value v, std::wstring error) {
        if (auto a = self.lock()) a->deliver(run, index, done_ok, done_ok ? nem::remoteResultText(v) : L"ERROR: " + error);
      });
      if (!deferred) text = nem::remoteResultText(ed_.call(name, *args));
    } catch (const NemError& e) {
      ok = false;
      text = L"ERROR: " + e.message;
    } catch (const std::exception& e) {
      ok = false;
      text = L"ERROR: " + nem::utf8ToWide(e.what());
    }
    if (deferred && ok) return;  // 値は後で届く
    deliver(run, index, ok, std::move(text));
  }

  void finish(const std::shared_ptr<Run>& run, bool completed, const std::wstring& reason) {
    if (!run->running) return;
    run->running = false;
    appendLog(completed ? L"---\n**完了**（ツールの呼び出し " + std::to_wstring(run->toolCalls) + L" 回）\n"
                        : L"---\n**止まりました**: " + reason + L"\n");
    ed_.message(completed ? std::wstring(L"AI: 完了しました（*AI* に経過）") : L"AI: " + reason);
    if (ed_.platform.notify && (completed || reason != L"止めました"))  // 役 R。自分で止めた時は出さない
      ed_.platform.notify(L"AI", completed ? std::wstring(L"完了しました") : std::wstring(L"止まりました"));
  }

  Editor& ed_;
  std::shared_ptr<Gate> gate_;
  ai::LLMSettings settings_;
  ai::Secrets secrets_;
  ai::Http http_;
  ai::LLMClient llm_;
  ai::Http agentHttp_;  // M-x ai の要求だけ（ai-stop で止めるのはこちら）
  ai::LLMClient agentLlm_;
  std::shared_ptr<Run> run_;
};

}  // namespace

void registerAiCommands(Editor& ed) {
  auto a = std::make_shared<Assistant>(ed);
  ed.onShutdown.push_back([a] { a->shutdown(); });
  // 引数の宣言・doc・remote は registry.json から登録済み。ここでは本体と、対話の引数の集め方を入れる。
  ed.implement(L"llm", [a](const CallContext& c) {
    a->replaceRegion(c.string(L"provider"));
    return Value::null();
  }).modifying = false;  // 読み取り専用の検査は領域の検査の後に本体で（§4.1 の順）

  {
    Command& c = ed.implement(L"llm-select-provider", [a](const CallContext& ctx) {
      std::optional<std::wstring> model;
      if (ctx.has(L"model")) model = ctx.string(L"model");
      return Value::string(a->selectProvider(ctx.string(L"provider"), model));
    });
    c.collect = [a](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
      if (args.get(L"provider")) {
        proceed(args);
        return;
      }
      auto pr = proceed;
      a->askProvider(L"LLM provider", [a = std::weak_ptr<Assistant>(a), pr](nem::assist::Provider p) {
        auto s = a.lock();
        if (!s) return;
        // 切り替えるのはモデルまで選び終えたとき（C-g でやめたら変えない）
        s->askModel(p, [p, pr](const std::wstring& m) {
          Value out = Value::obj({{L"provider", Value::string(nem::assist::providerName(p))}});
          if (!m.empty()) out.set(L"model", Value::string(m));
          pr(std::move(out));
        });
      });
    };
  }
  {
    Command& c = ed.implement(L"llm-set-model", [a](const CallContext& ctx) { return Value::string(a->setModel(ctx.string(L"model"))); });
    Editor* e = &ed;
    c.collect = [a, e](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
      if (args.get(L"model")) {
        proceed(args);
        return;
      }
      auto pr = proceed;
      a->askModelForCurrent([e, pr](const std::wstring& m) {
        if (m.empty()) {
          e->message(L"モデルは今のまま");  // 対話の空の答えは変えない
          return;
        }
        pr(Value::obj({{L"model", Value::string(m)}}));
      });
    };
  }
  ed.implement(L"llm-list-models", [a](const CallContext&) {
    a->listModelsToBuffer();
    return Value::null();
  });
  ed.implement(L"llm-set-api-key", [a](const CallContext&) {
    a->setApiKeyInteractively();
    return Value::null();
  });
  {
    Command& c = ed.implement(L"ai", [a](const CallContext& ctx) {
      a->start(ctx.string(L"task"), ctx.string(L"provider"), ctx.string(L"model"), ctx.string(L"preset"));
      return Value::boolean(true);
    });
    c.collect = ed.askString(L"task", [] {
      MinibufferRequest r;
      r.prompt = L"AI task: ";
      r.history = L"ai";
      return r;
    });
  }
  ed.implement(L"ai-stop", [a](const CallContext&) {
    a->stop();
    return Value::null();
  });
  ed.implement(L"ai-status", [a](const CallContext&) { return a->status(); });

  // C-g（keyboard-quit）は走っている ai も止める（§5.1）
  if (Command* kq = ed.commands().findMutable(L"keyboard-quit"); kq && kq->body) {
    auto orig = kq->body;
    kq->body = [a, orig](const CallContext& ctx) {
      if (a->running()) a->stop();
      return orig(ctx);
    };
  }
}

}  // namespace nem::core
