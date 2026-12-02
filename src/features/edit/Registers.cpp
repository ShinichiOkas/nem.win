// レジスタ（features §6）。1 つのレジスタは文字列か位置のどちらか。保存しない。
#include <map>

#include "EditCommon.h"

namespace nem::core {
namespace {

struct Register {
  bool isText = true;
  std::wstring text;
  BufferId buffer;
  text::MarkerId marker{};
  std::wstring bufferName;                    // 位置はバッファを名前で覚える（concepts §11）
  std::shared_ptr<Pos> last{};                // バッファを閉じた時の目印の位置
};
using Registers = std::map<std::wstring, Register>;

}  // namespace

void registerRegisterCommands(Editor& ed) {
  Editor* e = &ed;
  auto regs = std::make_shared<Registers>();

  // 上書きするときに目印を外す
  auto release = [e, regs](const std::wstring& name) {
    auto it = regs->find(name);
    if (it == regs->end()) return;
    if (!it->second.isText)
      if (Buffer* b = e->buffer(it->second.buffer)) b->text.removeMarker(it->second.marker);
    regs->erase(it);
  };

  // 対話では次に打った 1 文字を名前にする
  auto ask = [e](const std::wstring& prompt) -> Editor::Collect {
    return [e, prompt](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
      if (args.get(L"register")) {
        proceed(std::move(args));
        return;
      }
      auto cont = proceed;
      e->readChar(prompt, [e, args, cont](const std::wstring& typed) mutable {
        const std::wstring name = key::insertedText(typed).value_or(typed);  // 読んだ 1 打が挿入する文字（SPC → " "）。キー名の翻訳は鍵の層
        if (!Editor::graphemeCountOne(name)) {
          e->beep();
          e->message(L"レジスタには 1 文字を使います: " + typed);
          return;
        }
        args.set(L"register", Value::string(name));
        // 字が確定文字列（handleText）で来る道は呼び手が誤りを受けないので、ここでエコーに直す
        try {
          cont(args);
        } catch (const NemError& error) {
          e->message(error.message);
          e->beep();
        }
      });
    };
  };

  Command& copy = ed.implement(L"copy-to-register", [e, regs, release](const CallContext& c) {
    Buffer& b = e->working();
    auto r = b.region();
    if (!r) throw NemError(L"The mark is not set now, so there is no region");
    const std::wstring name = c.string(L"register");
    release(name);
    (*regs)[name] = Register{true, b.substring(r->first, r->second), {}, {}, {}, {}};
    b.markActive = false;
    e->message(L"Copied to register " + name);
    return Value::null();
  });
  copy.collect = ask(L"Copy to register: ");

  Command& insert = edit::implementModifying(ed, L"insert-register", [e, regs](const CallContext& c) {
    auto it = regs->find(c.string(L"register"));
    if (it == regs->end() || !it->second.isText) throw NemError(L"Register does not contain text");
    Buffer& b = e->working();
    const Pos from = b.point();
    const Pos before = b.size();
    b.insertAtPoint(it->second.text);
    const Pos length = b.size() - before;
    // ポイントは入れた頭、マークは末尾（Emacs と同じ）
    b.setMark(from + length);
    b.setPoint(from);
    b.markActive = false;
  });
  insert.collect = ask(L"Insert register: ");

  Command& save = ed.implement(L"point-to-register", [e, regs, release](const CallContext& c) {
    Buffer& b = e->working();
    const std::wstring name = c.string(L"register");
    release(name);
    const text::MarkerId marker = b.text.addMarker(b.point());
    auto last = std::make_shared<Pos>(b.point());
    Buffer* kept = &b;
    // レジスタを上書きしたら目印は外れる。その時は last も捨てられるので、閉じる時に何もしない
    b.onKill.push_back([kept, marker, weak = std::weak_ptr<Pos>(last)] {
      if (auto p = weak.lock()) *p = kept->text.markerPos(marker);
    });
    (*regs)[name] = Register{false, {}, b.id, marker, b.name, last};
    e->message(L"Saved position in register " + name);
    return Value::null();
  });
  save.collect = ask(L"Point to register: ");

  Command& jump = ed.implement(L"jump-to-register", [e, regs](const CallContext& c) {
    auto it = regs->find(c.string(L"register"));
    if (it == regs->end() || it->second.isText) throw NemError(L"Register doesn't contain a buffer position");
    Buffer* target = e->findBuffer(it->second.bufferName);
    if (!target) throw NemError(L"That register's buffer no longer exists");
    const Pos p = target->id == it->second.buffer ? target->text.markerPos(it->second.marker) : target->text.clamp(*it->second.last);
    if (e->working().id != target->id) e->switchToBuffer(*target);
    target->setPoint(p);
    return Value::null();
  });
  jump.collect = ask(L"Jump to register: ");
}

}  // namespace nem::core
