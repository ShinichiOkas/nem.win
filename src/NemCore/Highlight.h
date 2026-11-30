// NemCore: 色付けの処理本体（AD-5 界面 3・options-modes.md §3）。
// 規則は JS が宣言（データ）で渡し、処理本体は C++ が持つ。描画のたびに JS を呼ばない。
// 見えている行の分だけ色を付け（jit-lock）、変更があればその行から付け直す。
// 正規表現は OS の ICU（icu.h・icu.lib。std::regex は使わない）。Win32 の窓・描画・WebView2 に依存しない。
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "NemCore/Faces.h"
#include "NemCore/StyleTable.h"
#include "NemCore/Value.h"

namespace nem {

class Buffer;

// ICU の正規表現（uregex_*）の薄い包み。UTF-16 のオフセットで合わせる。
class Regex {
public:
    // 読めなければ nullptr（誤りの文言は呼び手が仕様どおりに組む）。multiline なら ^・$ は行の頭・終わり。
    static std::shared_ptr<Regex> compile(const std::wstring& pattern, bool multiline);
    ~Regex();
    Regex(const Regex&) = delete;
    Regex& operator=(const Regex&) = delete;

    const std::wstring& pattern() const { return pattern_; }
    int groupCount() const;

    // 合った範囲（UTF-16 の [start, end)）。組が合っていなければ start = end = -1。
    struct Match {
        std::vector<std::pair<int, int>> groups; // [0] は全体
        std::pair<int, int> group(int g) const {
            return g >= 0 && g < static_cast<int>(groups.size()) ? groups[static_cast<size_t>(g)] : std::make_pair(-1, -1);
        }
    };
    // 最初の 1 つ。無ければ nullopt。
    std::optional<Match> firstMatch(const std::wstring& text) const;
    // すべて。f が false を返したら止める。
    void forEachMatch(const std::wstring& text, const std::function<bool(const Match&)>& f) const;

private:
    Regex() = default;
    std::wstring pattern_;
    void* re_ = nullptr; // URegularExpression*
};

// コードブロックの規則（§3.5。中は言語のモードの規則で色付けし、背景に face を重ねる）
struct CodeBlockRule {
    std::shared_ptr<Regex> begin;
    std::shared_ptr<Regex> end;
    int languageGroup = 0;        // begin の何番目の組が言語の名前か（0 なら言語なし）
    std::wstring face = L"code-block";
    std::wstring fenceFace = L"markup";
    std::map<std::wstring, std::wstring> aliases; // 言語の名前（小文字）→ モードの名前
};

// 正規表現の規則 1 つ（faces の各組は別の規則に展開する）
struct PatternRule {
    std::shared_ptr<Regex> regex;
    int group = 0;
    std::wstring face;
};

// 色付けの規則（モードが宣言する。§3.1）
struct SyntaxRules {
    std::vector<std::wstring> lineComment;
    std::optional<std::pair<std::wstring, std::wstring>> blockComment;
    std::set<wchar_t> stringDelimiters;
    std::optional<wchar_t> escape = L'\\';
    std::map<std::wstring, std::wstring> keywords; // 語 → 顔の名前
    bool numbers = true;
    std::vector<PatternRule> patterns;
    std::set<wchar_t> extraWordChars = {L'_'};
    bool exclusivePatterns = false;
    std::optional<CodeBlockRule> codeBlock;

    // JS の宣言（JSON と同じ形の Value）から作る。誤りは定義の時点で NemError（文言は仕様・nem.mac と同じ）:
    //   `正規表現が読めません: <match>`・`patterns の各項目には match が要ります`・`patterns の各項目には face か faces が要ります: <match>`
    //   `faces の鍵は組の番号: <鍵>`・`blockComment は [開き, 閉じ] の 2 つ`・`codeBlock には begin と end が要ります`・`codeBlock の正規表現が読めません`
    static SyntaxRules fromValue(const Value& o);
};

// 行の頭の状態: 0 普通・1 ブロックコメントの中・2 以上 コードブロックの中（2 + 言語の番号 × 2 + 中のブロックコメント）
using LineState = std::uint8_t;

// バッファ 1 つの色付けの状態（Buffer に styles が無いので Highlighter が持つ。中核に要る API: Buffer.styles）
struct BufferHighlight {
    std::wstring fontMode;                    // 色を付けたときのモード（変わったら最初から）
    const SyntaxRules* rules = nullptr;       // 色を付けたときの規則（モードの再定義で変わったら最初から）
    long long validLines = 0;                 // 先頭から何行まで付いているか
    std::vector<LineState> states = {0};      // 行の頭の状態（validLines + 1 個）
    std::vector<std::vector<StyleId>> lines;  // 行ごとの書記素ごとの見た目の番号（validLines 行）
    std::optional<long long> changedFrom;     // 変更の位置（書記素）。次の fontify でその行から付け直す
    int changeCount = 0;                      // 前回の fontify からの noteChange の回数（1 回なら差分で付け直す）
    long long lineCountAtFontify = 0;         // 前回の fontify のときの行数

    bool hasStyles() const { return !lines.empty(); }
    void clear() { validLines = 0; states.assign(1, 0); lines.clear(); changedFrom.reset(); changeCount = 0; }
};

class Highlighter {
public:
    explicit Highlighter(Faces& faces);

    // ---- モードの解決（Modes の API に依存しないよう呼び戻しで受ける） ----
    // モードの名前 → 規則（子から親へたどって最初のもの）。無ければ nullptr。
    void setSyntaxResolver(std::function<const SyntaxRules*(const std::wstring& mode)> f) { syntaxOf_ = std::move(f); }
    // ファイル名 → モードの名前（無ければ "fundamental-mode" か空）。
    void setModeForFileName(std::function<std::wstring(const std::wstring& fileName)> f) { modeForFile_ = std::move(f); }
    // モードの色付けの規則（無ければ nullptr）。M-/ が語の記号（extraWordChars）を引く。
    const SyntaxRules* rulesFor(const std::wstring& mode) const { return syntaxOf_ ? syntaxOf_(mode) : nullptr; }
    // モードの名前が登録されているか。
    void setHasMode(std::function<bool(const std::wstring& mode)> f) { hasMode_ = std::move(f); }

    // ---- バッファの色付け（jit-lock） ----
    // 行 lastLine（0 始まり）まで色を付ける（描画の前に、見えている範囲で呼ぶ）。付けた行の数を返す。
    // 規則の無いモードなら色を消して 0。
    long long fontify(Buffer& b, long long lastLine);
    // 編集があった位置（書記素）を知らせる。次の fontify でその行から付け直す。
    void noteChange(const Buffer& b, long long position);
    // バッファが消えたとき。
    void forget(const Buffer& b);
    // 本文に直接付ける見た目（行ごとの書記素ごとの番号。*Customize* の顔の見本など）。付けている間は規則の色付けより優先し、
    //   fontify は触らない。本文が変われば（noteChange）捨てる。
    void setOwnStyles(const Buffer& b, std::vector<std::vector<StyleId>> lines);
    // 位置（書記素）の見た目の番号。付いていなければ 0。
    StyleId styleAt(const Buffer& b, long long position) const;
    // 行（0 始まり）の見た目の列。付いていなければ nullptr。
    const std::vector<StyleId>* lineStyles(const Buffer& b, long long line) const;
    const BufferHighlight* state(const Buffer& b) const;
    // 顔が変わった（全バッファを付け直す。Faces.onChange からも呼ぶ）。
    void invalidateAll();

    // ---- 1 行 ----
    // 1 行（改行を含まない）を規則 r で色付けする（codeBlock は見ない）。戻りは書記素ごとの番号と行末の状態。
    std::pair<std::vector<StyleId>, LineState> line(const std::wstring& text, LineState entry, const SyntaxRules& r);
    // コードブロックを含めた 1 行（§3.5）。
    std::pair<std::vector<StyleId>, LineState> fontifyLine(const std::wstring& text, LineState entry, const SyntaxRules& r);

    // ---- nem.highlight(code, lang) ----
    // コードを言語のモードの規則で色付けし、HTML にする（<span class="f-顔の名前">。& < > はエスケープ。規則が無ければエスケープした本文だけ）。
    std::wstring highlightHTML(const std::wstring& code, const std::wstring& language);

    Faces& faces() { return faces_; }

private:
    // 顔の名前 → 見た目の番号（覚える。顔が変わったら捨てる）
    StyleId fid(const std::wstring& name);
    StyleId overlay(StyleId base, const std::wstring& face);
    // コードブロックの言語の規則（別名 → 拡張子からのモード → <言語>-mode）。aliases は nullptr でもよい
    const SyntaxRules* embeddedRules(const std::wstring& lang, const std::map<std::wstring, std::wstring>* aliases);
    int languageIndex(const std::wstring& lang);

    Faces& faces_;
    std::function<const SyntaxRules*(const std::wstring&)> syntaxOf_;
    std::function<std::wstring(const std::wstring&)> modeForFile_;
    std::function<bool(const std::wstring&)> hasMode_;
    std::vector<std::wstring> languages_ = {L""};
    std::unordered_map<std::wstring, StyleId> faceIds_;
    std::unordered_map<const Buffer*, BufferHighlight> buffers_;
    std::unordered_map<const Buffer*, std::vector<std::vector<StyleId>>> own_; // 直接付けた見た目（setOwnStyles）
};

// HTML のエスケープ（& < >）。
std::wstring escapeHTML(const std::wstring& s);

} // namespace nem
