// キー状態 universal-argument（前置引数の入力の途中）と y-or-n-p のコマンド（ad1-commands §5.1・§7.2・§7.3）。
// どちらもキーを受けない: キーは keymaps.universal-argument・keymaps.y-or-n-p（bindings.js の宣言）→ コマンドで引く。
// 前置引数のコマンド（universal-argument・universal-argument-more・digit-argument・negative-argument）は handleKey を呼ばず、前置引数の状態を直接変える。
#include "EditorImpl.h"

namespace nem::core {
namespace {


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
  bool wantsASCII() const override { return true; }  // y/n の答えは英字だけ（S-62。keys §7.2）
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

// 外で書き換わったファイルの最初の編集の問い（Emacs の ask-user-about-supersession-threat の read-char-choice。y・n・r・C-h。files-state §3.3）。
// y・n・r・?・C-h → supersession-threat-yes・-no・-revert・-help、C-g・C-] → keyboard-quit（keymaps.supersession-threat）。割り当ての無いキーは
// supersession-threat-other（何もせず質問を続ける。Emacs の read-char-choice は選択肢の外の字を捨てて待つ）
class SupersessionState final : public KeyState {
 public:
  explicit SupersessionState(std::wstring fileName) : fileName_(std::move(fileName)) {}
  std::wstring keymapName() const override { return L"supersession-threat"; }
  std::wstring defaultCommand() const override { return L"supersession-threat-other"; }
  std::wstring prompt() const override { return fileName_ + L" changed on disk; really edit the buffer? (y, n, r or C-h) "; }
  bool wantsASCII() const override { return true; }  // 答えは英字だけ（S-62。keys §7.2）
  // 答える: 問いを終えてから、答えの動きをする（答えの動きの中で次の問いが始まってもよい）
  void answer(Editor& ed, const std::function<void()>& action) {
    const auto keep = action;
    ed.popKeyState(this);
    keep();
  }
  std::function<void()> yes, no, revert;

 private:
  std::wstring fileName_;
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
  echoKeystrokes(L"C-u-");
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
  s.prefixEcho = key::prefixArgumentEcho(s.prefixHasDigits, s.prefixNegative, s.prefixValue);
  echoKeystrokes(s.prefixEcho + L"-");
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
  s.prefixEcho = key::prefixArgumentEcho(s.prefixHasDigits, s.prefixNegative, s.prefixValue);
  echoKeystrokes(s.prefixEcho + L"-");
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
  s.prefixEcho = key::prefixArgumentEcho(s.prefixHasDigits, s.prefixNegative, s.prefixValue);
  echoKeystrokes(s.prefixEcho + L"-");
}

void Editor::endPrefixInput() {
  if (const auto input = keyState<UniversalArgumentState>()) popKeyState(input.get());
}

// ---------------------------------------------------------------- y-or-n-p

void Editor::yOrN(const std::wstring& prompt, std::function<void(bool)> done) {
  clearMessage();
  pushKeyState(std::make_shared<YesNoState>(prompt, std::move(done)));
}

// ---------------------------------------------------------------- 外で書き換わったファイルの最初の編集

void Editor::askSupersession(BufferId id, std::function<void()> resume) {
  Buffer* b = buffer(id);
  if (!b || !b->file.path) return;
  const std::wstring path = *b->file.path;
  auto st = std::make_shared<SupersessionState>(fileNameOf(path));
  // y: そのまま編集する。この外の書き換え（そのときのディスクの更新時刻）には再び問わない（Emacs は ask-user-about-supersession-threat が戻って編集が続く）
  st->yes = [this, id, path, resume] {
    impl_->supersessionApproved = id.v;
    if (Buffer* x = buffer(id); x && x->file.path) x->file.approvedWrite = lastWriteTime(*x->file.path).value_or(0);  // 同じ書き換えの続きでは再び問わない
    try {
      resume();
    } catch (...) {
      impl_->supersessionApproved = 0;
      throw;
    }
    impl_->supersessionApproved = 0;
  };
  // n: 編集しない（Emacs は file-supersession「File changed on disk」を投げる）
  st->no = [path] { throw NemError(L"File changed on disk: " + path); };
  // r: ディスクから読み直す（変更が無いので確認なし）。編集はしない（file-supersession「File reverted」）
  st->revert = [this, id, path] {
    if (working().id == id) commands_.call(L"revert-buffer", Value::obj());
    throw NemError(L"File reverted: " + path);
  };
  clearMessage();
  pushKeyState(st);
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

  // 外で書き換わったファイルの最初の編集の問い（質問の途中だけ）
  implementKeyStateCommand<SupersessionState>(ed, L"supersession-threat-yes", L"supersession-threat",
                                              L"外で書き換わったファイルの最初の編集の問いの途中だけ。そのまま編集する（y）", {},
                                              [e](SupersessionState& s, const CallContext&) { s.answer(*e, s.yes); });
  implementKeyStateCommand<SupersessionState>(ed, L"supersession-threat-no", L"supersession-threat",
                                              L"外で書き換わったファイルの最初の編集の問いの途中だけ。編集しない（n）。誤り「File changed on disk: <ファイル>」", {},
                                              [e](SupersessionState& s, const CallContext&) { s.answer(*e, s.no); });
  implementKeyStateCommand<SupersessionState>(ed, L"supersession-threat-revert", L"supersession-threat",
                                              L"外で書き換わったファイルの最初の編集の問いの途中だけ。ディスクから読み直して編集はしない（r）。誤り「File reverted: <ファイル>」", {},
                                              [e](SupersessionState& s, const CallContext&) { s.answer(*e, s.revert); });
  implementKeyStateCommand<SupersessionState>(
      ed, L"supersession-threat-help", L"supersession-threat",
      L"外で書き換わったファイルの最初の編集の問い（「changed on disk; really edit the buffer?」）の途中だけ。説明を *Help* に出して質問を続ける（?・C-h）", {},
      [e](SupersessionState&, const CallContext&) {
        e->showText(L"*Help*",
                    L"You want to modify a buffer whose disk file has changed\n"
                    L"since you last read it in or saved it with this buffer.\n\n"
                    L"If you say `y' to go ahead and modify this buffer,\n"
                    L"you risk ruining the work of whoever rewrote the file.\n"
                    L"If you say `r' to revert, the contents of the buffer are refreshed\n"
                    L"from the file on disk.\n"
                    L"If you say `n', the change you started to make will be aborted.\n\n"
                    L"Usually, you should type `r' to get the latest version of the\n"
                    L"file, then make the change again.\n");
      });
  implementKeyStateCommand<SupersessionState>(ed, L"supersession-threat-other", L"supersession-threat",
                                              L"外で書き換わったファイルの最初の編集の問いの途中だけ。y・n・r・?・C-h 以外のキー。何もせず質問を続ける", {},
                                              [](SupersessionState&, const CallContext&) {});
}

}  // namespace nem::core
