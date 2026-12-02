// キー状態 universal-argument（前置引数の入力の途中）と y-or-n-p のコマンド（ad1-commands §5.1・§7.2・§7.3）。
// どちらもキーを受けない: キーは keymaps.universal-argument・keymaps.y-or-n-p（bindings.js の宣言）→ コマンドで引く。
// 前置引数のコマンド（universal-argument・universal-argument-more・digit-argument・negative-argument）は handleKey を呼ばず、前置引数の状態を直接変える。
#include "EditorImpl.h"

namespace nem::core {
namespace {

// 前置引数の途中の表示: C-u- ・ C-u C-u- ・ C-u 12- ・ C-u -- ・ C-u -5-（concepts §12.1）
std::wstring prefixEchoText(bool hasDigits, bool negative, long long value) {
  if (hasDigits || negative) return L"C-u " + std::wstring(negative ? L"-" : L"") + (hasDigits ? std::to_wstring(value) : std::wstring());
  std::wstring s = L"C-u";
  for (long long v = value; v > 4; v /= 4) s += L" C-u";
  return s;
}

// 前置引数の入力の途中（Emacs の universal-argument-map の set-transient-map）。C-u・数字・- は universal-argument-more・digit-argument・
// negative-argument に割り当てる（keymaps.universal-argument）。割り当ての無いキーは状態を終えて、そのキーを前置引数つきで普通に処理する
class UniversalArgumentState final : public KeyState {
 public:
  std::wstring keymapName() const override { return L"universal-argument"; }
};

// y-or-n-p の質問（1 打で答える）。y・SPC → y-or-n-p-insert-y、n・DEL → y-or-n-p-insert-n、C-g → keyboard-quit（keymaps.y-or-n-p）。
// 割り当ての無いキーは y-or-n-p-insert-other（「Please answer y or n.」を出して質問を続ける）
class YesNoState final : public KeyState {
 public:
  YesNoState(std::wstring prompt, std::function<void(bool)> done) : prompt_(std::move(prompt)), done_(std::move(done)) {}
  std::wstring keymapName() const override { return L"y-or-n-p"; }
  std::wstring defaultCommand() const override { return L"y-or-n-p-insert-other"; }
  std::wstring prompt() const override { return prompt_ + L"(y or n) "; }
  // 答える: 質問を終えてから、答えを渡す（答えの中で次の質問が始まってもよい）
  void answer(Editor& ed, bool yes) {
    const auto done = done_;
    ed.popKeyState(this);
    done(yes);
  }

 private:
  std::wstring prompt_;
  std::function<void(bool)> done_;
};

constexpr long long kPrefixMax = 100000000000000000LL;

}  // namespace

// ---------------------------------------------------------------- 前置引数

void Editor::universalArgument() {
  Impl& s = *impl_;
  s.prefixActive = true;
  s.prefixHasDigits = s.prefixNegative = false;
  s.prefixValue = 4;
  s.prefixEcho = L"C-u";
  if (!keyState<UniversalArgumentState>()) pushKeyState(std::make_shared<UniversalArgumentState>());
  clearMessage();
  message(L"C-u-");
}

void Editor::universalArgumentMore() {
  Impl& s = *impl_;
  const auto state = keyState<UniversalArgumentState>();
  if (!state) throw NemError(L"universal-argument is not active");
  if (!s.prefixActive) {  // 前置引数が外から片付けられていた: 始め直す
    universalArgument();
    return;
  }
  if (s.prefixHasDigits || s.prefixNegative) popKeyState(state.get());  // 数字の入力を終える（続くキーは普通に処理される）
  else s.prefixValue *= 4;
  s.prefixEcho = prefixEchoText(s.prefixHasDigits, s.prefixNegative, s.prefixValue);
  message(s.prefixEcho + L"-");
}

void Editor::digitArgument(int digit) {
  Impl& s = *impl_;
  if (digit < 0 || digit > 9) throw NemError(L"digit-argument needs a digit");
  if (!s.prefixActive) {
    s.prefixActive = true;
    s.prefixNegative = false;
    s.prefixHasDigits = true;
    s.prefixValue = digit;
  } else if (s.prefixHasDigits) {
    if (s.prefixValue < kPrefixMax) s.prefixValue = s.prefixValue * 10 + digit;
  } else if (s.prefixNegative) {
    if (digit != 0) {  // C-u - 0 は - のまま（Emacs の (if (zerop digit) '- (- digit))）
      s.prefixHasDigits = true;
      s.prefixValue = digit;
    }
  } else {
    s.prefixHasDigits = true;  // C-u・C-u C-u の後の数字は、4 倍した値を置き換える
    s.prefixValue = digit;
  }
  if (!keyState<UniversalArgumentState>()) pushKeyState(std::make_shared<UniversalArgumentState>());
  s.prefixEcho = prefixEchoText(s.prefixHasDigits, s.prefixNegative, s.prefixValue);
  message(s.prefixEcho + L"-");
}

void Editor::negativeArgument() {
  Impl& s = *impl_;
  if (!s.prefixActive) {
    s.prefixActive = true;
    s.prefixHasDigits = false;
    s.prefixNegative = true;
    s.prefixValue = 4;
  } else {
    s.prefixNegative = !s.prefixNegative;  // 数字の後の M-- は符号を返す（M-5 M-- は −5）
  }
  if (!keyState<UniversalArgumentState>()) pushKeyState(std::make_shared<UniversalArgumentState>());
  s.prefixEcho = prefixEchoText(s.prefixHasDigits, s.prefixNegative, s.prefixValue);
  message(s.prefixEcho + L"-");
}

// ---------------------------------------------------------------- y-or-n-p

void Editor::yOrN(const std::wstring& prompt, std::function<void(bool)> done) {
  clearMessage();
  pushKeyState(std::make_shared<YesNoState>(prompt, std::move(done)));
}

// ---------------------------------------------------------------- コマンド

void registerKeyStateCommands(Editor& ed) {
  Editor* e = &ed;
  auto nothing = [](std::function<void(const CallContext&)> f) {
    return [f](const CallContext& c) {
      f(c);
      return Value::null();
    };
  };

  // 前置引数（キー・M-x・call-command のどこから呼んでも同じ。打ちかけの前置引数を消費せず、直前のコマンドも変えない）
  ed.implement(L"universal-argument", nothing([e](const CallContext&) { e->universalArgument(); }));
  ed.implement(L"negative-argument", nothing([e](const CallContext&) { e->negativeArgument(); }));
  {
    Command& c = ed.implement(L"digit-argument", nothing([e](const CallContext& ctx) {
                                int digit = -1;
                                if (ctx.has(L"digit")) digit = static_cast<int>(ctx.integer(L"digit", -1));  // call-command・MCP・AI のツール
                                else if (const auto d = key::eventDigit(e->lastCommandEvent())) digit = *d;  // 呼んだキーの数字（last-command-event）
                                e->digitArgument(digit);
                              }));
    c.params = {Param::optional(L"digit", L"integer", L"数字 0〜9（省略で呼んだキーの数字。キーも数字でなければ誤り）")};
    c.recordable = false;
  }
  implementKeyStateCommand<UniversalArgumentState>(ed, L"universal-argument-more", L"universal-argument",
                                                   L"前置引数の入力の途中だけ。C-u を続けて打った（数字・- が無ければ 4 倍。あれば数字の入力を終える）（universal-argument-map の C-u）", {},
                                                   [e](UniversalArgumentState&, const CallContext&) { e->universalArgumentMore(); });

  // y-or-n-p（質問の途中だけ）
  implementKeyStateCommand<YesNoState>(ed, L"y-or-n-p-insert-y", L"y-or-n-p", L"y-or-n-p の質問の途中だけ。はい（y・SPC）", {},
                                       [e](YesNoState& s, const CallContext&) { s.answer(*e, true); });
  implementKeyStateCommand<YesNoState>(ed, L"y-or-n-p-insert-n", L"y-or-n-p", L"y-or-n-p の質問の途中だけ。いいえ（n・DEL）", {},
                                       [e](YesNoState& s, const CallContext&) { s.answer(*e, false); });
  implementKeyStateCommand<YesNoState>(ed, L"y-or-n-p-insert-other", L"y-or-n-p",
                                       L"y-or-n-p の質問の途中だけ。y・n 以外のキー。「Please answer y or n.」を出して質問を続ける", {},
                                       [e](YesNoState&, const CallContext&) { e->message(L"Please answer y or n."); });
}

}  // namespace nem::core
