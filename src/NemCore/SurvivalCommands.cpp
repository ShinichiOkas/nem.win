// NemCore: Survival Card の基本コマンドを全部 defineUnimplemented で登録する（UI ファースト・中身は次の段）。
// 名前と doc は nem.mac の docs/spec/generated/registry.json に揃える（beginning-of-line は move-beginning-of-line、
// save-buffers-kill-emacs は save-buffers-kill-terminal が登録簿の名前）。
#include "NemCore/Command.h"

namespace nem {

void registerSurvivalCommands(CommandRegistry& reg) {
    struct Entry { const wchar_t* name; const wchar_t* doc; };
    static const Entry entries[] = {
        // 移動
        { L"forward-char",            L"1 文字進む" },
        { L"backward-char",           L"1 文字戻る" },
        { L"next-line",               L"次の行へ" },
        { L"previous-line",           L"前の行へ" },
        { L"move-beginning-of-line",  L"行頭へ" },
        { L"move-end-of-line",        L"行末へ" },
        { L"forward-word",            L"1 語進む" },
        { L"backward-word",           L"1 語戻る" },
        { L"beginning-of-buffer",     L"バッファの先頭へ" },
        { L"end-of-buffer",           L"バッファの末尾へ" },
        { L"scroll-up-command",       L"1 画面進む" },
        { L"scroll-down-command",     L"1 画面戻る" },
        // 編集
        { L"self-insert-command",     L"打った文字を入れる" },
        { L"newline",                 L"改行を入れる" },
        { L"delete-backward-char",    L"前の 1 文字を消す" },
        { L"delete-char",             L"後ろの 1 文字を消す" },
        { L"kill-line",               L"行末まで切り取る" },
        { L"kill-region",             L"リージョンを切り取る" },
        { L"kill-ring-save",          L"リージョンを写す" },
        { L"yank",                    L"貼り付ける" },
        { L"set-mark-command",        L"マークを置く" },
        { L"undo",                    L"取り消す" },
        // ファイル・バッファ
        { L"find-file",               L"ファイルを開く" },
        { L"save-buffer",             L"バッファを保存する" },
        { L"kill-buffer",             L"バッファを閉じる" },
        { L"switch-to-buffer",        L"バッファを切り替える" },
        // 検索・制御
        { L"isearch-forward",         L"前へ逐次検索" },
        { L"execute-extended-command", L"M-x: コマンドを名前で呼ぶ" },
        { L"keyboard-quit",           L"C-g: やめる" },
        { L"save-buffers-kill-terminal", L"終了する（未保存があれば確かめる）" },
    };
    for (const auto& e : entries) reg.defineUnimplemented(e.name, e.doc);
}

} // namespace nem
