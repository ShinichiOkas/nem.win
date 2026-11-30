// NemCore: 速度の計測点（docs/performance.md）。環境変数 NEM_PERF_LOG（書き出し先）があるときだけ働く。
//   無効のときの費用は、旗 1 つの判定だけ。区間は 1 行で足せる:  const perf::Span span("highlight");
//   - 時刻は QueryPerformanceCounter。区間は入れ子にでき、集計するのは「自分の時間」（中の区間を引いた分）なので、足し合わせられる
//   - 記録するのは start() を呼んだスレッド（UI）だけ。他のスレッドの区間は捨てる
//   - 記録はメモリに貯め、flush() でまとめて書く（測っている区間の中ではファイルに書かない）。区間の名前は文字列リテラルを渡す
#pragma once

#include <string>

namespace nem::perf {

namespace detail {
extern bool g_enabled;
void enter(const char* name, bool& active);
void leave();
} // namespace detail

inline bool enabled() { return detail::g_enabled; }

// NEM_PERF_LOG があれば計測を始める（呼んだスレッドを記録の対象にする）。NEM_PERF_TEST_DELAY_MS は測定器の確かめ用の待ち。
void startFromEnvironment();

// 名前つきの区間。生きている間の時間を name に足す。
class Span {
public:
    explicit Span(const char* name) {
        if (detail::g_enabled) detail::enter(name, active_);
    }
    ~Span() {
        if (active_) detail::leave();
    }
    Span(const Span&) = delete;
    Span& operator=(const Span&) = delete;

private:
    bool active_ = false;
};

// 起動の段などの 1 点（プロセスの開始からの時間）。その時点までの区間の累計も一緒に残す。
void mark(const std::string& name);
// 回数だけ数える（メッセージの種類など）。次の書き出しに載せて 0 に戻す。
void count(const std::string& name);

// 打鍵のメッセージ 1 つの受信から処理の終わりまで。isKey が偽なら何もしない。
class KeyScope {
public:
    explicit KeyScope(bool isKey);
    ~KeyScope();
    KeyScope(const KeyScope&) = delete;
    KeyScope& operator=(const KeyScope&) = delete;

private:
    bool active_ = false;
};

// 描画の始まりと終わり（EndDraw の後）。occluded は Direct2D が「隠れている」と答えたか。
//   終わった時点で処理済みの打鍵があれば、それらを閉じて 1 件の記録（sample）にする。
void paintBegin();
// Direct2D の描画を始める直前（コマンドの処理と描画の準備の終わり）。画面が消えていても意味のある区切り。
void drawBegin();
void paintEnd(bool occluded);

// 測定の道具からの同期。受けた打鍵がすべて処理済みで描くものが無ければ、描かずに閉じる。戻りは閉じた打鍵の累計。
long long sync(bool nothingToPaint);
// 貯めた記録を NEM_PERF_LOG に追記する。
void flush();
// 自由な記録を 1 行足す（json はオブジェクトの中身。例: "\"ev\":\"env\",\"dpi\":96"）。
void record(const std::string& jsonFields);
// プロセスの開始からの時間（ミリ秒）。
double nowMs();
// 測定器の確かめ用の待ち（NEM_PERF_TEST_DELAY_MS のミリ秒ちょうど、QPC を見て回る。区間 "perf.testDelay"）。
void testDelay();
// 測定器の確かめ用: NEM_PERF_NO_FLUSH があれば、計測のときだけ足している Flush を外す。
bool noFlush();

} // namespace nem::perf
