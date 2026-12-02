// NemCore: メジャー／マイナーモード（options-modes.md §2・AD-5 界面 2）。
// 階層・モードごとのキーマップ・ファイル名からの選択（§2.4）・モードを変える手順（§2.3）・マイナーモード 3 種（§2.7）・mode-info（§2.8）。
// Win32 の窓・描画に依存しない。バッファは鍵（BufferId）と名前だけで扱い、Buffer の中身は見ない。
#pragma once

#include "nem/core/Command.h"
#include "nem/core/Hooks.h"
#include "nem/core/Keymap.h"
#include "nem/core/Options.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace nem::core {

// メジャーモードの宣言（§2.1）。
struct MajorModeDecl {
    std::wstring name;                 // c-mode
    std::wstring parent;               // 空なら fundamental-mode の子（fundamental-mode 自身だけ空のまま）
    std::wstring lighter;              // モードラインの名前
    std::wstring doc;
    bool readOnly = false;             // special-mode
    std::vector<std::wstring> filePatterns;          // ファイル名の正規表現（大小無視・最後の要素に当てる）
    std::map<std::wstring, Value> optionDefaults;     // options（バッファごとの既定値）
    std::vector<std::pair<std::wstring, std::wstring>> keys; // キー列 → コマンド名
};

// マイナーモードの宣言（§2.7）。
struct MinorModeDecl {
    std::wstring name;
    std::wstring lighter;
    std::wstring doc;
    bool global = false;
    std::vector<std::pair<std::wstring, std::wstring>> keys;
    // 導出: 自分で答える（並びには入れない）。無ければ普通のマイナーモード。
    std::function<bool(BufferId)> isEnabled;
    // 切り替えの処理。誤りは NemError で投げる（並びを元に戻し、フックは走らせない）。
    // 自分で出すエコーの文言を返す（nullopt なら <name> enabled / disabled を出す）。無ければ何もしない。
    std::function<std::optional<std::wstring>(BufferId, bool on)> toggled;
};

// バッファごとのモードの状態。
struct BufferModeState {
    std::wstring name;                 // バッファの名前（フックに渡す）
    std::wstring major = L"fundamental-mode";
    std::vector<std::wstring> minor;   // 入っているバッファごとのマイナーモード（入れた順）
    bool readOnly = false;             // いまの読み取り専用
    bool userReadOnly = false;         // 利用者が read-only-mode（C-x C-q）で付けた
    bool terminal = false;             // 端末のバッファ
    std::wstring lighterSuffix;        // メジャーモードの名前の後ろに足す（Dired の " by date"。モードを変えると消える）
};

class ModeRegistry {
public:
    ModeRegistry(OptionRegistry& options, HookRegistry& hooks, KeymapService& keymaps);

    // ---- メジャーモード（§2.1・§2.3.1）。誤りは NemError ----
    void defineMajorMode(MajorModeDecl d);
    const MajorModeDecl* findMajor(const std::wstring& name) const;
    std::vector<std::wstring> majorNames() const;   // 辞書順
    // 列: 根 → … → 自分。未登録なら空。
    std::vector<std::wstring> chain(const std::wstring& name) const;
    Keymap* majorKeymap(const std::wstring& name);
    const Keymap* majorKeymap(const std::wstring& name) const;

    // ---- マイナーモード（§2.7） ----
    void defineMinorMode(MinorModeDecl d);
    const MinorModeDecl* findMinor(const std::wstring& name) const;
    std::vector<std::wstring> minorNames() const;
    Keymap* minorKeymap(const std::wstring& name);
    bool minorEnabled(const std::wstring& name, BufferId buffer) const;
    // コマンド <name> {arg}: 正→入れる・0 以下→切る・省略→反転。返り値はエコーの文言（空なら何も出さない）。誤りは NemError。
    std::wstring toggleMinorMode(const std::wstring& name, std::optional<long long> arg, BufferId buffer);
    // 入っているマイナーモードの全部（バッファごと → 全体 → 導出・名前順）。
    std::vector<std::wstring> enabledMinorModes(BufferId buffer) const;

    // ---- バッファの状態 ----
    BufferModeState& state(BufferId buffer);           // 無ければ fundamental-mode で作る
    const BufferModeState* findState(BufferId buffer) const;
    void setBufferName(BufferId buffer, const std::wstring& name);
    void setTerminal(BufferId buffer, bool terminal);
    void forgetBuffer(BufferId buffer);                 // 閉じたとき
    bool isReadOnly(BufferId buffer) const;
    // 読み取り専用を外から付ける（*AI* など、モードの外）。
    void setReadOnlyExternally(BufferId buffer, bool ro);

    // ---- モードを変える（§2.3）。誤りは NemError ----
    void setMajorMode(BufferId buffer, const std::wstring& name);

    // ---- ファイル名からの選択（§2.4） ----
    std::wstring modeForFileName(const std::wstring& path) const;   // 無ければ fundamental-mode
    // find-file などでファイルを結び付けたとき: 端末でなく、選んだモードがいまと違うか、いまが fundamental-mode なら変える。
    // 変えたら true。
    bool applyModeForFile(BufferId buffer, const std::wstring& path);
    // 表（登録の順。後ろが最も優先）。
    std::vector<std::pair<std::wstring, std::wstring>> autoModeRules() const; // (正規表現, モード)

    // ---- 表示（§2.7・§2.8） ----
    void setLighterSuffix(BufferId buffer, const std::wstring& suffix) { state(buffer).lighterSuffix = suffix; }
    std::wstring modeLineName(BufferId buffer) const;   // lighter（メジャー＋マイナー、空白区切り）
    Value modeInfo(BufferId buffer) const;              // {major, lighter, minor}
    std::wstring describeMode(BufferId buffer) const;   // *Help* の本文
    // モードラインの末尾に足す語（マクロの記録中の "Def"。nem.mac Modes.swift modeLineName）。空なら何も足さない。
    std::function<std::wstring()> modeLineSuffix;
    // エコー領域の読み書き（マイナーモードのコマンドが、toggled の出した文言を残すため。Editor が差し込む）
    std::function<std::wstring()> echoText;
    std::function<void(const std::wstring&)> setEcho;

    // ---- 引き順（keys.md §4.2）に使うキーマップの重なり ----
    KeymapStack keymapStack(BufferId buffer, bool minibufferSelected) const;

    // 色付けをやり直す印（§2.3 の 7）。表示側が入れる。
    std::function<void(BufferId)> invalidateHighlight;

    // ---- 字下げ・electric・プレビューの解決子（options-modes.md §2.9・§4.1、js-api.md §3.4。AD-5） ----
    //   JS を呼ぶ実体は NemScript（Bindings）が差し込む。NemCore は口だけ持ち、WebView2 に依存しない
    //   （Highlighter::setSyntaxResolver と同じ作法）。既定は空＝「モードに無い」。
    //   indent: モード名・0 始まりの行番号 → 字下げの桁。列（子→親）に indent が無い・数以外を返したら nullopt。
    //     JS の誤りは NemError で投げる。文言はそのままエコーになる（「indent: JS error: …」）。呼ぶ側はエコーにしてコマンドを続ける。
    using IndentResolver = std::function<std::optional<long long>(const std::wstring& mode, long long line)>;
    //   electric: モード名・打った 1 文字・打った後の行を取り出す口 → 字下げし直すか（§2.9。列のどれかの electric に含まれるか、
    //     electricWhen のその文字の正規表現に行が合う）。JS は呼ばない（宣言の値）。
    using ElectricResolver = std::function<bool(const std::wstring& mode, const std::wstring& ch, const std::function<std::wstring()>& line)>;
    //   preview: モード名・バッファの全文・ディレクトリ → プレビューの HTML。列に preview が無ければ nullopt。
    //     文字列を返さない・JS の誤りは NemError（preview-buffer の誤りになる）。
    using PreviewResolver =
        std::function<std::optional<std::wstring>(const std::wstring& mode, const std::wstring& text, const std::wstring& directory)>;
    void setIndentResolver(IndentResolver f) { indentOf_ = std::move(f); }
    void setElectricResolver(ElectricResolver f) { electricOf_ = std::move(f); }
    void setPreviewResolver(PreviewResolver f) { previewOf_ = std::move(f); }
    bool hasIndentResolver() const { return static_cast<bool>(indentOf_); }
    // いまのバッファのメジャーモードで引く。解決子が無ければ nullopt／false／nullopt。
    std::optional<long long> indentColumn(BufferId buffer, long long line) const;
    // 1 文字 ch を打った後に行を字下げし直すか（コアが先に見る。真なら呼ぶ側が indentColumn で字下げし直す）。
    // line は electricWhen の正規表現がある時だけ呼ぶ（打つたびに行を写さない）。
    bool isElectric(BufferId buffer, const std::wstring& ch, const std::function<std::wstring()>& line) const;
    std::optional<std::wstring> previewHTML(BufferId buffer, const std::wstring& text, const std::wstring& directory) const;

    // ---- 登録簿へ define する（<mode> ごとのコマンド・describe-mode・mode-info・auto-fill-mode・read-only-mode） ----
    void registerCommands(CommandRegistry& reg, std::function<BufferId()> currentBuffer);

private:
    struct MajorEntry {
        MajorModeDecl decl;
        std::unique_ptr<Keymap> keymap;
    };
    struct MinorEntry {
        MinorModeDecl decl;
        std::unique_ptr<Keymap> keymap;
    };

    void checkModeOptions(const std::wstring& mode, const std::map<std::wstring, Value>& options) const;
    void applyMode(BufferId buffer, const std::wstring& name);
    void registerMajorCommand(const std::wstring& name);
    void registerMinorCommand(const std::wstring& name);
    BufferId current() const { return currentBuffer_ ? currentBuffer_() : BufferId{}; }

    OptionRegistry& options_;
    HookRegistry& hooks_;
    KeymapService& keymaps_;
    CommandRegistry* commands_ = nullptr;
    std::function<BufferId()> currentBuffer_;
    std::map<std::wstring, MajorEntry> majors_;
    std::map<std::wstring, MinorEntry> minors_;
    std::vector<std::wstring> globalMinor_;             // 入っている全体のマイナーモード（入れた順）
    std::vector<std::pair<std::wstring, std::wstring>> autoModeRules_;
    std::map<BufferId, BufferModeState> states_;
    IndentResolver indentOf_;       // 空なら「モードに字下げが無い」
    ElectricResolver electricOf_;   // 空なら electric の文字は無い
    PreviewResolver previewOf_;     // 空なら「このモードにはプレビューがありません」
};

// ICU の正規表現が text のどこかに一致するか。式が読めなければ nullopt（打ち切りは不一致）。
std::optional<bool> regexFinds(const std::wstring& pattern, const std::wstring& text);

// コアが宣言するメジャーモード 11 件（fundamental/special/text/prog/help/completion-list/customize/dired/buffer-menu/compilation/grep）と
// マイナーモード 2 件（auto-fill-mode・read-only-mode）。
void registerCoreModes(ModeRegistry& modes);
// built-in package（nem-resources/scripts/*.js）が宣言するメジャーモード（markdown/c/c++/java/js/swift）。JS が無い間はここで宣言する。
void registerBundledModes(ModeRegistry& modes);

} // namespace nem::core
