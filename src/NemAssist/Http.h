// NemAssist: WinHTTP の包み（ai.md §1.1）。外部ライブラリは使わない。
//   POST JSON・ヘッダ・待ち時間（既定 600 秒）・SSE の逐次読み（WinHttpReadData で小さく読んで行ごとに切る）。
//   送るのは別スレッド。コールバックは「メインスレッドへ届ける口」（Dispatcher）を通して呼ぶ。
//   誤りの文言は仕様と一字一句同じ: 「通信できません: <理由>」「HTTP <状態>: <文>」。
#pragma once

#include "NemAssist/Json.h"

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace nem::assist {

// メインスレッドへ処理を届ける口。Win32 の窓に依存させないため関数で差し込む（nem.exe は PostMessage で、nem-agent は自前のキューで）。
using Dispatcher = std::function<void(std::function<void()>)>;

// 既定の Dispatcher: その場で呼ぶ（検査・単純なコンソール用）。
Dispatcher immediateDispatcher();

struct HttpRequest {
    std::wstring method = L"POST";
    std::wstring url;                                  // https://host[:port]/path?query
    std::map<std::wstring, std::wstring> headers;      // Content-Type は body があれば自動で application/json
    std::string body;                                  // UTF-8（空なら送らない）
    unsigned timeoutSeconds = 600;                     // 推奨 600 秒
};

struct HttpResponse {
    unsigned status = 0;
    std::string body;                                  // UTF-8 のまま
};

// 失敗か成功か。message は仕様の文言。
struct HttpResult {
    bool ok = false;
    HttpResponse response;
    std::string error;                                 // ok=false のとき「通信できません: …」「HTTP …: …」
};

// URL を分ける。読めなければ false。
struct UrlParts {
    bool secure = true;
    std::wstring host;
    unsigned short port = 443;
    std::wstring path;                                 // パスとクエリ
};
bool parseUrl(const std::wstring& url, UrlParts& out);

// HTTP の誤りの文（§1.2）: error.message > error（文字列） > 本体の先頭 300 バイト。
std::string httpErrorText(const std::string& body);

// SSE（text/event-stream）を行ごとに切り、data: の中身を順に返す。分割された塊をまたいでも壊れない。
class SseParser {
public:
    // 新しい塊を足し、できた data の列を返す（"[DONE]" もそのまま返す）。
    std::vector<std::string> feed(std::string_view chunk);
    // 残りを flush（終端に改行が無いとき）。
    std::vector<std::string> finish();

private:
    std::string buffer_;
    std::string data_;
    bool hasData_ = false;
    void line(std::string_view l, std::vector<std::string>& out);
};

class Http {
public:
    explicit Http(Dispatcher dispatch = immediateDispatcher());

    // 同期で送る（呼んだスレッドで待つ）。ストリームは読まず全体を受ける。
    HttpResult send(const HttpRequest& req);

    // 非同期で送る。done はメインスレッドへ届ける。
    void sendAsync(const HttpRequest& req, std::function<void(HttpResult)> done);

    // 非同期で送り、本体を届くたびに onChunk（メインスレッドへ）、終わりに done。SSE のストリーミング用。
    //   onChunk: 生の塊（UTF-8）。SseParser で行ごとに切る。
    void sendStreaming(const HttpRequest& req, std::function<void(std::string)> onChunk, std::function<void(HttpResult)> done);

    // 走っている要求をすべて中断する（止めたあとのコールバックは呼ばない）。
    void cancelAll();

    // 検査用: 実際には送らず、この関数で応答を作る（nullptr なら本物の WinHTTP）。
    std::function<HttpResult(const HttpRequest&)> transport;

private:
    struct Impl;
    std::shared_ptr<Impl> impl_;
    Dispatcher dispatch_;
};

// JSON の要求を送って JSON の応答を受ける（§1.2 の誤りの規則）。2xx でない・本体が JSON オブジェクトでなければ error。
struct JsonResult {
    bool ok = false;
    Json value;
    std::string error;
};
JsonResult toJsonResult(const HttpResult& r);

} // namespace nem::assist
