// *Customize External Tools*（M-x customize-external-tools・W-28）の画面。customize-mode のまま使う。
// customize のコマンド（RET・n・p・r・g）は、このバッファではここの振る舞いに替える（Features.cpp で customize より後に登録する）。
#include <algorithm>
#include <atomic>
#include <map>
#include <memory>
#include <set>
#include <thread>

#include "ExternalTools.h"
#include "nem/Cells.h"
#include "nem/core/FileIO.h"

namespace nem::core {
namespace {

using tools::ToolEntry;
using tools::ToolLater;
using tools::ToolLine;
using tools::ToolReport;
using tools::ToolState;

const wchar_t* const kBufferName = L"*Customize External Tools*";
constexpr long long kWrapColumns = 92;

const wchar_t* stateText(ToolState s) {
  switch (s) {
    case ToolState::Checking: return L"[確認中]";
    case ToolState::Ok: return L"[使える]";
    case ToolState::Partial: return L"[一部使えない]";
    case ToolState::Missing: return L"[使えない]";
    default: return L"[未確認]";
  }
}

int severity(ToolState s) {
  switch (s) {
    case ToolState::Missing: return 3;
    case ToolState::Partial: return 2;
    case ToolState::Ok: return 1;
    default: return 0;
  }
}

// 長い内容を折り返す（全角は 2 桁）。続きの行は indent で始める。
std::vector<std::wstring> wrap(std::wstring s, long long columns, const std::wstring& indent) {
  for (auto& c : s)
    if (c == L'\n' || c == L'\r' || c == L'\t') c = L' ';
  std::vector<std::wstring> rows;
  std::wstring row;
  long long width = 0;
  for (std::size_t i = 0; i < s.size(); ++i) {
    std::wstring unit(1, s[i]);
    if (s[i] >= 0xD800 && s[i] <= 0xDBFF && i + 1 < s.size()) unit += s[++i];
    const long long w = cellWidth(unit);  // display.md §1.1 の表（Cells.cpp の 1 か所）
    if (width + w > columns && !row.empty()) {
      rows.push_back(row);
      row = indent;
      width = static_cast<long long>(indent.size());
    }
    row += unit;
    width += w;
  }
  rows.push_back(row);
  return rows;
}

struct Item {
  LineNo line = 0;      // 見出しか設定の行
  long long more = 0;   // 続きの行の数
  std::wstring option;  // 設定の行の項目の名前（見出しは空）
};

class Screen : public std::enable_shared_from_this<Screen> {
 public:
  Screen(Editor& ed, std::wstring coreGrepDefault) : ed_(ed), entries_(tools::toolEntries(coreGrepDefault)) {}
  ~Screen() { stop(); }

  void stop() {
    alive_->store(false);
    for (std::thread& t : threads_)
      if (t.joinable()) t.join();  // 裏の調べは自分の時間切れ（版 5 秒・接続 3 秒）で終わる
    threads_.clear();
  }

  bool isMine(const Buffer& b) const { return b.name == kBufferName; }

  void open() {
    if (ed_.working().name != kBufferName) directory_ = ed_.working().directory;
    items_.clear();
    refresh();
    Buffer& b = show(std::nullopt);
    ed_.switchToBuffer(b);
    place(b, items_.empty() ? 0 : items_.front().line);
  }

  // すぐ分かることは戻る前に入り、deferred は裏のスレッドで走る
  void refresh() {
    ++epoch_;
    done_.clear();
    inFlight_.clear();
    evaluate();
  }

  // 設定項目を変えた後の作り直し。裏の調べは届いた結果を持ち越す
  void reevaluate() {
    if (!ed_.findBuffer(kBufferName)) return;
    evaluate();
    redraw();
  }

  void redraw() {
    Buffer* b = ed_.findBuffer(kBufferName);
    if (!b) return;
    // ポイントは「何番目の項目の何行下か」で覚える（直し方が足されて下の行がずれても同じ項目に残る）
    const Window* w = ed_.windowShowing(b->id);
    const Pos point = w ? ed_.windowPoint(*w) : b->point();
    const LineNo line = b->text.lineOf(point);
    std::size_t index = 0;
    LineNo offset = 0;
    bool anchored = false;
    for (std::size_t i = 0; i < items_.size() && items_[i].line <= line; ++i) {
      index = i;
      offset = line - items_[i].line;
      anchored = true;
    }
    Buffer& shown = show(std::nullopt);
    place(shown, anchored && index < items_.size() ? items_[index].line + offset : line);
  }

  void move(long long count) {
    Buffer& b = ed_.working();
    for (long long n = 0; n < (count < 0 ? -count : count); ++n) {
      const LineNo line = b.currentLine();
      std::optional<LineNo> target;
      for (const Item& i : items_) {
        if (count > 0 && i.line > line) {
          target = i.line;
          break;
        }
        if (count < 0 && i.line < line) target = i.line;
      }
      if (!target) throw NemError(count > 0 ? L"最後の項目です" : L"最初の項目です");
      place(b, *target);
    }
  }

  void select() {
    const LineNo line = ed_.working().currentLine();
    for (const Item& i : items_)
      if (!i.option.empty() && line >= i.line && line <= i.line + i.more) {
        ed_.call(L"customize-option", Value::obj({{L"name", Value::string(i.option)}}));
        return;
      }
    throw NemError(L"設定の行で使います");
  }

 private:
  static std::wstring key(const std::wstring& id, const ToolLine& l) { return id + L"\n" + l.label + L"\n" + l.value; }

  void evaluate() {
    base_.clear();
    for (const ToolEntry& e : entries_) {
      try {
        base_[e.id] = e.probe(ed_, directory_);
      } catch (const NemError& x) {
        ToolReport r;
        r.add(L"状態", L"調べる途中で誤りが起きました: " + x.message);
        base_[e.id] = std::move(r);
      } catch (const std::exception& x) {
        ToolReport r;
        r.add(L"状態", L"調べる途中で誤りが起きました: " + utf8ToWide(x.what()));
        base_[e.id] = std::move(r);
      }
    }
    for (const ToolEntry& e : entries_)
      for (const ToolLine& l : base_[e.id].lines) {
        if (!l.deferred) continue;
        const std::wstring k = key(e.id, l);
        if (done_.count(k) || inFlight_.count(k)) continue;
        inFlight_.insert(k);
        std::weak_ptr<Screen> weak = shared_from_this();
        Editor* ed = &ed_;
        threads_.emplace_back([work = l.deferred, k, weak, ed, alive = alive_, epoch = epoch_] {
          ToolLater result;
          try {
            result = work();
          } catch (...) {
            result = ToolLater{L"調べる途中で誤りが起きました", std::nullopt, {}};
          }
          if (!alive->load()) return;
          ed->post([weak, k, result, epoch] {
            auto self = weak.lock();
            if (!self || self->epoch_ != epoch) return;
            self->inFlight_.erase(k);
            self->done_[k] = result;
            self->redraw();
            self->ed_.dirty = true;
          });
        });
      }
  }

  // probe の結果に、届いた裏の結果を重ねる
  ToolReport compose(const std::wstring& id) const {
    const auto b = base_.find(id);
    if (b == base_.end()) return {};
    ToolReport r = b->second;
    bool waiting = false;
    for (ToolLine& l : r.lines) {
      if (!l.deferred) continue;
      const auto d = done_.find(key(id, l));
      if (d == done_.end()) {
        waiting = true;
        continue;
      }
      l.value = d->second.value;
      if (d->second.state && severity(*d->second.state) > severity(r.state)) r.state = *d->second.state;
      r.fixes.insert(r.fixes.end(), d->second.fixes.begin(), d->second.fixes.end());
    }
    if (waiting && r.state != ToolState::Missing) r.state = ToolState::Checking;
    return r;
  }

  std::wstring render(FixedFaces& faces) {
    items_.clear();
    std::wstring out, current;
    std::vector<HighlightSpan> spans;
    Pos column = 0;
    LineNo line = 0;
    auto piece = [&](const std::wstring& s, const wchar_t* face = nullptr) {
      const Pos n = text::graphemeCount(s);
      if (face && n > 0) spans.push_back({column, column + n, face});
      column += n;
      current += s;
    };
    auto end = [&] {
      out += current + L"\n";
      faces.lines.push_back(std::move(spans));
      spans.clear();
      current.clear();
      column = 0;
      ++line;
    };
    // 1 つの内容を折り返して書く。headFace は先頭の head 文字ぶんの色
    auto block = [&](const std::wstring& s, const wchar_t* face = nullptr, std::size_t head = 0,
                     const wchar_t* headFace = nullptr) -> long long {
      const std::vector<std::wstring> rows = wrap(s, kWrapColumns, L"        ");
      for (std::size_t i = 0; i < rows.size(); ++i) {
        if (i == 0 && headFace && head <= rows[0].size()) {
          piece(rows[0].substr(0, head), headFace);
          piece(rows[0].substr(head), face);
        } else {
          piece(rows[i], face);
        }
        end();
      }
      return static_cast<long long>(rows.size()) - 1;
    };
    piece(L"Customize", L"keyword");
    piece(L"  外部ツールの状態  g 調べ直す・n/p 次・前・RET 設定の行の項目を開く・q 閉じる", L"comment");
    end();
    block(L"調べた場所: " + displayPath(directory_) + L"（grep と compile の既定は場所で変わる）", L"comment");
    end();
    for (const ToolEntry& e : entries_) {
      const ToolReport r = compose(e.id);
      items_.push_back({line, 0, L""});
      piece(L"■ " + e.title, L"keyword");
      piece(L"  ");
      piece(stateText(r.state), r.state == ToolState::Ok ? L"string"
                                : r.state == ToolState::Missing || r.state == ToolState::Partial ? L"warning" : L"comment");
      end();
      block(L"    使うコマンド: " + e.commands, L"comment");
      for (const ToolLine& l : r.lines) {
        if (!l.option.empty()) {
          const LineNo at = line;
          const std::wstring head = L"    設定 " + l.option;
          const std::size_t index = items_.size();
          items_.push_back({at, 0, l.option});
          items_[index].more = block(head + L": " + l.value, nullptr, head.size(), L"function-name");
        } else {
          block(L"    " + l.label + L": " + l.value);
        }
      }
      // 直し方はいちばん読んでほしい行なので本文は地の色。見出しの語だけ色を付ける
      for (const std::wstring& f : r.fixes) {
        const std::wstring head = L"    直し方: ";
        block(head + f, nullptr, head.size(), L"keyword");
      }
      end();
    }
    return out;
  }

  Buffer& show(std::optional<LineNo>) {
    auto faces = std::make_shared<FixedFaces>();
    const std::wstring body = render(*faces);
    Buffer& b = ed_.getOrCreate(kBufferName);
    b.setContent(body);
    b.data[L"fixed-faces"] = faces;
    // g（special-mode の revert-buffer）は調べ直し。呼ばれている最中に置き換えないよう、無い時だけ置く
    if (!b.get<std::function<void()>>(L"revert"))
      b.ensure<std::function<void()>>(L"revert") = [weak = weak_from_this()] {
        if (auto self = weak.lock()) {
          self->refresh();
          self->redraw();
        }
      };
    const BufferModeState* state = ed_.modes().findState(b.id);
    if (!state || state->major != L"customize-mode") ed_.setMajorMode(b, L"customize-mode");
    return b;
  }

  void place(Buffer& b, LineNo line) {
    line = std::clamp<LineNo>(line, 0, std::max<LineNo>(0, b.text.lineCount() - 1));
    const Pos p = std::min<Pos>(b.text.lineStart(line) + 2, b.text.lineEnd(line));
    b.setPoint(p);
    if (Window* w = ed_.windowShowing(b.id)) ed_.setWindowPoint(*w, p);
    ed_.dirty = true;
  }

  Editor& ed_;
  std::vector<ToolEntry> entries_;
  std::wstring directory_;
  std::map<std::wstring, ToolReport> base_;
  std::map<std::wstring, ToolLater> done_;
  std::set<std::wstring> inFlight_;
  std::vector<Item> items_;
  std::vector<std::thread> threads_;
  std::shared_ptr<std::atomic<bool>> alive_ = std::make_shared<std::atomic<bool>>(true);
  unsigned epoch_ = 0;
};

}  // namespace

void registerExternalTools(Editor& ed) {
  // 同梱の JS が読み込まれる前の grep-command の宣言の既定を覚える
  const OptionDecl* decl = ed.options().find(L"grep-command");
  const std::wstring coreDefault = decl && decl->def.isString() ? decl->def.s : std::wstring();
  auto screen = std::make_shared<Screen>(ed, coreDefault);
  ed.onShutdown.push_back([screen] { screen->stop(); });
  Editor* e = &ed;

  // registry.json（共通仕様）に無い Windows 版だけのコマンドなので、本体を入れると新しく作られる
  Command& c = ed.implement(L"customize-external-tools", [screen](const CallContext&) {
    screen->open();
    return Value::null();
  });
  c.doc = L"外部ツール（grep・シェル・端末・compile・WebView2・AI・外からの口）の状態を調べて並べる（g で調べ直す）";
  c.recordable = false;

  // customize のコマンドは、このバッファと *Customize* の入口の行では差し替える
  auto wrapCommand = [&ed, screen, e](const wchar_t* name, std::function<void(const CallContext&)> mine) {
    Command* cmd = ed.commands().findMutable(name);
    if (!cmd || !cmd->body) return;
    auto original = cmd->body;
    cmd->body = [screen, e, original, mine](const CallContext& x) -> Value {
      if (!screen->isMine(e->working())) return original(x);
      mine(x);
      return Value::null();
    };
  };
  wrapCommand(L"customize-next", [screen](const CallContext&) { screen->move(1); });
  wrapCommand(L"customize-previous", [screen](const CallContext&) { screen->move(-1); });
  wrapCommand(L"customize-set", [screen](const CallContext&) { screen->select(); });
  wrapCommand(L"customize-reset", [](const CallContext&) {
    throw NemError(L"設定の行で RET を押すと項目の画面が開きます（既定に戻すのはそこで r）");
  });
  // *Customize* の入口の行（見出し・保存先の次の 3 行目）の RET
  if (Command* set = ed.commands().findMutable(L"customize-set"); set && set->body) {
    auto original = set->body;
    set->body = [screen, e, original](const CallContext& x) -> Value {
      Buffer& b = e->working();
      if (b.name == L"*Customize*" && b.currentLine() == 2 && b.lineText(2).rfind(L"外部ツールの状態", 0) == 0) {
        screen->open();
        return Value::null();
      }
      return original(x);
    };
  }
  const auto before = ed.options().onChanged;
  ed.options().onChanged = [screen, before](const std::wstring& name) {
    if (before) before(name);
    screen->reevaluate();
  };
}

}  // namespace nem::core
