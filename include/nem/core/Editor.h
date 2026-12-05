// 中核の公開ヘッダ: バッファ・窓・フレーム・ミニバッファ・コマンドの実行を、機能を載せ替える役が使う口。
// 持ち主は役 A（中核）。使ってよいのは中核（NemCore）の中の部品だけ（Shell・JsHost は include しない）。
// スレッド: ここの全部は中核のスレッドだけが触る。ほかのスレッドから中核へ戻すのは post() だけ。
// 誤りは NemError を投げる（コマンドの本体の誤りは呼び手がエコー・JS の Error・外の口の error に直す）。
//
// 機能を足す役の決まり:
//   1. src/features/<機能>.cpp に namespace nem::core の `void register<機能>(Editor&)` を書き、src/core/Features.cpp の
//      一覧に宣言と呼び出しを 1 行ずつ足す（衝突したら両方を残す）。src/features/ の *.cpp は CMake が自分で拾うので
//      CMakeLists.txt は直さなくてよい（要る .lib がある時だけ足す）。
//   2. 全 227 コマンドは registry.json（docs/spec/generated）から「未実装」で登録済み。
//      本体を入れるのは editor.implement(L"名前", body)（引数の宣言・doc・戻り値の型・remote は登録済みのまま）。
//      対話で尋ねるコマンドは implement の戻り値の collect を差し込む（下の ask… の部品）。
//      キーは registry.json の既定の割り当てがもう入っている。
//   3. JS（nem.*）の受け皿 NemApi は役 A が src/core/NemApi.cpp に書く。JS の定義したコマンドは中核の登録簿に載る。
#pragma once
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "nem/Base.h"
#include "nem/Input.h"
#include "nem/JsPort.h"
#include "nem/Snapshot.h"
#include "nem/Text.h"
#include "nem/core/Command.h"
#include "nem/core/FileIO.h"
#include "nem/core/Packages.h"
#include "nem/core/Hooks.h"
#include "nem/core/KeyName.h"
#include "nem/core/Keymap.h"
#include "nem/core/Modes.h"
#include "nem/core/Options.h"

namespace nem::core {

class Editor;
class CellSource;  // 格子で描くバッファ（端末）の差し込み口。下で定義（役 F が追加）

// ---------------------------------------------------------------- バッファ（concepts §2）
class Buffer {
 public:
  Buffer(BufferId id, std::wstring name);
  Buffer(const Buffer&) = delete;
  Buffer& operator=(const Buffer&) = delete;

  const BufferId id;
  std::wstring name;                 // 変えるときは Editor::renameBuffer
  text::Text text;                   // 読むのは自由。書くのは下の insert/erase/replace（読み取り専用と変更の印を守る）
  FileState file;                    // path・coding（files-state §3）。ファイルの無いバッファは path なし
  std::wstring directory;            // 既定のディレクトリ（OS の表記・末尾の区切りなし）

  Pos size() const { return text.size(); }
  Pos point() const { return text.markerPos(point_); }
  void setPoint(Pos p) { text.setMarker(point_, text.clamp(p)); }
  std::optional<Pos> mark() const;
  void setMark(Pos p);               // 置くだけ（mark ring に積まない。set-mark・exchange-point-and-mark）
  // Emacs の push-mark: 前のマークを mark ring（最大 mark-ring-max = 16）に積んでから、p にマークを置く（S-88）
  void pushMark(Pos p);
  // Emacs の pop-mark: ring の先頭をマークにし、いまのマークを ring の末尾へ回す。ring が空なら false
  bool popMarkRing();
  void clearMark();
  bool markActive = false;           // 領域の強調（concepts §3.4）
  // 選んでいる領域 [start, end)（マークが無ければ nullopt。markActive は問わない）
  std::optional<std::pair<Pos, Pos>> region() const;

  bool modified() const { return modified_; }
  // 偽にしたとき、その時点の取り消しの印を覚える（保存した状態。undo でそこまで戻ったら変更の印を下ろす。concepts §2.6・Emacs の primitive-undo）
  void setModified(bool m) {
    modified_ = m;
    if (!m) cleanMark_ = text.undoMark();
  }
  // 取り消しの後で呼ぶ: 保存した状態まで戻っていれば変更の印を下ろす
  void settleModifiedAfterUndo() {
    if (text.undoMark() == cleanMark_) modified_ = false;
  }

  std::wstring lineText(LineNo l) const { return text.lineText(l); }
  LineNo currentLine() const { return text.lineOf(point()); }
  std::wstring substring(Pos s, Pos e) const { return text.substring(s, e); }
  std::wstring allText() const { return text.substring(0, text.size()); }  // 大きいバッファでは使わない

  // ---- 書き換え（読み取り専用なら NemError「Buffer is read-only: <名前>」）
  // insert はポイントより前への挿入ならポイントがずれ、ちょうどポイントの位置なら動かさない。insertAtPoint は後ろへ動かす。
  void insert(Pos at, std::wstring_view s);
  void insertAtPoint(std::wstring_view s);
  void erase(Pos start, Pos end);
  void replace(Pos start, Pos end, std::wstring_view s);
  // 特別なバッファの作り直し（*Help*・Dired）。読み取り専用でも書き、取り消しを捨て、modified を偽にする。
  void setContent(std::wstring_view s, bool keepPoint = false);
  // nem.setBufferText: 読み取り専用でも書く。ファイルを訪れているバッファは modified を真に（S-48）、ファイルの無い特殊なバッファは偽にする。
  // 利用者の内容がありうるバッファ（ファイル・打った跡）では
  // 取り消しで戻せる（nem.mac と同じ）。作り物だけのバッファ（描き直しの繰り返し）では記録を貯めない。
  void setTextKeepingUndo(std::wstring_view s);
  // プロセスの出力の追記（読み取り専用でも書く・modified を立てない・ポイントが末尾なら追う）
  void appendOutput(std::wstring_view s);

  bool readOnly() const;                         // 中身は ModeRegistry（Editor::setReadOnly で変える）
  // バッファへの書き換えの直前（変更の印がまだ無いときだけ）に呼ぶ。外で書き換わったファイルの確かめ（files-state §3.3 の入口 ⑵。Editor が入れる）。
  // 誤りは NemError を投げて何も変えない。insert・insertAtPoint・erase・replace・setTextKeepingUndo の書き換えが通る
  std::function<void(Buffer&)> prepareToModify;

  // 機能ごとの状態（Dired の一覧・compile の出力の場所・端末の画面など）。鍵は機能の名前。
  std::map<std::wstring, std::shared_ptr<void>> data;
  template <class T> T* get(const std::wstring& key) const {
    auto it = data.find(key);
    return it == data.end() ? nullptr : static_cast<T*>(it->second.get());
  }
  template <class T> T& ensure(const std::wstring& key) {
    auto& p = data[key];
    if (!p) p = std::make_shared<T>();
    return *static_cast<T*>(p.get());
  }
  std::vector<std::function<void()>> onKill;    // 閉じる直前（プロセスを止める等）
  std::optional<std::pair<Pos, Pos>> isearchMatch;  // isearch の今の一致（描画の重ね）
  std::shared_ptr<CellSource> cells;                // 端末のバッファなら非 null（格子で描き、打鍵・マウスを先に受ける）
  bool internal = false;                        // 一覧に出さない（名前が空白で始まる物）
  bool isMinibuffer = false;

 private:
  friend class Editor;
  void checkWritable() const;
  text::MarkerId point_;
  std::optional<text::MarkerId> mark_;
  std::vector<text::MarkerId> markRing_;  // 新しい順（先頭が直前のマーク）
  bool modified_ = false;
  std::uint64_t cleanMark_ = 0;  // 変更の印が最後に下りた時点の text.undoMark()
  const ModeRegistry* modeRegistry_ = nullptr;
};

// ---------------------------------------------------------------- 窓とフレーム（concepts §7〜§8）
struct Window {
  WindowId id;
  BufferId buffer;
  std::vector<std::uint32_t> prevBuffers;  // この窓にこれまで出ていたバッファ（新しい物が末尾。Emacs の window-prev-buffers。quit-window が戻る先）
  text::MarkerId point;     // 選んでいない間のポイント（選んでいる窓のポイントは Buffer::point()）
  LineNo top = 0;           // 先頭に見える行（端末の格子はこれが正。文章の窓では start から作る写し）
  text::MarkerId start{};   // 先頭の表示行の頭の位置（nem.mac の Window.start と同じ本文の目印。v == 0 はまだ無い＝top の行の頭）
  bool recenter = false;    // 次の描画でポイントの表示行を中央にする（バッファを出した窓。nem.mac の recenterRequested）
  view::Rect rect;          // モードラインの行を含む。Editor が分け方から計算する
  bool recenterOnFirstSize = false;  // 画面の大きさが届く前に開いた行（起動の +行）は、最初の大きさで中央に寄せ直す
  bool partialWidth = false;  // フレームの幅より狭い（左右に分けた窓。余白の分、本文が 1 桁狭い）
  bool followCursor = true; // 次の描画でポイントが見える位置へ top を直す
  // ---- 画面の表示行（display.md）
  struct ShownRow { LineNo line = 0; Pos start = 0, end = 0; bool last = true; };
  std::vector<ShownRow> shown;  // 最後に描いた表示行（押した所の読み替え）
  int hscroll = 0;          // 横のずれ H（桁）
  bool manualHScroll = false;  // 手で横にずらした（ポイントが動くか中身が変わるまで自動の寄せをしない）
  Pos manualPoint = 0;
  Version manualVersion = 0;
  int bodyRows() const { return rect.rows > 1 ? rect.rows - 1 : 1; }
};

class Frame {
 public:
  FrameId id;
  int rows = 22, cols = 80;        // 画面の無い環境は本文 80 桁 × 20 行（display.md §4.2）。画面があれば Shell の ResizeEvent。最後の 1 行はミニバッファ／エコー、残りを窓が分ける
  bool sized = false;              // 画面の大きさ（ResizeEvent）が 1 度でも届いた
  WindowId selected;
  std::vector<std::unique_ptr<Window>> windows;   // other-window の順
  std::wstring title = L"nem";
  struct Split;                    // 分け方の木（Editor の中だけ）
  std::shared_ptr<Split> layout;
};

// ---------------------------------------------------------------- ミニバッファ（concepts §9）
using Completer = std::function<std::vector<std::wstring>(const std::wstring& input)>;

struct MinibufferRequest {
  std::wstring prompt;
  std::wstring initial;
  std::wstring history;            // 履歴の鍵（"command"・"file"・"buffer" など。空は履歴なし）
  Completer complete;              // 入力全体 → 候補（入力全体を置き換える形の文字列）。無ければ補完なし
  bool completingFiles = false;    // 候補の表示を末尾の名前にする
  bool defaultToFirst = false;     // 空の RET で最初の候補
  bool requireMatch = false;       // 候補に無ければ " [No match]"
  bool secret = false;             // • で表示
  bool asciiOnly = false;          // 英字だけの問い（keys §7.2）
  bool spaceCompletes = false;     // SPC・? を補完に使う表（コマンド名・設定項目の名前。concepts §9.2）
  std::function<void(const std::wstring&)> done;   // RET。中で次の read を呼んでよい
  std::function<void()> cancel;                    // C-g
  // 打つたびに呼ぶ（絞り込みの表示などの機能用・任意）
  std::function<void(const std::wstring&)> changed;
};

// キー状態（ad1-commands §5.1）: キーマップを持つ一時の状態（isearch など。Emacs の overriding-terminal-local-map・set-transient-map と
// 同じ作り）。キーはキー状態のキーマップ（登録簿の keymaps.<名前>）で引き、コマンドを呼ぶ。キーを受ける入口は持たない（A3・R2）。
// 割り当ての無いキーは「終えて、そのキーを普通に処理する」（exit-and-process）。状態の中の操作はコマンド（状態のコマンドの本体は
// Editor::keyState<T>() で取り出した状態を操作する）。割り当て（データ）は built-in の JS（bindings.js）の宣言。
class KeyState {
 public:
  virtual ~KeyState() = default;
  virtual std::wstring keymapName() const = 0;                 // 登録簿の keymaps の名前（"isearch"）
  virtual std::wstring printingCommand() const { return {}; }  // 文字キーの暗黙の割り当て先（"isearch-printing-char"）。無ければ空
  virtual bool allowsPrefix() const { return false; }          // 前置引数のキーで終えずに前置引数だけ積む（isearch-allow-prefix）
  // 割り当ての無いキーの既定のコマンド（y-or-n-p の y-or-n-p-insert-other）。空なら exit-and-process（終えて、そのキーを普通に処理する）
  virtual std::wstring defaultCommand() const { return {}; }
  virtual bool passesThrough() const { return false; }         // 割り当ての無いキーで終えず、普通に処理する（再帰編集）
  virtual std::wstring prompt() const { return {}; }           // エコーの行に出し続ける文字
  virtual bool wantsASCII() const { return false; }            // 英字だけを打つ問い（y/n。keys §7.2）。真なら入力ソースを英字にする（IME を閉じる）
  virtual void exitAndProcess(Editor&) {}                      // 割り当ての無いキーで終えるとき（外す前）。結果の確定・記録
  virtual void onLeave(Editor&) {}                             // 外されるとき（どの経路でも）。後片付け
};

// 1 打を値として読む入力待ち（Emacs の read-char・read-key-sequence。ad1-commands §2.1・段 3）。キーの意味を決めない（キーそのものが値で、
// 呼んだコマンドは読んだ値を使うだけ）。キーを横取りして操作を行う入口（旧 KeyReader。段 2 で廃止）は持たない（A3・R2）。
// 中断（C-g）は Editor が鍵の層の関数（key::isQuitKey）で 1 か所で扱うので、読み取りは中断のキーを見ない。読み取りは自分で
// popKeyValueReader して値を使う（使う中で次の読み取りを積んでよい）。キー名の比較・キー名を決めるキーマップへの割り当ては持たない。
class KeyValueReader {
 public:
  virtual ~KeyValueReader() = default;
  virtual void take(Editor& ed, const std::wstring& key) = 0;  // 1 打（キー名。IME の確定文字列のときは文字列）を値として受ける
  virtual std::wstring prompt() const { return {}; }           // エコーの行に出し続ける文字
};

// キー列を 1 打ずつ読んで引く読み取り（<f1> k・<f1> c）。引けたら done(列, コマンド名)、無ければ "<列> is undefined"
// origin は割り当てを宣言した所（"built-in: bindings.js"・"user: foo.js"・"init.js"。文字の自己挿入や不明は空。describe-key の「定義した場所」）
using KeySequenceDone = std::function<void(Editor&, const std::wstring& sequence, const std::wstring& command, const std::wstring& origin)>;
std::shared_ptr<KeyValueReader> makeKeySequenceReader(std::wstring prompt, KeySequenceDone done);

// ---------------------------------------------------------------- 色付け（役 C が実装して差し込む）
struct HighlightSpan {
  Pos start = 0, end = 0;     // 行の中の書記素の位置（行頭 0）
  std::wstring face;          // 顔の名前
};
// ---------------------------------------------------------------- 格子のバッファ（端末・役 F）
// Buffer::cells に置く。中核は描画の写し・打鍵・マウスでこの口を呼ぶだけで、中身は features/terminal が持つ。
class CellSource {
 public:
  virtual ~CellSource() = default;
  virtual void prepare(Editor& ed, Window& w) = 0;  // 窓の写しを作る直前（大きさ合わせ・先頭の固定。本文を書き換えてよい）
  virtual void spans(Editor& ed, LineNo line, std::vector<HighlightSpan>& out) = 0;  // 行の顔の区間（構文の色付けの代わり）
  virtual std::wstring modeName() const = 0;        // モードラインのモード名
  virtual bool charMode() const = 0;                // 打鍵を端末へ送る状態
  virtual bool cursorVisible() const = 0;
  // char モードのとき、打鍵の行き先を決める物（キーはコマンドへの割り当て。AD-1・ad1-commands 段 4）。keymap は登録簿の keymaps の名前
  // （エディタが取るキーだけを割り当て／Pass の印で持つ）。そこに無いキーは、文字（1 つの字・SPC）なら textCommand {text}・
  // それ以外は keyCommand {key} を、キー・IME の確定文字列から呼ぶ。マウスの事象も同じで、keymap に割り当ての無い事象は
  // mouseCommand（事象の持ち物を引数に解決して）を呼ぶ（ad1-commands §8.1）。char モードでなければ nullopt
  struct CharInput {
    std::wstring keymap;
    std::wstring textCommand;
    std::wstring keyCommand;
    std::wstring mouseCommand;
  };
  virtual std::optional<CharInput> charInput() const { return std::nullopt; }
  // 窓の中のマウスの位置を、格子の座標（画面の行・桁）と本文の位置にして返す（引くだけ。バッファ・窓は変えない）。char モードの端末だけが
  // 答える（それ以外は nullopt＝中核が窓・見える行・書記素から本文の位置を引く）
  struct MouseCell {
    int row = 0, col = 0;  // 画面のマス（0 始まり）
    Pos position = 0;      // 本文の位置
  };
  virtual std::optional<MouseCell> mouseCell(const Window& w, const input::MouseEvent& e) const { (void)w; (void)e; return std::nullopt; }
};

// 画面が自分で色を持つバッファ（*Customize*）: data[L"fixed-faces"] に行ごとの区間を置くと、色付けの処理の代わりに使う
struct FixedFaces {
  std::vector<std::vector<HighlightSpan>> lines;
};
class Highlighter {
 public:
  virtual ~Highlighter() = default;
  // 行 [first, first+count) の顔の区間（重ならない・昇順）。out の大きさは count。
  // clip（あれば大きさ count）: 行ごとの見える書記素の範囲 [first, second)。second が 0 以上の行は、この範囲に掛かる区間だけを返す
  virtual void spans(Editor& ed, Buffer& b, LineNo first, LineNo count, std::vector<std::vector<HighlightSpan>>& out,
                     const std::vector<std::pair<Pos, Pos>>* clip = nullptr) = 0;
  virtual void invalidate(BufferId) {}       // モードが変わった・規則が変わった
  virtual void forget(BufferId) {}           // バッファを閉じた
};

// OS の葉（app が差し込む。無ければ何もしない）
struct Platform {
  std::function<std::optional<std::wstring>()> readClipboard;
  std::function<void(const std::wstring&)> writeClipboard;
  std::function<void()> beep;
  // OS 連携（役 R が追加）。無ければ何もしない
  std::function<void(const std::wstring& title, const std::wstring& body)> notify;  // 長い処理の終わり。前面かは UI が決める
  std::function<void(FrameId, const std::wstring& title, const std::wstring& text)> shareText;  // Windows の共有の画面
  std::function<void(FrameId, const std::wstring& text)> dragText;                             // 外へのドラッグを始める
  std::function<void(const std::wstring& title, const std::wstring& text)> showError;  // 起動の誤りのダイアログ（built-in の宣言が読めない）。無ければ何もしない
  std::function<std::wstring()> webView2Version;  // WebView2 ランタイムの版（無ければ空）。状態の画面が使う（役 N が追加）
  // 入力法（nem では OS の入力ソース。toggle-input-method・isearch の C-\ と C-^）。無ければ「入力法が使えない」誤り
  std::function<void()> toggleInputMethod;                    // 入力ソース（IME）の開閉を切り替える
  std::function<std::vector<std::wstring>()> inputMethods;    // 使える入力ソースの名前
  std::function<bool(const std::wstring&)> selectInputMethod; // 名前の入力ソースに切り替える。無い・失敗は偽
  bool previewWindows = false;  // プレビューの窓を出す表示側がある（無ければ preview-buffer は誤り。features §18・役 Y が追加）
};

struct EditorConfig {
  std::wstring resourceDirectory;   // scripts/（built-in package）のある場所（exe の隣の nem-resources）
  std::wstring startDirectory;      // *scratch* のディレクトリ
  std::vector<std::wstring> openFiles;  // コマンドラインのファイル
  bool loadStartup = true;          // 同梱の JS と init.js を読む
  std::wstring scratchText;         // 起動の *scratch* の初期の本文（窓のある起動だけ。concepts §2.3）
  bool loadUserFiles = true;        // custom.json と init.js も読み、外の口を開く（nem-agent は偽・ai.md §7）
  bool quick = false;               // -q・--no-init-file: custom.json・user package・init.js を読まない（packages §5.2）
};

// ---------------------------------------------------------------- Editor
class Editor {
 public:
  Editor();
  ~Editor();
  Editor(const Editor&) = delete;

  EditorConfig config;
  Platform platform;

  // ---- 登録簿
  CommandRegistry& commands() { return commands_; }
  KeymapService& keymaps() { return keymaps_; }
  OptionRegistry& options() { return options_; }
  HookRegistry& hooks() { return hooks_; }
  ModeRegistry& modes() { return modes_; }

  // 登録済みのコマンドに本体を入れる（implemented になる）。名前が無ければ新しく作る（引数なし）。
  Command& implement(const std::wstring& name, std::function<Value(const CallContext&)> body);

  // 対話の引数の集め方の部品（implement(...).collect = ... に入れる）。
  using Collect = std::function<void(const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed)>;
  // param が無ければミニバッファで尋ねて args に入れ proceed する。make は尋ね方（done は上書きされる）を作る。
  Collect askString(const std::wstring& param, std::function<MinibufferRequest()> make, Collect next = {});

  // 型つきの option の値（いまの作業のバッファ）
  Value option(const std::wstring& name);
  std::int64_t optionInt(const std::wstring& name, std::int64_t dflt = 0);
  bool optionBool(const std::wstring& name, bool dflt = false);
  std::wstring optionString(const std::wstring& name, const std::wstring& dflt = L"");

  // ---- バッファ
  Buffer& current();                        // 打鍵が向くバッファ（ミニバッファを出していればミニバッファ）
  Buffer& working();                        // コマンドの作業のバッファ（withBuffer の中はそれ。ふだんは current）
  Buffer& workingBuffer();                  // nem.mac の workingBuffer（ミニバッファを使っている最中は、呼んだ窓のバッファ。js-api §3.0）
  Buffer* buffer(BufferId id);
  Buffer* findBuffer(const std::wstring& name);
  Buffer& getOrCreate(const std::wstring& name);    // 無ければ作る（directory は作業のバッファから）
  Buffer& createBuffer(const std::wstring& base);   // 同じ名前があれば name<2>
  std::vector<Buffer*> bufferList();        // 最近使った順（内部のバッファは除く）
  bool killBuffer(BufferId id);             // 最後の 1 つは *scratch* を作り直す
  void buryBuffer(BufferId id);             // 最も古い側へ回す（quit-window・concepts §2.4）
  void renameBuffer(Buffer& b, const std::wstring& name);
  void renameForFile(Buffer& b, const std::wstring& path);  // ファイル名に変える（重なれば <2>）
  Buffer* otherBuffer();                                    // C-x b の既定（無ければ null）
  void setReadOnly(Buffer& b, bool ro);
  void setMajorMode(Buffer& b, const std::wstring& mode);   // フックと当て直しまで
  void withBuffer(Buffer& b, const std::function<void()>& body);  // 作業のバッファを一時的に替える

  // ---- 窓とフレーム
  Frame& currentFrame();
  std::vector<Frame*> frameList();
  Window& selectedWindow();
  Window* window(WindowId id);
  Window* windowShowing(BufferId id);       // 今のフレームで b を出している窓（選んでいる窓を優先）
  void selectWindow(WindowId id);
  void showInWindow(Window& w, Buffer& b);  // 窓のバッファを替える
  void switchToBuffer(Buffer& b);           // 選んでいる窓に出す
  Window& displayBuffer(Buffer& b, bool select = false);  // 別の窓に出す（無ければ分ける）
  Window& otherWindowForDisplay(BufferId preferred = {});  // いまの窓以外の窓を選ぶ（無ければ上下に分ける。concepts §7.4）
  Window& splitWindow(Window& w, bool below);
  bool deleteWindow(Window& w);             // 最後の 1 つは消せない
  void deleteOtherWindows(Window& w);
  Frame& makeFrame();
  bool deleteFrame(FrameId id);
  void selectFrame(FrameId id);
  Pos windowPoint(const Window& w);
  void setWindowPoint(Window& w, Pos p);

  // 特別なバッファに本文を書いて別の窓に出す（*Help*・一覧など）。mode は読み取り専用のモード名。
  Buffer& showText(const std::wstring& name, const std::wstring& text, const std::wstring& mode = L"help-mode", bool select = false);

  // ---- ファイル（files-state §3・§4）
  std::wstring expandPath(const std::wstring& path);      // ~・作業のバッファのディレクトリからの相対 → 絶対
  // 開いて（開いていればそれ）選んでいる窓に出し、モードとフックまで。ディレクトリは dired の機能が openDirectory で受ける。
  Buffer& findFile(const std::wstring& path, bool select = true);
  void saveBuffer(Buffer& b);                             // Wrote … と after-save-hook まで
  std::function<Buffer&(const std::wstring& absDir)> openDirectory;  // dired の役が入れる

  // ---- 表示
  void message(const std::wstring& m);      // エコー（最後の 1 つ）。*Messages* にも残す
  // 打ちかけのキーのエコー（「C-x-」「C-u 3-」）。エコーの 1 つ（currentMessage に出る）だが *Messages* には残さない
  // （Emacs の echo_keystrokes は message3_nolog で出す。src/keyboard.c の echo_now）
  void echoKeystrokes(const std::wstring& m);
  const std::wstring& currentMessage() const { return echo_; }
  void clearMessage();
  void beep();

  // ---- ミニバッファと読み取り
  void read(MinibufferRequest r);           // 出ている間の read は誤り「Command attempted to use minibuffer while in minibuffer」
  void readChar(const std::wstring& prompt, std::function<void(const std::wstring& key)> done);
  void yesOrNo(const std::wstring& prompt, std::function<void(bool)> done);  // yes/no を打つ
  void yOrN(const std::wstring& prompt, std::function<void(bool)> done);     // y/n の 1 打
  // 外で書き換わったファイルの最初の編集の問い（Emacs の ask-user-about-supersession-threat。y・n・r・C-h を 1 打で）。y なら resume を呼ぶ
  void askSupersession(BufferId id, std::function<void()> resume);
  // 外で書き換わったファイルの確かめ（Emacs の prepare_to_modify_buffer の lock_file の部分。files-state §3.3）。開いた・保存した後にファイルが外で書き換わっていて、
  // 中身がバッファと違い、まだ変更していないバッファなら true（y と答えた書き換えの間は false）。中身が同じなら覚えた時刻だけ更新して false
  bool supersessionThreat(Buffer& b);
  bool minibufferActive() const;
  bool minibufferSelected() const;          // 開いていて、ミニバッファの窓を選んでいる
  void leaveMinibuffer(WindowId to);        // ミニバッファの窓から to へ移る（閉じた時に戻る窓も to になる）
  void selectMinibuffer();                  // ほかの窓からミニバッファの窓へ戻る
  void otherWindow(long long count);        // C-x o（開いていればミニバッファの窓も輪に入る）
  std::wstring minibufferInput() const;
  void setMinibufferInput(const std::wstring& s);
  void abortMinibuffer();                   // cancel を呼んで閉じる
  void returnFromMinibuffer();              // ほかの窓を選んでいたら、開く前の窓へ戻る（閉じる前に呼ぶ）
  void exitMinibuffer();                    // RET の中身
  void minibufferComplete(bool word = false);
  void minibufferCompletionHelp();                     // ?（候補の一覧を出す）
  bool minibufferInFrame(FrameId id) const;            // 開いたミニバッファの元の窓がそのフレームか
  std::vector<std::wstring> effectiveKeys(const std::wstring& command);  // いまのバッファで効くキー（where-is の並び）
  void leaveTransientInput();                          // 打ちかけのキー列・読み取り・ミニバッファをやめる（フレームを移る時）
  void showCompletions(const std::vector<std::wstring>& candidates);
  bool minibufferSpaceCompletes() const;               // 空白で補完する問いか（SPC・? は minibuffer-completion のキーマップが引く）
  void minibufferHistory(int delta);
  // 履歴の中身（名前 → 古い順）と、確定した入力が足されたときの知らせ（history.json は features/persist）
  std::map<std::wstring, std::vector<std::wstring>>& minibufferHistories();
  std::function<void()> onHistoryAdded;
  // 起動の順の 2（custom.json より前）で読むもの。読めなかったものは problems に足す
  std::vector<std::function<void(std::vector<std::wstring>& problems)>> onStartupLoad;
  // 同梱の JS と init.js を読んだ後。起動の知らせに足す文を notes に積む（W-21）
  std::vector<std::function<void(std::vector<std::wstring>& notes)>> onStartupAfterJs;
  // 顔の既定の宣言（同梱の faces.js）を読み終えた直後に走る物。customize が既定の顔を控え、custom.json の @faces を当てる
  // （顔の既定の宣言が先・利用者の保存値が後。ad1-commands §5.5・js-api §5）。faces.js が無い・読めなくても、同梱の JS の後（JS を読まない起動では起動の終わり）に必ず 1 度走る
  std::vector<std::function<void()>> onFaceDefaultsDeclared;
  // パッケージの表（nem.packages()。読んだ順。起動の読み込みが作る。packages §3.2）
  std::vector<packages::PackageEntry> packages;
  // user package の置き場（user-scripts-directory を絶対パスにした物。読むだけで、フォルダは作らない）
  std::wstring userScriptsDirectory();
  Completer commandCompleter();
  Completer bufferCompleter();
  Completer fileCompleter(bool directoriesOnly = false);
  static Completer listCompleter(std::vector<std::wstring> all);

  void pushKeyValueReader(std::shared_ptr<KeyValueReader> r);   // 1 打を値として読む入力待ち（read-char・read-key-sequence）
  void popKeyValueReader(KeyValueReader* r);
  // 動いているコマンド（runCommand）が戻った後に fn を走らせる（コマンドでないときはすぐ）。状態のコマンドが結果の記録（search-forward など）を
  // 入れ子でなく最も外側の呼び出しとして流すのに使う（マクロの記録の口は入れ子の呼び出しを記録しない）
  void afterCommand(std::function<void()> fn);

  // ---- キー状態（ad1-commands §5.1）
  // entryKey: 状態に入ったキー（登録簿のキーマップの `<repeat-key>` の割り当てが、この 1 打に当たる。Emacs の set-transient-map の repeat-key。
  // ad1-commands §5.2）。空なら呼んでいるコマンドを呼んだキー（lastCommandEvent）。キーが無ければ `<repeat-key>` はどのキーにも当たらない
  void pushKeyState(std::shared_ptr<KeyState> s, const std::wstring& entryKey = L"");
  void popKeyState(KeyState* s);                 // onLeave を呼んで外す。スタックに無ければ何もしない
  std::shared_ptr<KeyState> topKeyState() const; // スタックの最上位（無ければ空）
  // 最上位にある T の状態だけ（終えた後・上に別の状態があるときは空。「検索中だけ」の定義）
  // いちばん新しい読み取りが、いまのキー状態より新しいか（状態の最中に積んだ読み取り）。真ならキーは読み取りが先に受ける
  template <class T> std::shared_ptr<T> keyState() const { return std::dynamic_pointer_cast<T>(topKeyState()); }
  // いまのコマンドを呼んだキー（Emacs の last-command-event）。キーから呼ばれていなければ空
  const std::wstring& lastCommandEvent() const;
  // いまのコマンドを呼んだキー列の長さ（Emacs の (length (this-single-command-keys))）。キーから呼ばれていなければ 0
  std::size_t lastCommandKeyCount() const;

  // ---- コマンドの実行
  // 対話で実行する（キー・M-x）。誤りはエコーに出す。
  void runCommand(const std::wstring& name, std::optional<long long> prefix = std::nullopt,
                  const std::optional<std::wstring>& typed = std::nullopt,
                  const std::optional<std::wstring>& eventKey = std::nullopt);  // eventKey: 呼んだキー（端末の terminal-send-key が key に使う）
  Value call(const std::wstring& name, const Value& args = Value::obj());  // 対話なし。誤りは NemError
  // 値が後で届く呼び出し（S-29。外の口・M-x ai のツールが使う）。コマンドが非同期の本体（Command::startAsync）を持ち、この引数でそれを使うなら、
  // 始めて真を返し、done を中核のスレッドで 1 回呼ぶ（待つあいだも中核は止まらない）。そうでなければ偽（同期の call で呼ぶ）。引数の誤りは NemError
  bool callAsync(const std::wstring& name, const Value& args, AsyncDone done);
  // 同期の待ちの途中で、C-g（keyboard-quit に当たるキー）が打たれていれば取り出して真（S-28 と同じ手。Core が入れる）。無ければ偽・未設定なら空
  std::function<bool()> quitKeyPoll;
  // 打鍵 1 つ（keys §2.1）。remote の send-keys・マクロの再生も使う
  void handleKey(const std::wstring& key);
  void unreadKey(const std::wstring& key);  // 読み取り（read-quoted-char など）が終わりの打を返す: その打を次の入力として普通に処理する（Emacs の unread-command-events）
  // 打ちかけの前置引数（C-u・M-数字）を取り出して消す（nem.runCommand が M-x と同じく消費する。CommandSystem.swift consumePrefix）
  std::optional<long long> consumePendingPrefix();
  void handleText(const std::wstring& text);   // IME の確定文字列（keys §2.4）
  // JS の nem.insert（js-api §3.1・ad1-commands §8.1）: self-insert-command {text} を対話の経路で走らせる（electric・auto-fill が効く。
  // 読み取り専用はエコーだけ）。前置き・前置引数・キー状態（isearch など）・読み取り・ミニバッファ・端末の char モードの途中は、
  // 文字の入力としてその状態の処理へ渡す（handleText）
  void insertFromScript(const std::wstring& text);
  void insertText(const std::wstring& text, long long count = 1);   // 対話の self-insert（electric を含む）。count 回分
  const std::wstring& lastCommand() const { return lastCommand_; }
  const std::wstring& thisCommand() const { return thisCommand_; }
  void setThisCommand(const std::wstring& n) { thisCommand_ = n; }
  std::optional<long long> prefixArgument() const { return prefix_; }
  bool prefixArgumentIsUniversalOnce() const;   // 走っているコマンドの前置引数の生の形が C-u 1 回だけか（Emacs の (equal arg '(4))。C-u 4 は偽）
  // キーマップの割り当ての条件 when（ad1-commands §5.1。語彙は keymapWhenKnown）が今成り立つか。prefix-not-integer は
  // 前置引数がまだ整数でない（C-u だけ・- だけ・無い）とき真（Emacs の (integerp prefix-arg) の否定）
  bool keyWhenHolds(const std::wstring& when) const;
  // 前置引数のコマンドの本体（ad1-commands §5.1・§7.3。キー・M-x・call-command のどこから呼んでも同じ）。handleKey を呼ばず、前置引数の状態を
  // 直接変え、キー状態 universal-argument（keymaps.universal-argument）を積む。
  void universalArgument();                 // C-u（4。状態が無ければ始める）
  void universalArgumentMore();             // 状態の中の C-u（4 倍。数字・- が既にあれば数字の入力を終える）。状態が無ければ誤り
  void digitArgument(int digit);            // 数字（M-5・状態の中の 5）
  void negativeArgument();                  // M--・状態の中の - （符号を返す）
  void endPrefixInput();                    // 前置引数の入力の状態（universal-argument）が最上位にあれば外す（前置引数を外から取り出したとき）
  void keyboardQuit();
  std::vector<std::wstring> lastKeys;          // 直前に打ったキー列（describe-key 等）

  // ---- キルリング（concepts §5）
  void killNew(const std::wstring& s);
  void killAppend(const std::wstring& s, bool before);
  std::optional<std::wstring> currentKill(int rotate = 0);
  std::vector<std::wstring> killRingEntries() const;  // キルリングの全部（新しい順。isearch-yank-from-kill-ring が選ぶ）
  std::optional<std::wstring> latestKill();
  bool lastCommandWasKill() const;

  // ---- 字下げ・electric（options-modes §2.9）
  bool indentLine(Buffer& b, LineNo line);     // モードの indent が無ければ偽

  // ---- 色と顔（options-modes §3・mac-behavior §4）
  void setFace(const view::FaceStyle& f);      // 丸ごと置き換え
  const view::FaceStyle* findFace(const std::wstring& name) const;
  view::FaceId faceId(const std::wstring& name);
  const std::vector<view::FaceStyle>& faces() const { return faces_; }
  void setHighlighter(std::unique_ptr<Highlighter> h);
  Highlighter* highlighter() { return highlighter_.get(); }
  void rehighlight(BufferId id);

  // ---- プレビュー（features の preview-buffer）
  void showPreview(const view::PreviewView& p);
  void closePreview(BufferId id);
  const std::vector<view::PreviewView>& previews() const { return previews_; }

  // ---- 時計とスレッド
  void post(std::function<void()> fn);         // どのスレッドからでもよい。中核のスレッドで走る
  std::uint64_t setTimer(std::chrono::milliseconds delay, std::function<void()> fn);  // 中核のタイマー（1 回）
  void cancelTimer(std::uint64_t id);
  std::function<void(const input::RemoteRequest&)> remoteHandler;  // 外の口の役が入れる
  std::function<std::wstring()> remoteStatus;  // この nem が開いている口のパス（開いていなければ空）。外の口の部品が入れる（役 N が追加）
  input::Inbox* inbox = nullptr;               // Core が入れる。働き手は post を使う

  // ---- JS
  // メジャーモードの JS の宣言のうち登録簿（RegistryDump）に出す項 {indent, syntax, preview, electric}。NemApi が入れる。無ければ null
  std::function<Value(const std::wstring& mode)> modeDeclInfo;
  // revert-buffer の読み直しをメジャーモードの revert（JS の宣言。Emacs の revert-buffer-function）へ任せる。NemApi が入れる。
  // バッファのモードの列（子 → 親）に revert があればそれを呼んで true を返す。無ければ false
  std::function<bool(BufferId)> modeRevert;
  js::JsPort* js = nullptr;                    // JS が立ち上がっていなければ nullptr
  // JS の宣言のうち機能の役が読む物（関数は Value::Kind::Function の札。呼ぶのは js->enter の ProjectCommand・AiSystem）
  std::vector<Value> projectTypes;             // nem.defineProjectType の spec（定義の順・同じ name は置き換え）
  std::vector<Value> aiPresets;                // nem.defineAIPreset の spec
  Value survivalCard;                          // nem.setSurvivalCard の spec
  // nem.generate（js-api §3.11・docs/spec/generate.md）。features/ai/GenerateCommands.cpp が入れる
  std::function<void(const std::wstring& requestJson, const Value& done)> generateStart;  // 誤りは NemError（nem.generate が棄却に変える）
  std::function<std::int64_t(const std::wstring& tag)> generateCancel;                    // tag の付いた物を取り消した件数
  std::function<void()> generateCancelAll;                                                // C-g・load-file
  std::vector<std::function<void()>> idlePollers;                                         // sleep-for が待つ間に回す（非同期の完了を届ける）

  // ---- 終わり
  void requestExit() { exitRequested_ = true; }
  bool exitRequested() const { return exitRequested_; }
  std::vector<std::function<void()>> onShutdown;

  // ---- 描画の写し・入力（Core が使う）
  view::SnapshotPtr buildSnapshot();
  // 位置つきの事象（マウス。ad1-commands §8.1）。窓の層の事象を「事象名＋事象の持ち物」に翻訳する（mouseEvent。窓・見える行・書記素 →
  // 窓の id・本文の位置を引くだけで、バッファ・窓は変えない）と、handleEvent がキー（handleKey）と同じ引き順でキーマップを引いて、
  // コマンドを名前で呼ぶ（事象の持ち物は、コマンドの引数の名前に合うものを解決済みの引数として渡す。AD-2）。割り当ての無い事象は黙って捨てる
  struct PositionedEvent {
    std::wstring name;        // "<down-mouse-1>"・"S-<wheel-up>"（修飾つき・正規化済み）
    std::wstring area;        // 本文以外の領域（"mode-line"）。空は本文。あれば「<領域> <事象名>」のキー列で引く
    bool press = false;       // 押す系（キー状態は割り当てが無ければ終えて、この事象を普通に処理する。§5.1）
    WindowId window{};        // 事象の窓（0 はミニバッファの窓）
    Value context = Value::obj();  // window・position・start・click-count・rows・columns（コマンドの引数の名前）
  };
  std::optional<PositionedEvent> mouseEvent(const input::MouseEvent& e);
  void handleEvent(const PositionedEvent& ev);
  bool inMouseRelease() const;  // いま処理しているのはボタンを離した事象（handleEvent の間だけ真）
  void handleResize(const input::ResizeEvent& e);
  void setDark(bool dark) { systemDark_ = dark; dirty = true; }
  bool dark() const {
    const Value v = options_.value(L"window-theme", BufferId{});
    if (v.isString()) {
      if (v.s == L"light") return false;
      if (v.s == L"dark") return true;
    }
    return systemDark_;
  }
  input::Seq processedSeq = 0;
  void startup();                              // 起動の順（js-api §5）
  void loadJsPackages(std::vector<std::wstring>& others, bool& declarationsLoaded, bool& facesLoaded);  // built-in → user → init.js を読む（起動と recoverJs）
  bool faceHooksRan_ = false;                  // onFaceDefaultsDeclared を走らせたか（プロセスで 1 度。recoverJs の読み直しでは走らせない）
  // JS が時間切れか C-g の中断で使えなくなったとき（S-28）、JS の状態（realm）を作り直して built-in・user・init.js を読み直す。
  // 回復に失敗したら諦める（jsRecoveryGivenUp）。中核の主ループが、どの事象の後でも呼ぶ
  void recoverJs();
  bool jsRecoveryGivenUp = false;
  void installExecuteHooks();
  static bool graphemeCountOne(const std::wstring& s);
  void runDueTimers(std::chrono::steady_clock::time_point now);
  std::optional<std::chrono::steady_clock::time_point> nextTimer() const;
  void scheduleAutoRevert();
  void checkAutoRevert();
  bool dirty = true;                           // 次に写しを出す
  // 対話で走らせたコマンド（キー・M-x）が誤りで終わった。Emacs の command-error-default-function が呼ぶ discard-input に当たる
  // （定義中のキーボードマクロは、その誤りのコマンドを捨てて定義を終える。ミニバッファの C-g〈quit〉はここに来ない）。
  // 引数は、そのコマンドを始めた runCommand の通し番号（runSerial()）
  std::function<void(unsigned long long)> onCommandError;
  unsigned long long runSerial() const { return runSerial_; }
  void logMessage(const std::wstring& m);  // message の履歴を *Messages* に積む（message が呼ぶ。S-88）
  std::function<void()> redisplay;             // 本体の中で長く待つ間にいまの画面を出す（sleep-for・features §21。Core が入れる）

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  void closeCompletions();
  void dispatchKey(const std::wstring& rawKey);   // handleKey の本体（窓の打鍵と、1 文字の確定〔handleText〕の共通の入口）
  // 端末の char モードの打鍵（引き順の ③ の前。ad1-commands §8・段 4）。キーマップ（charInput().keymap）に割り当ても「下位へ譲る」印も
  // 無いキーは、端末へ送るコマンド（文字は textCommand・ほかは keyCommand）として走らせる。走らせたら真
  bool handleCharModeKey(const std::wstring& key);
  CommandRegistry commands_;
  KeymapService keymaps_;
  OptionRegistry options_;
  HookRegistry hooks_;
  ModeRegistry modes_{options_, hooks_, keymaps_};
  std::vector<view::FaceStyle> faces_;
  std::unique_ptr<Highlighter> highlighter_;
  std::vector<view::PreviewView> previews_;
  std::wstring echo_;
  std::wstring lastCommand_, thisCommand_;
  unsigned long long runSerial_ = 0;
  std::optional<long long> prefix_;
  bool exitRequested_ = false;
  bool systemDark_ = false;
};

// キー状態のコマンドを登録する（ad1-commands §5.1。isearch・query-replace・y-or-n-p・universal-argument・kmacro-repeat が共通に使う）。
// 本体は「スタックの最上位にある T の状態」を操作する。状態が無ければ誤り「<what> is not active」（call-command・MCP・AI のツール・M-x のどこから
// 呼んでも。状態は変えない）。remote: write・rec: false（状態の結果は終えたとき 1 つの構造化の呼び出しで記録する。AD-2・§5.3）・int: false・戻り値 null。
template <class T>
Command& implementKeyStateCommand(Editor& ed, const std::wstring& name, const std::wstring& what, const std::wstring& doc, std::vector<Param> params,
                                  std::function<void(T&, const CallContext&)> body) {
  Editor* e = &ed;
  Command& c = ed.implement(name, [e, what, body](const CallContext& ctx) {
    const std::shared_ptr<T> s = e->keyState<T>();  // 最上位にあるその型の状態だけ。終えた後は無い
    if (!s) throw NemError(what + L" is not active");
    body(*s, ctx);
    return Value::null();
  });
  c.doc = doc;
  c.params = std::move(params);
  c.returnType = L"null";
  c.returns.clear();
  c.recordable = false;
  c.interactive = false;
  c.remote = L"write";
  c.modifying = false;
  c.collect = nullptr;
  return c;
}

// 機能の登録（src/core/Features.cpp が全部を呼ぶ）
void registerAllFeatures(Editor& ed);

}  // namespace nem::core
