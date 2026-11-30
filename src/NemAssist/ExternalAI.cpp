// NemAssist: 外部ツールの状態の AI の 3 行（W-28）。
#include "NemAssist/ExternalAI.h"

#include "NemCore/ExternalPrograms.h"
#include "NemCore/Persist.h"

#include <algorithm>
#include <cwctype>

namespace nem::assist {

namespace {

constexpr unsigned kProbeTimeoutSeconds = 3;
const wchar_t* const kStatusHint = L"状態は M-x customize-external-tools";

std::wstring lowerCase(std::wstring s) {
    for (auto& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

std::wstring envNameList(Provider p) {
    std::wstring out;
    for (const std::wstring& n : envKeyNames(p)) out += (out.empty() ? L"" : L"・") + n;
    return out;
}

// 鍵がどこにあるか（置き場の名前だけ。値は持ち出さない）。無ければ空。探す順は LLMClient::apiKey と同じ。
std::wstring keySource(LLMClient& llm, Provider p) {
    if (llm.secrets().read(providerName(p))) return L"資格情報マネージャー";
    for (const std::wstring& name : envKeyNames(p))
        if (environmentVariable(name)) return L"環境変数 " + name;
    return L"";
}

std::wstring keyFix(Provider p) {
    return providerName(p) + L" の鍵は M-x llm-set-api-key（資格情報マネージャーに保存）か、環境変数 " + envNameList(p) +
           L" を設定して nem を起こし直す";
}

struct OllamaTarget {
    std::wstring host;   // 接続先（そのまま）
    std::wstring shown;  // 画面に出す形
    bool local = false;  // この PC を指す
    bool readable = false;
};

OllamaTarget ollamaTarget(LLMClient& llm) {
    OllamaTarget t;
    t.host = llm.settings().ollamaHost();
    t.shown = displayUrl(t.host);
    UrlParts parts;
    t.readable = parseUrl(t.host, parts);
    t.local = t.readable && isLoopbackHost(parts.host);
    return t;
}

// ローカルの ollama に GET /api/tags を 1 回送る（本文は送らない・クラウドは呼ばない）行。wanted は有無を見るモデル。
ToolLine connectionLine(LLMClient& llm, const OllamaTarget& target, const std::wstring& wanted) {
    ToolLine line;
    line.label = L"接続";
    if (!target.readable) { line.value = L"接続先の URL が読めないので調べない"; return line; }
    if (!target.local) { line.value = L"この PC の外の接続先なので調べない（何も送らない）"; return line; }
    line.value = L"確認中…（" + target.shown + L" の /api/tags・モデル " + wanted + L"）";
    line.deferred = [transport = llm.http().transport, host = target.host, shown = target.shown, wanted]() -> ToolLater {
        HttpRequest request;
        request.method = L"GET";
        std::wstring base = host;
        while (!base.empty() && base.back() == L'/') base.pop_back();
        request.url = base + L"/api/tags";
        request.timeoutSeconds = kProbeTimeoutSeconds;
        Http http; // この裏の調べだけで使う（M-x ai-stop の中断に巻き込まれない）
        http.transport = transport;
        const JsonResult result = toJsonResult(http.send(request));
        ToolLater later;
        if (!result.ok) {
            const std::wstring why(utf8ToWide(result.error));
            later.value = L"つながらない（" + shown + L"）: " + (why.size() > 160 ? why.substr(0, 160) + L"…" : why);
            later.state = ToolState::Missing;
            later.fixes.push_back(L"ollama を起こす（アプリか ollama serve）。入手先: https://ollama.com/download 。接続先は ~/.nem/llm.json の llm.ollama.host か環境変数 OLLAMA_HOST");
            return later;
        }
        const std::vector<std::wstring> models = parseModelList(Provider::Ollama, result.value);
        later.value = L"つながる（" + shown + L"・モデル " + std::to_wstring(models.size()) + L" 件）";
        if (!wanted.empty()) {
            const bool listed = std::any_of(models.begin(), models.end(), [&](const std::wstring& m) {
                return m == wanted || (wanted.find(L':') == std::wstring::npos && m == wanted + L":latest");
            });
            later.value += L"。モデル " + wanted + (listed ? L" は一覧にある" : L" は一覧に無い");
            if (!listed) {
                later.state = ToolState::Partial;
                later.fixes.push_back(L"ollama pull " + wanted + L" で入れるか、M-x llm-set-model で一覧にあるモデルを選ぶ");
            }
        }
        return later;
    };
    return line;
}

void aiOption(nem::Editor& ed, ToolReport& r, const std::wstring& name) {
    const bool user = ed.options.globalValue(name).has_value();
    r.addOption(name, nem::customizeValueText(ed.options.value(name, nullptr)) + (user ? L"（利用者の値）" : L"（既定）"));
}

ToolReport probeSelected(nem::Editor& ed, LLMClient& llm) {
    ToolReport r;
    const Provider p = llm.settings().provider();
    const std::wstring name = providerName(p);
    const std::wstring model = llm.settings().model(p);
    r.add(L"提供元", name);
    r.add(L"モデル", (model.empty() ? std::wstring(L"（一覧の最初のモデル）") : model) +
                         (llm.settings().hasExplicitModel(p) ? L"（llm.json の値）" : L"（既定）"));
    r.add(L"置き場", llm.settings().path() + L"（M-x llm-select-provider・llm-set-model・llm-set-api-key で変える）");
    r.state = ToolState::Ok;
    if (p == Provider::Apple) {
        r.add(L"llm・ai", L"使えない（Windows には端末内モデルの口が無い）");
        r.state = ToolState::Missing;
        r.fixes.push_back(L"M-x llm-select-provider で ollama・anthropic・openai・gemini・grok を選ぶ（apple は提供元が未設定のときの既定）");
    } else {
        r.add(L"ai（ツール呼び出し）", supportsToolCalls(p) ? L"この提供元で使える" : L"この提供元ではまだ使えない（llm は使える）");
        if (!supportsToolCalls(p)) {
            r.state = ToolState::Partial;
            r.fixes.push_back(L"M-x ai を使うときは M-x llm-select-provider で ollama・anthropic・openai・grok を選ぶ");
        }
    }
    if (needsKey(p)) {
        const std::wstring source = keySource(llm, p);
        r.add(L"API キー", source.empty() ? std::wstring(L"設定されていない") : L"設定されている（" + source + L"）");
        r.add(L"接続", L"確かめない（クラウドの API は呼ばない）");
        if (source.empty()) {
            r.state = ToolState::Missing;
            r.fixes.push_back(keyFix(p));
        }
    }
    if (p == Provider::Ollama) r.lines.push_back(connectionLine(llm, ollamaTarget(llm), model));
    aiOption(ed, r, L"ai-preset");
    aiOption(ed, r, L"ai-max-steps");
    return r;
}

ToolReport probeOllama(LLMClient& llm) {
    ToolReport r;
    const OllamaTarget target = ollamaTarget(llm);
    r.add(L"接続先", target.shown + L"（~/.nem/llm.json の llm.ollama.host → 環境変数 OLLAMA_HOST → http://localhost:11434）");
    if (const auto cli = findProgram(L"ollama")) r.add(L"ollama のコマンド", *cli);
    else r.add(L"ollama のコマンド", L"PATH に無い（nem は接続先へ直接つなぐので、無くても使える）");
    const bool selected = llm.settings().provider() == Provider::Ollama;
    r.lines.push_back(connectionLine(llm, target, selected ? llm.settings().model(Provider::Ollama) : std::wstring()));
    r.state = target.local ? ToolState::Ok : ToolState::Unchecked; // ローカルは裏の調べの結果で悪くなる
    if (!target.readable) {
        r.state = ToolState::Missing;
        r.fixes.push_back(L"llm.ollama.host か OLLAMA_HOST を http://<ホスト>:<ポート> の形にする");
    }
    return r;
}

ToolReport probeKeys(LLMClient& llm) {
    ToolReport r;
    int found = 0, total = 0;
    for (const Provider p : {Provider::Anthropic, Provider::OpenAI, Provider::Gemini, Provider::Grok}) {
        ++total;
        const std::wstring source = keySource(llm, p);
        if (!source.empty()) ++found;
        r.add(providerName(p) + L" の API キー",
              source.empty() ? L"設定されていない（環境変数 " + envNameList(p) + L" も無い）" : L"設定されている（" + source + L"）");
    }
    r.add(L"接続", L"確かめない（クラウドの API は呼ばない。鍵の値は表示しない）");
    r.state = found == total ? ToolState::Ok : (found ? ToolState::Partial : ToolState::Missing);
    if (found < total)
        r.fixes.push_back(L"使う提供元の鍵だけでよい。M-x llm-set-api-key（資格情報マネージャーに保存）か、上の環境変数を設定して nem を起こし直す");
    return r;
}

} // namespace

bool isLoopbackHost(const std::wstring& hostIn) {
    const std::wstring host = lowerCase(hostIn);
    if (host == L"localhost" || host == L"::1" || host == L"[::1]" || host == L"0.0.0.0") return true;
    int dots = 0, digits = 0;
    if (host.rfind(L"127.", 0) != 0) return false;
    for (const wchar_t c : host) {
        if (c == L'.') {
            if (!digits) return false;
            ++dots;
            digits = 0;
        } else if (iswdigit(c)) {
            ++digits;
        } else {
            return false; // 127.example.com は外
        }
    }
    return dots == 3 && digits > 0;
}

std::wstring displayUrl(const std::wstring& url) {
    std::wstring out = url.substr(0, url.find_first_of(L"?#"));
    const size_t scheme = out.find(L"://");
    const size_t from = scheme == std::wstring::npos ? 0 : scheme + 3;
    const size_t slash = out.find(L'/', from);
    const size_t at = out.rfind(L'@', slash == std::wstring::npos ? std::wstring::npos : slash);
    if (at != std::wstring::npos && at >= from) out = out.substr(0, from) + L"***@" + out.substr(at + 1);
    return out;
}

std::wstring explainProviderError(Provider p, const std::wstring& error, const std::wstring& ollamaHost) {
    if (p == Provider::Apple) return error + L"。M-x llm-select-provider で提供元を選ぶ（" + kStatusHint + L"）";
    if (p == Provider::Ollama && error.rfind(L"通信できません", 0) == 0)
        return error + L"。ollama が " + displayUrl(ollamaHost) + L" で動いているかを確かめる（" + kStatusHint + L"）";
    return error;
}

void registerAssistantToolProbes(nem::Editor& ed, LLMClient& llm, std::weak_ptr<bool> alive) {
    if (!ed.externalTools) return;
    nem::Editor* E = &ed;
    LLMClient* L = &llm;
    auto guarded = [alive](std::function<ToolReport()> probe) {
        return [alive, probe = std::move(probe)](const ToolContext&) -> ToolReport {
            const auto a = alive.lock();
            return a && *a ? probe() : ToolReport{};
        };
    };
    ed.externalTools->setProbe(L"llm", guarded([E, L] { return probeSelected(*E, *L); }));
    ed.externalTools->setProbe(L"ollama", guarded([L] { return probeOllama(*L); }));
    ed.externalTools->setProbe(L"llm-keys", guarded([L] { return probeKeys(*L); }));
}

} // namespace nem::assist
