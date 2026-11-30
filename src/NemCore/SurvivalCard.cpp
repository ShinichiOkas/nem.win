// NemCore: nem の操作一覧（<f1> t）。GNU Emacs Survival Card と同じ粒度で、nem 独自の操作も載せる。
//   区分・コマンド・説明の並びと文言は features.md §16（nem.mac SurvivalCard.swift）。Windows の違い:
//   2 行目の Option は Alt、macOS だけの項目（siri）と ⌘ のキーは載せない。
//   本格的なチュートリアルは機能が落ち着いてから（師匠 2026-11-29）。
#include "NemCore/SurvivalCard.h"

#include "NemCore/Editor.h"
#include "NemCore/KeyName.h"

#include <optional>
#include <vector>

namespace nem {

namespace {

struct Row { const wchar_t* command; const wchar_t* doc; };
struct Section { const wchar_t* title; std::vector<Row> rows; };

const std::vector<Section>& card() {
    static const std::vector<Section> sections = {
        {L"起動と終了・ファイル", {
            {L"save-buffers-kill-terminal", L"終了する"}, {L"find-file", L"ファイルを開く（ディレクトリなら Dired）"},
            {L"save-buffer", L"保存する"}, {L"write-file", L"名前を付けて保存する"}, {L"kill-buffer", L"バッファを閉じる"},
            {L"keyboard-quit", L"やめる（ミニバッファ・検索・前置き・マクロの記録）"}, {L"undo", L"取り消す"},
            {L"revert-buffer", L"ファイルから読み直す"}, {L"cd", L"カレントディレクトリを変える"},
        }},
        {L"移動", {
            {L"recenter-top-bottom", L"今の行を窓の中央へ"}, {L"switch-to-buffer", L"バッファを切り替える"},
            {L"beginning-of-buffer", L"バッファの先頭へ"}, {L"end-of-buffer", L"バッファの末尾へ"}, {L"goto-line", L"行番号へ飛ぶ"},
        }},
        {L"窓", {
            {L"delete-window", L"今の窓を閉じる"}, {L"delete-other-windows", L"今の窓だけにする"},
            {L"split-window-below", L"上下に分ける"}, {L"split-window-right", L"左右に分ける"}, {L"other-window", L"次の窓へ"},
        }},
        {L"領域・切り取りと貼り付け", {
            {L"set-mark-command", L"マークを置く（領域の始まり）"}, {L"mark-paragraph", L"段落を選ぶ"}, {L"mark-whole-buffer", L"全体を選ぶ"},
            {L"kill-region", L"領域を切り取る"}, {L"kill-ring-save", L"領域を写す"}, {L"kill-line", L"行末まで切り取る"},
            {L"backward-kill-word", L"前の語を切り取る"}, {L"yank", L"貼る（他のアプリのコピーも）"}, {L"yank-pop", L"貼ったものを一つ前の切り取りに替える"},
        }},
        {L"検索・置換（正規表現は ICU の書き方、置換は $1）", {
            {L"isearch-forward", L"前へ探す（もう一度押すと次へ）"}, {L"isearch-backward", L"後ろへ探す"},
            {L"isearch-forward-regexp", L"正規表現で前へ探す"}, {L"isearch-backward-regexp", L"正規表現で後ろへ探す"},
            {L"query-replace", L"確かめながら置き換える（SPC 置換・DEL 飛ばす・! 全部・^ 戻る・RET 終わる）"},
            {L"query-replace-regexp", L"正規表現で確かめながら置き換える"},
        }},
        {L"補完と履歴（ミニバッファ）", {
            {L"minibuffer-complete", L"コマンド名・ファイル名・バッファ名を補完（M-x では SPC で語ごと、? で一覧）"},
            {L"previous-history-element", L"前に入力したもの（M-n で戻る）"}, {L"dabbrev-expand", L"前に出てきた語で補う（続けて押すと次）"},
        }},
        {L"編集", {
            {L"indent-for-tab-command", L"モードの規則で字下げ（RET・} でも）"}, {L"fill-paragraph", L"段落を詰め直す（fill-column）"},
            {L"copy-to-register", L"領域をレジスタへ"}, {L"insert-register", L"レジスタから入れる"},
            {L"point-to-register", L"位置をレジスタへ"}, {L"jump-to-register", L"レジスタの位置へ飛ぶ"},
        }},
        {L"キーボードマクロ（コマンドと引数の列で記録・AI のツールと同じ形）", {
            {L"start-kbd-macro", L"記録を始める（C-u で足す）"}, {L"end-kbd-macro", L"記録を終える"},
            {L"call-last-kbd-macro", L"流す（続けて e で繰り返し、C-u 0 で誤りまで）"},
            {L"describe-kbd-macro", L"中身を見る"}, {L"name-last-kbd-macro", L"名前を付けてコマンドにする"},
        }},
        {L"シェルと端末（nem 独自: 端末の中で Coding agent が動く）", {
            {L"shell-command", L"シェルのコマンド（C-u で挿入、末尾 & で裏で）"}, {L"shell-command-on-region", L"領域をコマンドに通す（C-u で置き換え）"},
            {L"terminal", L"バッファの中に端末（claude なども動く）"}, {L"terminal-copy-mode", L"端末でエディタ操作に（移動・検索・コピー）"},
            {L"terminal-char-mode", L"端末へ戻る"}, {L"terminal-interrupt", L"端末へ C-c を送る"},
        }},
        {L"ビルド（今風: プロジェクトの種類から既定のコマンド）", {
            {L"compile", L"ビルドする（swift build・cargo build・npm run build など）"}, {L"next-error", L"次のエラーの場所へ"},
            {L"previous-error", L"前のエラーの場所へ"}, {L"recompile", L"*compilation* で g: もう一度"},
        }},
        {L"Dired（d 印・u 外す・x 消す〈ゴミ箱へ〉・C 写す・RET 開く・^ 上へ・s 並べ替え・g 読み直し）", {
            {L"dired", L"ディレクトリの一覧を開く"},
        }},
        {L"文字コード（UTF-8・CP932、改行 LF・CRLF。モードラインの U: S\\）", {
            {L"set-buffer-file-coding-system", L"保存の文字コード・改行を変える（例: cp932-dos）"},
            {L"revert-buffer-with-coding-system", L"文字コードを指定して読み直す"},
        }},
        {L"設定とモード", {
            {L"customize", L"設定画面。RET 変える・C-c C-c 保存"}, {L"set-option", L"設定項目を一つ変える（C-u でこのバッファだけ）"},
            {L"describe-mode", L"今のモードの説明"}, {L"eval-expression", L"JavaScript を評価する（拡張は ~/.nem/init.js）"},
        }},
        {L"AI（nem 独自）", {
            {L"llm", L"領域を LLM に渡して応答で置き換える"}, {L"llm-select-provider", L"LLM を選ぶ（Ollama・Anthropic・OpenAI・Gemini・Grok）"},
        }},
        {L"ヘルプ（C-h は DEL のまま。<f1> がヘルプの前置き）", {
            {L"help-for-help", L"ヘルプの一覧"}, {L"describe-key", L"キーの説明"}, {L"describe-command", L"コマンドの説明"},
            {L"apropos-command", L"名前・説明でコマンドを探す"}, {L"describe-bindings", L"今効くキーの一覧"}, {L"help-with-tutorial", L"この一覧"},
        }},
    };
    return sections;
}

// キーが複数あるコマンドで、先に見せるキー（実際に割り当てがあるものだけ出す）
std::vector<std::wstring> preferredKeys(const std::wstring& command) {
    if (command == L"set-mark-command") return {L"C-SPC"};
    if (command == L"undo") return {L"C-x u", L"C-/"};
    if (command == L"goto-line") return {L"M-g M-g"};
    if (command == L"minibuffer-complete") return {L"TAB"};
    if (command == L"previous-history-element") return {L"M-p", L"<up>"};
    if (command == L"next-error") return {L"C-x `"};
    return {};
}

std::optional<std::wstring> firstKeyIn(const Keymap& map, const std::wstring& command) {
    for (const auto& [sequence, bound] : map.bindings()) if (bound == command) return sequence;
    return std::nullopt;
}

// カードに出すキー（好みのキー → メジャーモードの子→親 → 全体 → ミニバッファ）。
//   カードは参照の表なので、いまのバッファ（端末・マイナーモード）で隠れるかを見ない（commands.md §11.5）。
std::optional<std::wstring> cardKey(Editor& ed, const std::wstring& command) {
    std::wstring preferred;
    for (const std::wstring& sequence : preferredKeys(command)) {
        const std::vector<std::wstring> keys = key::splitSequence(sequence);
        for (const Keymap* map : {static_cast<const Keymap*>(&ed.keymaps.global), static_cast<const Keymap*>(&ed.keymaps.minibuffer)}) {
            const Keymap::Lookup found = map->lookup(keys);
            if (found.kind == Keymap::Kind::Command && found.command == command) {
                if (!preferred.empty()) preferred += L" / ";
                preferred += sequence;
                break;
            }
        }
    }
    if (!preferred.empty()) return preferred;
    const std::vector<std::wstring> chain = ed.modes.chain(ed.modes.state(ed.currentBufferId()).major); // 根 → 自分
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        if (const Keymap* map = ed.modes.majorKeymap(*it)) if (auto k = firstKeyIn(*map, command)) return k;
    }
    if (auto k = firstKeyIn(ed.keymaps.global, command)) return k;
    return firstKeyIn(ed.keymaps.minibuffer, command);
}

} // namespace

std::wstring survivalCardText(Editor& ed) {
    std::wstring t = L"nem Survival Card — 基本の操作（GNU Emacs Survival Card と同じ粒度。nem 独自の操作も）\n"
                     L"C-x は Ctrl を押しながら x、M-x は Alt を押しながら x（または ESC の後に x）。本格的なチュートリアルは後で。\n";
    for (const Section& section : card()) {
        t += L"\n■ ";
        t += section.title;
        t += L"\n";
        for (const Row& row : section.rows) {
            std::wstring shown;
            if (auto k = cardKey(ed, row.command)) shown = *k;
            else shown = ed.registry.find(row.command) ? L"M-x " + std::wstring(row.command) : std::wstring(L"（なし）");
            const long long width = displayWidth(shown); // 22 は桁（全角は 2。「（なし）」の行も説明の位置がそろう）
            if (width < 22) shown.append(static_cast<size_t>(22 - width), L' ');
            t += L"  " + shown + L" " + row.doc + L"\n";
        }
    }
    return t;
}

} // namespace nem
