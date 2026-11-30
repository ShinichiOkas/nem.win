// NemWin: Win32 の窓 1 つ。DirectWrite+Direct2D で等幅の格子にテキストを出す最小の骨格。
//   下 1 行がミニバッファ（中身と編集は中核が持ち、窓は描くだけ）／エコー領域。打鍵はキー名と確定文字にして中核へ渡す。
//   Alt+F4・Alt+Space・F10 は OS に残す（W-15）。
#include "NemAssist/Agent.h"
#include "NemAssist/Http.h"
#include "NemAssist/LLM.h"
#include "NemAssist/Secrets.h"
#include "NemCore/Buffer.h"
#include "NemCore/Command.h"
#include "NemCore/Editor.h"
#include "NemCore/Highlight.h"
#include "NemCore/Perf.h"
#include "NemCore/SearchMacroCommands.h"
#include "NemCore/StyleTable.h"
#include "NemCore/TerminalSession.h"
#include "NemScript/Bindings.h"
#include "NemScript/Loader.h"
#include "NemScript/RuntimeStatus.h"
#include "NemScript/ScriptHost.h"
#include "NemWin/Clipboard.h"
#include "NemWin/Dpi.h"
#include "NemWin/DropTarget.h"
#include "NemWin/FileAssoc.h"
#include "NemWin/InstallCheck.h"
#include "NemWin/JumpList.h"
#include "NemWin/KeyTranslate.h"
#include "NemWin/Launch.h"
#include "NemWin/Mouse.h"
#include "NemWin/PerfProbe.h"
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

// UI スレッドへ処理を届けるメッセージ（runOnMain・redisplay・Http の Dispatcher・端末の wake が使う）。
// wParam は new した std::function<void()>*（受け側が delete する）。
constexpr UINT WM_NEM_RUN_ON_MAIN = WM_APP + 0x52; // 'R'

// フレーム 1 つ = OS の窓 1 つ（concepts.md §8）。窓ごとに持つのは IME の文書・未確定文字列・D&D の受け口だけ。
//   書体・色（Renderer・Theme）はすべての窓で共有する。
struct FrameWindow {
    HWND hwnd = nullptr;
    int frameId = 0;                       // 中核の nem::Frame の id
    nem::win::TsfInput tsf;
    std::wstring composition;              // 未確定文字列（描画に写す）
    size_t compositionCaret = 0;
    nem::drop::DropTarget* dropTarget = nullptr;
    std::wstring title;                    // いまのタイトル（変わったときだけ SetWindowTextW）
};

struct App {
    // 中核（統合点 1）。custom.json は Editor の構築（installEditorHost）で読まれる。registry は editor.registry。
    nem::Editor editor;
    // アプリの窓（画面に出ないメッセージ専用の窓）。タイマー・別スレッドからの渡し口・クリップボード・テーマの通知はここ。
    //   フレームの窓は閉じられるので、これらを持たせない。
    HWND hwnd = nullptr;
    std::vector<std::unique_ptr<FrameWindow>> windows; // 作った順
    std::vector<std::unique_ptr<FrameWindow>> dying;   // 閉じると決まり、次のメッセージで壊す窓
    int frameOp = 0;                       // 中核の指示で窓を作る・消す・前に出す間（OS の焦点の通知でフレームを選び替えない）
    HINSTANCE instance = nullptr;
    UINT currentFrameMessage = 0;          // "nem.currentFrame"（撮影の道具がいまのフレームの窓を尋ねる）
    nem::CommandRegistry& registry = editor.registry;

    // nem.* の受け皿・同梱 JS の読み込み（ScriptHost の後に作る）
    std::unique_ptr<nem::Bindings> bindings;

    // LLM の仕組み（NemAssist）。Http の Dispatcher は PostMessage で UI スレッドへ。
    std::unique_ptr<nem::assist::LLMSettings> llmSettings;
    std::unique_ptr<nem::assist::Secrets> secrets;
    std::unique_ptr<nem::assist::Http> http;
    std::unique_ptr<nem::assist::LLMClient> llm;
    std::unique_ptr<nem::assist::Assistant> assistant;

    // ミニバッファは中核が持つ（専用のバッファと窓。Editor::useCoreMinibuffer）。窓は下の 1 行を描くだけで、入力欄は持たない。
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

    // 終了が決まった（quitHandler が立てる）。立っていれば WM_CLOSE は確かめずに窓を壊す。
    bool quitConfirmed = false;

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

    // マウス（ホイール・クリック）。メッセージの座標を指している窓・位置にして中核の操作を呼ぶ。
    nem::win::MouseInput mouse;

    FrameWindow* imeClosedBy = nullptr;   // 英字だけの読み込みのために IME を閉じた窓（SyncMinibufferIme が戻す）

    // JS（W-2: 非表示の WebView2）。起こせなければ nullptr のまま（eval-expression が理由を出す）
    std::unique_ptr<nem::ScriptHost> script;

    // 統合点 3: 描画（Renderer・Theme）。FrameModel は editor.frames() の写し（BuildFrameModel）。
    nem::win::Theme theme;
    nem::win::Renderer renderer;
    nem::win::FaceTable faces;

    // 撮影（scripts/snapshot.ps1）: 環境変数 NEM_SNAPSHOT_PNG があるときだけ、メッセージ "nem.snapshot" でいまのコマをそのファイルに描く。
    std::wstring snapshotPng;
    UINT snapshotMessage = 0;
    UINT snapshotCellMessage = 0; // "nem.cell"（格子の大きさ。同じく撮影のときだけ）
    UINT perfMessage = 0;         // "nem.perf"（scripts/perf.ps1。NEM_PERF_LOG があるときだけ）
    bool startupDone = false;     // 起動の要求を終えた（計測: この後の最初の描画に印を付ける）
};

App* g_app = nullptr;

void PostToMain(HWND hwnd, std::function<void()> fn); // 定義は WndProc の後

FrameWindow* FindFrameWindow(App& app, HWND hwnd) {
    for (auto& w : app.windows) if (w->hwnd == hwnd) return w.get();
    return nullptr;
}

nem::Frame* FrameOf(App& app, const FrameWindow& fw) {
    for (const auto& f : app.editor.frames().all()) if (f->id() == fw.frameId) return f.get();
    return nullptr;
}

// いまのフレームの窓（無ければ nullptr）
FrameWindow* CurrentFrameWindow(App& app) {
    const int id = app.editor.frames().current().id();
    for (auto& w : app.windows) if (w->frameId == id) return w.get();
    return nullptr;
}

// タイトルはフレームの作業の窓のバッファ名（nem.mac の updateTitle）。ファイルの未保存は後ろに * を付ける。
void UpdateTitle(App& app, FrameWindow& fw) {
    nem::Frame* f = FrameOf(app, fw);
    if (!f) return;
    nem::Buffer& b = f->workingWindow().buffer();
    std::wstring title = b.name();
    if (b.modified() && !b.filePath().empty()) title += L" *";
    if (title == fw.title) return;
    fw.title = title;
    SetWindowTextW(fw.hwnd, title.c_str());
}

// すべてのフレームの窓を描き直す（バッファは全部のフレームで共有する。nem.mac の refreshAll）
void InvalidateAll(App& app) {
    for (auto& w : app.windows) {
        UpdateTitle(app, *w);
        InvalidateRect(w->hwnd, nullptr, FALSE);
    }
}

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
    const nem::perf::Span span("paint.lineStyles");
    std::vector<std::vector<nem::win::StyleRun>> out;
    const long long lineCount = b.lineCount();
    const long long last = std::min(lineCount - 1, topLine + kVisibleLinesGuess);
    if (topLine < 0 || topLine > last) return out;
    try { app.editor.highlighter.fontify(b, last); }
    catch (...) { return out; } // 色付けの失敗で描画を落とさない（既定の見た目で描く）
    const nem::StyleTable& table = app.editor.faces.styles();
    out.reserve(static_cast<size_t>(last - topLine + 1));
    const std::vector<long long> starts = b.lineStarts(topLine + 1, last + 1); // 1 始まり。1 行ずつ先頭から数え直さない
    for (long long line = topLine; line <= last; ++line) {
        std::vector<nem::win::StyleRun> runs;
        const std::vector<nem::StyleId>* ids = app.editor.highlighter.lineStyles(b, line);
        if (ids && !ids->empty()) {
            const long long startGrapheme = starts[static_cast<size_t>(line - topLine)];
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
    const nem::perf::Span span("paint.lineStyles");
    std::vector<std::vector<nem::win::StyleRun>> out;
    const long long lineCount = b.lineCount();
    const long long last = std::min(lineCount - 1, topLine + kVisibleLinesGuess);
    if (topLine < 0 || topLine > last) return out;
    const nem::TerminalSession& session = tb.session();
    std::map<uint32_t, nem::win::Face> faceCache;
    out.reserve(static_cast<size_t>(last - topLine + 1));
    const std::vector<long long> starts = b.lineStarts(topLine + 1, last + 1);
    for (long long line = topLine; line <= last; ++line) {
        std::vector<nem::win::StyleRun> runs;
        const long long start = starts[static_cast<size_t>(line - topLine)];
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
//   カーソル・領域・太いモードラインはいまのフレームだけ（nem.mac の FrameView.drawWindow）。
nem::win::FrameModel BuildFrameModel(App& app, FrameWindow& fw, nem::Frame& frame, int columns) {
    nem::win::FrameModel m;
    const bool isCurrent = &frame == &app.editor.frames().current();
    std::vector<nem::Window*> order = frame.windows();
    const nem::Window* selected = isCurrent ? &frame.selectedWindow() : nullptr;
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
        v.tabWidth = nem::win::tabWidthOf(app.editor.options, w->buffer());
        // 統合点 7: 端末のバッファのモード名は Term:char／Term:copy／Term:exited（端末でなければ空）。
        std::wstring term = app.editor.terminalHost().modeLineName(w->buffer());
        {
            const nem::perf::Span span("paint.modeLine");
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
    // ミニバッファは開いたフレームに、エコーとキーの読み取りの問いはいまのフレームに出す（nem.mac の drawMinibuffer）
    const nem::MinibufferRead* read = app.editor.minibufferState();
    const bool readHere = read && read->frame == &frame;
    const bool inMinibuffer = readHere && isCurrent && app.editor.minibufferSelected();
    if (isCurrent && (app.keyReadActive || app.charReadActive)) {
        // 統合点 11: readKeySequence／readChar の問い。前置きの途中は "C-x-" のような途中表示を続ける（keys.md §5）。
        std::wstring pend = app.keyReadDispatcher.echoText();
        if (pend.empty() && !app.keyReadKeys.empty()) { for (size_t i = 0; i < app.keyReadKeys.size(); ++i) { if (i) pend += L' '; pend += app.keyReadKeys[i]; } pend += L'-'; }
        const nem::win::MinibufferLine line = nem::win::fitMinibuffer(app.keyReadPrompt, pend, pend.size(), L"", L"", columns);
        m.minibuffer = line.text;
        m.minibufferActive = true;
        m.minibufferCursor = line.cursor;
    } else if (readHere) {
        const nem::win::MinibufferLine line = nem::win::coreMinibufferLine(app.editor, fw.composition, columns);
        m.minibuffer = line.text;
        m.minibufferActive = inMinibuffer;
        m.minibufferCursor = line.cursor; // 注記の前にカーソル
    } else if (isCurrent) {
        m.minibuffer = app.echo; // エコー領域は nem.mac と同じく 1 行で、はみ出す右は切る
    }
    // 統合点 2: IME の未確定文字列（TSF の onCompositionChanged で写したもの。カーソル位置に下線で出す）
    //   ミニバッファの窓を選んでいればそこへ、そうでなければ選んでいる窓のポイントへ。
    if (inMinibuffer) {
        m.composition = fw.composition;
        m.compositionCaret = fw.compositionCaret;
    } else {
        for (auto& v : m.windows) {
            if (!v.selected) continue;
            v.composition = fw.composition;
            v.compositionCaret = fw.compositionCaret;
        }
    }
    m.faces = &app.faces;
    return m;
}

// 外部ツールの状態の裏の調べは runOnMain で結果が届く（ここのタイマーは要らない）。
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
    try { app.editor.withWorkingWindow([&] { changed = app.editor.compile->pump(); }); }
    catch (const nem::NemError& e) { app.editor.echo(e.message); }
    if (!app.editor.compile->running()) { KillTimer(hwnd, kCompileTimerId); app.compileTimerActive = false; }
    if (changed) InvalidateAll(app);
}

// 描画の前: 各窓の行数・桁数を格子から決めてポイントが見えるようにする（ViewModel の syncWindowGeometry）。
//   窓の大きさが替わったら、端末の大きさを追従させる pumpAll を描画の外（次のメッセージ）で回す。
void SyncWindowGeometry(App& app, nem::Frame& frame, HWND hwnd) {
    RECT client{};
    if (IsIconic(hwnd) || !GetClientRect(hwnd, &client) || client.right <= client.left || client.bottom <= client.top) return; // 最小化中は触らない
    nem::win::applyFontOptions(app.renderer, app.editor.options); // 格子を決める前に、設定の文字の大きさ・名前を当てる
    if (nem::win::syncWindowGeometry(frame, app.renderer.gridSize(hwnd))) {
        PostToMain(app.hwnd, []() {
            if (g_app && g_app->editor.terminalHost().pumpAll()) InvalidateAll(*g_app);
        });
    }
}

void Paint(App& app, FrameWindow& fw) {
    nem::Frame* frame = FrameOf(app, fw);
    if (!frame) return;
    const HWND hwnd = fw.hwnd;
    nem::perf::paintBegin();
    {
        const nem::perf::Span span("paint.geometry");
        EnsureCompileTimer(app); // compile・grep を起こした打鍵は必ず再描画を呼ぶ（外の口からの起動は afterBody も見る）
        SyncWindowGeometry(app, *frame, hwnd);
    }
    UpdateTitle(app, fw);
    nem::win::FrameModel model;
    {
        const nem::perf::Span span("paint.model");
        model = BuildFrameModel(app, fw, *frame, app.renderer.gridSize(hwnd).cols);
    }
    nem::perf::testDelay(); // 測定器の確かめ用（NEM_PERF_TEST_DELAY_MS があるときだけ待つ）
    app.renderer.paint(hwnd, model);
    nem::perf::paintEnd(app.renderer.lastPaintOccluded());
    nem::win::perfAfterPaint(app.startupDone);
}

// 統合点 2（keys.md §7.2 ②）: 英字だけの読み込みのミニバッファに居る間と、キー・1 文字を読む間は TSF で IME を閉じる
//   （配列は替えない）。離れたら戻す。ミニバッファの開閉と打鍵の後に呼ぶ（C-x o で出入りするため）。
void SyncMinibufferIme(App& app) {
    const bool close = app.editor.wantsAsciiInput() || app.keyReadActive || app.charReadActive;
    FrameWindow* current = CurrentFrameWindow(app);
    if (close && !app.imeClosedBy && current && current->tsf.isActive()) {
        current->tsf.setImeOpen(false);
        app.imeClosedBy = current;
    } else if (!close && app.imeClosedBy) {
        FrameWindow* by = app.imeClosedBy;
        app.imeClosedBy = nullptr;
        if (by->tsf.isActive()) by->tsf.restoreImeOpen();
    }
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
    SyncMinibufferIme(app);
    InvalidateAll(app);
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
    SyncMinibufferIme(app);
    return done;
}

// 統合点 11: readKeySequence に 1 打。前置きなら続きを待ち、束縛（コマンド・self-insert）か未定義に届いたら done("C-x C-f" の形)。
void FeedKeyRead(App& app, HWND hwnd, const std::wstring& keyName) {
    app.keyReadKeys.push_back(keyName);
    nem::KeyDispatcher::Outcome o = app.keyReadDispatcher.feed(keyName, app.editor.keymaps.stack());
    if (o.kind == nem::KeyDispatcher::Kind::Prefix) { InvalidateAll(app); return; }
    const std::vector<std::wstring>& keys = o.sequence.empty() ? app.keyReadKeys : o.sequence; // ESC を Meta に畳んだ列があればそれ
    std::wstring seq;
    for (size_t i = 0; i < keys.size(); ++i) { if (i) seq += L' '; seq += keys[i]; }
    auto done = EndKeyRead(app);
    if (o.kind == nem::KeyDispatcher::Kind::Quit) { app.editor.echo(L"Quit"); InvalidateAll(app); return; }
    if (done) {
        try { done(seq); }
        catch (const nem::NemError& e) { app.editor.echo(e.message); }
    }
    InvalidateAll(app);
}

// 統合点 11: C-g で読み取りを取り消す。
void QuitKeyRead(App& app, HWND hwnd) {
    EndKeyRead(app);
    app.editor.echo(L"Quit");
    InvalidateAll(app);
}

// 統合点 2: WM_CHAR。KeyTranslate を通して editor.insertText／feedKey（ミニバッファに居れば中核がそこへ入れる）。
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
        InvalidateAll(app);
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
    if (app.editor.wantsAsciiInput() && ch > 0x7E) return; // 英字だけの読み込み（IME は TSF で閉じている。保険の弾き）
    auto r = nem::win::translateChar(wParam, lParam, app.editor.dispatcher.pending());
    using K = nem::win::KeyTranslation::Kind;
    if (r.kind == K::Text && !r.text.empty()) app.editor.insertText(r.text);
    else if (r.kind == K::Key && !r.keyName.empty()) app.editor.feedKey(r.keyName);
    else return;
    InvalidateAll(app);
}

// 統合点 2: WM_KEYDOWN / WM_SYSKEYDOWN。Alt=Meta。処理したら true、OS に残すなら false（Alt+F4・Alt+Space・F10・W-15）。
bool OnKeyDown(App& app, HWND hwnd, WPARAM vk, LPARAM lParam, bool alt) {
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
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
            InvalidateAll(app);
            return true;
        }
        auto r = nem::win::translateKeyDown(vk, lParam, app.keyReadDispatcher.pending());
        using K = nem::win::KeyTranslation::Kind;
        if (r.kind == K::Key && !r.keyName.empty()) { FeedKeyRead(app, hwnd, r.keyName); return true; }
        if (r.kind == K::PassToOS) return false;
        return r.kind != K::Text; // Text は WM_CHAR に任せる。Ignore は食べる
    }
    // ミニバッファの打鍵もここを通る（中核が選んでいる窓のバッファとキーマップに通す）
    auto r = nem::win::translateKeyDown(vk, lParam, app.editor.dispatcher.pending());
    using K = nem::win::KeyTranslation::Kind;
    switch (r.kind) {
    case K::PassToOS: return false;
    case K::Ignore:   return false;
    case K::Text:     return false; // WM_CHAR に任せる
    case K::Key:
        // M-x は中核の keymap（execute-extended-command）が受ける。中核の対話は editor.askString（統合点 5）で UI に戻る。
        app.editor.feedKey(r.keyName);
        InvalidateAll(app);
        return true;
    }
    return false;
}

bool IsSnapshotRun(const App& app) { return !app.snapshotPng.empty(); }

// 窓を前に出す口はここだけ。撮影の起動は前面もキー入力も取らない（最小化から戻すだけ）。
void RaiseFrameWindow(App& app, HWND hwnd) {
    ++app.frameOp;
    if (IsSnapshotRun(app)) {
        if (IsIconic(hwnd)) ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    } else {
        ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(hwnd);
    }
    --app.frameOp;
}

// OS の焦点・打鍵・クリックが来た窓のフレームを選ぶ（nem.mac の windowDidBecomeKey・keyDown・mouseDown）
void SelectFrameOfWindow(App& app, FrameWindow& fw) {
    if (app.frameOp > 0) return;
    nem::Frame* f = FrameOf(app, fw);
    if (!f || f == &app.editor.frames().current()) return;
    try { app.editor.selectFrame(*f); }
    catch (const nem::NemError& e) { app.editor.echo(e.message); }
    SyncMinibufferIme(app);
    InvalidateAll(app);
}

// 閉じるボタン（WM_CLOSE。Alt+F4・タスクバーの「閉じる」も SC_CLOSE を経てここ）。何をするかは中核（requestCloseFrame）:
//   最後のフレームなら save-buffers-kill-terminal（未保存があれば尋ねる）、2 つ以上なら delete-frame。
void OnCloseButton(App& app, FrameWindow& fw) {
    // キー・1 文字の読み取りは打鍵をミニバッファより先に取るので、やめてから尋ねる
    if (app.keyReadActive || app.charReadActive) EndKeyRead(app);
    const size_t before = app.editor.frames().count();
    try { app.editor.requestCloseFrame(FrameOf(app, fw)); }
    catch (const nem::NemError& e) { app.editor.echo(e.message); }
    // 閉じないで残るときは、問いが見えるようにする（最小化したままタスクバーから閉じた場合）
    if (!app.quitConfirmed && app.editor.frames().count() == before) {
        if (FrameWindow* current = CurrentFrameWindow(app)) RaiseFrameWindow(app, current->hwnd);
    }
    SyncMinibufferIme(app);
    InvalidateAll(app);
}

// Windows のシャットダウン・サインアウト・再起動マネージャー（WM_QUERYENDSESSION。W-29）。
//   未保存があれば理由を OS に登録して FALSE（OS の「終了を妨げているアプリ」の画面に理由が出て、利用者が選ぶ）。
//   ここでは尋ねない・窓を出さない（OS の作法。5 秒以内に返す）。キャンセルして戻った利用者にはエコー領域の理由が残る。
BOOL OnQueryEndSession(App& app, HWND hwnd) {
    ShutdownBlockReasonDestroy(hwnd); // 前の理由を捨てて作り直す（無ければ何もしない）
    if (app.quitConfirmed) return TRUE; // 保存せずに終了すると答えた後
    const std::wstring reason = app.editor.sessionEndBlockReason();
    if (reason.empty()) return TRUE;
    if (!ShutdownBlockReasonCreate(hwnd, reason.c_str()))
        app.editor.echo(L"Windows に終了を止める理由を登録できません（エラー " + std::to_wstring(GetLastError()) + L"）。" + reason);
    else
        app.editor.echo(L"Windows の終了を止めました。" + reason);
    InvalidateAll(app);
    return FALSE;
}

// WM_ENDSESSION: ending が偽なら終了は取りやめ（理由を下ろす）。真なら OS がこのプロセスを終わらせる（止められない）。
void OnEndSession(HWND hwnd, bool ending) {
    if (!ending) ShutdownBlockReasonDestroy(hwnd);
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
        wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(1)); // nem.rc のアプリのアイコン
        wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(WHITE_BRUSH));
        if (!RegisterClassW(&wc)) return nullptr;
        registered = true;
    }
    FrameWindow* beside = CurrentFrameWindow(app);
    const RECT r = PreviewInitialRect(beside ? beside->hwnd : nullptr);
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
    if (IsSnapshotRun(app)) SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    else ShowWindow(hwnd, SW_SHOWNOACTIVATE); // 焦点は主窓に残す（打ち続けられる）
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
        SetWindowPos(pw->hwnd, IsSnapshotRun(app) ? HWND_BOTTOM : HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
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

constexpr UINT WM_NEM_QUIT = WM_APP + 0x51;          // 終了が決まった（全部の窓を閉じる）
constexpr UINT WM_NEM_DESTROY_DEAD = WM_APP + 0x53;  // 閉じると決まった窓を壊す（その窓の処理の外で）
const wchar_t* kAppClassName = L"NemWinApp";

void HideFrameWindow(App& app, HWND hwnd);

// フレームの窓を 1 つ片付けて壊す
void DestroyFrameWindow(App& app, FrameWindow& fw) {
    if (app.imeClosedBy == &fw) {
        app.imeClosedBy = nullptr;
        if (fw.tsf.isActive()) fw.tsf.restoreImeOpen();
    }
    if (fw.dropTarget) { nem::drop::detach(fw.hwnd, fw.dropTarget); fw.dropTarget = nullptr; }
    fw.tsf.shutdown();
    RemovePropW(fw.hwnd, L"nem.ready");
    app.renderer.release(fw.hwnd);
    DestroyWindow(fw.hwnd);
}

void DestroyDeadWindows(App& app) {
    std::vector<std::unique_ptr<FrameWindow>> dead;
    dead.swap(app.dying);
    ++app.frameOp;
    for (auto& w : dead) {
        if (IsWindowVisible(w->hwnd)) HideFrameWindow(app, w->hwnd); // 見えたまま壊すと次の窓が活性になる
        DestroyFrameWindow(app, *w);
    }
    --app.frameOp;
}

// 終了: プレビューと全部のフレームの窓を閉じて、本体の輪を抜ける
void QuitApp(App& app) {
    nem::perf::flush();
    if (!app.previews.empty()) {
        KillTimer(app.hwnd, kPreviewTimerId);
        std::vector<HWND> hs;
        for (auto& [b, pw] : app.previews) if (pw && pw->hwnd) hs.push_back(pw->hwnd);
        for (HWND h : hs) DestroyWindow(h); // 反復の外で（WM_DESTROY が map を変える）
    }
    for (auto& w : app.windows) app.dying.push_back(std::move(w));
    app.windows.clear();
    DestroyDeadWindows(app);
    PostQuitMessage(0);
}

// 2 枚目からの窓の置き場: 基準の窓と同じ大きさで、タイトルバーの高さぶんずらす。作業領域に収まらなければ左上へ戻す。
RECT NextFrameRect(HWND base) {
    RECT r{ CW_USEDEFAULT, CW_USEDEFAULT, 960, 640 };
    if (!base) return r;
    WINDOWPLACEMENT place{};
    place.length = sizeof(place);
    RECT b{};
    if (!GetWindowRect(base, &b)) return r;
    if ((IsIconic(base) || IsZoomed(base)) && GetWindowPlacement(base, &place)) b = place.rcNormalPosition;
    const LONG width = b.right - b.left, height = b.bottom - b.top;
    const LONG step = static_cast<LONG>(32 * GetDpiForWindow(base) / 96);
    LONG x = b.left + step, y = b.top + step;
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromWindow(base, MONITOR_DEFAULTTONEAREST), &mi)) {
        if (x + width > mi.rcWork.right) x = mi.rcWork.left;
        if (y + height > mi.rcWork.bottom) y = mi.rcWork.top;
    }
    return RECT{ x, y, width, height }; // right・bottom は幅と高さ
}

// フレーム f の OS の窓を作る（まだ画面に出さない。出し方は呼ぶ側）
FrameWindow* CreateFrameWindow(App& app, nem::Frame& f) {
    const RECT r = NextFrameRect(app.windows.empty() ? nullptr : app.windows.back()->hwnd);
    ++app.frameOp;
    HWND hwnd = CreateWindowExW(0, nem::launch::mainWindowClassName(), kTitle, WS_OVERLAPPEDWINDOW,
                                r.left, r.top, r.right, r.bottom, nullptr, nullptr, app.instance, nullptr);
    --app.frameOp;
    if (!hwnd) return nullptr;
    auto owned = std::make_unique<FrameWindow>();
    FrameWindow* fw = owned.get();
    fw->hwnd = hwnd;
    fw->frameId = f.id();
    app.windows.push_back(std::move(owned));
    app.renderer.bind(hwnd);
    app.renderer.setDpi(nem::win::dpiForWindow(hwnd));
    app.theme.applyToTitleBar(hwnd);
    return fw;
}

// 撮影の起動（NEM_SNAPSHOT_PNG）は、何枚目の窓も前面もキー入力も取らず、ほかの窓の下に出す（利用者がそのとき打った字が
//   撮影の窓に入らないように。打鍵とマウスは撮影の道具がメッセージで送る）。
void ShowUnderOthers(HWND hwnd) {
    SetWindowPos(hwnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

// 窓に IME（TSF）と D&D を結ぶ（窓ごと）。TSF を起こせなければ IME 無しで動く（WM_CHAR の文字はそのまま入る）。
void AttachFrameInput(App& app, FrameWindow& fw) {
    const HWND hwnd = fw.hwnd;
    nem::win::TsfCallbacks cb;
    cb.onCommit = [hwnd](const std::wstring& text) {
        if (!g_app || text.empty()) return;
        FrameWindow* w = FindFrameWindow(*g_app, hwnd);
        if (!w) return;
        SelectFrameOfWindow(*g_app, *w);
        try { g_app->editor.insertText(text); } // ミニバッファに居れば中核がそこへ入れる
        catch (const nem::NemError& e) { g_app->editor.echo(e.message); }
        InvalidateAll(*g_app);
    };
    cb.onCompositionChanged = [hwnd](const std::wstring& composition, size_t caret) {
        if (!g_app) return;
        FrameWindow* w = FindFrameWindow(*g_app, hwnd);
        if (!w) return;
        w->composition = composition;
        w->compositionCaret = caret;
        InvalidateRect(hwnd, nullptr, FALSE);
    };
    cb.caretRectProvider = [hwnd](RECT& out) {
        if (!g_app) return false;
        g_app->renderer.bind(hwnd);
        auto r = g_app->renderer.caretRect();
        if (!r) return false;
        out = *r;
        return true;
    };
    fw.tsf.init(hwnd, std::move(cb));
    if (GetFocus() == hwnd) fw.tsf.onFocus(true);
    // 統合点 9: エクスプローラーからの D&D。落とした窓のフレームで find-file（ディレクトリも同じ口）。
    fw.dropTarget = nem::drop::attach(hwnd, [hwnd](const nem::launch::OpenRequest& r) {
        if (!g_app) return;
        if (FrameWindow* w = FindFrameWindow(*g_app, hwnd)) SelectFrameOfWindow(*g_app, *w);
        try { g_app->editor.withWorkingWindow([&] { g_app->registry.call(L"find-file", r.toArgs()); }); }
        catch (const nem::NemError& e) { g_app->editor.echo(e.message); }
        InvalidateAll(*g_app);
    });
}

// 窓を隠す。撮影の起動では活性を動かさない（ShowWindow(SW_HIDE) は次の窓を活性にし、前面になることがある）。
void HideFrameWindow(App& app, HWND hwnd) {
    ++app.frameOp;
    if (IsSnapshotRun(app))
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_HIDEWINDOW | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
    else
        ShowWindow(hwnd, SW_HIDE);
    --app.frameOp;
}

// 中核のフレームの開閉を OS の窓にする（nem.mac の frameCreated・frameDeleted・frameRaised）
void InstallFrameHooks(App& app) {
    auto& frames = app.editor.frames();
    frames.frameCreated = [&app](nem::Frame& f) {
        FrameWindow* fw = CreateFrameWindow(app, f);
        if (!fw) { app.editor.echo(L"フレームの窓を作れません（エラー " + std::to_wstring(GetLastError()) + L"）"); return; }
        if (IsSnapshotRun(app)) ShowUnderOthers(fw->hwnd);
        AttachFrameInput(app, *fw);
        RaiseFrameWindow(app, fw->hwnd);
        SetPropW(fw->hwnd, L"nem.ready", reinterpret_cast<HANDLE>(1));
        InvalidateAll(app);
    };
    frames.frameDeleted = [&app](nem::Frame& f) {
        for (auto it = app.windows.begin(); it != app.windows.end(); ++it) {
            if ((*it)->frameId != f.id()) continue;
            app.dying.push_back(std::move(*it));
            app.windows.erase(it);
            // 前面のうちに残る窓を前に出してから隠す（先に隠すと、別のアプリが前面になる）。壊すのは後で。
            if (FrameWindow* current = CurrentFrameWindow(app)) RaiseFrameWindow(app, current->hwnd);
            HideFrameWindow(app, app.dying.back()->hwnd);
            PostMessageW(app.hwnd, WM_NEM_DESTROY_DEAD, 0, 0);
            break;
        }
    };
    frames.frameRaised = [&app](nem::Frame&) {
        if (FrameWindow* current = CurrentFrameWindow(app)) RaiseFrameWindow(app, current->hwnd);
        SyncMinibufferIme(app);
        InvalidateAll(app);
    };
}

// アプリの窓（メッセージ専用）: タイマー・別スレッドからの処理・テーマの通知・終了。
LRESULT CALLBACK AppWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    App* app = g_app;
    if (nem::perf::enabled()) nem::win::perfCountMessage(msg);
    switch (msg) {
    case WM_TIMER:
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
                    try { app->editor.withWorkingWindow(fn); }
                    catch (const nem::NemError& e) { app->editor.echo(e.message); }
                }
                InvalidateAll(*app);
                return 0;
            }
        }
        break;
    case nem::win::WM_NEM_THEME_CHANGED:
        // 統合点 9: OS の明暗・アクセント色の変化（Theme::watch）。
        if (app) {
            app->theme = nem::win::Theme::fromSystem();
            app->renderer.setTheme(app->theme);
            for (auto& w : app->windows) app->theme.applyToTitleBar(w->hwnd);
            InvalidateAll(*app);
        }
        return 0;
    case WM_NEM_RUN_ON_MAIN: {
        // 統合点 4: runOnMain／redisplay／Dispatcher／端末の wake が別スレッドから PostMessage した処理を UI スレッドで走らせる。
        auto* fn = reinterpret_cast<std::function<void()>*>(wParam);
        if (fn) {
            try {
                if (app) app->editor.withWorkingWindow(*fn); // 外の口・AI・端末の仕事は打ちかけのミニバッファに書かない
                else (*fn)();
            }
            catch (const nem::NemError& e) { if (app) app->editor.echo(e.message); }
            catch (...) {}
            delete fn;
        }
        return 0;
    }
    case WM_NEM_QUIT:
        if (app) QuitApp(*app);
        return 0;
    case WM_NEM_DESTROY_DEAD:
        if (app) DestroyDeadWindows(*app);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// フレームの窓
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    App* app = g_app;
    FrameWindow* fw = app ? FindFrameWindow(*app, hwnd) : nullptr;
    if (!fw) return DefWindowProc(hwnd, msg, wParam, lParam); // 作っている途中・閉じると決まった窓
    // 速度の計測（NEM_PERF_LOG があるときだけ働く）: 打鍵のメッセージの受信から処理の終わりまで
    const nem::perf::KeyScope perfKey(msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN || msg == WM_CHAR);
    if (nem::perf::enabled()) nem::win::perfCountMessage(msg);
    app->renderer.bind(hwnd);
    if (app->perfMessage != 0 && msg == app->perfMessage)
        return nem::win::perfMessage(hwnd, wParam, lParam, app->script.get(), app->renderer);
    // 撮影の道具がいまのフレームの窓を尋ねる（実機の打鍵は焦点の窓＝いまのフレームの窓に届く）
    if (app->currentFrameMessage != 0 && msg == app->currentFrameMessage) {
        FrameWindow* current = CurrentFrameWindow(*app);
        return reinterpret_cast<LRESULT>(current ? current->hwnd : nullptr);
    }
    // 撮影の道具がマウスのメッセージを送るための格子の大きさ（1 桁の幅・1 行の高さの物理画素の 1000 倍を上下に詰める）
    if (app->snapshotCellMessage != 0 && msg == app->snapshotCellMessage) {
        const auto [cellWidth, cellHeight] = app->renderer.cellPixels();
        return (static_cast<LRESULT>(cellWidth * 1000.0) << 32) | static_cast<LRESULT>(cellHeight * 1000.0);
    }
    if (app->snapshotMessage != 0 && msg == app->snapshotMessage) {
        nem::Frame* frame = FrameOf(*app, *fw);
        if (!frame) return 0;
        SyncWindowGeometry(*app, *frame, hwnd);
        const nem::win::FrameModel model = BuildFrameModel(*app, *fw, *frame, app->renderer.gridSize(hwnd).cols);
        return app->renderer.renderToPng(hwnd, model, app->snapshotPng) ? 1 : 0;
    }
    switch (msg) {
    case WM_CLOSE:
        if (!app->quitConfirmed) { OnCloseButton(*app, *fw); return 0; }
        PostMessageW(app->hwnd, WM_NEM_QUIT, 0, 0);
        return 0;
    case WM_QUERYENDSESSION:
        return OnQueryEndSession(*app, hwnd);
    case WM_ENDSESSION:
        OnEndSession(hwnd, wParam != 0);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        Paint(*app, *fw);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SIZE:
        app->renderer.resize(LOWORD(lParam), HIWORD(lParam));
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_ERASEBKGND:
        return 1; // Direct2D が全部塗る
    case WM_TIMER:
        // 統合点 3: 再描画の束ね（Renderer::requestRedraw が 16 ms に 1 回の InvalidateRect にする）。
        if (wParam == nem::win::kRedrawTimerId) { app->renderer.onRedrawTimer(hwnd); return 0; }
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_DPICHANGED:
        // 統合点 3: Per-Monitor V2。OS の勧める矩形に動かし Renderer に DPI を伝える。
        return nem::win::onDpiChanged(hwnd, wParam, lParam, app->renderer);
    case WM_SETFOCUS:
        SelectFrameOfWindow(*app, *fw);    // 焦点の追従（concepts.md §8）
        fw->tsf.onFocus(true);             // 統合点 2: TSF に焦点を伝える
        return 0;
    case WM_KILLFOCUS:
        fw->tsf.onFocus(false);
        return 0;
    case WM_SYSKEYDOWN:
        SelectFrameOfWindow(*app, *fw);
        if (OnKeyDown(*app, hwnd, wParam, lParam, true)) return 0;
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_KEYDOWN:
        SelectFrameOfWindow(*app, *fw);
        // 統合点 2（keys.md §7.1 ①）: 前置きの途中でなければ IME（TIP）に先に見せる。食べたら何もしない。
        //   ただし Ctrl／Alt を押した組（C-e など）は、未確定文字列が無ければ IME に見せない（IME が食うと C-e が効かない）。
        {
            const bool chord = (GetKeyState(VK_CONTROL) & 0x8000) != 0 || (GetKeyState(VK_MENU) & 0x8000) != 0;
            if (!app->editor.dispatcher.pending() && fw->tsf.isActive() && (!chord || fw->tsf.isComposing()) &&
                fw->tsf.handleKeyDown(wParam, lParam)) return 0;
        }
        if (OnKeyDown(*app, hwnd, wParam, lParam, false)) {
            SyncMinibufferIme(*app); // C-x o でミニバッファを出入りする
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
        if (fw->tsf.isActive() && fw->tsf.handleKeyUp(wParam, lParam)) return 0;
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_SYSCHAR:
        // Alt の組の WM_SYSCHAR をメニューのニーモニックとして鳴らさせない（Alt+Space は WM_SYSKEYDOWN で OS に残している）。
        return 0;
    case WM_CHAR:
        SelectFrameOfWindow(*app, *fw);
        OnChar(*app, hwnd, wParam, lParam);
        SyncMinibufferIme(*app);
        return 0;
    case WM_LBUTTONDOWN: case WM_MBUTTONDOWN: case WM_RBUTTONDOWN:
        SelectFrameOfWindow(*app, *fw); // クリックはその窓のフレームを選ぶ
        [[fallthrough]];
    case WM_MOUSEWHEEL:                 // ホイールは選ばずに、指している窓を送る
    case WM_LBUTTONUP: case WM_MBUTTONUP: case WM_RBUTTONUP:
        if (nem::Frame* frame = FrameOf(*app, *fw);
            frame && app->mouse.handle(app->editor, *frame, app->renderer, hwnd, msg, wParam, lParam, fw->composition)) {
            SyncMinibufferIme(*app); // クリックでミニバッファを出入りする
            InvalidateAll(*app);
            return 0;
        }
        return DefWindowProc(hwnd, msg, wParam, lParam);
    case WM_COPYDATA:
        // 統合点 1: 2 つ目の nem（Launch::sendToRunningInstance）からの find-file。いまのフレームに開いて前に出す。
        return static_cast<LRESULT>(nem::launch::onCopyData(static_cast<std::intptr_t>(lParam),
            [app](const nem::launch::OpenRequest& r) {
                try { app->editor.withWorkingWindow([&] { app->registry.call(L"find-file", r.toArgs()); }); }
                catch (const nem::NemError& e) { app->editor.echo(e.message); }
                InvalidateAll(*app);
            },
            [app]() { if (FrameWindow* current = CurrentFrameWindow(*app)) RaiseFrameWindow(*app, current->hwnd); }));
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
    nem::perf::startFromEnvironment(); // NEM_PERF_LOG があるときだけ（docs/performance.md）
    nem::perf::mark("wWinMain");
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
    // 導入の自己検査（NEM_INSTALL_CHECK。InstallCheck.h）。単一インスタンスの口を開ける前に終える（起動中の nem へ渡さない）。
    if (const auto code = nem::win::runInstallCheckIfRequested()) return *code;
    // 統合点 1: 起動の口（Launch）。+行・nemac: URL・単一インスタンス。2 つ目なら起動中の nem へ渡して終わる。
    nem::launch::SingleInstance inst;
    auto reqs = nem::launch::parseCommandLine(GetCommandLineW());
    if (!inst.isFirst()) { nem::launch::sendToRunningInstance(reqs); return 0; }

    // COM（TSF・WebView2・ジャンプリスト・D&D が使う。STA）。統合点 9: D&D（RegisterDragDrop）には OLE が要るので
    // OleInitialize で初期化する（中で CoInitializeEx(STA) も済む。終わりは OleUninitialize）。
    HRESULT coHr = OleInitialize(nullptr);
    bool coInited = SUCCEEDED(coHr);
    nem::perf::mark("ole");

    // 統合点 9: ジャンプリスト・トーストで使う AppUserModelID（窓を作る前に 1 回。失敗しても続ける）。
    nem::jumplist::setAppUserModelId();

    nem::perf::mark("appUserModelId");
    App app;
    g_app = &app;
    nem::perf::mark("editor");
    app.instance = hInstance;
    // Editor の構築子が survival・builtins・file・frame・partial-edit・feature の登録と custom.json の読み込みを済ませる。
    app.editor.echoCallback = [&app](const std::wstring& text) {
        app.echo = text;
        InvalidateAll(app);
    };
    app.editor.currentBuffer().setText(L"nem.win\nM-x でコマンド名を打ち RET で呼ぶ。C-g でやめる。\n");
    app.echo = L"nem.win: M-x find-file を試す";

    // 統合点 3: 外観（UISettings の明暗・アクセント）と描画（DirectWrite・Direct2D）。DPI は Per-Monitor V2（窓を作る前に 1 回）。
    nem::win::enablePerMonitorV2();
    app.theme = nem::win::Theme::fromSystem();
    nem::perf::mark("theme");
    if (!app.renderer.init(app.theme)) {
        MessageBoxW(nullptr, L"Direct2D / DirectWrite の初期化に失敗しました", kTitle, MB_ICONERROR);
        return 1;
    }
    nem::perf::mark("renderer");

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = nem::launch::mainWindowClassName(); // NEM_HOME を分けた起動は別の名前（利用者の nem へ渡さない）
    wc.hCursor = LoadCursor(nullptr, IDC_IBEAM);
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(1)); // nem.rc のアプリのアイコン（タイトルバー・タスクバー・Alt+Tab）
    wc.hbrBackground = nullptr;
    if (!RegisterClassW(&wc)) return 1;

    WNDCLASSW appClass{};
    appClass.lpfnWndProc = AppWndProc;
    appClass.hInstance = hInstance;
    appClass.lpszClassName = kAppClassName;
    if (!RegisterClassW(&appClass)) return 1;
    const HWND hwnd = CreateWindowExW(0, kAppClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, hInstance, nullptr);
    if (!hwnd) return 1;
    app.hwnd = hwnd;

    FrameWindow* first = CreateFrameWindow(app, app.editor.frames().current());
    if (!first) return 1;
    const HWND firstWindow = first->hwnd;
    nem::perf::mark("window");
    if (nem::perf::enabled()) app.perfMessage = RegisterWindowMessageW(L"nem.perf");
    {
        wchar_t buf[MAX_PATH * 4] = {};
        const DWORD n = GetEnvironmentVariableW(L"NEM_SNAPSHOT_PNG", buf, static_cast<DWORD>(std::size(buf)));
        if (n > 0 && n < std::size(buf)) {
            app.snapshotPng.assign(buf, n);
            app.snapshotMessage = RegisterWindowMessageW(L"nem.snapshot");
            app.snapshotCellMessage = RegisterWindowMessageW(L"nem.cell");
            app.currentFrameMessage = RegisterWindowMessageW(L"nem.currentFrame");
        }
    }
    // 統合点 9: テーマの変化（WM_NEM_THEME_CHANGED）を見る。
    uint64_t themeToken = nem::win::Theme::watch(hwnd);
    if (IsSnapshotRun(app)) ShowUnderOthers(firstWindow);
    else ShowWindow(firstWindow, nCmdShow);
    nem::perf::mark("showWindow");

    // 統合点 2・9: IME（TSF）と D&D は窓ごと。
    AttachFrameInput(app, *first);
    nem::perf::mark("tsf");
    // これより後のフレームの開閉は OS の窓になる（init.js の make-frame も）
    InstallFrameHooks(app);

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
    app.editor.redisplay = [&app]() { InvalidateAll(app); };
    // 設定が変わったら描き直す（値は描画の前に読む）
    app.editor.options.onChanged = [&app](const std::wstring&) { if (app.editor.redisplay) app.editor.redisplay(); };
    // save-buffers-kill-terminal（C-x C-c）の終了の口。未保存の確かめは中核が済ませている（quitConfirmed で二重に尋ねない）。
    //   WM_CLOSE → DestroyWindow → WM_DESTROY の既存の終了処理へ流す（問いの続きの中では窓を壊さない）。
    app.editor.quitHandler = [&app, hwnd]() { app.quitConfirmed = true; PostMessageW(hwnd, WM_NEM_QUIT, 0, 0); };

    // 統合点 5: ミニバッファは中核のもの（尋ねる口・履歴・補完の口を中核のバッファにつなぐ）。窓は開閉と中身の変化を受けて
    //   IME を切り替え、描き直すだけ。
    app.editor.useCoreMinibuffer();
    app.editor.minibufferStateChanged = [&app]() {
        SyncMinibufferIme(app);
        InvalidateAll(app);
    };

    // 統合点 7: 端末のバッファ（TerminalHost）。wake は読み取りスレッドから来る → PostMessage → UI で pumpAll → 再描画。
    {
        auto& th = app.editor.terminalHost();
        // 窓の一覧は中核の既定（選んでいる窓が先頭の、全部のフレームの窓）を使う
        th.hooks.redraw = [&app]() { InvalidateAll(app); };
        th.hooks.wake = [hwnd]() {
            PostToMain(hwnd, []() {
                if (!g_app) return;
                if (g_app->editor.terminalHost().pumpAll()) InvalidateAll(*g_app);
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
    //   環境変数 NEM_NO_CLIPBOARD が立っていたらつながない（撮影・確かめで利用者のクリップボードを読まない・書かない。
    //   切り取りと貼り付けは nem の中の kill ring だけで動く）。
    if (GetEnvironmentVariableW(L"NEM_NO_CLIPBOARD", nullptr, 0) <= 1) {
        app.clipboard.init(hwnd);
        app.editor.clipboardWrite = [&app](const std::wstring& s) { app.clipboard.writeText(s); };
        app.editor.clipboardRead = [&app]() -> std::optional<std::wstring> { return app.clipboard.readText(); };
    }

    // JS エンジン（W-2）: 非表示の WebView2 を起こす。親は ScriptHost 自前の非表示窓（メイン窓のフォーカスに触らせない）。
    // 初期化は非同期。最初の eval が準備を待つ（ScriptHost::eval）。
    app.script = std::make_unique<nem::ScriptHost>(app.registry, [&app](const std::wstring& text) {
        app.editor.echo(text);
    });
    // 起動の要求のファイルを開き終えるまで、打鍵は処理せずキューに残す。JS の読み込みは内側でメッセージを回すので、
    //   残さないと起動の直後の打鍵が *scratch* に入る。残した打鍵は下の本体の輪が打った順に受ける。
    app.script->setHoldKeyboardInput(true);
    nem::perf::mark("beforeWebView2");
    if (!app.script->start(nullptr)) {
        app.script.reset();
        app.editor.echo(L"JS error: WebView2 を起こせません（ランタイムの有無を確かめる）");
    }
    nem::perf::mark("webview2.startCalled");

    // 統合点 1: nem.* の受け皿 → 同梱の JS（nem-resources\modes\*.js）→ ~/.nem/init.js。
    std::wstring exeDir;
    {
        wchar_t buf[MAX_PATH * 4] = {};
        DWORD n = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
        exeDir.assign(buf, n);
        size_t slash = exeDir.find_last_of(L"\\/");
        if (slash != std::wstring::npos) exeDir.erase(slash);
    }
    std::wstring jsLoadSummary;
    if (app.script) {
        app.bindings = std::make_unique<nem::Bindings>(app.editor, *app.script);
        nem::Loader loader(*app.script);
        auto r = loader.loadAll(nem::Loader::bundledModesDirectory(exeDir), nem::Loader::initJsPath());
        jsLoadSummary = r.summary;
        if (!r.summary.empty()) app.editor.echo(r.summary);
    } else {
        // JavaScript を起こせないときは、eval-expression・load-file が原因を言う（W-28）
        nem::registerUnavailableScriptCommands(app.registry);
    }
    nem::perf::mark("js.loaded");
    // 外部ツールの状態の画面の WebView2 の行（W-28）。起こせなかったときも調べられるように、いつも差す
    nem::registerWebView2ToolProbe(app.editor, [&app, jsLoadSummary, modes = nem::Loader::bundledModesDirectory(exeDir)]() {
        nem::ScriptRuntimeStatus status;
        status.running = app.script && app.script->ready();
        status.loadSummary = jsLoadSummary;
        status.modesDirectory = modes;
        return status;
    });

    // 統合点 1・8: LLM の仕組み（NemAssist）。Dispatcher は PostMessage で UI スレッドへ（統合点 4 と同じ作法）。
    app.llmSettings = std::make_unique<nem::assist::LLMSettings>();
    app.secrets = std::make_unique<nem::assist::Secrets>();
    app.http = std::make_unique<nem::assist::Http>([hwnd](std::function<void()> fn) { PostToMain(hwnd, std::move(fn)); });
    app.llm = std::make_unique<nem::assist::LLMClient>(*app.llmSettings, *app.secrets, *app.http);
    {
        // 統合点 8: AssistHost。文言・候補は NemAssist が持ち、NemWin はミニバッファ・タイマー・窓だけを貸す。
        nem::assist::AssistHost host;
        App* appPtr = &app;
        host.readString = [appPtr](const std::wstring& prompt, std::vector<std::wstring> completions, bool requireMatch,
                                         const std::wstring& history, std::function<void(std::optional<std::wstring>)> done) {
            auto shared = std::make_shared<std::function<void(std::optional<std::wstring>)>>(std::move(done));
            nem::AskOptions opts;
            opts.candidates = std::move(completions);
            opts.requireMatch = requireMatch;
            appPtr->editor.readString(prompt, history, [shared](const std::wstring& s) { if (*shared) (*shared)(s); },
                                      opts, false, [shared]() { if (*shared) (*shared)(std::nullopt); });
        };
        host.readSecret = [appPtr](const std::wstring& prompt, std::function<void(std::optional<std::wstring>)> done) {
            auto shared = std::make_shared<std::function<void(std::optional<std::wstring>)>>(std::move(done));
            appPtr->editor.readString(prompt, L"", [shared](const std::wstring& s) { if (*shared) (*shared)(s); },
                                      {}, true, [shared]() { if (*shared) (*shared)(std::nullopt); });
        };
        host.minibufferBusy = [appPtr]() { return appPtr->editor.minibufferOpen(); };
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
        host.displayBuffer = [appPtr](const std::wstring& bufferName) {
            if (auto* b = appPtr->editor.findBuffer(bufferName)) appPtr->editor.showInOtherWindow(*b);
            InvalidateAll(*appPtr);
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
    // 統合点 11: load-file・find-file 等（履歴名 file）のファイル名の補完は中核（MinibufferCompletion.cpp）が引く。

    nem::perf::mark("assistant");
    // 統合点 4: 外部操作の口（remote-enabled が t か NEM_SOCKET があれば開く）。
    app.editor.startRemoteIfEnabled();
    nem::perf::mark("remote");

    // 起動時の要求（files-state.md §4.1: 起動前の要求は貯めて最後に開く）。
    for (const auto& r : reqs) {
        const nem::perf::Span span("startup.findFile");
        try { app.registry.call(L"find-file", r.toArgs()); }
        catch (const nem::NemError& e) { app.editor.echo(e.message); }
    }
    if (!reqs.empty()) nem::perf::mark("startupFiles");
    app.startupDone = true;
    InvalidateAll(app);
    if (app.script) app.script->setHoldKeyboardInput(false);
    // 起動を終えた印。撮影（scripts/snapshot.ps1）はこれを待ってから打鍵を送る（-NoWait は待たずに送る）。
    for (auto& w : app.windows) SetPropW(w->hwnd, L"nem.ready", reinterpret_cast<HANDLE>(1));
    nem::perf::mark("ready");

    MSG m{};
    while (GetMessageW(&m, nullptr, 0, 0)) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    nem::perf::flush();
    nem::win::Theme::unwatch(themeToken);
    for (auto& w : app.windows) w->tsf.shutdown(); // 統合点 2: OleUninitialize の前に TSF を畳む（ふつうは QuitApp で済み）
    app.assistant.reset();
    app.bindings.reset();
    app.script.reset();
    g_app = nullptr;
    if (coInited) OleUninitialize(); // OleInitialize と対（統合点 9）
    return static_cast<int>(m.wParam);
}
