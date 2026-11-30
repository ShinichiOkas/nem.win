// NemScript: 非表示の WebView2（Edge の V8）を 1 つ持ち、JS の評価と nem.* の束ねを行う（W-2）。
//   - eval(code): ExecuteScript の結果 JSON をそのまま返す。初期化が済むまで待つ（UI スレッドでメッセージを回しながら）
//   - JS→ホストの口: AddHostObjectToScript（chrome.webview.hostObjects.sync.nem）。
//     理由: js-api.md §3 の nem.call は同期に値を返す必須。WebMessageReceived（postMessage）は一方向で
//     同期の戻り値を作れない。往復の速さは測って決める（測定 2026-11-30: 未・Build Tools なし）。
//   NemCore はこのヘッダに依存しない（NemScript → NemCore の向きだけ）。
#pragma once

#include "NemCore/Command.h"

#include <windows.h>
#include <oaidl.h>      // IDispatch（WIN32_LEAN_AND_MEAN だと windows.h が含まない）
#include <wrl/client.h>

#include <functional>
#include <optional>
#include <string>

struct ICoreWebView2;
struct ICoreWebView2Controller;
struct ICoreWebView2Environment;

namespace nem {

class ScriptHost {
public:
    // registry: nem.call / nem.defineCommand の行き先。onMessage: nem.message の行き先（ミニバッファ）。
    ScriptHost(CommandRegistry& registry, std::function<void(const std::wstring&)> onMessage);
    ~ScriptHost();
    ScriptHost(const ScriptHost&) = delete;
    ScriptHost& operator=(const ScriptHost&) = delete;

    // WebView2 の環境・コントローラを作り始める（非同期）。失敗は false。
    // parent: 非表示の子窓の親。nullptr なら自前の非表示のトップレベル窓を作る。
    bool start(HWND parent = nullptr);

    // 真の間、eval・waitReady が回すメッセージの輪はキーのメッセージ（WM_KEYFIRST…WM_KEYLAST）を取り出さずキューに残す。
    //   起動の間に使う: 起動の要求のファイルが開く前に打鍵を処理しない。残した打鍵は、偽に戻した後に本体の輪が打った順に受ける
    //   （修飾キーの状態は Windows がキューと一緒に進めるので変わらない）。
    void setHoldKeyboardInput(bool hold) { holdKeyboard_ = hold; }

    // 初期化が済んで JS を評価できるか。
    bool ready() const { return ready_; }

    // 準備ができるまでメッセージを回して待つ。timeoutMs を超えたら false。
    bool waitReady(DWORD timeoutMs = 10000);

    // JS を評価し、結果の JSON（ExecuteScript の result）をそのまま返す。
    // 準備中なら待つ。例外は "JS error: …" の JSON 文字列として返る（nem の文言規則）。
    std::wstring eval(const std::wstring& code);

    // 式を評価して人が読む文字列にする（eval-expression 用）。
    // classic script として評価（間接 eval）。例外は "JS error: <String(e)>"（js-api.md §2.2）。
    // 文字列はそのまま・オブジェクトは JSON・それ以外は String(値)。
    std::wstring evalDisplay(const std::wstring& code);

    // eval の結果 JSON を人が読む文字列にする（"3" → 3、"\"a\"" → a、null → ""）。
    static std::wstring displayOf(const std::wstring& resultJson);

    // JSON の文字列リテラルにする（引用符つき）。
    static std::wstring jsonQuote(const std::wstring& s);

    // 初期化にかかった時間（ms）。ready になるまで -1。
    double initMillis() const { return initMillis_; }

    // HostBridge から呼ばれる（JS → ホスト）。invokeDelegate があれば先にそれへ渡し、nullopt のときだけ自前の message/define/call を見る。
    std::wstring onInvoke(const std::wstring& kind, const std::wstring& a, const std::wstring& b);

    // nem.* の受け皿（Bindings）が入れる振り分け口。kind を受けなければ nullopt を返す。
    std::function<std::optional<std::wstring>(const std::wstring& kind, const std::wstring& a, const std::wstring& b)> invokeDelegate;

private:
    void onControllerCreated(ICoreWebView2Controller* controller);
    void defineJsCommand(const std::wstring& name, const std::wstring& doc);

    CommandRegistry& registry_;
    std::function<void(const std::wstring&)> onMessage_;

    HWND hiddenWindow_ = nullptr;   // 自前で作った非表示の窓（親が無いとき）
    bool ownsWindow_ = false;
    bool comInited_ = false;
    bool ready_ = false;
    bool failed_ = false;
    bool holdKeyboard_ = false;
    double initMillis_ = -1.0;
    double startMillis_ = 0.0;

    Microsoft::WRL::ComPtr<ICoreWebView2Environment> env_;
    Microsoft::WRL::ComPtr<ICoreWebView2Controller> controller_;
    Microsoft::WRL::ComPtr<ICoreWebView2> webview_;
    Microsoft::WRL::ComPtr<IDispatch> bridge_;   // HostBridge（IDispatch の実装。ScriptHost.cpp の中）
};

} // namespace nem
