// NemAssist: M-x llm・siri・llm-*・ai・ai-stop・ai-status（ai.md §4〜§7）。
//   Win32 の窓・描画に依存しない。時刻だけ OS の GetLocalTime を使う。
#include "NemAssist/Agent.h"
#include "NemAssist/ExternalAI.h"

#include <algorithm>
#include <set>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace nem::assist {

namespace {

std::wstring u2w(const std::string& s) { return nem::utf8ToWide(s); }

std::wstring trimW(const std::wstring& s) {
    size_t b = 0, e = s.size();
    while (b < e && iswspace(s[b])) ++b;
    while (e > b && iswspace(s[e - 1])) --e;
    return s.substr(b, e - b);
}

// 先頭 n 単位で切る（サロゲートの上位で切れたら 1 つ戻す）。
std::wstring cut(const std::wstring& s, size_t n) {
    if (s.size() <= n) return s;
    size_t k = n;
    if (k > 0 && s[k - 1] >= 0xD800 && s[k - 1] <= 0xDBFF) --k;
    return s.substr(0, k);
}

std::wstring joinW(const std::vector<std::wstring>& v, const std::wstring& sep) {
    std::wstring out;
    for (size_t i = 0; i < v.size(); ++i) { if (i) out += sep; out += v[i]; }
    return out;
}

std::wstring replaceAll(std::wstring s, const std::wstring& from, const std::wstring& to) {
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::wstring::npos) { s.replace(pos, from.size(), to); pos += to.size(); }
    return s;
}

const wchar_t* kLlmSystem =
    L"あなたはテキストエディタに組み込まれたアシスタントです。利用者が渡したテキストに応答してください。\n"
    L"応答は、エディタ上でそのテキストと置き換えられます。前置き・説明・引用符を付けず、置き換える本文だけを返してください。";

} // namespace

// ---- 結果の文字列・never・*AI* の書式 ----

std::wstring toolResultText(const nem::Value& v) {
    if (v.isString()) return v.s;
    if (v.isNull()) return L"ok";
    if (v.isBool()) return v.b ? L"true" : L"false";
    return v.jsonString();
}

std::wstring truncateToolResult(const std::wstring& s, size_t limit) {
    if (s.size() <= limit) return s;
    return cut(s, limit) + L"…（" + std::to_wstring(s.size()) + L" 文字のうち " + std::to_wstring(limit) + L" 文字）";
}

bool isNeverCommand(const std::wstring& name) {
    return name == L"save-buffers-kill-terminal" || name == L"llm-set-api-key" ||
           name == L"ui-key-event" || name == L"ui-mouse-event";
}

std::wstring aiHeading(const std::wstring& label, const std::wstring& preset, size_t toolCount, const std::wstring& hhmmss,
                       const std::wstring& task) {
    return L"\n# AI（" + label + L"・組 " + preset + L"・ツール " + std::to_wstring(toolCount) + L" 個）" + hhmmss +
           L"\n\n> " + replaceAll(task, L"\n", L"\n> ") + L"\n\n";
}

std::wstring aiToolCallBlock(int index, const std::wstring& name, const std::wstring& argsJson) {
    std::wstring shown = argsJson;
    if (shown.size() > 600) shown = cut(shown, 600) + L"…";
    return L"### " + std::to_wstring(index) + L". `" + name + L"`\n\n```json\n" + shown + L"\n```\n\n";
}

std::wstring aiToolResultBlock(bool ok, const std::wstring& result) {
    std::wstring shown = result;
    if (shown.size() > 1200) shown = cut(shown, 1200) + L"…";
    return std::wstring(ok ? L"→ " : L"**失敗**: ") + L"\n```\n" + shown + L"\n```\n\n";
}

std::wstring aiEnding(bool completed, int toolCalls, const std::wstring& reason) {
    if (completed) return L"---\n**完了**（ツールの呼び出し " + std::to_wstring(toolCalls) + L" 回）\n";
    return L"---\n**止まりました**: " + reason + L"\n";
}

AIPreset fallbackPreset() {
    AIPreset p;
    p.name = L"default";
    p.doc = L"JS が無いときの組";
    p.tools = {L"find-file", L"save-buffer", L"buffer-lines", L"search-lines", L"apply-patch",
               L"replace-text", L"insert", L"erase-buffer", L"shell-command", L"load-file", L"call-command"};
    p.system = [](const std::wstring& cwd, const std::wstring&) {
        return L"You are an agent inside the nem editor. Act only through the tools (editor commands). "
               L"Read files partially with buffer-lines/search-lines and edit with apply-patch or replace-text. "
               L"Current directory: " + cwd + L". Reply with a short Japanese summary when done.";
    };
    return p;
}

// ---- Assistant ----

struct Assistant::Run {
    Provider provider = Provider::Ollama;
    std::wstring model;
    std::wstring label;          // <提供元>:<モデル>
    std::wstring presetName;
    std::wstring system;
    std::wstring task;
    std::vector<Json> messages;
    std::vector<Json> tools;
    std::set<std::wstring> toolNames;
    int steps = 0;
    int toolCalls = 0;
    bool running = true;
    AgentTurn turn;
    std::vector<Json> anthropicResults;
};

Assistant::Assistant(nem::Editor& ed, nem::OptionRegistry* opts, LLMClient& llm, AssistHost host)
    : ed_(ed), opts_(opts), llm_(llm), host_(std::move(host)), alive_(std::make_shared<bool>(true)) {}

Assistant::~Assistant() { *alive_ = false; }

std::wstring Assistant::now() const {
    if (host_.clock) return host_.clock();
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t buf[16];
    swprintf_s(buf, L"%02u:%02u:%02u", t.wHour, t.wMinute, t.wSecond);
    return buf;
}

long long Assistant::maxSteps() const {
    if (opts_) {
        nem::Value v = opts_->value(L"ai-max-steps", ed_.currentBufferId());
        if (v.isInt()) return v.i;
    }
    return 40;
}

std::wstring Assistant::presetOption() const {
    if (opts_) {
        nem::Value v = opts_->value(L"ai-preset", ed_.currentBufferId());
        if (v.isString() && !v.s.empty()) return v.s;
    }
    return L"default";
}

std::wstring Assistant::warnNoKey(Provider p) const {
    return (needsKey(p) && !llm_.apiKey(p)) ? L"（API キー未設定: M-x llm-set-api-key）" : L"";
}

std::optional<AIPreset> Assistant::findPreset(const std::wstring& name, std::wstring* error) const {
    if (presets.find) {
        if (auto p = presets.find(name)) return p;
    }
    if (name == L"default") return fallbackPreset();
    std::vector<std::wstring> names;
    if (presets.names) names = presets.names();
    if (names.empty()) names = {L"default"};
    if (error) *error = L"AI の組がありません: " + name + L"（" + joinW(names, L"・") + L"）";
    return std::nullopt;
}

void Assistant::appendToAILog(const std::wstring& text) {
    nem::Buffer& b = ed_.getOrCreateBuffer(L"*AI*");
    b.append(text);          // 読み取り専用の見張りは登録簿の層。ここは直接書く
    b.setModified(false);
    b.clearUndo();
    b.setPoint(b.size());
    b.setReadOnly(true);
}

bool Assistant::agentRunning() const { return run_ && run_->running; }
int Assistant::agentSteps() const { return run_ ? run_->steps : 0; }

nem::Value Assistant::agentStatus() const {
    nem::Value v = nem::Value::obj();
    if (!run_) { v.set(L"running", nem::Value::boolean(false)); return v; }
    v.set(L"running", nem::Value::boolean(run_->running));
    v.set(L"steps", nem::Value::integer(run_->steps));
    v.set(L"provider", nem::Value::string(providerName(run_->provider)));
    v.set(L"model", nem::Value::string(run_->model));
    return v;
}

void Assistant::startAgent(const std::wstring& task, const std::optional<std::wstring>& provider,
                           const std::optional<std::wstring>& model, const std::optional<std::wstring>& preset) {
    // 1
    if (agentRunning()) throw nem::NemError(L"AI が走っています（M-x ai-stop で止める）");
    // 2
    if (trimW(task).empty()) throw nem::NemError(L"やってほしいことが空です");
    // 3
    Provider p = llm_.settings().provider();
    if (provider && !provider->empty()) {
        auto pp = providerFromName(*provider);
        if (!pp) throw nem::NemError(L"提供元が読めません: " + *provider);
        p = *pp;
    }
    // 4
    if (!supportsToolCalls(p)) {
        throw nem::NemError(L"未実装: " + providerName(p) +
                            L" のツールコール（M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ）");
    }
    // 5
    if (needsKey(p) && !llm_.apiKey(p)) throw nem::NemError(L"API キーが未設定です（M-x llm-set-api-key）");
    // 6
    std::wstring m = (model && !trimW(*model).empty()) ? trimW(*model) : llm_.settings().model(p);
    // 7
    std::wstring presetName = (preset && !preset->empty()) ? *preset : presetOption();
    std::wstring err;
    auto pr = findPreset(presetName, &err);
    if (!pr) throw nem::NemError(err);

    auto run = std::make_shared<Run>();
    run->provider = p;
    run->model = m;
    run->label = providerName(p) + L":" + m;
    run->presetName = pr->name.empty() ? presetName : pr->name;
    run->task = task;

    // 8: 登録簿にあって実装済みのものだけ（never は外す）
    for (const auto& name : pr->tools) {
        if (run->toolNames.count(name)) continue;
        if (isNeverCommand(name)) continue;
        const nem::Command* c = ed_.registry.find(name);
        if (!c || !c->implemented) continue;
        run->toolNames.insert(name);
        run->tools.push_back(toolDefinition(p, toJson(ed_.registry.commandSchema(*c))));
    }
    // 9
    run->system = pr->system ? pr->system(ed_.currentBuffer().defaultDirectory(), ed_.currentBuffer().name()) : L"";
    run->messages = initialMessages(p, run->system, task);

    run_ = run;
    appendToAILog(aiHeading(run->label, run->presetName, run->toolNames.size(), now(), task));
    if (host_.displayBuffer) host_.displayBuffer(L"*AI*");
    ed_.echo(L"AI: " + run->label + L" で始めました（C-g で止める）");
    stepAgent(run);
}

void Assistant::stepAgent(const std::shared_ptr<Run>& run) {
    if (!run->running || run != run_) return;
    if (run->steps >= maxSteps()) {
        finishAgent(run, false, L"手数の上限（ai-max-steps = " + std::to_wstring(maxSteps()) + L"）に達しました");
        return;
    }
    ++run->steps;
    Json body = buildAgentBody(run->provider, run->model, run->system, run->messages, run->tools);
    std::weak_ptr<bool> alive = alive_;
    llm_.agentRequest(run->provider, run->model, body, [this, alive, run](JsonResult r) {
        auto a = alive.lock();
        if (!a || !*a) return;
        if (!run->running || run != run_) return; // 止めたあとの応答は捨てる
        if (!r.ok) { finishAgent(run, false, explainProviderError(run->provider, u2w(r.error), llm_.settings().ollamaHost())); return; }
        AgentTurn t = parseAgentResponse(run->provider, r.value, run->steps);
        if (t.refused) { finishAgent(run, false, L"応答が拒否されました"); return; }
        std::wstring text = trimW(t.text);
        if (!text.empty()) appendToAILog(text + L"\n\n");
        run->messages.push_back(t.assistantMessage);
        if (t.calls.empty()) { finishAgent(run, true, L""); return; }
        run->turn = std::move(t);
        run->anthropicResults.clear();
        executeTools(run, 0);
    });
}

void Assistant::executeTools(const std::shared_ptr<Run>& run, size_t index) {
    if (!run->running || run != run_) return;
    if (index >= run->turn.calls.size()) {
        if (run->provider == Provider::Anthropic) run->messages.push_back(anthropicToolResultsMessage(run->anthropicResults));
        run->anthropicResults.clear();
        stepAgent(run);
        return;
    }
    const ToolCall call = run->turn.calls[index];
    const Json argsJson = call.args.isObject() ? call.args : Json::obj();
    ++run->toolCalls;
    appendToAILog(aiToolCallBlock(run->toolCalls, call.name, u2w(argsJson.dump())));

    std::weak_ptr<bool> alive = alive_;
    auto deliver = [this, alive, run, index, call](bool ok, std::wstring text) {
        auto a = alive.lock();
        if (!a || !*a) return;
        if (!run->running || run != run_) return;
        text = truncateToolResult(text);
        appendToAILog(aiToolResultBlock(ok, text));
        Json m = toolResultMessage(run->provider, call, text, !ok);
        if (run->provider == Provider::Anthropic) run->anthropicResults.push_back(std::move(m));
        else run->messages.push_back(std::move(m));
        executeTools(run, index + 1);
    };

    const std::wstring& name = call.name;
    // never（call-command で包んだ中の name にも当てる）
    if (isNeverCommand(name)) { deliver(false, L"ERROR: " + name + L" は AI のツールからは呼べません"); return; }
    if (name == L"call-command") {
        if (const Json* inner = argsJson.get("name"); inner && inner->isString()) {
            std::wstring in = u2w(inner->s);
            if (isNeverCommand(in)) { deliver(false, L"ERROR: " + in + L" は AI のツールからは呼べません"); return; }
        }
    }
    if (!run->toolNames.count(name)) {
        deliver(false, L"ERROR: " + name + L" はツールにありません（call-command で名前を指定して呼べます）");
        return;
    }
    // 引数を nem の値へ（整数だけ）
    std::optional<nem::Value> args = argsJson.integersOnly() ? toValue(argsJson) : std::nullopt;
    if (!args) {
        deliver(false, L"ERROR: 引数が読めません（数は整数だけ）: " + u2w(argsJson.dump()));
        return;
    }
    // sleep-for: エディタを止めずに待つ
    if (name == L"sleep-for") {
        long long sec = 1;
        if (const nem::Value* s = args->get(L"seconds"); s && s->isInt()) sec = s->i;
        sec = std::max<long long>(0, std::min<long long>(10, sec));
        if (host_.setTimer) host_.setTimer(static_cast<unsigned>(sec * 1000), [deliver]() { deliver(true, L"ok"); });
        else deliver(true, L"ok");
        return;
    }
    bool ok = true;
    std::wstring text;
    try {
        text = toolResultText(ed_.registry.call(name, *args));
    } catch (const nem::NemError& e) {
        ok = false;
        text = L"ERROR: " + e.message;
    } catch (const std::exception& e) {
        ok = false;
        text = L"ERROR: " + u2w(e.what());
    }
    deliver(ok, std::move(text));
}

void Assistant::finishAgent(const std::shared_ptr<Run>& run, bool completed, const std::wstring& reason) {
    if (!run->running) return;
    run->running = false;
    appendToAILog(aiEnding(completed, run->toolCalls, reason));
    ed_.echo(completed ? L"AI: 完了しました（*AI* に経過）" : L"AI: " + reason);
    if (onAgentFinished) {
        auto f = onAgentFinished;
        f();
    }
}

void Assistant::stopAgent() {
    if (!agentRunning()) throw nem::NemError(L"走っている AI はありません");
    ++generation_;
    llm_.http().cancelAll();
    finishAgent(run_, false, L"止めました");
}

bool Assistant::stopIfRunning() {
    if (!agentRunning()) return false;
    stopAgent();
    return true;
}

// ---- llm（§4.1） ----

void Assistant::replaceRegionWithLLM(Provider p) {
    nem::Buffer& b = ed_.currentBuffer();
    auto mk = b.mark();
    if (!mk || *mk == b.point()) throw nem::NemError(L"The mark is not set now, so there is no region");
    if (b.readOnly()) throw nem::NemError(L"Buffer is read-only: " + b.name());
    const long long start = std::min(*mk, b.point());
    const long long end = std::max(*mk, b.point());
    const std::wstring text = b.substring(start, end);
    auto startMarker = b.makeMarker(start, false);
    auto endMarker = b.makeMarker(end, true);   // 終わりの目印は挿入で進む
    b.markActive = false;
    const std::wstring bufName = b.name();
    const std::wstring model = llm_.settings().model(p);
    const std::wstring label = providerLabel(p, model);
    ed_.echo(label + L" に問い合わせ中…");
    ++llmGeneration_;

    std::weak_ptr<bool> alive = alive_;
    llm_.complete(p, model, kLlmSystem, text, [this, alive, p, bufName, label, startMarker, endMarker](TextResult r) {
        auto a = alive.lock();
        if (!a || !*a) return;
        if (!r.ok) { ed_.echo(label + L": " + explainProviderError(p, r.error, llm_.settings().ollamaHost())); return; }
        nem::Buffer* tb = ed_.findBuffer(bufName);
        if (!tb) { ed_.echo(label + L": バッファが閉じられました（" + bufName + L"）"); return; }
        if (tb->readOnly()) { ed_.echo(label + L": Buffer is read-only: " + bufName); return; }
        const long long s = startMarker->position;
        const long long e = std::max(s, endMarker->position);
        const long long pt = tb->point();
        const bool pointInside = pt >= s && pt <= e;
        tb->undoBoundary();
        tb->deleteRange(s, e);
        tb->insert(s, r.text);
        tb->undoBoundary();
        if (pointInside) tb->setPoint(s + static_cast<long long>(nem::graphemeCount(r.text)));
        ed_.echo(label + L": 置き換えました（C-/ で元に戻す）");
    });
}

// ---- 設定の操作（§4.2〜§4.5） ----

std::wstring Assistant::selectProvider(const std::wstring& provider, const std::optional<std::wstring>& model) {
    auto p = providerFromName(trimW(provider));
    if (!p) throw nem::NemError(L"知らない提供元: " + provider);
    llm_.settings().setProvider(*p);
    if (model && !trimW(*model).empty()) llm_.settings().setModel(*p, trimW(*model)); // 省略なら触れない
    llm_.settings().save();
    const std::wstring label = providerLabel(*p, llm_.settings().model(*p));
    std::wstring warn = warnNoKey(*p);
    ed_.echo(L"LLM: " + label + (warn.empty() ? L"" : L" " + warn));
    return label;
}

std::wstring Assistant::setModel(const std::wstring& model) {
    const Provider p = llm_.settings().provider();
    llm_.settings().setModel(p, trimW(model)); // 空なら設定を消して既定へ
    llm_.settings().save();
    const std::wstring label = providerLabel(p, llm_.settings().model(p));
    std::wstring warn = warnNoKey(p);
    ed_.echo(L"LLM: " + label + (warn.empty() ? L"" : L" " + warn));
    return label;
}

void Assistant::listModelsToBuffer() {
    const Provider p = llm_.settings().provider();
    const std::wstring pn = providerName(p);
    ed_.echo(pn + L" のモデルを取得中…");
    std::weak_ptr<bool> alive = alive_;
    llm_.listModels(p, [this, alive, p, pn](bool ok, std::vector<std::wstring> models, std::wstring error) {
        auto a = alive.lock();
        if (!a || !*a) return;
        if (!ok) { ed_.echo(pn + L": " + explainProviderError(p, error, llm_.settings().ollamaHost())); return; }
        nem::Buffer& b = ed_.getOrCreateBuffer(L"*LLM Models*");
        std::wstring body = L"# " + pn + L" のモデル（M-x llm-set-model で選ぶ）\n";
        for (const auto& m : models) body += m + L"\n";
        b.setText(body);
        b.setModified(false);
        if (host_.displayBuffer) host_.displayBuffer(L"*LLM Models*");
        ed_.echo(std::to_wstring(models.size()) + L" 件");
    });
}

void Assistant::askProvider(const std::wstring& prompt, const std::function<void(Provider)>& done) {
    if (!host_.readString) throw nem::NemError(L"対話では集められません（ミニバッファがありません）");
    const Provider cur = llm_.settings().provider();
    std::weak_ptr<bool> alive = alive_;
    auto d = done;
    if (ed_.askString.started) {
        nem::AskOptions asking;
        asking.candidates = providerNames();
        asking.requireMatch = true;
        ed_.askString.started(L"llm-provider", asking);
    }
    host_.readString(prompt + L" (default " + providerName(cur) + L"): ", providerNames(), true, L"llm-provider",
                     [this, alive, cur, d](std::optional<std::wstring> ans) {
                         auto a = alive.lock();
                         if (!a || !*a || !ans) return;
                         if (ed_.askString.answered) ed_.askString.answered(L"llm-provider", *ans);
                         std::wstring t = trimW(*ans);
                         if (t.empty()) { d(cur); return; }
                         auto p = providerFromName(t);
                         if (!p) { ed_.echo(L"知らない提供元: " + t); return; }
                         d(*p);
                     });
}

void Assistant::askModelThenProceed(Provider p, const std::function<void(std::optional<std::wstring>)>& done) {
    if (!host_.readString) throw nem::NemError(L"対話では集められません（ミニバッファがありません）");
    const std::wstring pn = providerName(p);
    const std::wstring cur = llm_.settings().model(p);
    std::weak_ptr<bool> alive = alive_;
    auto d = done;
    ed_.echo(pn + L" のモデルの一覧を取得中…");
    llm_.listModels(p, [this, alive, p, pn, cur, d](bool ok, std::vector<std::wstring> models, std::wstring error) {
        auto a = alive.lock();
        if (!a || !*a) return;
        // 一覧を待つあいだに別のミニバッファが開いていたら尋ねない
        if (host_.minibufferBusy && host_.minibufferBusy()) return;
        std::wstring note;
        if (!ok) {
            ed_.echo(L"一覧を取れません（" + error + L"）。名前を打ってください");
            models.clear();
        } else if (!models.empty()) {
            note = L"・" + std::to_wstring(models.size()) + L" 件から TAB で";
        }
        if (ed_.askString.started) {
            nem::AskOptions asking;
            asking.candidates = models;
            ed_.askString.started(L"llm-model", asking);
        }
        host_.readString(L"Model for " + pn + note + L" (default " + (cur.empty() ? std::wstring(L"最初のモデル") : cur) + L"): ",
                         models, false, L"llm-model",
                         [this, alive, d](std::optional<std::wstring> ans) {
                             auto a2 = alive.lock();
                             if (!a2 || !*a2) return;
                             if (!ans) { d(std::nullopt); return; }
                             if (ed_.askString.answered) ed_.askString.answered(L"llm-model", *ans);
                             d(trimW(*ans));
                         });
    });
}

// ---- コマンドの登録 ----

void Assistant::install() {
    nem::CommandRegistry& reg = ed_.registry;
    using nem::Command;
    using nem::Param;
    using nem::Value;

    // llm
    {
        Command c;
        c.name = L"llm";
        c.doc = L"領域を選んだ LLM に渡し、応答で置き換える";
        c.returnType = L"null";
        c.recordable = true;
        c.remote = L"write";
        c.modifying = true;
        c.implemented = true;
        c.body = [this](const nem::CallContext&) {
            replaceRegionWithLLM(llm_.settings().provider());
            return Value::null();
        };
        reg.define(std::move(c));
    }
    // siri（W-7: Windows には端末内モデルの口が無い。未実装）
    reg.defineUnimplemented(L"siri", L"領域を Apple Intelligence（端末内モデル）に渡し、応答で置き換える");
    reg.setRemote(L"siri", L"write");
    reg.setModifying(L"siri", true);

    // llm-select-provider
    {
        Command c;
        c.name = L"llm-select-provider";
        c.doc = L"M-x llm・M-x ai で使う LLM の提供元を選び、続けてモデルを選ぶ（どちらも TAB で補完）";
        c.params = {Param::requiredString(L"provider", L"提供元（apple・ollama・anthropic・openai・gemini・grok）"),
                    Param::optional(L"model", L"string", L"モデル（省略で今のもの）")};
        c.returnType = L"string";
        c.returns = L"提供元とモデルの表示";
        c.recordable = false;
        c.interactive = true;
        c.remote = L"write";
        c.implemented = true;
        c.collect = [this](const std::optional<long long>&, Value, const std::function<void(Value)>& proceed) {
            auto pr = proceed;
            askProvider(L"LLM provider", [this, pr](Provider p) {
                // 切り替えるのはモデルまで選び終えたとき（C-g でやめたら変えない）
                askModelThenProceed(p, [p, pr](std::optional<std::wstring> m) {
                    if (!m) return;
                    Value args = Value::obj();
                    args.set(L"provider", Value::string(providerName(p)));
                    if (!m->empty()) args.set(L"model", Value::string(*m)); // 空の答えはモデルに触れない
                    pr(std::move(args));
                });
            });
        };
        c.body = [this](const nem::CallContext& ctx) {
            std::optional<std::wstring> model;
            if (ctx.has(L"model")) model = ctx.string(L"model");
            return Value::string(selectProvider(ctx.string(L"provider"), model));
        };
        reg.define(std::move(c));
    }
    // llm-set-model
    {
        Command c;
        c.name = L"llm-set-model";
        c.doc = L"選んでいる LLM のモデルを変える（提供元にあるモデルを TAB で補完）";
        c.params = {Param::requiredString(L"model", L"モデル（空で既定に戻す）")};
        c.returnType = L"string";
        c.returns = L"提供元とモデルの表示";
        c.recordable = false;
        c.interactive = true;
        c.remote = L"write";
        c.implemented = true;
        c.collect = [this](const std::optional<long long>&, Value, const std::function<void(Value)>& proceed) {
            auto pr = proceed;
            askModelThenProceed(llm_.settings().provider(), [this, pr](std::optional<std::wstring> m) {
                if (!m || m->empty()) { ed_.echo(L"モデルは今のまま"); return; } // 空の答えは変えない
                Value args = Value::obj();
                args.set(L"model", Value::string(*m));
                pr(std::move(args));
            });
        };
        c.body = [this](const nem::CallContext& ctx) { return Value::string(setModel(ctx.string(L"model"))); };
        reg.define(std::move(c));
    }
    // llm-list-models
    {
        Command c;
        c.name = L"llm-list-models";
        c.doc = L"選んでいる LLM のモデル一覧をバッファに出す";
        c.returnType = L"null";
        c.recordable = true;
        c.remote = L"write";
        c.implemented = true;
        c.body = [this](const nem::CallContext&) {
            listModelsToBuffer();
            return Value::null();
        };
        reg.define(std::move(c));
    }
    // llm-set-api-key（対話専用・秘密入力・外の口からは呼べない）
    {
        Command c;
        c.name = L"llm-set-api-key";
        c.doc = L"API キーをキーチェーンに保存する（提供元は TAB で補完）";
        c.returnType = L"null";
        c.recordable = true;
        c.remote = L"never";
        c.implemented = true;
        c.body = [this](const nem::CallContext&) {
            if (!host_.readString || !host_.readSecret) throw nem::NemError(L"対話では集められません（ミニバッファがありません）");
            askProvider(L"API key for", [this](Provider p) {
                const std::wstring pn = providerName(p);
                if (!needsKey(p)) { ed_.echo(pn + L" に API キーは要りません"); return; }
                std::weak_ptr<bool> alive = alive_;
                host_.readSecret(L"API key for " + pn + L"（空で削除）: ", [this, alive, p, pn](std::optional<std::wstring> k) {
                    auto a = alive.lock();
                    if (!a || !*a || !k) return;
                    const std::wstring key = trimW(*k);
                    const bool ok = key.empty() ? llm_.secrets().erase(pn) : llm_.secrets().write(pn, nem::wideToUtf8(key));
                    ed_.echo(ok ? pn + L" の API キーを資格情報マネージャーに" + (key.empty() ? L"削除" : L"保存") + L"しました"
                                : std::wstring(L"資格情報マネージャーに保存できませんでした"));
                });
            });
            return Value::null();
        };
        reg.define(std::move(c));
    }
    // ai
    {
        Command c;
        c.name = L"ai";
        c.doc = L"AI にやってほしいことを渡し、nem のコマンドをツールとして呼びながら進めてもらう（経過は *AI*。C-g か M-x ai-stop で止める）";
        c.params = {Param::requiredString(L"task", L"やってほしいこと"),
                    Param::optional(L"provider", L"string", L"提供元（ollama・anthropic・openai・grok。省略で選んでいるもの）"),
                    Param::optional(L"model", L"string", L"モデル（省略で提供元の既定）"),
                    Param::optional(L"preset", L"string", L"組（指示とツール。省略で ai-preset）")};
        c.returnType = L"boolean";
        c.returns = L"始めたか";
        c.recordable = false;
        c.interactive = true;
        c.remote = L"write";
        c.implemented = true;
        c.collect = [this](const std::optional<long long>&, Value seed, const std::function<void(Value)>& proceed) {
            if (!host_.readString) { proceed(seed); return; } // 欠けていれば検査が「引数 task が要ります」
            auto pr = proceed;
            std::weak_ptr<bool> alive = alive_;
            if (ed_.askString.started) ed_.askString.started(L"ai", {});
            host_.readString(L"AI task: ", {}, false, L"ai", [this, alive, pr](std::optional<std::wstring> ans) {
                auto a = alive.lock();
                if (!a || !*a || !ans) return;
                if (ed_.askString.answered) ed_.askString.answered(L"ai", *ans);
                Value args = Value::obj();
                args.set(L"task", Value::string(*ans));
                pr(std::move(args));
            });
        };
        c.body = [this](const nem::CallContext& ctx) {
            auto opt = [&](const wchar_t* k) -> std::optional<std::wstring> {
                if (ctx.has(k)) return ctx.string(k);
                return std::nullopt;
            };
            startAgent(ctx.string(L"task"), opt(L"provider"), opt(L"model"), opt(L"preset"));
            return Value::boolean(true);
        };
        reg.define(std::move(c));
    }
    // ai-stop
    {
        Command c;
        c.name = L"ai-stop";
        c.doc = L"走っている M-x ai を止める";
        c.returnType = L"null";
        c.recordable = false;
        c.remote = L"write";
        c.implemented = true;
        c.body = [this](const nem::CallContext&) {
            stopAgent();
            return Value::null();
        };
        reg.define(std::move(c));
    }
    // ai-status
    {
        Command c;
        c.name = L"ai-status";
        c.doc = L"M-x ai の状態を返す";
        c.returnType = L"object";
        c.returns = L"{running, steps, provider, model}";
        c.recordable = false;
        c.remote = L"read";
        c.implemented = true;
        c.body = [this](const nem::CallContext&) { return agentStatus(); };
        reg.define(std::move(c));
    }

    // 外部ツールの状態の画面（W-28）の AI の行
    registerAssistantToolProbes(ed_, llm_, alive_);

    // C-g（keyboard-quit）が実装済みなら、本体を包んで走っている ai も止める（§5.1）。
    //   未実装のあいだは触らない（中核が keyboard-quit を実装したあとに install を呼ぶ）。
    if (nem::Command* kq = reg.findMutable(L"keyboard-quit"); kq && kq->body) {
        auto orig = kq->body;
        kq->body = [this, orig](const nem::CallContext& ctx) {
            stopIfRunning();
            return orig(ctx);
        };
    }
}

} // namespace nem::assist
