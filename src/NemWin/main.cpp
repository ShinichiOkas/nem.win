// NemWin: Win32 の窓 1 つ。DirectWrite+Direct2D で等幅の格子にテキストを出す最小の骨格。
//   下 1 行がミニバッファ。Alt+x（M-x）でコマンド名を打ち、RET で登録簿を名前で呼び、戻り値をミニバッファに出す。
//   Ctrl+g でミニバッファを抜ける。Alt+F4 は OS に残す（W-15）。それ以外のキーは何もしない。
#include "NemAssist/Agent.h"
#include "NemAssist/Http.h"
#include "NemAssist/LLM.h"
#include "NemAssist/Secrets.h"
#include "NemCore/Buffer.h"
#include "NemCore/Command.h"
#include "NemCore/Editor.h"
#include "NemCore/Highlight.h"
#include "NemCore/SearchMacroCommands.h"
#include "NemCore/StyleTable.h"
#include "NemCore/TerminalSession.h"
#include "NemScript/Bindings.h"
#include "NemScript/Loader.h"
#include "NemScript/ScriptHost.h"
#include "NemWin/Clipboard.h"
#include "NemWin/Dpi.h"
#include "NemWin/DropTarget.h"
#include "NemWin/FileAssoc.h"
#include "NemWin/JumpList.h"
#include "NemWin/KeyTranslate.h"
#include "NemWin/Launch.h"
#include "NemWin/Renderer.h"
#include "NemWin/Theme.h"
#include "NemWin/Tsf.h"
#include "NemWin/ViewModel.h"

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <WebView2.h>   // 統合点 10: プレビューの窓（表示用の WebView2。SDK は NemScript の include から見える）
#include <wrl.h>
#include <wrl/client.h>
#include <wrl/event.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

const wchar_t* kTitle = L"nem";
const float kFontSize = 16.0f;

// UI スレッドへ処理を届けるメッセージ（runOnMain・redisplay・Http の Dispatcher・端末の wake が使う）。
// wParam は new した std::function<void()>*（受け側が delete する）。
constexpr UINT WM_NEM_RUN_ON_MAIN = WM_APP + 0x52; // 'R'

struct App {
    // 中核（統合点 1）。custom.json は Editor の構築（installEditorHost）で読まれる。registry は editor.registry。
    nem::Editor editor;
    HWND hwnd = nullptr;
    nem::CommandRegistry& registry = editor.registry;

    // nem.* の受け皿・同梱 JS の読み込み（ScriptHost の後に作る）
    std::unique_ptr<nem::Bindings> bindings;

    // LLM の仕組み（NemAssist）。Http の Dispatcher は PostMessage で UI スレッドへ。
    std::unique_ptr<nem::assist::LLMSettings> llmSettings;
    std::unique_ptr<nem::assist::Secrets> secrets;
    std::unique_ptr<nem::assist::Http> http;
    std::unique_ptr<nem::assist::LLMClient> llm;
    std::unique_ptr<nem::assist::Assistant> assistant;

    // ミニバッファの状態（統合点 5: 中核の askString が差し込む。文言・候補は中核が持つ）
    bool minibufferActive = false;   // 何かを打っている間 true
    std::wstring minibufferPrompt;   // "M-x " や "Eval (JS): "
    std::wstring minibufferInput;    // 打っている文字列
    std::function<void(const std::wstring&)> minibufferDone; // RET で呼ぶ（空なら M-x のコマンド名として扱う）
    nem::AskOptions minibufferOpts;  // 候補（前方一致・TAB）・requireMatch・spaceCompletes・asciiOnly
    std::wstring minibufferHistory;  // 履歴の名前（空なら履歴に足さない）
    std::wstring minibufferFlash;    // 「 [No match]」などの一時表示（次の打鍵で消す）
    std::function<void()> minibufferCancel; // C-g で呼ぶ（統合点 8: AssistHost の readString は done(nullopt) を受ける）
    bool minibufferSecret = false;   // 統合点 8: readSecret（画面に * を出す）
    std::wstring echo;               // 結果の表示（未実装: … など）

    // 統合点 11: readKeySequence（describe-key）／readChar（レジスタ）。ミニバッファの問いを出し、WM_KEYDOWN／WM_CHAR を 1 打ずつ受ける。
    //   keyReadDispatcher は editor.dispatcher と別の物（前置きか束縛かの判定だけに使う。コマンドは走らせない）。
    bool keyReadActive = false;      // readKeySequence の途中（束縛か未定義に届くまで続く）
    bool charReadActive = false;     // readChar の途中（1 文字で即確定）
    std::wstring keyReadPrompt;
    std::vector<std::wstring> keyReadKeys;   // 受けたキー名の列（ESC を畳む前）
    nem::KeyDispatcher keyReadDispatcher;
    std::function<void(const std::wstring&)> keyReadDone;

    bool compileTimerActive = false; // compile・grep の pump のタイマー（EnsureCompileTimer）

    // 統合点 8: AssistHost::setTimer（SetTimer）。id → 呼ぶ処理。WM_TIMER で 1 回呼んで消す。
    std::map<UINT_PTR, std::function<void()>> timers;
    UINT_PTR nextTimerId = 0x5000;

    // 統合点 10: プレビューの窓（features.md §18）。バッファごとに 1 つの Win32 窓（題 "Preview: <バッファ名>"）に表示用の WebView2。
    //   環境は ScriptHost と同じ利用者データのフォルダ（%LOCALAPPDATA%\nem\webview2）で作る（同じフォルダなら同じブラウザのプロセスを共有する）。
    //   追従: 主窓の SetTimer 250 ms（kPreviewTimerId）で、各窓のバッファの本文が変わっていればモードの preview を引き直して再表示。
    //   作り直しでもスクロールの位置を保つ（再表示の前に window.scrollY を取り、NavigationCompleted で scrollTo）。
    struct PreviewWindow {
        HWND hwnd = nullptr;
        Microsoft::WRL::ComPtr<ICoreWebView2Environment> env;
        Microsoft::WRL::ComPtr<ICoreWebView2Controller> controller;
        Microsoft::WRL::ComPtr<ICoreWebView2> webView;
        std::wstring bufferName;   // 追従しているバッファ（名前。findBuffer で引き直し、消えていれば追従をやめる）
        std::wstring lastText;     // 最後に表示した時点の本文（変化の検出）
        std::wstring pendingHtml;  // WebView2 の準備ができる前に受けた HTML（準備後に出す）
        bool ready = false;
        double scrollY = 0;        // 作り直しの前に取ったスクロール位置（NavigationCompleted で戻す）
    };
    std::map<nem::Buffer*, std::unique_ptr<PreviewWindow>> previews; // バッファ → 窓（閉じたら消す。killBuffer は closePreview 経由で閉じる）

    // 統合点 6: OS のクリップボード（CF_UNICODETEXT・LF⇄CRLF・W-20）
    nem::win::ClipboardBridge clipboard;

    // 統合点 9: エクスプローラーからの D&D（RegisterDragDrop）。attach の戻り。WM_DESTROY で detach。
    nem::drop::DropTarget* dropTarget = nullptr;

    // 統合点 2: IME（TSF だけ。IMM32 は使わない）。確定文字は insertText、未確定文字列は FrameModel::composition へ。
    nem::win::TsfInput tsf;
    std::wstring composition;        // 未確定文字列（描画に写す）
    size_t compositionCaret = 0;
    bool imeClosedForMinibuffer = false; // asciiOnly のミニバッファで IME を閉じた（抜けるときに restoreImeOpen）

    // JS（W-2: 非表示の WebView2）。起こせなければ nullptr のまま（eval-expression が理由を出す）
    std::unique_ptr<nem::ScriptHost> script;

    // 統合点 3: 描画（Renderer・Theme）。FrameModel は editor.frames() の写し（BuildFrameModel）。
    nem::win::Theme theme;
    nem::win::Renderer renderer;
    nem::win::FaceTable faces;
};

App* g_app = nullptr;

void PostToMain(HWND hwnd, std::function<void()> fn); // 定義は WndProc の後

// 統合点 3（lineStyles）: 中核の Color → 描画の ColorRef、FaceStyle → Face の写し。
nem::win::ColorRef ToColorRef(const nem::Color& c) {
    switch (c.kind) {
    case nem::Color::Kind::Indexed: return nem::win::ColorRef::indexed(c.index);
    case nem::Color::Kind::Rgb:     return nem::win::ColorRef::fromRgb((static_cast<uint32_t>(c.r) << 16) | (static_cast<uint32_t>(c.g) << 8) | c.b);
    case nem::Color::Kind::Named:   return nem::win::ColorRef::named(c.name);
    default:                        return nem::win::ColorRef::none();
    }
}

nem::win::Face ToFace(const nem::FaceStyle& s) {
    nem::win::Face f;
    f.fg = ToColorRef(s.fg);
    f.bg = ToColorRef(s.bg);
    f.bold = s.bold;
    f.italic = s.italic;
    f.underline = s.underline;
    f.strike = s.strike;
    return f;
}

// 統合点 3（lineStyles）: 窓に見えている行の色（Highlighter の jit-lock）を StyleRun の列に直す。
//   Highlighter は行ごとに書記素ごとの StyleId を持つ。StyleRun は UTF-16 の区間なので Buffer::utf16Offset で直す。
//   見えている行数は描画側（Renderer）が格子から決めるためここでは分からず、topLine から kVisibleLinesGuess 行まで付ける。
constexpr long long kVisibleLinesGuess = 200;
std::vector<std::vector<nem::win::StyleRun>> BuildLineStyles(App& app, nem::Buffer& b, long long topLine) {
    std::vector<std::vector<nem::win::StyleRun>> out;
    const long long lineCount = b.lineCount();
    const long long last = std::min(lineCount - 1, topLine + kVisibleLinesGuess);
    if (topLine < 0 || topLine > last) return out;
    try { app.editor.highlighter.fontify(b, last); }
    catch (...) { return out; } // 色付けの失敗で描画を落とさない（既定の見た目で描く）
    const nem::StyleTable& table = app.editor.faces.styles();
    out.reserve(static_cast<size_t>(last - topLine + 1));
    for (long long line = topLine; line <= last; ++line) {
        std::vector<nem::win::StyleRun> runs;
        const std::vector<nem::StyleId>* ids = app.editor.highlighter.lineStyles(b, line);
        if (ids && !ids->empty()) {
            const long long startGrapheme = b.lineStartOfLine(line + 1); // 1 始まり
            const size_t lineUtf16 = b.utf16Offset(startGrapheme);
            size_t i = 0;
            while (i < ids->size()) {
                nem::StyleId id = (*ids)[i];
                size_t j = i + 1;
                while (j < ids->size() && (*ids)[j] == id) ++j;
                if (id != 0) {
                    nem::win::StyleRun r;
                    size_t s = b.utf16Offset(startGrapheme + static_cast<long long>(i)) - lineUtf16;
                    size_t e = b.utf16Offset(startGrapheme + static_cast<long long>(j)) - lineUtf16;
                    r.start = s;
                    r.length = e > s ? e - s : 0;
                    r.face = ToFace(table.style(id));
                    if (r.length > 0) runs.push_back(std::move(r));
                }
                i = j;
            }
        }
        out.push_back(std::move(runs));
    }
    return out;
}

// 統合点 7（styleAt）: 端末の見た目 TermStyle → 描画の Face。Default は none（既定の見た目）・Palette は indexed・Rgb は fromRgb。
//   Inverse は前景と背景を入れ替える（両方 Default なら既定色〈theme〉の RGB を入れ替えて使う）。Dim（SGR 2）は Face::dim（前景のアルファを落として描く）。
nem::win::Face ToFaceFromTerm(App& app, const nem::TermStyle& s) {
    auto conv = [](const nem::TermColor& c) -> nem::win::ColorRef {
        switch (c.kind) {
        case nem::TermColor::Palette: return nem::win::ColorRef::indexed(static_cast<int>(c.value));
        case nem::TermColor::Rgb:     return nem::win::ColorRef::fromRgb(c.value);
        default:                      return nem::win::ColorRef::none();
        }
    };
    nem::win::Face f;
    nem::win::ColorRef fg = conv(s.fg), bg = conv(s.bg);
    if (s.attrs & nem::TermInverse) {
        auto toRgb = [](const nem::win::Rgba& c) -> uint32_t {
            auto ch = [](float v) -> uint32_t { int i = static_cast<int>(v * 255.0f + 0.5f); return static_cast<uint32_t>(i < 0 ? 0 : (i > 255 ? 255 : i)); };
            return (ch(c.r) << 16) | (ch(c.g) << 8) | ch(c.b);
        };
        if (s.fg.kind == nem::TermColor::Default) fg = nem::win::ColorRef::fromRgb(toRgb(app.theme.foreground()));
        if (s.bg.kind == nem::TermColor::Default) bg = nem::win::ColorRef::fromRgb(toRgb(app.theme.background()));
        std::swap(fg, bg);
    }
    f.fg = fg;
    f.bg = bg;
    f.bold = (s.attrs & nem::TermBold) != 0;
    f.italic = (s.attrs & nem::TermItalic) != 0;
    f.underline = (s.attrs & nem::TermUnderline) != 0;
    f.strike = (s.attrs & nem::TermStrike) != 0;
    f.dim = (s.attrs & nem::TermDim) != 0;
    return f;
}

// 統合点 7（styleAt）: 端末のバッファの見えている行の色を StyleRun の列に直す（lineStyles と同じ型）。
//   TerminalBuffer::styleAt(行〈1 始まり〉, UTF-16 の桁) → スタイル番号 → session().styleOf → Face。番号 0 は既定（run を作らない）。
std::vector<std::vector<nem::win::StyleRun>> BuildTerminalLineStyles(App& app, nem::TerminalBuffer& tb, nem::Buffer& b, long long topLine) {
    std::vector<std::vector<nem::win::StyleRun>> out;
    const long long lineCount = b.lineCount();
    const long long last = std::min(lineCount - 1, topLine + kVisibleLinesGuess);
    if (topLine < 0 || topLine > last) return out;
    const nem::TerminalSession& session = tb.session();
    std::map<uint32_t, nem::win::Face> faceCache;
    out.reserve(static_cast<size_t>(last - topLine + 1));
    for (long long line = topLine; line <= last; ++line) {
        std::vector<nem::win::StyleRun> runs;
        const long long start = b.lineStartOfLine(line + 1);
        const long long end = b.lineEnd(start);
        const size_t s16 = b.utf16Offset(start);
        const size_t e16 = b.utf16Offset(end);
        size_t i = 0;
        const size_t n = e16 > s16 ? e16 - s16 : 0;
        while (i < n) {
            uint32_t id = tb.styleAt(line + 1, i);
            size_t j = i + 1;
            while (j < n && tb.styleAt(line + 1, j) == id) ++j;
            if (id != 0) {
                auto it = faceCache.find(id);
                if (it == faceCache.end()) it = faceCache.emplace(id, ToFaceFromTerm(app, session.styleOf(id))).first;
                nem::win::StyleRun r;
                r.start = i;
                r.length = j - i;
                r.face = it->second;
                runs.push_back(std::move(r));
            }
            i = j;
        }
        out.push_back(std::move(runs));
    }
    return out;
}

// 統合点 3: editor.frames() の写しを FrameModel に組む（窓ごとのポイントは Editor が同期済み）。columns は窓の幅（桁）。
nem::win::FrameModel BuildFrameModel(App& app, int columns) {
    nem::win::FrameModel m;
    nem::Frame& frame = app.editor.frames().current();
    std::vector<nem::Window*> order = frame.windows();
    const nem::Window* selected = &frame.selectedWindow();
    // isearch・query-replace のいまの一致（nem.mac の searchHighlight）
    std::optional<nem::win::GraphemeRange> match;
    if (app.editor.extras) {
        const auto* found = app.editor.extras->isearch.state();
        const auto* replacing = app.editor.extras->queryReplace.state();
        if (found && found->match) match = nem::win::GraphemeRange{ found->match->begin, found->match->end };
        else if (replacing && replacing->match) match = nem::win::GraphemeRange{ replacing->match->begin, replacing->match->end };
    }
    for (nem::Window* w : order) {
        // 位置（point・先頭行・リージョン）は描画の単位（UTF-16・0 始まり）に直して組む（ViewModel）
        nem::win::WindowView v = nem::win::makeWindowView(*w, w == selected, match);
        const long long topLine = static_cast<long long>(v.topLine);
        // 統合点 7: 端末のバッファのモード名は Term:char／Term:copy／Term:exited（端末でなければ空）。
        std::wstring term = app.editor.terminalHost().modeLineName(w->buffer());
        {
            nem::FileCoding coding; // ファイルの無いバッファは既定（UTF-8・LF）
            if (auto it = app.editor.fileStates.find(&w->buffer()); it != app.editor.fileStates.end()) coding = it->second.coding;
            const bool terminal = !term.empty();
            const bool readOnly = w->buffer().readOnly() || app.editor.modes.isReadOnly(&w->buffer());
            v.modeline = nem::win::modeLineText(*w, coding, readOnly, terminal,
                                                terminal ? term : app.editor.modes.modeLineName(&w->buffer()));
        }
        // 統合点 3: lineStyles（Highlighter の jit-lock → StyleRun）。端末のバッファは色付けの対象外。
        //   空のままなら Renderer が既定の見た目で描く。
        // 統合点 7: 端末のバッファは TerminalBuffer::styleAt（スタイル番号）→ TerminalSession::styleOf（TermStyle）→ Face で StyleRun を作る。
        if (term.empty()) {
            v.lineStyles = BuildLineStyles(app, w->buffer(), topLine);
        } else if (nem::TerminalBuffer* tb = app.editor.terminalHost().find(&w->buffer())) {
            v.lineStyles = BuildTerminalLineStyles(app, *tb, w->buffer(), topLine);
        }
        m.windows.push_back(std::move(v));
    }
    m.root = nem::win::toLayoutNode(frame.layout(), order);
    // 統合点 8: readSecret（API キー等）は入力を * に伏せる。長さは保つ（カーソル位置を変えない）。
    const std::wstring shownInput = app.minibufferSecret ? std::wstring(app.minibufferInput.size(), L'*') : app.minibufferInput;
    if (app.keyReadActive || app.charReadActive) {
        // 統合点 11: readKeySequence／readChar の問い。前置きの途中は "C-x-" のような途中表示を続ける（keys.md §5）。
        std::wstring pend = app.keyReadDispatcher.echoText();
        if (pend.empty() && !app.keyReadKeys.empty()) { for (size_t i = 0; i < app.keyReadKeys.size(); ++i) { if (i) pend += L' '; pend += app.keyReadKeys[i]; } pend += L'-'; }
        const nem::win::MinibufferLine line = nem::win::fitMinibuffer(app.keyReadPrompt, pend, pend.size(), L"", L"", columns);
        m.minibuffer = line.text;
        m.minibufferActive = true;
        m.minibufferCursor = line.cursor;
    } else if (app.minibufferActive) {
        // 打っている所（カーソルと、後ろに一時的に出す注記）が見えるように横へ送る
        const nem::win::MinibufferLine line = nem::win::fitMinibuffer(app.minibufferPrompt, shownInput, shownInput.size(),
                                                                     app.minibufferFlash, app.composition, columns);
        m.minibuffer = line.text;
        m.minibufferActive = true;
        m.minibufferCursor = line.cursor; // 注記の前にカーソル
    } else {
        m.minibuffer = app.echo; // エコー領域は nem.mac と同じく 1 行で、はみ出す右は切る
    }
    // 統合点 2: IME の未確定文字列（TSF の onCompositionChanged で写したもの。カーソル位置に下線で出す）
    //   ミニバッファが開いていればそこへ、そうでなければ選んでいる窓のポイントへ。
    if (app.minibufferActive) {
        m.composition = app.composition;
        m.compositionCaret = app.compositionCaret;
    } else {
        for (auto& v : m.windows) {
            if (!v.selected) continue;
            v.composition = app.composition;
            v.compositionCaret = app.compositionCaret;
        }
    }
    m.faces = &app.faces;
    return m;
}

// compile・grep は子の出力を別スレッドで読み、バッファへ移すのは UI スレッドの pump（CompileEngine）。
//   走っている間だけ主窓のタイマーで回し、全部終わったら止める。Renderer の kRedrawTimerId・kPreviewTimerId・0x5000〜 と重ねない。
constexpr UINT_PTR kCompileTimerId = 0x4F43; // 'OC'
constexpr UINT kCompilePumpIntervalMs = 50;

void EnsureCompileTimer(App& app) {
    if (!app.hwnd || app.compileTimerActive || !app.editor.compile || !app.editor.compile->running()) return;
    app.compileTimerActive = SetTimer(app.hwnd, kCompileTimerId, kCompilePumpIntervalMs, nullptr) != 0;
}

void OnCompileTimer(App& app, HWND hwnd) {
    bool changed = false;
    try { changed = app.editor.compile->pump(); }
    catch (const nem::NemError& e) { app.editor.echo(e.message); }
    if (!app.editor.compile->running()) { KillTimer(hwnd, kCompileTimerId); app.compileTimerActive = false; }
    if (changed) InvalidateRect(hwnd, nullptr, FALSE);
}

// 描画の前: 各窓の行数・桁数を格子から決めてポイントが見えるようにする（ViewModel の syncWindowGeometry）。
//   窓の大きさが替わったら、端末の大きさを追従させる pumpAll を描画の外（次のメッセージ）で回す。
void SyncWindowGeometry(App& app, HWND hwnd) {
    RECT client{};
    if (IsIconic(hwnd) || !GetClientRect(hwnd, &client) || client.right <= client.left || client.bottom <= client.top) return; // 最小化中は触らない
    if (nem::win::syncWindowGeometry(app.editor.frames().current(), app.renderer.gridSize(hwnd))) {
        PostToMain(hwnd, []() {
            if (g_app && g_app->editor.terminalHost().pumpAll()) InvalidateRect(g_app->hwnd, nullptr, FALSE);
        });
    }
}

void Paint(App& app, HWND hwnd) {
    EnsureCompileTimer(app); // compile・grep を起こした打鍵は必ず再描画を呼ぶ（外の口からの起動は afterBody も見る）
    SyncWindowGeometry(app, hwnd);
    nem::win::FrameModel model = BuildFrameModel(app, app.renderer.gridSize(hwnd).cols);
    app.renderer.paint(hwnd, model);
}

// 統合点 5: 前方一致の候補（opts.candidates から prefix で絞る）。
std::vector<std::wstring> MatchingCandidates(const App& app, const std::wstring& prefix) {
    std::vector<std::wstring> out;
    for (const auto& c : app.minibufferOpts.candidates) {
        if (c.size() >= prefix.size() && c.compare(0, prefix.size(), prefix) == 0) out.push_back(c);
    }
    return out;
}

// 共通の前置（候補の列の最長共通の頭）。
std::wstring CommonPrefix(const std::vector<std::wstring>& v) {
    if (v.empty()) return L"";
    std::wstring p = v[0];
    for (size_t i = 1; i < v.size() && !p.empty(); ++i) {
        size_t k = 0;
        while (k < p.size() && k < v[i].size() && p[k] == v[i][k]) ++k;
        p.resize(k);
    }
    return p;
}

// 統合点 11: ファイル名の補完候補（履歴名 file: load-file・find-file 等の問い）。入力をディレクトリ＋接頭辞に分け、
//   ディレクトリの中身から前方一致する名前を「打っていたディレクトリ ＋ 名前」の形で返す（ディレクトリは末尾に `\`。W-10）。
//   `~` は %USERPROFILE% に展開して探す（表示はそのまま `~` を保つ）。読めないディレクトリは候補なし（落とさない）。
std::vector<std::wstring> FileCompletionCandidates(const std::wstring& input) {
    namespace fs = std::filesystem;
    std::vector<std::wstring> out;
    size_t cut = input.find_last_of(L"\\/");
    std::wstring dirTyped = (cut == std::wstring::npos) ? L"" : input.substr(0, cut + 1);
    std::wstring prefix = (cut == std::wstring::npos) ? input : input.substr(cut + 1);
    std::wstring dirReal = dirTyped;
    if (!dirReal.empty() && dirReal[0] == L'~' && (dirReal.size() == 1 || dirReal[1] == L'\\' || dirReal[1] == L'/')) {
        wchar_t buf[MAX_PATH * 4] = {};
        DWORD n = GetEnvironmentVariableW(L"USERPROFILE", buf, static_cast<DWORD>(std::size(buf)));
        if (n > 0 && n < std::size(buf)) dirReal = std::wstring(buf, n) + dirReal.substr(1);
    }
    std::error_code ec;
    fs::path dirPath = dirReal.empty() ? fs::current_path(ec) : fs::path(dirReal);
    if (ec) return out;
    for (fs::directory_iterator it(dirPath, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::wstring name = it->path().filename().wstring();
        if (name.size() < prefix.size() || name.compare(0, prefix.size(), prefix) != 0) continue;
        std::error_code ec2;
        bool isDir = it->is_directory(ec2);
        out.push_back(dirTyped + name + (isDir ? L"\\" : L""));
    }
    std::sort(out.begin(), out.end());
    return out;
}

// 統合点 5: TAB の補完（前方一致）。1 件なら確定・複数なら共通の頭まで伸ばす・無ければ [No match]。
//   wordOnly（SPC）は次の区切り（空白・`-`）までだけ伸ばす。
//   統合点 11: 履歴名が file のときは候補をディレクトリの中身から作る（FileCompletionCandidates。opts.candidates は使わない）。
void CompleteMinibuffer(App& app, HWND hwnd, bool wordOnly) {
    std::vector<std::wstring> hits;
    if (app.minibufferHistory == L"file") {
        hits = FileCompletionCandidates(app.minibufferInput);
    } else {
        if (app.minibufferOpts.candidates.empty()) return;
        hits = MatchingCandidates(app, app.minibufferInput);
    }
    if (hits.empty()) { app.minibufferFlash = L" [No match]"; InvalidateRect(hwnd, nullptr, FALSE); return; }
    std::wstring target = (hits.size() == 1) ? hits[0] : CommonPrefix(hits);
    if (wordOnly && target.size() > app.minibufferInput.size()) {
        size_t cut = target.find_first_of(L" -", app.minibufferInput.size());
        if (cut != std::wstring::npos) target.resize(cut + 1);
    }
    if (target.size() <= app.minibufferInput.size()) {
        // 伸びない: 候補の一覧をエコーに出す（文言の体裁は最小。中核の一覧表示が入れば差し替える）
        if (hits.size() > 1) {
            // 統合点 11: ファイル補完の一覧はディレクトリを除いた名前だけ（末尾の `\` は残す）
            auto shown = [&](const std::wstring& h) -> std::wstring {
                if (app.minibufferHistory != L"file") return h;
                size_t endPos = (!h.empty() && (h.back() == L'\\' || h.back() == L'/')) ? h.size() - 1 : h.size();
                size_t cut = h.find_last_of(L"\\/", endPos ? endPos - 1 : 0);
                return (cut == std::wstring::npos) ? h : h.substr(cut + 1);
            };
            std::wstring list;
            for (size_t i = 0; i < hits.size() && i < 30; ++i) { if (i) list += L"  "; list += shown(hits[i]); }
            if (hits.size() > 30) list += L"  ...";
            app.minibufferFlash = L" {" + list + L"}";
        } else {
            app.minibufferFlash = L" [Sole completion]";
        }
    } else {
        app.minibufferInput = target;
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

// ミニバッファで文字列を聞き始める。RET で done(入力) を呼ぶ。opts は中核の AskOptions（統合点 5）。
void BeginMinibuffer(App& app, HWND hwnd, const std::wstring& prompt,
                     std::function<void(const std::wstring&)> done,
                     const nem::AskOptions& opts = {}, const std::wstring& history = L"") {
    app.minibufferActive = true;
    app.minibufferPrompt = prompt;
    app.minibufferInput = opts.initial;
    app.minibufferDone = std::move(done);
    app.minibufferOpts = opts;
    app.minibufferHistory = history;
    app.minibufferFlash.clear();
    app.minibufferCancel = nullptr;
    app.minibufferSecret = false;
    app.echo.clear();
    // 統合点 2（keys.md §7.2 ②）: 英字だけの読み込みの間は TSF で IME を閉じる（配列は替えない）。抜けるときに restoreImeOpen。
    if (opts.asciiOnly && app.tsf.isActive() && !app.imeClosedForMinibuffer) {
        app.tsf.setImeOpen(false);
        app.imeClosedForMinibuffer = true;
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

// ミニバッファを抜けるとき、閉じていた IME を元に戻す（RET・C-g の両方から）。
void RestoreImeAfterMinibuffer(App& app) {
    if (app.imeClosedForMinibuffer) {
        app.imeClosedForMinibuffer = false;
        if (app.tsf.isActive()) app.tsf.restoreImeOpen();
    }
}

// RET: 聞いていた続き（minibufferDone）があればそれを呼ぶ。無ければ M-x のコマンド名として登録簿を呼ぶ。
void RunMinibufferCommand(App& app, HWND hwnd) {
    std::wstring input = app.minibufferInput;
    // 統合点 5: requireMatch — 候補に無い入力は受けない（前方一致で 1 件に絞れるならそれに確定）。
    //   空の入力は受ける（nem.mac の minibufferCompleteAndExit と同じ。"Kill buffer (default x): " の RET は既定値）。
    if (app.minibufferOpts.requireMatch && !app.minibufferOpts.candidates.empty() && !input.empty()) {
        const auto& cs = app.minibufferOpts.candidates;
        bool exact = std::find(cs.begin(), cs.end(), input) != cs.end();
        if (!exact) {
            auto hits = MatchingCandidates(app, input);
            if (hits.size() == 1) { input = hits[0]; app.minibufferInput = input; }
            else { app.minibufferFlash = hits.empty() ? L" [No match]" : L" [Incomplete]"; InvalidateRect(hwnd, nullptr, FALSE); return; }
        }
    }
    auto done = std::move(app.minibufferDone);
    app.minibufferActive = false;
    app.minibufferInput.clear();
    app.minibufferPrompt.clear();
    app.minibufferDone = nullptr;
    app.minibufferOpts = {};
    app.minibufferFlash.clear();
    app.minibufferCancel = nullptr;
    app.minibufferSecret = false;
    RestoreImeAfterMinibuffer(app);
    // 未配線: 履歴への追加は中核（SearchMacroExtras）が askString の done の中で行う想定。ここでは名前を持つだけ。
    app.minibufferHistory.clear();
    if (done) {
        try { done(input); }
        catch (const nem::NemError& e) { app.editor.echo(e.message); }
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    if (input.empty()) { app.echo.clear(); return; }

    // 統合点 1: 登録簿は Editor のもの。eval-expression・load-file は Bindings が登録簿に載せる（対話は editor.askString）。
    //   Value 版の call は ExecuteHooks（対話の collect・前置引数・誤りのエコー）を通る。NemError はエコーに出して投げない。
    try {
        nem::Value r = app.registry.call(input, nem::Value::obj());
        (void)r; // 戻り値のエコーは ExecuteHooks 側（editor.echo）。ここでは重ねて出さない
    } catch (const nem::NemError& e) {
        app.editor.echo(e.message);
    }
}

// ミニバッファを抜ける（C-g）。
void QuitMinibuffer(App& app, HWND hwnd) {
    auto cancel = std::move(app.minibufferCancel);
    app.minibufferActive = false;
    app.minibufferInput.clear();
    app.minibufferPrompt.clear();
    app.minibufferDone = nullptr;
    app.minibufferCancel = nullptr;
    app.minibufferSecret = false;
    RestoreImeAfterMinibuffer(app);
    app.editor.echo(L"Quit");
    if (cancel) cancel(); // AssistHost の readString／readSecret に done(nullopt)（C-g）を返す
    InvalidateRect(hwnd, nullptr, FALSE);
}

// 統合点 11: readKeySequence／readChar の開始。問いをミニバッファに出し、打鍵の間は TSF で IME を閉じる（asciiOnly 相当）。
void BeginKeyRead(App& app, HWND hwnd, const std::wstring& prompt, std::function<void(const std::wstring&)> done, bool singleChar) {
    app.keyReadActive = !singleChar;
    app.charReadActive = singleChar;
    app.keyReadPrompt = prompt;
    app.keyReadKeys.clear();
    app.keyReadDispatcher.reset();
    app.keyReadDone = std::move(done);
    app.echo.clear();
    if (app.tsf.isActive() && !app.imeClosedForMinibuffer) {
        app.tsf.setImeOpen(false);
        app.imeClosedForMinibuffer = true;
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

// 統合点 11: 読み取りを終える（確定・C-g の両方から）。done を返して呼ぶ側が呼ぶ。
std::function<void(const std::wstring&)> EndKeyRead(App& app) {
    auto done = std::move(app.keyReadDone);
    app.keyReadActive = false;
    app.charReadActive = false;
    app.keyReadPrompt.clear();
    app.keyReadKeys.clear();
    app.keyReadDispatcher.reset();
    app.keyReadDone = nullptr;
    RestoreImeAfterMinibuffer(app);
    return done;
}

// 統合点 11: readKeySequence に 1 打。前置きなら続きを待ち、束縛（コマンド・self-insert）か未定義に届いたら done("C-x C-f" の形)。
void FeedKeyRead(App& app, HWND hwnd, const std::wstring& keyName) {
    app.keyReadKeys.push_back(keyName);
    nem::KeyDispatcher::Outcome o = app.keyReadDispatcher.feed(keyName, app.editor.keymaps.stack());
    if (o.kind == nem::KeyDispatcher::Kind::Prefix) { InvalidateRect(hwnd, nullptr, FALSE); return; }
    const std::vector<std::wstring>& keys = o.sequence.empty() ? app.keyReadKeys : o.sequence; // ESC を Meta に畳んだ列があればそれ
    std::wstring seq;
    for (size_t i = 0; i < keys.size(); ++i) { if (i) seq += L' '; seq += keys[i]; }
    auto done = EndKeyRead(app);
    if (o.kind == nem::KeyDispatcher::Kind::Quit) { app.editor.echo(L"Quit"); InvalidateRect(hwnd, nullptr, FALSE); return; }
    if (done) {
        try { done(seq); }
        catch (const nem::NemError& e) { app.editor.echo(e.message); }
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

// 統合点 11: C-g で読み取りを取り消す。
void QuitKeyRead(App& app, HWND hwnd) {
    EndKeyRead(app);
    app.editor.echo(L"Quit");
    InvalidateRect(hwnd, nullptr, FALSE);
}

// 統合点 2: WM_CHAR。ミニバッファが開いていればそこへ。それ以外は KeyTranslate を通して editor.insertText／feedKey。
void OnChar(App& app, HWND hwnd, WPARAM wParam, LPARAM lParam) {
    wchar_t ch = static_cast<wchar_t>(wParam);
    // 統合点 11: readChar は 1 文字で即確定（制御文字は捨てる。C-g は WM_KEYDOWN 側）。
    if (app.charReadActive) {
        if (ch < 0x20) return;
        auto done = EndKeyRead(app);
        if (done) {
            try { done(std::wstring(1, ch)); }
            catch (const nem::NemError& e) { app.editor.echo(e.message); }
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    // 統合点 11: readKeySequence。WM_KEYDOWN で既にキー名にした打鍵は Ignore。修飾の無い文字はその文字をキー名にする。
    if (app.keyReadActive) {
        auto r = nem::win::translateChar(wParam, lParam, app.keyReadDispatcher.pending());
        using K = nem::win::KeyTranslation::Kind;
        if (r.kind == K::Key && !r.keyName.empty()) FeedKeyRead(app, hwnd, r.keyName);
        else if (r.kind == K::Text && !r.text.empty()) FeedKeyRead(app, hwnd, r.text);
        return;
    }
    if (app.minibufferActive) {
        app.minibufferFlash.clear();
        if (ch == L'\r') { RunMinibufferCommand(app, hwnd); InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (ch == L'\b') { if (!app.minibufferInput.empty()) app.minibufferInput.pop_back(); InvalidateRect(hwnd, nullptr, FALSE); return; }
        if (ch == L'\t') { CompleteMinibuffer(app, hwnd, false); return; }          // 統合点 5: TAB 補完
        if (ch < 0x20) return; // 制御文字は捨てる（C-g は WM_KEYDOWN 側）
        if (app.minibufferOpts.spaceCompletes && !app.minibufferOpts.candidates.empty()) {
            if (ch == L' ') { CompleteMinibuffer(app, hwnd, true); return; }       // SPC で単語の補完
            if (ch == L'?') {                                                      // ? で候補の一覧
                auto hits = MatchingCandidates(app, app.minibufferInput);
                std::wstring list;
                for (size_t i = 0; i < hits.size() && i < 30; ++i) { if (i) list += L"  "; list += hits[i]; }
                if (hits.size() > 30) list += L"  ...";
                app.minibufferFlash = hits.empty() ? L" [No match]" : (L" {" + list + L"}");
                InvalidateRect(hwnd, nullptr, FALSE);
                return;
            }
        }
        if (app.minibufferOpts.asciiOnly && ch > 0x7E) return; // 英字だけの読み込み（IME は BeginMinibuffer で TSF が閉じている。保険の弾き）
        app.minibufferInput.push_back(ch);
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    auto r = nem::win::translateChar(wParam, lParam, app.editor.dispatcher.pending());
    using K = nem::win::KeyTranslation::Kind;
    if (r.kind == K::Text && !r.text.empty()) app.editor.insertText(r.text);
    else if (r.kind == K::Key && !r.keyName.empty()) app.editor.feedKey(r.keyName);
    else return;
    InvalidateRect(hwnd, nullptr, FALSE);
}

// 統合点 2: WM_KEYDOWN / WM_SYSKEYDOWN。Alt=Meta。処理したら true、OS に残すなら false（Alt+F4・Alt+Space・F10・W-15）。
bool OnKeyDown(App& app, HWND hwnd, WPARAM vk, LPARAM lParam, bool alt) {
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    // 統合点 11: readKeySequence／readChar の間。C-g は取り消し。Alt+F4・Alt+Space は OS に残す（W-15）。
    if (app.keyReadActive || app.charReadActive) {
        if (ctrl && vk == 'G') { QuitKeyRead(app, hwnd); return true; }
        if (alt && (vk == VK_F4 || vk == VK_SPACE)) return false;
        if (app.charReadActive) {
            // 文字は WM_CHAR で受ける。修飾つき・名前のキー（SPC を除く）はキー名のまま渡し、受け側が「1 文字を使います」と言う
            //   （nem.mac の feedCharReader）。
            auto key = nem::win::translateKeyDown(vk, lParam, false);
            if (key.kind != nem::win::KeyTranslation::Kind::Key || key.keyName == L"SPC") return false;
            auto done = EndKeyRead(app);
            if (done) {
                try { done(key.keyName); }
                catch (const nem::NemError& e) { app.editor.echo(e.message); }
            }
            InvalidateRect(hwnd, nullptr, FALSE);
            return true;
        }
        auto r = nem::win::translateKeyDown(vk, lParam, app.keyReadDispatcher.pending());
        using K = nem::win::KeyTranslation::Kind;
        if (r.kind == K::Key && !r.keyName.empty()) { FeedKeyRead(app, hwnd, r.keyName); return true; }
        if (r.kind == K::PassToOS) return false;
        return r.kind != K::Text; // Text は WM_CHAR に任せる。Ignore は食べる
    }
    if (app.minibufferActive) {
        // ミニバッファの間の処理。文字・TAB・RET・BS は WM_CHAR へ。履歴（M-p/M-n）は中核のコマンドに渡し、
        // 中核が minibufferText／setMinibufferText／flash（統合点 5 の 4 口）で UI に戻す。
        if (ctrl && vk == 'G') { QuitMinibuffer(app, hwnd); return true; }
        if (alt) {
            if (vk == VK_F4 || vk == VK_SPACE) return false;   // W-15: OS に残す
            if (vk == 'P') { app.editor.feedKey(L"M-p"); InvalidateRect(hwnd, nullptr, FALSE); return true; }
            if (vk == 'N') { app.editor.feedKey(L"M-n"); InvalidateRect(hwnd, nullptr, FALSE); return true; }
            return true; // ほかの Alt の組は食べる（OS のメニューを鳴らさない）
        }
        return false;
    }
    auto r = nem::win::translateKeyDown(vk, lParam, app.editor.dispatcher.pending());
    using K = nem::win::KeyTranslation::Kind;
    switch (r.kind) {
    case K::PassToOS: return false;
    case K::Ignore:   return false;
    case K::Text:     return false; // WM_CHAR に任せる
    case K::Key:
        // M-x は中核の keymap（execute-extended-command）が受ける。中核の対話は editor.askString（統合点 5）で UI に戻る。
        app.editor.feedKey(r.keyName);
        InvalidateRect(hwnd, nullptr, FALSE);
        return true;
    }
    return false;
}

// ---- 統合点 10: プレビューの窓（features.md §18） ----
//   バッファごとに 1 つの Win32 窓（NemWinPreview。題 "Preview: <バッファ名>"）に表示用の WebView2 を作り、モードの preview が返した HTML を
//   NavigateToString で出す。初めて出すときは nem の主窓の右隣（8 px あけて）に同じ大きさ（画面外ならモニタの作業領域に収める）。
//   相対の画像・CSS が引けるように、バッファのディレクトリを仮想ホスト nem.preview に割り当て（SetVirtualHostNameToFolderMapping）、
//   HTML の <head> に <base href="https://nem.preview/"> を差す。追従は主窓の SetTimer 250 ms（各窓のバッファの本文が変わっていれば preview を引き直す）。
constexpr UINT_PTR kPreviewTimerId = 0x4F52; // 'OR'（Renderer の kRedrawTimerId・AssistHost の 0x5000〜 と重ねない）
const wchar_t* kPreviewClassName = L"NemWinPreview";
const wchar_t* kPreviewHost = L"nem.preview";
using PreviewWindow = App::PreviewWindow;

// 窓のハンドルから PreviewWindow を引く（無ければ nullptr）。WndProc と非同期の完了ハンドラが使う（閉じた後に届いた完了を捨てるため）。
PreviewWindow* FindPreviewByHwnd(App& app, HWND hwnd) {
    for (auto& [b, pw] : app.previews) if (pw && pw->hwnd == hwnd) return pw.get();
    return nullptr;
}

PreviewWindow* FindPreview(App& app, nem::Buffer& b) {
    auto it = app.previews.find(&b);
    return it == app.previews.end() ? nullptr : it->second.get();
}

// 初回の置き場: 主窓の右隣（8 px あけて）・同じ大きさ。はみ出すならモニタの作業領域（タスクバーを除く）に収める。
RECT PreviewInitialRect(HWND mainHwnd) {
    RECT m{};
    if (!mainHwnd || !GetWindowRect(mainHwnd, &m)) return RECT{ CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT + 720, CW_USEDEFAULT + 640 };
    const LONG w = m.right - m.left, h = m.bottom - m.top;
    LONG x = m.right + 8, y = m.top;
    HMONITOR mon = MonitorFromWindow(mainHwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{}; mi.cbSize = sizeof(mi);
    if (mon && GetMonitorInfoW(mon, &mi)) {
        const RECT& wa = mi.rcWork;
        if (x + w > wa.right) x = wa.right - w;
        if (x < wa.left) x = wa.left;
        if (y + h > wa.bottom) y = wa.bottom - h;
        if (y < wa.top) y = wa.top;
    }
    return RECT{ x, y, x + w, y + h };
}

// ScriptHost と同じ利用者データのフォルダ（%LOCALAPPDATA%\nem\webview2）。同じフォルダならブラウザのプロセスを共有する。
std::wstring PreviewUserDataFolder() {
    wchar_t buf[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"";
    std::wstring dir = std::wstring(buf) + L"\\nem";
    CreateDirectoryW(dir.c_str(), nullptr);
    dir += L"\\webview2";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir;
}

// <head> の直後に <base> を差す（無ければ先頭に）。NavigateToString の文書は about:blank 由来なので、これが無いと相対の参照が解けない。
std::wstring WithPreviewBase(const std::wstring& html) {
    const std::wstring base = std::wstring(L"<base href=\"https://") + kPreviewHost + L"/\">";
    size_t p = html.find(L"<head>");
    if (p == std::wstring::npos) p = html.find(L"<HEAD>");
    if (p == std::wstring::npos) return base + html;
    return html.substr(0, p + 6) + base + html.substr(p + 6);
}

// バッファのディレクトリを仮想ホストに割り当てる（WebView2 の準備ができてから）。
void MapPreviewBase(PreviewWindow& pw, const std::wstring& dir) {
    if (!pw.webView || dir.empty()) return;
    ComPtr<ICoreWebView2_3> wv3;
    if (SUCCEEDED(pw.webView.As(&wv3)) && wv3)
        wv3->SetVirtualHostNameToFolderMapping(kPreviewHost, dir.c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
}

// HTML を出す。WebView2 の準備ができる前なら貯めて、準備後に出す。
//   作り直し（2 回目以降）はスクロールの位置を保つ: 先に window.scrollY を取り、取れたら NavigateToString（NavigationCompleted で scrollTo）。
void NavigatePreview(App& app, PreviewWindow& pw, const std::wstring& html) {
    if (!pw.ready || !pw.webView) { pw.pendingHtml = html; return; }
    HWND hwnd = pw.hwnd;
    std::wstring h = html;
    HRESULT hr = pw.webView->ExecuteScript(L"window.scrollY",
        Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [hwnd, h](HRESULT hrExec, LPCWSTR json) -> HRESULT {
                App* a = g_app;
                if (!a) return S_OK;
                PreviewWindow* p = FindPreviewByHwnd(*a, hwnd);
                if (!p || !p->webView) return S_OK; // 閉じた後に届いた
                p->scrollY = 0;
                if (SUCCEEDED(hrExec) && json) { try { p->scrollY = std::stod(json); } catch (...) { p->scrollY = 0; } }
                if (FAILED(p->webView->NavigateToString(h.c_str()))) a->editor.echo(L"preview: 表示に失敗しました");
                return S_OK;
            }).Get());
    if (FAILED(hr)) {
        pw.scrollY = 0;
        if (FAILED(pw.webView->NavigateToString(html.c_str()))) app.editor.echo(L"preview: 表示に失敗しました");
    }
}

LRESULT CALLBACK PreviewWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    App* app = g_app;
    switch (msg) {
    case WM_SIZE:
        if (app) {
            if (PreviewWindow* pw = FindPreviewByHwnd(*app, hwnd); pw && pw->controller) {
                RECT rc{}; GetClientRect(hwnd, &rc); pw->controller->put_Bounds(rc);
            }
        }
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (app) {
            // この窓の PreviewWindow だけ片付ける（他のバッファの窓は触らない）。
            for (auto it = app->previews.begin(); it != app->previews.end(); ++it) {
                PreviewWindow* pw = it->second.get();
                if (!pw || pw->hwnd != hwnd) continue;
                if (pw->controller) pw->controller->Close();
                pw->webView.Reset();
                pw->controller.Reset();
                pw->env.Reset();
                pw->hwnd = nullptr;
                pw->ready = false;
                // 中核へ「このバッファのプレビューを閉じた」と伝える（Editor::previewClosed。features.md §18「閉じたら追従をやめる」）。
                //   バッファは名前で引き直す（killBuffer の後なら引けない＝中核側の記録も既に無い。キーの Buffer* は参照しない）。
                if (nem::Buffer* b = app->editor.findBuffer(pw->bufferName)) {
                    if (b == it->first) app->editor.previewClosed(*b);
                }
                app->previews.erase(it);
                break;
            }
            if (app->previews.empty() && app->hwnd) KillTimer(app->hwnd, kPreviewTimerId);
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// バッファのプレビューの窓と WebView2 を新しく作る（題 "Preview: <バッファ名>"・主窓の右隣に同じ大きさ）。環境・コントローラは非同期。
//   失敗は nullptr（echo は呼ぶ側）。完了ハンドラは hwnd で PreviewWindow を引き直す（閉じた後に届いた完了は捨てる）。
PreviewWindow* CreatePreviewWindow(App& app, nem::Buffer& b, HINSTANCE hInstance) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = PreviewWndProc;
        wc.hInstance = hInstance;
        wc.lpszClassName = kPreviewClassName;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
        if (!RegisterClassW(&wc)) return nullptr;
        registered = true;
    }
    const RECT r = PreviewInitialRect(app.hwnd);
    const std::wstring title = L"Preview: " + b.name();
    HWND hwnd = CreateWindowExW(0, kPreviewClassName, title.c_str(), WS_OVERLAPPEDWINDOW,
                                r.left, r.top, r.right - r.left, r.bottom - r.top, nullptr, nullptr, hInstance, nullptr);
    if (!hwnd) return nullptr;
    auto pw = std::make_unique<PreviewWindow>();
    pw->hwnd = hwnd;
    pw->bufferName = b.name();
    PreviewWindow* raw = pw.get();
    app.previews[&b] = std::move(pw);
    std::wstring udf = PreviewUserDataFolder();
    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, udf.empty() ? nullptr : udf.c_str(), nullptr,
        Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [hwnd](HRESULT hrEnv, ICoreWebView2Environment* env) -> HRESULT {
                App* a = g_app;
                if (!a) return S_OK;
                PreviewWindow* p = FindPreviewByHwnd(*a, hwnd);
                if (!p) return S_OK; // 閉じた後に届いた
                if (FAILED(hrEnv) || !env) { a->editor.echo(L"preview: WebView2 の環境を作れません（ランタイムの有無を確かめる）"); return S_OK; }
                p->env = env;
                HRESULT h = env->CreateCoreWebView2Controller(
                    hwnd,
                    Microsoft::WRL::Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [hwnd](HRESULT hrCtl, ICoreWebView2Controller* ctl) -> HRESULT {
                            App* a2 = g_app;
                            if (!a2) return S_OK;
                            PreviewWindow* p2 = FindPreviewByHwnd(*a2, hwnd);
                            if (!p2) return S_OK; // 閉じた後に届いた
                            if (FAILED(hrCtl) || !ctl) { a2->editor.echo(L"preview: WebView2 を起こせません"); return S_OK; }
                            p2->controller = ctl;
                            if (FAILED(ctl->get_CoreWebView2(&p2->webView)) || !p2->webView) return S_OK;
                            RECT rc{}; GetClientRect(hwnd, &rc);
                            ctl->put_Bounds(rc);
                            ctl->put_IsVisible(TRUE);
                            // 作り直してもスクロールの位置を保つ（features.md §18）: 読み込みが終わったら、再表示の前に取った scrollY へ戻す。
                            p2->webView->add_NavigationCompleted(
                                Microsoft::WRL::Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                    [hwnd](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs*) -> HRESULT {
                                        App* a3 = g_app;
                                        if (!a3) return S_OK;
                                        PreviewWindow* p3 = FindPreviewByHwnd(*a3, hwnd);
                                        if (!p3 || !p3->webView || p3->scrollY <= 0) return S_OK;
                                        const std::wstring js = L"window.scrollTo(0, " + std::to_wstring(p3->scrollY) + L")";
                                        p3->webView->ExecuteScript(js.c_str(),
                                            Microsoft::WRL::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
                                                [](HRESULT, LPCWSTR) -> HRESULT { return S_OK; }).Get());
                                        return S_OK;
                                    }).Get(), nullptr);
                            if (nem::Buffer* b2 = a2->editor.findBuffer(p2->bufferName)) MapPreviewBase(*p2, b2->defaultDirectory());
                            p2->ready = true;
                            if (!p2->pendingHtml.empty()) {
                                std::wstring h2 = std::move(p2->pendingHtml);
                                p2->pendingHtml.clear();
                                NavigatePreview(*a2, *p2, h2);
                            }
                            return S_OK;
                        }).Get());
                if (FAILED(h)) a->editor.echo(L"preview: WebView2 を起こせません");
                return S_OK;
            }).Get());
    if (FAILED(hr)) { DestroyWindow(hwnd); return nullptr; } // WM_DESTROY が map から消す
    ShowWindow(hwnd, SW_SHOWNOACTIVATE); // 焦点は主窓に残す（打ち続けられる）
    return raw;
}

// editor.showPreview の中身。バッファの窓が無ければ作り、あれば前に出す（焦点は主窓のまま）。HTML を出し、250 ms の追従を始める。
void ShowPreview(App& app, nem::Buffer& b, const std::wstring& html) {
    HINSTANCE hInst = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(app.hwnd, GWLP_HINSTANCE));
    PreviewWindow* pw = FindPreview(app, b);
    if (pw && !pw->hwnd) { app.previews.erase(&b); pw = nullptr; }
    if (!pw) {
        pw = CreatePreviewWindow(app, b, hInst);
        if (!pw) { app.editor.echo(L"preview: 窓を作れません"); return; }
    } else {
        // 既にあれば前に出して作り直すだけ（features.md §18）。題はバッファ名の変更（rename）に追従させる。
        SetWindowTextW(pw->hwnd, (L"Preview: " + b.name()).c_str());
        SetWindowPos(pw->hwnd, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    pw->bufferName = b.name();
    pw->lastText = b.text();
    MapPreviewBase(*pw, b.defaultDirectory()); // 準備前なら ready の中で引き直す
    NavigatePreview(app, *pw, WithPreviewBase(html));
    SetTimer(app.hwnd, kPreviewTimerId, 250, nullptr);
}

// 250 ms ごと: 各窓のバッファの本文が変わっていれば preview を引き直して出す。バッファが消えていればその窓を閉じる。
void OnPreviewTimer(App& app) {
    if (app.previews.empty()) { KillTimer(app.hwnd, kPreviewTimerId); return; }
    std::vector<HWND> gone;
    for (auto& [key, pw] : app.previews) {
        if (!pw || !pw->hwnd) continue;
        nem::Buffer* b = app.editor.findBuffer(pw->bufferName);
        if (!b || b != key) { gone.push_back(pw->hwnd); continue; } // バッファが消えた（killBuffer の closePreview が届かなかったときの保険）
        if (b->text() == pw->lastText) continue;
        pw->lastText = b->text();
        std::optional<std::wstring> html;
        try { html = app.editor.modes.previewHTML(b, b->text(), b->defaultDirectory()); }
        catch (const nem::NemError& e) { app.editor.echo(e.message); continue; }
        catch (...) { continue; }
        if (html) NavigatePreview(app, *pw, WithPreviewBase(*html));
    }
    for (HWND h : gone) DestroyWindow(h); // 反復の外で（WM_DESTROY が map から消す）
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    App* app = g_app;
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        if (app) Paint(*app, hwnd);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        if (app) app->renderer.resize(LOWORD(lParam), HIWORD(lParam));
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1; // Direct2D が全部塗る
    case WM_TIMER:
        // 統合点 3: 再描画の束ね（Renderer::requestRedraw が 16 ms に 1 回の InvalidateRect にする）。
        if (app && wParam == nem::win::kRedrawTimerId) { app->renderer.onRedrawTimer(hwnd); return 0; }
        if (app && wParam == kCompileTimerId) { OnCompileTimer(*app, hwnd); return 0; }
        // 統合点 10: プレビューの 250 ms の追従。
        if (app && wParam == kPreviewTimerId) { OnPreviewTimer(*app); return 0; }
        // 統合点 8: AssistHost::setTimer の 1 回きりのタイマー。呼ぶ前に表から外す（中で setTimer を呼び直しても壊れない）。
        if (app) {
            auto it = app->timers.find(wParam);
            if (it != app->timers.end()) {
                auto fn = std::move(it->second);
                app->timers.erase(it);
                KillTimer(hwnd, wParam);
                if (fn) {
                    try { fn(); }
                    catch (const nem::NemError& e) { app->editor.echo(e.message); }
                }
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
        }
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_DPICHANGED:
        // 統合点 3: Per-Monitor V2。OS の勧める矩形に動かし Renderer に DPI を伝える。
        if (app) return nem::win::onDpiChanged(hwnd, wParam, lParam, app->renderer, kFontSize);
        return 0;
    case nem::win::WM_NEM_THEME_CHANGED:
        // 統合点 9: OS の明暗・アクセント色の変化（Theme::watch）。
        if (app) {
            app->theme = nem::win::Theme::fromSystem();
            app->renderer.setTheme(app->theme);
            app->theme.applyToTitleBar(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_SETFOCUS:
        if (app) app->tsf.onFocus(true);   // 統合点 2: TSF に焦点を伝える
        return 0;
    case WM_KILLFOCUS:
        if (app) app->tsf.onFocus(false);
        return 0;
    case WM_SYSKEYDOWN:
        if (app && OnKeyDown(*app, hwnd, wParam, lParam, true)) return 0;
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_KEYDOWN:
        if (!app) return DefWindowProc(hwnd, msg, wParam, lParam);
        // 統合点 2（keys.md §7.1 ①）: 前置きの途中でなければ IME（TIP）に先に見せる。食べたら何もしない。
        //   ただし Ctrl／Alt を押した組（C-e など）は、未確定文字列が無ければ IME に見せない（IME が食うと C-e が効かない）。
        {
            const bool chord = (GetKeyState(VK_CONTROL) & 0x8000) != 0 || (GetKeyState(VK_MENU) & 0x8000) != 0;
            if (!app->editor.dispatcher.pending() && app->tsf.isActive() && (!chord || app->tsf.isComposing()) &&
                app->tsf.handleKeyDown(wParam, lParam)) return 0;
        }
        if (OnKeyDown(*app, hwnd, wParam, lParam, false)) {
            // Key として処理した打鍵（ESC x → M-x など）は、TranslateMessage が続けて積む WM_CHAR を捨てる。
            // 捨てないと、開いたばかりのミニバッファに 'x' が入る。
            // 捨てるのは同じキー（同じスキャンコード）の WM_CHAR だけ。次の打鍵の文字まで巻き込まない。
            MSG chr;
            const UINT scan = static_cast<UINT>((lParam >> 16) & 0xFF);
            while (PeekMessageW(&chr, hwnd, WM_CHAR, WM_DEADCHAR, PM_NOREMOVE) &&
                   static_cast<UINT>((chr.lParam >> 16) & 0xFF) == scan) {
                PeekMessageW(&chr, hwnd, WM_CHAR, WM_DEADCHAR, PM_REMOVE);
            }
            return 0;
        }
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_KEYUP:
        if (app && app->tsf.isActive() && app->tsf.handleKeyUp(wParam, lParam)) return 0;
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_SYSCHAR:
        // Alt の組の WM_SYSCHAR をメニューのニーモニックとして鳴らさせない（Alt+Space は WM_SYSKEYDOWN で OS に残している）。
        return 0;
    case WM_CHAR:
        if (app) OnChar(*app, hwnd, wParam, lParam);
        return 0;
    case WM_COPYDATA:
        // 統合点 1: 2 つ目の nem（Launch::sendToRunningInstance）からの find-file。要求が空なら前に出すだけ。
        if (!app) return 0;
        return static_cast<LRESULT>(nem::launch::onCopyData(static_cast<std::intptr_t>(lParam),
            [app](const nem::launch::OpenRequest& r) {
                try { app->registry.call(L"find-file", r.toArgs()); }
                catch (const nem::NemError& e) { app->editor.echo(e.message); }
                InvalidateRect(app->hwnd, nullptr, FALSE);
            },
            [hwnd]() { SetForegroundWindow(hwnd); }));
    case WM_NEM_RUN_ON_MAIN: {
        // 統合点 4: runOnMain／redisplay／Dispatcher／端末の wake が別スレッドから PostMessage した処理を UI スレッドで走らせる。
        auto* fn = reinterpret_cast<std::function<void()>*>(wParam);
        if (fn) {
            try { (*fn)(); }
            catch (const nem::NemError& e) { if (app) app->editor.echo(e.message); }
            catch (...) {}
            delete fn;
        }
        return 0;
    }
    case WM_DESTROY:
        // 統合点 9: D&D を外す（RevokeDragDrop）。窓が消える前に。
        if (app && app->dropTarget) { nem::drop::detach(hwnd, app->dropTarget); app->dropTarget = nullptr; }
        // 統合点 10: 開いているプレビューの窓を全部閉じる（PreviewWndProc の WM_DESTROY が WebView2 を片付け、map から消す）。
        if (app && !app->previews.empty()) {
            KillTimer(hwnd, kPreviewTimerId);
            std::vector<HWND> hs;
            for (auto& [b, pw] : app->previews) if (pw && pw->hwnd) hs.push_back(pw->hwnd);
            for (HWND h : hs) DestroyWindow(h); // 反復の外で（WM_DESTROY が map を変える）
        }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

// 別スレッドから UI スレッドへ処理を届ける（PostMessage）。hwnd が無ければその場で呼ぶ。
void PostToMain(HWND hwnd, std::function<void()> fn) {
    if (!hwnd) { fn(); return; }
    auto* heap = new std::function<void()>(std::move(fn));
    if (!PostMessageW(hwnd, WM_NEM_RUN_ON_MAIN, reinterpret_cast<WPARAM>(heap), 0)) delete heap;
}

// 落ちた原因を %TEMP%\nem-crash.txt に残す（terminate と未捕捉の SEH。モジュール内の RVA は nem.map で関数名に引く）。
void WriteCrashLog(const std::wstring& text) {
    wchar_t tmp[MAX_PATH] = {};
    DWORD n = GetTempPathW(MAX_PATH, tmp);
    if (n == 0 || n >= MAX_PATH) return;
    std::wstring path = std::wstring(tmp) + L"nem-crash.txt";
    HANDLE h = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    std::wstring line = text + L"\r\n";
    int bytes = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), nullptr, 0, nullptr, nullptr);
    if (bytes > 0) {
        std::string u8(static_cast<size_t>(bytes), '\0');
        WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()), u8.data(), bytes, nullptr, nullptr);
        DWORD written = 0;
        WriteFile(h, u8.data(), static_cast<DWORD>(u8.size()), &written, nullptr);
    }
    CloseHandle(h);
}

LONG WINAPI CrashFilter(EXCEPTION_POINTERS* ep) {
    const auto base = reinterpret_cast<ULONG_PTR>(GetModuleHandleW(nullptr));
    const auto addr = reinterpret_cast<ULONG_PTR>(ep->ExceptionRecord->ExceptionAddress);
    wchar_t buf[256];
    swprintf(buf, 256, L"SEH code=0x%08lX rva=0x%llX (nem.exe base) access=%llu addr=0x%llX",
             static_cast<unsigned long>(ep->ExceptionRecord->ExceptionCode),
             static_cast<unsigned long long>(addr - base),
             ep->ExceptionRecord->NumberParameters > 0 ? static_cast<unsigned long long>(ep->ExceptionRecord->ExceptionInformation[0]) : 0ULL,
             ep->ExceptionRecord->NumberParameters > 1 ? static_cast<unsigned long long>(ep->ExceptionRecord->ExceptionInformation[1]) : 0ULL);
    WriteCrashLog(buf);
    return EXCEPTION_CONTINUE_SEARCH;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    SetUnhandledExceptionFilter(CrashFilter);
    std::set_terminate([] {
        std::wstring msg = L"terminate";
        try {
            if (auto e = std::current_exception()) std::rethrow_exception(e);
        } catch (const nem::NemError& ex) {
            msg = L"terminate NemError: " + ex.message;
        } catch (const std::exception& ex) {
            const char* w = ex.what();
            int n = MultiByteToWideChar(CP_ACP, 0, w, -1, nullptr, 0);
            std::wstring ws(n > 0 ? static_cast<size_t>(n - 1) : 0, L'\0');
            if (n > 1) MultiByteToWideChar(CP_ACP, 0, w, -1, ws.data(), n);
            msg = L"terminate std::exception: " + ws;
        } catch (...) {
            msg = L"terminate unknown exception";
        }
        WriteCrashLog(msg);
        std::abort();
    });
    // 統合点 1: 起動の口（Launch）。+行・nemac: URL・単一インスタンス。2 つ目なら起動中の nem へ渡して終わる。
    nem::launch::SingleInstance inst;
    auto reqs = nem::launch::parseCommandLine(GetCommandLineW());
    if (!inst.isFirst()) { nem::launch::sendToRunningInstance(reqs); return 0; }

    // COM（TSF・WebView2・ジャンプリスト・D&D が使う。STA）。統合点 9: D&D（RegisterDragDrop）には OLE が要るので
    // OleInitialize で初期化する（中で CoInitializeEx(STA) も済む。終わりは OleUninitialize）。
    HRESULT coHr = OleInitialize(nullptr);
    bool coInited = SUCCEEDED(coHr);

    // 統合点 9: ジャンプリスト・トーストで使う AppUserModelID（窓を作る前に 1 回。失敗しても続ける）。
    nem::jumplist::setAppUserModelId();

    App app;
    g_app = &app;
    // Editor の構築子が survival・builtins・file・frame・partial-edit・feature の登録と custom.json の読み込みを済ませる。
    app.editor.echoCallback = [&app](const std::wstring& text) {
        app.echo = text;
        if (app.hwnd) InvalidateRect(app.hwnd, nullptr, FALSE);
    };
    app.editor.currentBuffer().setText(L"nem.win\nM-x でコマンド名を打ち RET で呼ぶ。C-g でやめる。\n");
    app.echo = L"nem.win: M-x find-file を試す";

    // 統合点 3: 外観（UISettings の明暗・アクセント）と描画（DirectWrite・Direct2D）。DPI は Per-Monitor V2（窓を作る前に 1 回）。
    nem::win::enablePerMonitorV2();
    app.theme = nem::win::Theme::fromSystem();
    if (!app.renderer.init(app.theme, kFontSize)) {
        MessageBoxW(nullptr, L"Direct2D / DirectWrite の初期化に失敗しました", kTitle, MB_ICONERROR);
        return 1;
    }

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = nem::launch::mainWindowClassName(); // NEM_HOME を分けた起動は別の名前（利用者の nem へ渡さない）
    wc.hCursor = LoadCursor(nullptr, IDC_IBEAM);
    wc.hbrBackground = nullptr;
    if (!RegisterClassW(&wc)) return 1;

    HWND hwnd = CreateWindowExW(0, nem::launch::mainWindowClassName(), kTitle, WS_OVERLAPPEDWINDOW,
                                CW_USEDEFAULT, CW_USEDEFAULT, 960, 640,
                                nullptr, nullptr, hInstance, nullptr);
    if (!hwnd) return 1;
    app.hwnd = hwnd;
    // 統合点 3・9: 窓の DPI を Renderer に伝え、タイトルバーを明暗に合わせ、テーマの変化（WM_NEM_THEME_CHANGED）を見る。
    app.renderer.setDpi(nem::win::dpiForWindow(hwnd));
    app.theme.applyToTitleBar(hwnd);
    uint64_t themeToken = nem::win::Theme::watch(hwnd);
    ShowWindow(hwnd, nCmdShow);

    // 統合点 2: IME（TSF）。確定文字は insertText、未確定文字列は FrameModel::composition、候補窓の位置は Renderer::caretRect。
    // 起こせなければ IME 無しで動く（isActive が false。WM_CHAR の文字はそのまま入る）。
    {
        nem::win::TsfCallbacks cb;
        cb.onCommit = [&app](const std::wstring& text) {
            if (text.empty()) return;
            if (app.minibufferActive) { app.minibufferInput += text; }
            else {
                try { app.editor.insertText(text); }
                catch (const nem::NemError& e) { app.editor.echo(e.message); }
            }
            if (app.hwnd) InvalidateRect(app.hwnd, nullptr, FALSE);
        };
        cb.onCompositionChanged = [&app](const std::wstring& composition, size_t caret) {
            app.composition = composition;
            app.compositionCaret = caret;
            if (app.hwnd) InvalidateRect(app.hwnd, nullptr, FALSE);
        };
        cb.caretRectProvider = [&app](RECT& out) {
            auto r = app.renderer.caretRect();
            if (!r) return false;
            out = *r;
            return true;
        };
        app.tsf.init(hwnd, std::move(cb)); // 失敗しても続ける（IME 無し）
    }

    // 統合点 9: エクスプローラーからの D&D。落とされた物は find-file で開く（ディレクトリも同じ口）。失敗なら nullptr（D&D 無しで続ける）。
    app.dropTarget = nem::drop::attach(hwnd, [&app](const nem::launch::OpenRequest& r) {
        try { app.registry.call(L"find-file", r.toArgs()); }
        catch (const nem::NemError& e) { app.editor.echo(e.message); }
        if (app.hwnd) InvalidateRect(app.hwnd, nullptr, FALSE);
    });

    // 統合点 9: ファイルの関連付け・nemac: の登録（HKCU・W-24。最初の nem のときだけ＝ここは isFirst の後なので常に最初）。
    // 既に同じ値なら書かない。失敗しても起動は続ける（結果は起動のまとめの echo に）。
    // 環境変数 NEM_NO_SHELL_REGISTER が立っていたら、シェルへの書き込み（関連付け・nemac:・ジャンプリスト・最近使ったファイル）をしない
    //   （撮影・確かめで build の nem.exe を起こすとき、利用者の関連付けを build の exe に向けないため）。
    const bool noShellRegister = GetEnvironmentVariableW(L"NEM_NO_SHELL_REGISTER", nullptr, 0) > 1;
    std::wstring startupNotes;
    if (!noShellRegister) {
        const std::wstring exePath = nem::assoc::currentExePath();
        auto reg = nem::assoc::registerIfNeeded(exePath);
        if (reg.written > 0) startupNotes += L"関連付け " + std::to_wstring(reg.written) + L" 件を登録。";
        if (!reg.ok()) startupNotes += L"関連付けの失敗 " + std::to_wstring(reg.errors.size()) + L" 件: " + reg.errors.front() + L" ";
        // 統合点 9: ジャンプリスト（タスク「新しい窓」＋ 最近使ったファイル）。失敗しても続ける。
        std::wstring jl = nem::jumplist::rebuild(exePath);
        if (!jl.empty()) startupNotes += L"ジャンプリスト: " + jl;
    }
    if (!startupNotes.empty()) app.echo = startupNotes;

    // 統合点 9: 最近使ったファイル（SHAddToRecentDocs）。find-file／save-buffer／write-file の本体の後に、いまのバッファのパスを渡す。
    // Editor（installEditorHost）が入れた afterBody は先に呼ぶ（上書きしない・包むだけ）。
    if (!noShellRegister) {
        auto prevAfterBody = app.registry.hooks.afterBody;
        app.registry.hooks.afterBody = [&app, prevAfterBody](const std::wstring& name) {
            if (prevAfterBody) prevAfterBody(name);
            if (name == L"find-file" || name == L"save-buffer" || name == L"write-file") {
                const std::wstring& p = app.editor.currentBuffer().filePath();
                if (!p.empty()) nem::jumplist::noteRecentFile(p);
            }
        };
    }

    {
        auto prevAfterBody = app.registry.hooks.afterBody;
        app.registry.hooks.afterBody = [&app, prevAfterBody](const std::wstring& name) {
            if (prevAfterBody) prevAfterBody(name);
            EnsureCompileTimer(app);
        };
    }

    // 統合点 4: 主スレッドへの渡し口（別スレッドから PostMessage）。remoteHost の runOnMain は editor.runOnMain を使う。
    app.editor.runOnMain = [hwnd](std::function<void()> fn) { PostToMain(hwnd, std::move(fn)); };
    app.editor.redisplay = [hwnd]() { InvalidateRect(hwnd, nullptr, FALSE); };
    // save-buffers-kill-terminal（C-x C-c）の終了の口。未保存の確かめは中核が済ませている。WM_CLOSE → DestroyWindow → WM_DESTROY の既存の終了処理へ流す。
    app.editor.quitHandler = [hwnd]() { PostMessageW(hwnd, WM_CLOSE, 0, 0); };

    // 統合点 5: ミニバッファで尋ねる口。askString は 4 引数（AskOptions つき）で差し込む（3 引数だと補完が落ちる）。
    app.editor.askString = [&app, hwnd](const std::wstring& prompt, const std::wstring& history,
                                        nem::AskStringHook::Done done, const nem::AskOptions& opts) {
        BeginMinibuffer(app, hwnd, prompt, std::move(done), opts, history);
    };
    app.editor.askNumber = [&app, hwnd](const std::wstring& prompt, std::function<void(long long)> done) {
        BeginMinibuffer(app, hwnd, prompt, [&app, done](const std::wstring& s) {
            try { done(std::stoll(s)); }
            catch (const std::exception&) { app.editor.echo(L"数ではありません: " + s); }
        });
    };
    // 履歴（M-p/M-n）の 4 口。文言・履歴の中身は中核（SearchMacroExtras）が持つ。NemWin は入力欄の読み書きだけ。
    app.editor.currentHistoryName = [&app]() -> std::optional<std::wstring> {
        if (!app.minibufferActive) return std::nullopt;
        return app.minibufferHistory;
    };
    app.editor.minibufferText = [&app]() { return app.minibufferInput; };
    app.editor.setMinibufferText = [&app, hwnd](const std::wstring& s) { app.minibufferInput = s; InvalidateRect(hwnd, nullptr, FALSE); };
    app.editor.flash = [&app, hwnd](const std::wstring& s) { app.minibufferFlash = s; InvalidateRect(hwnd, nullptr, FALSE); };

    // 統合点 7: 端末のバッファ（TerminalHost）。wake は読み取りスレッドから来る → PostMessage → UI で pumpAll → 再描画。
    {
        auto& th = app.editor.terminalHost();
        th.hooks.windows = [&app]() { return app.editor.frames().allWindows(); };
        th.hooks.redraw = [hwnd]() { InvalidateRect(hwnd, nullptr, FALSE); };
        th.hooks.wake = [hwnd]() {
            PostToMain(hwnd, []() {
                if (!g_app) return;
                if (g_app->editor.terminalHost().pumpAll()) InvalidateRect(g_app->hwnd, nullptr, FALSE);
            });
        };
        th.hooks.defaultColors = [&app]() -> std::pair<uint32_t, uint32_t> {
            auto toRgb = [](const nem::win::Rgba& c) -> uint32_t {
                auto ch = [](float v) -> uint32_t { int i = static_cast<int>(v * 255.0f + 0.5f); return static_cast<uint32_t>(i < 0 ? 0 : (i > 255 ? 255 : i)); };
                return (ch(c.r) << 16) | (ch(c.g) << 8) | ch(c.b);
            };
            return { toRgb(app.theme.foreground()), toRgb(app.theme.background()) };
        };
    }

    // 統合点 6: OS のクリップボード（CF_UNICODETEXT・LF⇄CRLF・W-20）。kill → 書く、yank の前 → 読む。
    app.clipboard.init(hwnd);
    app.editor.clipboardWrite = [&app](const std::wstring& s) { app.clipboard.writeText(s); };
    app.editor.clipboardRead = [&app]() -> std::optional<std::wstring> { return app.clipboard.readText(); };

    // JS エンジン（W-2）: 非表示の WebView2 を起こす。親は ScriptHost 自前の非表示窓（メイン窓のフォーカスに触らせない）。
    // 初期化は非同期。最初の eval が準備を待つ（ScriptHost::eval）。
    app.script = std::make_unique<nem::ScriptHost>(app.registry, [&app](const std::wstring& text) {
        app.editor.echo(text);
    });
    if (!app.script->start(nullptr)) {
        app.script.reset();
        app.editor.echo(L"JS error: WebView2 を起こせません（ランタイムの有無を確かめる）");
    }

    // 統合点 1: nem.* の受け皿 → 同梱の JS（Resources/modes/*.js）→ ~/.nem/init.js。
    std::wstring exeDir;
    {
        wchar_t buf[MAX_PATH * 4] = {};
        DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
        exeDir.assign(buf, n);
        size_t slash = exeDir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) exeDir.erase(slash);
    }
    if (app.script) {
        app.bindings = std::make_unique<nem::Bindings>(app.editor, *app.script);
        nem::Loader loader(*app.script);
        auto r = loader.loadAll(nem::Loader::bundledModesDirectory(exeDir), nem::Loader::initJsPath());
        if (!r.summary.empty()) app.editor.echo(r.summary);
    }

    // 統合点 1・8: LLM の仕組み（NemAssist）。Dispatcher は PostMessage で UI スレッドへ（統合点 4 と同じ作法）。
    app.llmSettings = std::make_unique<nem::assist::LLMSettings>();
    app.secrets = std::make_unique<nem::assist::Secrets>();
    app.http = std::make_unique<nem::assist::Http>([hwnd](std::function<void()> fn) { PostToMain(hwnd, std::move(fn)); });
    app.llm = std::make_unique<nem::assist::LLMClient>(*app.llmSettings, *app.secrets, *app.http);
    {
        // 統合点 8: AssistHost。文言・候補は NemAssist が持ち、NemWin はミニバッファ・タイマー・窓だけを貸す。
        nem::assist::AssistHost host;
        App* appPtr = &app;
        host.readString = [appPtr, hwnd](const std::wstring& prompt, std::vector<std::wstring> completions, bool requireMatch,
                                         const std::wstring& history, std::function<void(std::optional<std::wstring>)> done) {
            auto shared = std::make_shared<std::function<void(std::optional<std::wstring>)>>(std::move(done));
            nem::AskOptions opts;
            opts.candidates = std::move(completions);
            opts.requireMatch = requireMatch;
            BeginMinibuffer(*appPtr, hwnd, prompt,
                            [shared](const std::wstring& s) { if (*shared) (*shared)(s); },
                            opts, history);
            appPtr->minibufferCancel = [shared]() { if (*shared) (*shared)(std::nullopt); };
        };
        host.readSecret = [appPtr, hwnd](const std::wstring& prompt, std::function<void(std::optional<std::wstring>)> done) {
            auto shared = std::make_shared<std::function<void(std::optional<std::wstring>)>>(std::move(done));
            BeginMinibuffer(*appPtr, hwnd, prompt,
                            [shared](const std::wstring& s) { if (*shared) (*shared)(s); });
            appPtr->minibufferSecret = true; // BuildFrameModel で * に伏せる（BeginMinibuffer が false に戻すので後で立てる）
            appPtr->minibufferCancel = [shared]() { if (*shared) (*shared)(std::nullopt); };
        };
        host.minibufferBusy = [appPtr]() { return appPtr->minibufferActive; };
        host.setTimer = [appPtr, hwnd](unsigned ms, std::function<void()> f) {
            UINT_PTR id = appPtr->nextTimerId++;
            appPtr->timers[id] = std::move(f);
            if (!SetTimer(hwnd, id, ms == 0 ? 1u : ms, nullptr)) {
                // SetTimer が失敗したら UI スレッドの次の回で呼ぶ（落とさない）
                auto fn = std::move(appPtr->timers[id]);
                appPtr->timers.erase(id);
                PostToMain(hwnd, std::move(fn));
            }
        };
        host.displayBuffer = [appPtr, hwnd](const std::wstring& bufferName) {
            if (auto* b = appPtr->editor.findBuffer(bufferName)) appPtr->editor.showInOtherWindow(*b);
            InvalidateRect(hwnd, nullptr, FALSE);
        };
        // clock は未設定（NemAssist の既定の時計を使う）
        app.assistant = std::make_unique<nem::assist::Assistant>(app.editor, &app.editor.options, *app.llm, std::move(host));
        if (app.bindings) {
            app.assistant->presets.find = app.bindings->presetFinderAs<nem::assist::AIPreset>();
            app.assistant->presets.names = app.bindings->presetNames();
        }
        app.assistant->install(); // 登録簿が揃った後に 1 回
    }

    // 統合点 10: editor.showPreview（features.md §18）。別の Win32 窓（NemWinPreview）の WebView2 に HTML を出し、
    //   バッファのディレクトリを仮想ホスト nem.preview に割り当て（相対の参照の基準）、SetTimer 250 ms で本文の変化に追従する。
    //   窓を閉じたら（WM_DESTROY）中核へ previewClosed を伝えて追従を止め、次の preview-buffer で作り直す。
    app.editor.showPreview = [&app](nem::Buffer& b, const std::wstring& html) { ShowPreview(app, b, html); };
    // 追従しているバッファが kill-buffer で消えるとき中核が呼ぶ（features.md §18「バッファを閉じたらプレビューの窓も閉じる」）。
    //   該当バッファの窓だけ壊す（DestroyWindow は WM_DESTROY を同期で届け、そこで PreviewWindow を map から消して previewClosed を呼び返す。
    //   この時点でバッファはまだ buffers_ にある。killBuffer 側でも記録を消すので二重に呼んでも害は無い。他のバッファの窓は触らない）。
    app.editor.closePreview = [&app](nem::Buffer& b) {
        if (PreviewWindow* pw = FindPreview(app, b); pw && pw->hwnd) DestroyWindow(pw->hwnd);
    };
    // 統合点 11: describe-key の readKeySequence（キーを 1 打ずつ読み、束縛か未定義に届いたら止まる）・レジスタの readChar（1 文字で即確定）。
    //   いずれも問いをミニバッファに出し、打鍵の間は TSF で IME を閉じる。C-g で取り消し（echo "Quit"・done は呼ばない）。
    app.editor.readKeySequence = [&app, hwnd](const std::wstring& prompt, std::function<void(const std::wstring&)> done) {
        BeginKeyRead(app, hwnd, prompt, std::move(done), false);
    };
    app.editor.readChar = [&app, hwnd](const std::wstring& prompt, std::function<void(const std::wstring&)> done) {
        BeginKeyRead(app, hwnd, prompt, std::move(done), true);
    };
    // 統合点 11: load-file・find-file 等（履歴名 file）のファイル名 TAB 補完は CompleteMinibuffer（FileCompletionCandidates）で効く。

    // 統合点 4: 外部操作の口（remote-enabled が t か NEM_SOCKET があれば開く）。
    app.editor.startRemoteIfEnabled();

    // 起動時の要求（files-state.md §4.1: 起動前の要求は貯めて最後に開く）。
    for (const auto& r : reqs) {
        try { app.registry.call(L"find-file", r.toArgs()); }
        catch (const nem::NemError& e) { app.editor.echo(e.message); }
    }
    InvalidateRect(hwnd, nullptr, FALSE);

    MSG m{};
    while (GetMessageW(&m, nullptr, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    nem::win::Theme::unwatch(themeToken);
    app.tsf.shutdown(); // 統合点 2: OleUninitialize の前に TSF を畳む
    app.assistant.reset();
    app.bindings.reset();
    app.script.reset();
    g_app = nullptr;
    if (coInited) OleUninitialize(); // OleInitialize と対（統合点 9）
    return static_cast<int>(m.wParam);
}
