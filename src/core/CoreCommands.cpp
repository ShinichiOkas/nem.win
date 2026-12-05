// 中核寄りのコマンド: 部分編集（concepts §13.2）・読み直しと文字コード（files-state §3.6）・ディレクトリ・
// 窓とフレームの一覧とフレームで開く（features §19）・buffer-info・call-command・preview-buffer・前置引数。
#include <algorithm>
#include <cwctype>

#include "PartialEdit.h"
#include "nem/core/Editor.h"

namespace nem::core {
namespace {

Buffer& targetBuffer(Editor& ed, const CallContext& c) {
  const std::wstring name = c.string(L"buffer");
  if (name.empty()) return ed.working();
  Buffer* b = ed.findBuffer(name);
  if (!b) throw NemError(L"No such buffer: " + name);
  return *b;
}

FileCoding reload(Editor& ed, Buffer& b, std::optional<std::wstring> coding, bool keepExplicit) {
  if (!b.file.path) throw NemError(L"このバッファは読み直せません");
  const LoadResult r = keepExplicit ? revertBuffer(b.file) : revertWithCoding(b.file, coding);
  const Pos p = b.point();
  b.setContent(r.text);
  b.setPoint(p);
  b.file.lastWrite = r.lastWrite;
  ed.rehighlight(b.id);
  return r.coding;
}

Value codingValue(const FileCoding& c) {
  return Value::obj({{L"coding", Value::string(c.codingName())},
                     {L"eol", Value::string(c.eolName())},
                     {L"bom", Value::boolean(c.bom)},
                     {L"name", Value::string(c.name())}});
}

// "Directory ~\src\" の形（~ で縮め、末尾に区切り）
std::wstring directoryMessage(const std::wstring& dir) {
  std::wstring d = displayPath(dir);
  if (!d.empty() && d.back() != L'\\' && d.back() != L'/') d += L'\\';
  return L"Directory " + d;
}

std::function<Value(const CallContext&)> nothing(std::function<void(const CallContext&)> f) {
  return [f](const CallContext& c) {
    f(c);
    return Value::null();
  };
}

}  // namespace

void registerCoreCommands(Editor& ed) {
  Editor* e = &ed;

  // ---------------------------------------------------------------- 部分編集
  ed.implement(L"buffer-lines", [e](const CallContext& c) {
    return Value::string(bufferLines(targetBuffer(*e, c), c.integer(L"start", 1), c.integer(L"count", 200)));
  });
  ed.implement(L"search-lines", [e](const CallContext& c) {
    return Value::string(searchLines(targetBuffer(*e, c), c.string(L"regexp"), c.integer(L"limit", 100)));
  });
  ed.implement(L"replace-text", [e](const CallContext& c) {
    return Value::string(replaceText(targetBuffer(*e, c), c.string(L"old"), c.string(L"new"), c.boolean(L"all")));
  });
  ed.implement(L"apply-patch", [e](const CallContext& c) {
    std::wstring echo;
    const std::wstring r = applyPatch(targetBuffer(*e, c), c.string(L"patch"), &echo);
    if (!echo.empty()) e->message(echo);
    return Value::string(r);
  });
  ed.implement(L"create-file", [e](const CallContext& c) {
    // 窓に出さずに開いて書き、保存の後で出す（PartialEdit.swift create-file。フックの中の「いまのバッファ」は前のまま）
    Buffer& b = e->findFile(c.string(L"path"), false);
    if (b.readOnly()) throw NemError(L"Buffer is read-only: " + b.name);
    const std::wstring text = c.string(L"text");
    b.text.undoBoundary();
    b.replace(0, b.size(), text);
    e->saveBuffer(b);
    if (b.id != e->current().id) e->switchToBuffer(b);
    return Value::string(L"ok: " + std::to_wstring(b.text.lineCount()) + L" 行を " + (b.file.path ? *b.file.path : c.string(L"path")) + L" に保存");
  });
  // toggle-input-method（C-\）: 入力法を切り替える。nem の入力法は OS の入力ソース（IME・キーボード配列）。method を与える（C-u C-\ は尋ねる）と、その入力ソースに切り替える
  {
    Command& c = ed.implement(L"toggle-input-method", [e](const CallContext& ctx) -> Value {
      const std::wstring method = ctx.string(L"method");
      if (method.empty()) {
        if (!e->platform.toggleInputMethod) throw NemError(L"No input method is available");
        e->platform.toggleInputMethod();
        e->message(L"Input method toggled");
        return Value::null();
      }
      if (!e->platform.selectInputMethod || !e->platform.selectInputMethod(method)) throw NemError(L"Can't activate input method `" + method + L"'");
      e->message(L"Input method: " + method);
      return Value::null();
    });
    c.collect = [e](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
      if (!prefix || args.get(L"method") || !e->platform.inputMethods) {
        proceed(std::move(args));
        return;
      }
      const std::vector<std::wstring> names = e->platform.inputMethods();  // C-u C-\: 入力法を選ぶ（Emacs の toggle-input-method の前置引数）
      MinibufferRequest r;
      r.prompt = L"Input method: ";
      r.requireMatch = true;
      r.complete = [names](const std::wstring& input) {
        std::vector<std::wstring> out;
        for (const std::wstring& s : names)
          if (input.empty() || s.find(input) != std::wstring::npos) out.push_back(s);
        return out;
      };
      r.done = [args, proceed](const std::wstring& name) mutable {
        args.set(L"method", Value::string(name));
        proceed(args);
      };
      e->read(std::move(r));
    };
  }
  ed.implement(L"buffer-info", [e](const CallContext&) {
    Buffer& b = e->working();
    const LineNo l = b.currentLine();
    const auto m = b.mark();
    return Value::obj({{L"name", Value::string(b.name)},
                       {L"file", b.file.path ? Value::string(*b.file.path) : Value::null()},
                       {L"modified", Value::boolean(b.modified())},
                       {L"size", Value::integer(b.size())},
                       {L"point", Value::integer(b.point())},
                       {L"mark", m ? Value::integer(*m) : Value::null()},
                       {L"line", Value::integer(l + 1)},
                       {L"column", Value::integer(b.point() - b.text.lineStart(l))},
                       {L"lines", Value::integer(b.text.lineCount())}});
  });

  // ---------------------------------------------------------------- 読み直しと文字コード
  auto revert = [e](const CallContext& c, bool withCoding) {
    Buffer& b = e->working();
    const std::optional<std::wstring> coding = c.has(L"coding") ? std::optional<std::wstring>(c.string(L"coding")) : std::nullopt;
    const FileCoding read = reload(*e, b, coding, !withCoding);
    e->message(L"Reverted " + fileNameOf(*b.file.path) + L" (" + read.name() + L")");
    return Value::null();
  };
  // Dired などの一覧のバッファは自分の読み直しを data["revert"]（std::function<void()>）に置く
  ed.implement(L"revert-buffer", [e, revert](const CallContext& c) {
    if (auto* f = e->working().get<std::function<void()>>(L"revert")) {
      (*f)();
      return Value::null();
    }
    // メジャーモードの revert（JS の宣言。list-packages など）
    if (e->modeRevert && e->modeRevert(e->working().id)) return Value::null();
    return revert(c, false);
  });
  // 対話は 1 つの文字列で尋ね、末尾の -dos／-unix を改行に、残りを文字コードに割る（files-state §3.6・Coding.swift askCoding）
  auto codingPrompt = [e](const std::wstring& prompt) -> Editor::Collect {
    return [e, prompt](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
      if (args.get(L"coding") || args.get(L"eol")) {
        proceed(std::move(args));
        return;
      }
      MinibufferRequest r;
      r.prompt = prompt;
      r.history = L"minibuffer";
      r.complete = Editor::listCompleter(codingNameCandidates());
      auto cont = proceed;
      r.done = [args, cont](const std::wstring& input) mutable {
        std::wstring n = input;
        for (auto& ch : n)
          if (ch >= L'A' && ch <= L'Z') ch = static_cast<wchar_t>(ch - L'A' + L'a');
        auto ends = [&n](const wchar_t* tail) {
          const std::wstring t = tail;
          return n.size() >= t.size() && n.compare(n.size() - t.size(), t.size(), t) == 0;
        };
        if (ends(L"-dos")) {
          args.set(L"eol", Value::string(L"crlf"));
          n.erase(n.size() - 4);
        } else if (ends(L"-unix")) {
          args.set(L"eol", Value::string(L"lf"));
          n.erase(n.size() - 5);
        }
        if (!n.empty()) args.set(L"coding", Value::string(n));
        cont(args);
      };
      e->read(std::move(r));
    };
  };
  Command& rc = ed.implement(L"revert-buffer-with-coding-system", [revert](const CallContext& c) { return revert(c, true); });
  rc.collect = codingPrompt(L"Coding system for visited file (utf-8, cp932): ");
  ed.implement(L"describe-coding-system", [e](const CallContext& c) {
    const FileCoding coding = e->working().file.coding;
    e->message(L"Coding system: " + coding.name());
    return codingValue(coding);
  });
  Command& sc = ed.implement(L"set-buffer-file-coding-system", [e](const CallContext& c) {
    Buffer& b = e->working();
    const auto coding = c.has(L"coding") ? std::optional<std::wstring>(c.string(L"coding")) : std::nullopt;
    const auto eol = c.has(L"eol") ? std::optional<std::wstring>(c.string(L"eol")) : std::nullopt;
    const std::wstring name = setBufferFileCodingSystem(b.file, coding, eol);
    b.setModified(true);
    e->message(L"Coding system: " + name);
    return Value::null();
  });
  sc.collect = codingPrompt(L"Coding system for saving file (utf-8, utf-8-with-signature, cp932, -unix/-dos): ");

  // ---------------------------------------------------------------- ディレクトリ
  Command& cd = ed.implement(L"cd", [e](const CallContext& c) {
    const std::wstring dir = e->expandPath(substituteTypedPath(c.string(L"directory")));
    if (!isDirectory(dir)) throw NemError(c.string(L"directory") + L" is not a directory");
    e->working().directory = dir;
    e->message(directoryMessage(dir));
    return Value::string(dir);
  });
  cd.collect = ed.askString(L"directory", [e] {
    MinibufferRequest r;
    r.prompt = L"Change default directory: ";
    r.initial = displayPath(e->working().directory) + L"\\";
    r.history = L"file";
    r.complete = e->fileCompleter(true);  // cd の補完はディレクトリだけ
    r.completingFiles = true;
    return r;
  });
  ed.implement(L"pwd", [e](const CallContext& c) {
    const std::wstring d = e->working().directory;
    e->message(directoryMessage(d));  // cd と pwd はどちらもエコーに出す（concepts §2.8）
    return Value::string(d);
  });

  // ---------------------------------------------------------------- 窓とフレーム
  ed.implement(L"window-list", [e](const CallContext&) {
    Value r = Value::array();
    std::int64_t i = 0;
    for (auto& w : e->currentFrame().windows) {
      Buffer* b = e->buffer(w->buffer);
      r.list.push_back(Value::obj({{L"index", Value::integer(i++)},
                                   {L"buffer", Value::string(b ? b->name : L"")},
                                   {L"point", Value::integer(e->windowPoint(*w))},
                                   {L"selected", Value::boolean(w->id == e->currentFrame().selected)},
                                   {L"hscroll", Value::integer(w->hscroll)}}));  // 窓の横のずれ（桁。Emacs の window-hscroll。S-63 の 4）
    }
    return r;
  });
  ed.implement(L"frame-list", [e](const CallContext&) {
    Value r = Value::array();
    for (Frame* f : e->frameList()) {
      std::wstring name;
      for (auto& w : f->windows)
        if (w->id == f->selected)
          if (Buffer* b = e->buffer(w->buffer)) name = b->name;
      r.list.push_back(Value::obj({{L"id", Value::integer(f->id.v)},
                                   {L"buffer", Value::string(name)},
                                   {L"windows", Value::integer(static_cast<std::int64_t>(f->windows.size()))},
                                   {L"selected", Value::boolean(f == &e->currentFrame())}}));
    }
    return r;
  });
  ed.implement(L"delete-other-frames", nothing([e](const CallContext&) {
                 const FrameId keep = e->currentFrame().id;
                 std::vector<FrameId> others;
                 for (Frame* f : e->frameList())
                   if (!(f->id == keep)) others.push_back(f->id);
                 for (FrameId id : others) e->deleteFrame(id);
               }));
  Command& ffo = ed.implement(L"find-file-other-frame", [e](const CallContext& c) {
    const std::wstring path = e->expandPath(substituteTypedPath(c.string(L"path")));
    e->makeFrame();
    return Value::string(e->findFile(path).name);
  });
  ffo.collect = ed.askString(L"path", [e] {
    MinibufferRequest r;
    r.prompt = L"Find file in other frame: ";
    r.initial = displayPath(e->working().directory) + L"\\";
    r.history = L"file";
    r.complete = e->fileCompleter();
    r.completingFiles = true;
    return r;
  });
  Command& sbo = ed.implement(L"switch-to-buffer-other-frame", [e](const CallContext& c) {
    Buffer& b = e->getOrCreate(c.string(L"name"));
    e->makeFrame();
    e->switchToBuffer(b);
    return Value::string(b.name);
  });
  // 空の RET は C-x b と同じ既定（Frames.swift switch-to-buffer-other-frame）
  sbo.collect = [e](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
    if (args.get(L"name")) {
      proceed(std::move(args));
      return;
    }
    Buffer* other = e->otherBuffer();
    const std::wstring fallback = other ? other->name : std::wstring(L"*scratch*");
    MinibufferRequest r;
    r.prompt = L"Switch to buffer in other frame (default " + fallback + L"): ";
    r.history = L"buffer";
    r.complete = e->bufferCompleter();
    auto cont = proceed;
    r.done = [args, cont, fallback](const std::wstring& in) mutable {
      args.set(L"name", Value::string(in.empty() ? fallback : in));
      cont(args);
    };
    e->read(std::move(r));
  };

  // ---- C-x 4 系統（別の窓で開く・表示する。concepts §7.4）
  auto findExistingFileBuffer = [e](const std::wstring& absPath) -> BufferId {
    auto samePath = [](const std::wstring& a, const std::wstring& b) {
      if (a.size() != b.size()) return false;
      for (std::size_t i = 0; i < a.size(); ++i)
        if (std::towlower(a[i]) != std::towlower(b[i])) return false;
      return true;
    };
    for (Buffer* b : e->bufferList()) {
      if (b->file.path && samePath(*b->file.path, absPath)) return b->id;
    }
    return BufferId{};
  };
  auto askOtherWindowFile = [e](const std::wstring& prompt) {
    return [e, prompt] {
      MinibufferRequest r;
      r.prompt = prompt;
      std::wstring init = displayPath(e->working().directory);
      if (!init.empty() && init.back() != L'\\' && init.back() != L'/') init += L'\\';
      r.initial = std::move(init);
      r.history = L"file";
      r.complete = e->fileCompleter();
      r.completingFiles = true;
      return r;
    };
  };
  Command& ffow = ed.implement(L"find-file-other-window", [e, findExistingFileBuffer](const CallContext& c) {
    const std::wstring path = e->expandPath(substituteTypedPath(c.string(L"path")));
    Window& w = e->otherWindowForDisplay(findExistingFileBuffer(path));
    e->selectWindow(w.id);
    return Value::string(e->findFile(path).name);
  });
  ffow.collect = ed.askString(L"path", askOtherWindowFile(L"Find file in other window: "));

  Command& ffro = ed.implement(L"find-file-read-only-other-window", [e, findExistingFileBuffer](const CallContext& c) {
    const std::wstring path = e->expandPath(substituteTypedPath(c.string(L"path")));
    Window& w = e->otherWindowForDisplay(findExistingFileBuffer(path));
    e->selectWindow(w.id);
    Buffer& b = e->findFile(path);
    e->setReadOnly(b, true);
    return Value::string(b.name);
  });
  ffro.collect = ed.askString(L"path", askOtherWindowFile(L"Find file read-only in other window: "));

  auto askOtherWindowBuffer = [e](const std::wstring& prefix) {
    return [e, prefix](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
      if (args.get(L"name")) {
        proceed(std::move(args));
        return;
      }
      Buffer* other = e->otherBuffer();
      const std::wstring fallback = other ? other->name : std::wstring(L"*scratch*");
      MinibufferRequest r;
      r.prompt = prefix + L" (default " + fallback + L"): ";
      r.history = L"buffer";
      r.complete = e->bufferCompleter();
      auto cont = proceed;
      r.done = [args, cont, fallback](const std::wstring& in) mutable {
        args.set(L"name", Value::string(in.empty() ? fallback : in));
        cont(args);
      };
      e->read(std::move(r));
    };
  };
  Command& sbow = ed.implement(L"switch-to-buffer-other-window", [e](const CallContext& c) {
    Buffer& b = e->getOrCreate(c.string(L"name"));
    Window& w = e->otherWindowForDisplay(b.id);
    e->selectWindow(w.id);
    e->switchToBuffer(b);
    return Value::string(b.name);
  });
  sbow.collect = askOtherWindowBuffer(L"Switch to buffer in other window");

  Command& dbuf = ed.implement(L"display-buffer", [e](const CallContext& c) {
    Buffer& b = e->getOrCreate(c.string(L"name"));
    Window& w = e->otherWindowForDisplay(b.id);
    e->showInWindow(w, b);
    return Value::string(b.name);
  });
  dbuf.collect = askOtherWindowBuffer(L"Display buffer");

  ed.implement(L"buffer-menu-this-window", [e](const CallContext&) {
    Buffer& b = e->working();
    const auto* rows = b.get<std::vector<BufferId>>(L"buffer-menu-rows");
    const LineNo row = b.currentLine() - 2;  // 見出しの 2 行の下
    if (!rows || row < 0 || row >= static_cast<LineNo>(rows->size())) throw NemError(L"この行にバッファはありません");
    Buffer* target = e->buffer((*rows)[static_cast<std::size_t>(row)]);
    if (!target) throw NemError(L"この行にバッファはありません");
    e->switchToBuffer(*target);
    return Value::string(target->name);
  });

  // 前置引数のコマンド（universal-argument・digit-argument・negative-argument ほか）は KeyStateCommands.cpp（handleKey を呼ばない）

  // ---------------------------------------------------------------- ほか
  ed.implement(L"call-command", [e](const CallContext& c) {
    const Value* a = c.arg(L"args");
    if (c.string(L"name") == L"call-command") throw NemError(L"call-command は入れ子にできません");
    if (!e->commands().find(c.string(L"name"))) throw NemError(c.string(L"name") + L" は定義されていません（M-x apropos-command で探す）");
    return e->call(c.string(L"name"), a && a->isObject() ? *a : Value::obj());
  });
  ed.implement(L"completing-read-candidates", [e](const CallContext& c) {
    const std::wstring kind = c.string(L"kind");
    const std::wstring input = c.string(L"input");
    Completer complete = kind == L"command" ? e->commandCompleter() : kind == L"buffer" ? e->bufferCompleter() : kind == L"file" ? e->fileCompleter() : Completer();
    if (!complete) throw NemError(L"kind は command・buffer・file のどれか: " + kind);
    std::vector<std::wstring> list = complete(input);
    if (kind != L"file") std::sort(list.begin(), list.end());  // ファイル名は大文字・小文字を区別せずに並んでいる（concepts §9.2）
    Value r = Value::array();
    for (const auto& s : list) r.list.push_back(Value::string(s));
    return r;
  });
}

}  // namespace nem::core
