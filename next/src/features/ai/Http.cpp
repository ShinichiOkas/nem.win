// NemAssist: WinHTTP の包み。外部ライブラリは使わない（winhttp.lib だけ）。
#include "Http.h"
#include "Secrets.h"

#include <windows.h>
#include <winhttp.h>

#include <atomic>
#include <map>
#include <mutex>
#include <thread>

namespace nem::assist {

Dispatcher immediateDispatcher() {
    return [](std::function<void()> f) { if (f) f(); };
}

namespace {

std::string wideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

// WinHTTP の誤り番号を文にする（winhttp.dll の表 → システムの表 → 番号だけ）。
std::string describeError(DWORD code) {
    wchar_t* msg = nullptr;
    DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_IGNORE_INSERTS;
    HMODULE mod = GetModuleHandleW(L"winhttp.dll");
    DWORD n = 0;
    if (mod) n = FormatMessageW(flags | FORMAT_MESSAGE_FROM_HMODULE, mod, code, 0, reinterpret_cast<LPWSTR>(&msg), 0, nullptr);
    if (n == 0) n = FormatMessageW(flags | FORMAT_MESSAGE_FROM_SYSTEM, nullptr, code, 0, reinterpret_cast<LPWSTR>(&msg), 0, nullptr);
    std::wstring w;
    if (n > 0 && msg) { w.assign(msg, n); LocalFree(msg); }
    while (!w.empty() && (w.back() == L'\r' || w.back() == L'\n' || w.back() == L' ')) w.pop_back();
    if (w.empty()) w = L"error " + std::to_wstring(code);
    return wideToUtf8(w);
}

std::string cannotConnect(DWORD code) { return "通信できません: " + describeError(code); }

} // namespace

bool parseUrl(const std::wstring& url, UrlParts& out) {
    URL_COMPONENTS c{};
    c.dwStructSize = sizeof c;
    wchar_t host[256]{};
    wchar_t path[4096]{};
    wchar_t extra[4096]{};
    c.lpszHostName = host; c.dwHostNameLength = 256;
    c.lpszUrlPath = path; c.dwUrlPathLength = 4096;
    c.lpszExtraInfo = extra; c.dwExtraInfoLength = 4096;
    if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &c)) return false;
    if (c.nScheme != INTERNET_SCHEME_HTTP && c.nScheme != INTERNET_SCHEME_HTTPS) return false;
    out.secure = (c.nScheme == INTERNET_SCHEME_HTTPS);
    out.host.assign(host, c.dwHostNameLength);
    out.port = c.nPort;
    out.path.assign(path, c.dwUrlPathLength);
    out.path.append(extra, c.dwExtraInfoLength);
    if (out.path.empty()) out.path = L"/";
    return !out.host.empty();
}

std::string httpErrorText(const std::string& body) {
    bool ok = false;
    Json j = Json::parse(body, &ok);
    if (ok && j.isObject()) {
        if (const Json* e = j.get("error")) {
            if (e->isObject()) {
                std::string m = e->str("message");
                if (!m.empty()) return m;
            } else if (e->isString()) {
                return e->s;
            }
        }
    }
    if (body.empty()) return "?";
    return body.substr(0, 300);
}

// ---- SSE ----

void SseParser::line(std::string_view l, std::vector<std::string>& out) {
    if (!l.empty() && l.back() == '\r') l.remove_suffix(1);
    if (l.empty()) {
        if (hasData_) { out.push_back(data_); }
        data_.clear();
        hasData_ = false;
        return;
    }
    if (l.front() == ':') return; // コメント
    std::string_view field = l, value;
    size_t colon = l.find(':');
    if (colon != std::string_view::npos) {
        field = l.substr(0, colon);
        value = l.substr(colon + 1);
        if (!value.empty() && value.front() == ' ') value.remove_prefix(1);
    }
    if (field == "data") {
        if (hasData_) data_.push_back('\n');
        data_.append(value);
        hasData_ = true;
    }
    // event・id・retry は読み飛ばす（提供元の SSE は data だけを使う）
}

std::vector<std::string> SseParser::feed(std::string_view chunk) {
    std::vector<std::string> out;
    buffer_.append(chunk);
    size_t start = 0;
    for (;;) {
        size_t nl = buffer_.find('\n', start);
        if (nl == std::string::npos) break;
        line(std::string_view(buffer_).substr(start, nl - start), out);
        start = nl + 1;
    }
    buffer_.erase(0, start);
    return out;
}

std::vector<std::string> SseParser::finish() {
    std::vector<std::string> out;
    if (!buffer_.empty()) { line(buffer_, out); buffer_.clear(); }
    line("", out); // 最後の事象を閉じる
    return out;
}

// ---- Http ----

struct Http::Impl {
    std::mutex mu;
    std::atomic<unsigned> generation{0};
    std::map<unsigned, HINTERNET> active; // 走っている要求の handle（中断で閉じる）
    unsigned nextId = 1;

    // 送る前に覚える（応答の頭を待っている間の中断で閉じられるように）。覚える前に中断されていたら 0。
    unsigned track(HINTERNET h, unsigned gen) {
        std::lock_guard<std::mutex> g(mu);
        if (generation.load() != gen) return 0;
        unsigned id = nextId++;
        active[id] = h;
        return id;
    }
    // 自分で閉じる。既に中断で閉じられていれば何もしない。
    void release(unsigned id) {
        HINTERNET h = nullptr;
        {
            std::lock_guard<std::mutex> g(mu);
            auto it = active.find(id);
            if (it != active.end()) { h = it->second; active.erase(it); }
        }
        if (h) WinHttpCloseHandle(h);
    }
    void cancelAll() {
        ++generation;
        std::map<unsigned, HINTERNET> taken;
        {
            std::lock_guard<std::mutex> g(mu);
            taken.swap(active);
        }
        for (auto& [id, h] : taken) if (h) WinHttpCloseHandle(h);
    }
};

Http::Http(Dispatcher dispatch) : impl_(std::make_shared<Impl>()), dispatch_(std::move(dispatch)) {
    if (!dispatch_) dispatch_ = immediateDispatcher();
}

namespace {

struct Handles {
    HINTERNET session = nullptr, connect = nullptr, request = nullptr;
    // request は Impl が管理する（中断で閉じられることがある）。覚えた後はこれで閉じる。覚える前なら空
    std::function<void()> releaseRequest;
    ~Handles() {
        if (releaseRequest) releaseRequest();
        else if (request) WinHttpCloseHandle(request);
        if (connect) WinHttpCloseHandle(connect);
        if (session) WinHttpCloseHandle(session);
    }
};

// 試験の形の行き先（testAiEndpoint）。127.0.0.1 あてでない物は <口>/<ホスト><パス> に向ける。向けられなければ false。
bool routeForTest(const std::wstring& endpoint, UrlParts& u) {
    if (!u.secure && u.host == L"127.0.0.1") return true;
    const std::wstring prefix = L"http://127.0.0.1:";
    if (endpoint.rfind(prefix, 0) != 0 || endpoint.size() == prefix.size() ||
        endpoint.find_first_not_of(L"0123456789", prefix.size()) != std::wstring::npos) return false;
    UrlParts base;
    if (!parseUrl(endpoint, base) || base.host != L"127.0.0.1") return false;
    u.path = L"/" + u.host + u.path;
    u.host = base.host;
    u.port = base.port;
    u.secure = false;
    return true;
}

// 開いた要求の handle を覚えて、閉じ方を返す。中断の後なら空を返す。
using Adopt = std::function<std::function<void()>(HINTERNET)>;

// 要求を開いて送り、応答の頭まで受ける。失敗なら error を詰めて false。
bool openAndSend(const HttpRequest& req, Handles& h, HttpResult& result, const Adopt& adopt) {
    UrlParts u;
    if (!parseUrl(req.url, u)) { result.error = "通信できません: URL が読めません " + wideToUtf8(req.url); return false; }
    const auto test = testAiEndpoint();
    if (test && !routeForTest(*test, u)) { result.error = "通信できません: 試験の口（NEM_TEST_AI_ENDPOINT）が読めません"; return false; }
    h.session = WinHttpOpen(L"nem.win", test ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h.session) { result.error = cannotConnect(GetLastError()); return false; }
    int ms = static_cast<int>(req.timeoutSeconds) * 1000;
    WinHttpSetTimeouts(h.session, ms, ms, ms, ms);
    DWORD http2 = WINHTTP_PROTOCOL_FLAG_HTTP2;
    WinHttpSetOption(h.session, WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &http2, sizeof http2);
    h.connect = WinHttpConnect(h.session, u.host.c_str(), u.port, 0);
    if (!h.connect) { result.error = cannotConnect(GetLastError()); return false; }
    h.request = WinHttpOpenRequest(h.connect, req.method.c_str(), u.path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES, u.secure ? WINHTTP_FLAG_SECURE : 0);
    if (!h.request) { result.error = cannotConnect(GetLastError()); return false; }
    h.releaseRequest = adopt(h.request);
    if (!h.releaseRequest) { result.error = "通信できません: 止めました"; return false; }
    std::wstring headers;
    bool hasContentType = false;
    for (const auto& [k, v] : req.headers) {
        if (_wcsicmp(k.c_str(), L"Content-Type") == 0) hasContentType = true;
        headers += k + L": " + v + L"\r\n";
    }
    if (!req.body.empty() && !hasContentType) headers += L"Content-Type: application/json\r\n";
    if (!headers.empty()) {
        WinHttpAddRequestHeaders(h.request, headers.c_str(), static_cast<DWORD>(headers.size()),
                                 WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    }
    LPVOID bodyPtr = req.body.empty() ? WINHTTP_NO_REQUEST_DATA : const_cast<char*>(req.body.data());
    DWORD bodyLen = static_cast<DWORD>(req.body.size());
    if (!WinHttpSendRequest(h.request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, bodyPtr, bodyLen, bodyLen, 0)) {
        result.error = cannotConnect(GetLastError()); return false;
    }
    if (!WinHttpReceiveResponse(h.request, nullptr)) { result.error = cannotConnect(GetLastError()); return false; }
    DWORD status = 0, size = sizeof status;
    if (!WinHttpQueryHeaders(h.request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                             &status, &size, WINHTTP_NO_HEADER_INDEX)) {
        result.error = cannotConnect(GetLastError()); return false;
    }
    result.response.status = status;
    return true;
}

// 本体を小さく読む。onChunk が無ければ body に溜める。失敗なら false。
bool readBody(HINTERNET request, HttpResult& result, const std::function<void(std::string)>* onChunk) {
    for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(request, &avail)) { result.error = cannotConnect(GetLastError()); return false; }
        if (avail == 0) return true;
        std::string buf(avail, '\0');
        DWORD got = 0;
        if (!WinHttpReadData(request, buf.data(), avail, &got)) { result.error = cannotConnect(GetLastError()); return false; }
        if (got == 0) return true;
        buf.resize(got);
        if (onChunk && *onChunk) (*onChunk)(std::move(buf));
        else result.response.body += buf;
    }
}

void finishStatus(HttpResult& result) {
    unsigned st = result.response.status;
    if (st >= 200 && st < 300) { result.ok = true; return; }
    result.ok = false;
    result.error = "HTTP " + std::to_string(st) + ": " + httpErrorText(result.response.body);
}

} // namespace

HttpResult Http::send(const HttpRequest& req) {
    if (transport) return transport(req);
    HttpResult result;
    Handles h;
    auto impl = impl_;
    unsigned gen = impl->generation.load();
    Adopt adopt = [impl, gen](HINTERNET r) -> std::function<void()> {
        unsigned id = impl->track(r, gen);
        if (!id) return {};
        return [impl, id]() { impl->release(id); };
    };
    if (!openAndSend(req, h, result, adopt)) return result;
    if (!readBody(h.request, result, nullptr)) return result;
    finishStatus(result);
    return result;
}

void Http::sendAsync(const HttpRequest& req, std::function<void(HttpResult)> done) {
    auto impl = impl_;
    auto dispatch = dispatch_;
    unsigned gen = impl->generation.load();
    auto tr = transport;
    std::thread([impl, dispatch, gen, req, done, tr]() {
        HttpResult result;
        if (tr) {
            result = tr(req);
        } else {
            Handles h;
            Adopt adopt = [impl, gen](HINTERNET r) -> std::function<void()> {
                unsigned id = impl->track(r, gen);
                if (!id) return {};
                return [impl, id]() { impl->release(id); };
            };
            if (openAndSend(req, h, result, adopt) && readBody(h.request, result, nullptr)) finishStatus(result);
        }
        if (impl->generation.load() != gen) return; // 中断された: 届けない
        dispatch([done, result]() { if (done) done(result); });
    }).detach();
}

void Http::sendStreaming(const HttpRequest& req, std::function<void(std::string)> onChunk, std::function<void(HttpResult)> done) {
    auto impl = impl_;
    auto dispatch = dispatch_;
    unsigned gen = impl->generation.load();
    auto tr = transport;
    std::thread([impl, dispatch, gen, req, onChunk, done, tr]() {
        HttpResult result;
        auto deliverChunk = [&](std::string chunk) {
            if (impl->generation.load() != gen) return;
            dispatch([onChunk, chunk]() { if (onChunk) onChunk(chunk); });
        };
        if (tr) {
            result = tr(req);
            if (result.ok && !result.response.body.empty()) {
                // 検査用の transport は本体を一度に返す。SSE の分割は SseParser 側で確かめる
                deliverChunk(result.response.body);
            }
        } else {
            Handles h;
            Adopt adopt = [impl, gen](HINTERNET r) -> std::function<void()> {
                unsigned id = impl->track(r, gen);
                if (!id) return {};
                return [impl, id]() { impl->release(id); };
            };
            if (openAndSend(req, h, result, adopt)) {
                unsigned st = result.response.status;
                if (st >= 200 && st < 300) {
                    std::function<void(std::string)> f = deliverChunk;
                    if (readBody(h.request, result, &f)) result.ok = true;
                } else {
                    // 誤りの本体は溜めて文にする
                    if (readBody(h.request, result, nullptr)) finishStatus(result);
                }
            }
        }
        if (impl->generation.load() != gen) return;
        dispatch([done, result]() { if (done) done(result); });
    }).detach();
}

void Http::cancelAll() { impl_->cancelAll(); }

JsonResult toJsonResult(const HttpResult& r) {
    JsonResult out;
    if (!r.ok) { out.error = r.error; return out; }
    bool ok = false;
    Json j = Json::parse(r.response.body, &ok);
    if (!ok || !j.isObject()) {
        out.error = "HTTP " + std::to_string(r.response.status) + ": " + httpErrorText(r.response.body);
        return out;
    }
    out.ok = true;
    out.value = std::move(j);
    return out;
}

} // namespace nem::assist
