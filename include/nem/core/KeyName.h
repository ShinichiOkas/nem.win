// NemCore: キー名の文法（keys.md §1〜§2）。構文解析・正規化・キー列の分割。
// Win32 には依存しない（OS のキーからキー名への変換は NemWin/KeyTranslate にある）。
#pragma once

#include <optional>
#include <string>
#include <vector>

namespace nem::core::key {

// 1 つのキー名を分解した形。基は 1 文字（"a"・"%"）か名前（"RET"・"TAB"・"DEL"・"ESC"・"SPC"・"<f1>"・"<up>" など）。
struct Key {
    bool ctrl = false;   // C-
    bool meta = false;   // M-
    bool shift = false;  // S-（普通のバッファでは S-RET だけ。端末へ行くキーでは名前キーの Shift を残す）
    bool super_ = false; // s-（前置きの途中のメニューに無い ⌘ の組。Windows では出ない）
    std::wstring base;

    bool hasModifier() const { return ctrl || meta || shift || super_; }
};

// キー名を分解する。修飾は "C-" "M-" "S-" "s-" の繰り返し（順不同・重複可）。空文字列なら nullopt。
std::optional<Key> parse(const std::wstring& keyName);

// 修飾の前置き（"C-M-S-" のような物。マウス事象の modifiers）を分解する。端末のマウスの符号化などが使う（修飾の翻訳は鍵の層）。
struct Modifiers {
    bool ctrl = false, meta = false, shift = false;
};
Modifiers modifiersOf(const std::wstring& modifierPrefix);

// 分解した形から正規の書き方へ（修飾は C- M- S- s- の順）。
std::wstring format(const Key& k);

// 正規化（必須）: 修飾の順を C- M- S- s- にそろえ、重なった修飾は 1 つにする（"M-C-s" → "C-M-s"）。
// 入力の側と割り当ての側の両方で使う。読めない名前はそのまま返す。
std::wstring normalize(const std::wstring& keyName);

// キー列（"C-x C-f"）を空白で割る。連続した空白は 1 つと同じ（空の要素は捨てる）。各キーは正規化する。
std::vector<std::wstring> splitSequence(const std::wstring& sequence);

// 入力（キーを打つ側: 台本の keys 段・nem.keys・--drive の key 行）のキー列の読み方。Emacs の kbd（key-parse）と同じ:
// 空白で割った語のうち、キー名として読める語（"C-x"・"RET"・"<f1>"・"a"）は 1 打、キー名として読めない修飾なしの語は 1 字ずつ打つ
// （"-1" → "-" "1"、"10" → "1" "0"、"abc" → "a" "b" "c"。`C-u -1 C-f` は `C-u - 1 C-f`）、"M-" と数字だけの語は 1 字ずつ Meta つき（"M-10" → "M-1" "M-0"）。
// 修飾つきで 1 キーに読めない語（"C-xy"）は誤り（Emacs の "C- must prefix a single character"）。誤りのときは error に文言が入り、keys は空。
// 割り当て（bind・nem.bindKey）の側は splitSequence のまま（語をそのまま 1 キー名として扱う）。
struct SequenceParse {
    std::vector<std::wstring> keys;
    std::wstring error;
};
SequenceParse parseInputSequence(const std::wstring& sequence);

// キー列を半角空白でつなぐ。
std::wstring joinSequence(const std::vector<std::wstring>& keys);

// 基が名前のキーか（RET TAB DEL ESC SPC <backtab> <left> … <f12>）。"<" や ">" 1 文字は文字のキー。
bool isNamedBase(const std::wstring& base);

// 既知の名前キーの一覧に載っているか（<f13> 以上や <kp-…> は無い）。
bool isKnownNamedBase(const std::wstring& base);

// 修飾も名前も無い 1 文字（書記素 1 つ）のキーか。割り当てに当たらなければ self-insert-command になる（keys.md §4.3）。
// "SPC" も真（空白 1 文字を挿入する）。
bool isSelfInsertable(const std::wstring& keyName);

// 1 文字キー → 挿入する文字列（"SPC" → " "）。self-insertable でなければ nullopt。
std::optional<std::wstring> insertedText(const std::wstring& keyName);

// キー状態の「文字のコマンド」（isearch-printing-char など）が、呼んだキーから取る文字列。Emacs の last-command-event に当たる。
// 文字キー・SPC・S-SPC は文字、C-j は改行、TAB・C-i はタブ。それ以外は nullopt。キー名の翻訳層（この関数）が持つ。
std::optional<std::wstring> eventText(const std::wstring& keyName);
// 引用符つきの入力（read-quoted-char・isearch-quote-char）で、1 打が表す字。制御キーはその制御文字（C-a は U+0001・RET は U+000D・ESC は U+001B・DEL は U+007F）、
// 印字できる字はその字。字にならないキー（矢印・ファンクション）は nullopt
std::optional<std::wstring> quotedCharText(const std::wstring& keyName);
// ESC か（Meta の前置き。keys §4.3）
bool isEscapeKey(const std::wstring& keyName);
// 8 進数の字コードの入力を終える打のうち、捨てられる打（RET だけ。read-quoted-char はこの打を食い、ほかの終わりの打はその打として処理される）
bool endsQuotedNumber(const std::wstring& keyName);

// マウスのボタンを離した事象か（<mouse-1>・<drag-mouse-1>・<double-mouse-1>・<triple-mouse-1>。修飾は問わない）。
// 範囲を引いて離したときだけ動かす（mouse-drag-and-drop-region。S-33）ための判定。事象名を知るのは鍵の層だけ。
bool isMouseReleaseEvent(const std::wstring& eventName);

// 中断のキーか（C-g。Emacs の quit）。1 打を値として読む入力待ち（read-char・read-key-sequence）が中断する判定の 1 か所。
bool isQuitKey(const std::wstring& keyName);

// 文字（IME・WM_CHAR の 1 文字）→ そのキー名（" " → "SPC"。ほかの 1 文字はそのまま）。handleText が打鍵と同じに扱うための翻訳。
std::wstring fromText(const std::wstring& text);


// digit-argument が、呼んだキーから取る数字（Emacs の last-command-event の下位 7 ビットから ?0 を引く）。"5"・"M-5"・"C-5"・"C-M-5" は 5。
// 数字のキーでなければ nullopt。キー名の翻訳層（この関数）が持つ。
std::optional<int> eventDigit(const std::wstring& keyName);

// 前置引数の入力の途中のエコー（末尾の - を除く）: C-u ・ C-u C-u ・ C-u 12 ・ C-u - ・ C-u -5（concepts §12.1）。value は 4 の冪か、数字の値（符号は negative）。
// キー名の整形はキー名の翻訳層（この関数）が持つ。
std::wstring prefixArgumentEcho(bool hasDigits, bool negative, long long value);

// Meta を足す（ESC の畳み込みに使う。keys.md §4.3 の 7）: "x" → "M-x"、"C-s" → "C-M-s"、既に Meta つきならそのまま。
std::wstring withMeta(const std::wstring& keyName);

} // namespace nem::core::key
