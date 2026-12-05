// Dired（features.md §1）。main の src/NemCore/Dired.cpp の書式・並び・ファイル操作を中核の口に載せ替えた物。
// 状態はバッファの data["dired"]。本文の行 0 が見出し、行 i+1 が entries[i]。名前は 41 桁目から。
#include <windows.h>
#include <shlwapi.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "nem/core/Editor.h"
#include "nem/core/SyntaxHighlighter.h"

namespace nem::core {
namespace {

const wchar_t* const kKey = L"dired";
constexpr Pos kNameColumn = 41;

struct DiredEntry {
  std::wstring name;  // `..` を含む。ディレクトリでも末尾の `/` は付けない
  bool dir = false;
  bool symlink = false;
  bool readOnly = false;  // W-19: 読み取り専用なら r-xr-xr-x
  unsigned long long size = 0;
  long long modifiedUnix = 0;
  bool flagged = false;
};

struct DiredState {
  std::wstring directory;  // 正規化した絶対パス
  std::vector<DiredEntry> entries;
  bool byDate = false;
};

// ---------------------------------------------------------------- パスとファイル
bool isSep(wchar_t c) { return c == L'\\' || c == L'/'; }

std::wstring joinPath(const std::wstring& dir, const std::wstring& name) {
  if (dir.empty()) return name;
  if (isSep(dir.back())) return dir + name;
  return dir + L"\\" + name;
}

bool isRoot(const std::wstring& d) { return d.size() <= 3 && d.size() >= 2 && d[1] == L':'; }

std::wstring lastName(const std::wstring& p) {
  if (isRoot(p)) return L"";
  const size_t pos = p.find_last_of(L"\\/");
  return pos == std::wstring::npos ? p : p.substr(pos + 1);
}

std::optional<std::wstring> parentDir(const std::wstring& d) {
  if (isRoot(d)) return std::nullopt;
  const size_t pos = d.find_last_of(L"\\/");
  if (pos == std::wstring::npos || pos == 0) return std::nullopt;
  if (pos == 2 && d[1] == L':') return d.substr(0, 3);
  return d.substr(0, pos);
}

bool exists(const std::wstring& p) { return GetFileAttributesW(osPath(p).c_str()) != INVALID_FILE_ATTRIBUTES; }
bool samePath(const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) == 0; }

bool deleteRecursive(const std::wstring& path) {
  const DWORD a = GetFileAttributesW(osPath(path).c_str());
  if (a == INVALID_FILE_ATTRIBUTES) return false;
  if ((a & FILE_ATTRIBUTE_DIRECTORY) && !(a & FILE_ATTRIBUTE_REPARSE_POINT)) {
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(osPath(joinPath(path, L"*")).c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
      do {
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        deleteRecursive(joinPath(path, n));
      } while (FindNextFileW(h, &fd));
      FindClose(h);
    }
    return RemoveDirectoryW(osPath(path).c_str()) != 0;
  }
  if (a & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(osPath(path).c_str(), a & ~FILE_ATTRIBUTE_READONLY);
  if (a & FILE_ATTRIBUTE_DIRECTORY) return RemoveDirectoryW(osPath(path).c_str()) != 0;
  return DeleteFileW(osPath(path).c_str()) != 0;
}

bool copyRecursive(const std::wstring& from, const std::wstring& to) {
  if (isDirectory(from)) {
    if (!CreateDirectoryW(osPath(to).c_str(), nullptr)) return false;
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW(osPath(joinPath(from, L"*")).c_str(), &fd);
    bool ok = true;
    if (h != INVALID_HANDLE_VALUE) {
      do {
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        if (!copyRecursive(joinPath(from, n), joinPath(to, n))) ok = false;
      } while (FindNextFileW(h, &fd));
      FindClose(h);
    }
    return ok;
  }
  return CopyFileW(osPath(from).c_str(), osPath(to).c_str(), TRUE) != 0;
}

// ---------------------------------------------------------------- 書式
long long fileTimeToUnix(const FILETIME& ft) {
  ULARGE_INTEGER u;
  u.LowPart = ft.dwLowDateTime;
  u.HighPart = ft.dwHighDateTime;
  return static_cast<long long>(u.QuadPart / 10000000ULL) - 11644473600LL;
}

std::wstring formatSize(unsigned long long bytes) {
  if (bytes < 1024) return std::to_wstring(bytes);
  static const wchar_t* units = L"KMGT";
  double v = static_cast<double>(bytes);
  int u = -1;
  while (v >= 1024.0 && u < 3) {
    v /= 1024.0;
    ++u;
  }
  wchar_t buf[32];
  if (v < 10.0) std::swprintf(buf, 32, L"%.1f%lc", v, units[u]);
  else std::swprintf(buf, 32, L"%.0f%lc", v, units[u]);
  return buf;
}

std::wstring formatTime(long long unixSeconds, bool iso) {
  const std::time_t t = static_cast<std::time_t>(unixSeconds);
  std::tm tm{};
  if (iso) gmtime_s(&tm, &t);
  else localtime_s(&tm, &t);
  wchar_t buf[32] = {};
  std::wcsftime(buf, 32, iso ? L"%Y-%m-%dT%H:%M:%SZ" : L"%Y-%m-%d %H:%M", &tm);
  return buf;
}

std::wstring formatLine(const DiredEntry& e) {
  std::wstring line;
  line += e.flagged ? L"D" : L" ";
  line += L" ";
  line += e.symlink ? L"l" : (e.dir ? L"d" : L"-");
  line += e.readOnly ? L"r-xr-xr-x" : L"rwxrwxrwx";
  line += L"  ";
  const std::wstring size = formatSize(e.size);
  if (size.size() < 7) line += std::wstring(7 - size.size(), L' ');
  line += size;
  line += L"  ";
  line += formatTime(e.modifiedUnix, false);
  line += L"  ";
  if (line.size() < static_cast<size_t>(kNameColumn)) line += std::wstring(static_cast<size_t>(kNameColumn) - line.size(), L' ');
  line += e.name;
  if (e.dir) line += L"/";
  return line;
}

std::wstring formatText(const DiredState& st) {
  std::wstring shown = displayPath(st.directory);
  std::wstring t = L"  " + shown + L":\n";
  for (const auto& e : st.entries) t += formatLine(e) + L"\n";
  return t;
}

std::vector<DiredEntry> readEntries(const std::wstring& directory) {
  std::vector<DiredEntry> out;
  DiredEntry up;
  up.name = L"..";
  up.dir = true;
  {
    const std::optional<std::wstring> parent = parentDir(directory);
    const std::wstring target = parent ? *parent : directory;
    WIN32_FILE_ATTRIBUTE_DATA ad{};
    if (GetFileAttributesExW(osPath(target).c_str(), GetFileExInfoStandard, &ad)) {
      up.modifiedUnix = fileTimeToUnix(ad.ftLastWriteTime);
      up.readOnly = (ad.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
    }
  }
  out.push_back(up);
  WIN32_FIND_DATAW fd{};
  HANDLE h = FindFirstFileExW(osPath(joinPath(directory, L"*")).c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, 0);
  if (h == INVALID_HANDLE_VALUE) return out;
  do {
    const std::wstring n = fd.cFileName;
    if (n == L"." || n == L"..") continue;
    DiredEntry e;
    e.name = n;
    e.symlink = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && fd.dwReserved0 == IO_REPARSE_TAG_SYMLINK;
    e.dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (e.symlink && !e.dir) e.dir = isDirectory(joinPath(directory, n));
    e.readOnly = (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0;
    e.size = (static_cast<unsigned long long>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
    e.modifiedUnix = fileTimeToUnix(fd.ftLastWriteTime);
    out.push_back(e);
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  return out;
}

// `..` は常に先頭。名前順は自然順（StrCmpLogicalW）、byDate は新しい順。
void sortEntries(std::vector<DiredEntry>& entries, bool byDate) {
  if (entries.size() < 2) return;
  auto begin = std::stable_partition(entries.begin(), entries.end(), [](const DiredEntry& e) { return e.name == L".."; });
  std::stable_sort(begin, entries.end(), [byDate](const DiredEntry& a, const DiredEntry& b) {
    if (byDate && a.modifiedUnix != b.modifiedUnix) return a.modifiedUnix > b.modifiedUnix;
    return StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0;
  });
}

// ---------------------------------------------------------------- バッファ
DiredState* stateOf(Buffer& b) { return b.get<DiredState>(kKey); }

DiredState& require(Editor& ed) {
  DiredState* st = stateOf(ed.working());
  if (!st) throw NemError(L"Dired のバッファではありません");
  return *st;
}

LineNo entryCount(const DiredState& st) { return static_cast<LineNo>(st.entries.size()); }

// ポイントの行の項目（見出しや末尾の空の行なら -1）
long long indexAtPoint(Buffer& b, const DiredState& st) {
  const LineNo i = b.currentLine() - 1;
  return (i >= 0 && i < entryCount(st)) ? static_cast<long long>(i) : -1;
}

// 行 line の名前の頭へ。選んでいない窓に出ていれば、その窓のポイントも動かす。
void gotoLine(Editor& ed, Buffer& b, LineNo line) {
  const Pos p = std::min(b.text.lineStart(line) + kNameColumn, b.text.lineEnd(line));
  b.setPoint(p);
  if (Window* w = ed.windowShowing(b.id)) ed.setWindowPoint(*w, p);
}

LineNo defaultLine(const DiredState& st) { return st.entries.size() > 1 ? 2 : 1; }

LineNo lineOfName(const DiredState& st, const std::wstring& name, LineNo dflt) {
  for (size_t i = 0; i < st.entries.size(); ++i)
    if (samePath(st.entries[i].name, name)) return static_cast<LineNo>(i + 1);
  return dflt;
}

void render(Editor& ed, Buffer& b, DiredState& st, LineNo line) {
  b.setContent(formatText(st));
  gotoLine(ed, b, std::clamp<LineNo>(line, 0, entryCount(st)));
  ed.dirty = true;
}

// 読み直す（印は残る。無くなった名前の印は捨てる）。ポイントの行の名前を保つ。
void refresh(Editor& ed, Buffer& b, DiredState& st) {
  std::wstring pointName;
  const long long i = indexAtPoint(b, st);
  if (i >= 0) pointName = st.entries[static_cast<size_t>(i)].name;
  std::vector<std::wstring> flags;
  for (const auto& e : st.entries)
    if (e.flagged) flags.push_back(e.name);
  if (!isDirectory(st.directory)) throw NemError(L"ディレクトリを読めません: " + st.directory);
  st.entries = readEntries(st.directory);
  for (auto& e : st.entries) e.flagged = std::find(flags.begin(), flags.end(), e.name) != flags.end();
  sortEntries(st.entries, st.byDate);
  render(ed, b, st, lineOfName(st, pointName, defaultLine(st)));
}

// ディレクトリの Dired バッファ（あればそれ。読み直さない）。窓には出さない。
Buffer& openBuffer(Editor& ed, const std::wstring& directory) {
  for (Buffer* x : ed.bufferList()) {
    DiredState* st = stateOf(*x);
    if (st && samePath(st->directory, directory)) return *x;
  }
  std::vector<DiredEntry> entries = readEntries(directory);
  sortEntries(entries, false);
  const std::wstring last = lastName(directory);
  Buffer& b = ed.createBuffer(last.empty() ? std::wstring(L"/") : last + L"/");
  b.directory = directory;
  DiredState& st = b.ensure<DiredState>(kKey);
  st.directory = directory;
  st.entries = std::move(entries);
  b.text.setUndoRecording(false);
  b.setContent(formatText(st));
  ed.setMajorMode(b, L"dired-mode");
  // g（revert-buffer）の読み直し
  Editor* e = &ed;
  const BufferId id = b.id;
  b.ensure<std::function<void()>>(L"revert") = [e, id] {
    if (Buffer* x = e->buffer(id))
      if (DiredState* d = stateOf(*x)) refresh(*e, *x, *d);
  };
  gotoLine(ed, b, defaultLine(st));
  return b;
}

Buffer& diredCommand(Editor& ed, const std::wstring& typed) {
  const std::wstring dir = ed.expandPath(substituteTypedPath(typed));
  if (!isDirectory(dir)) throw NemError(L"ディレクトリではありません: " + typed);
  Buffer& b = openBuffer(ed, dir);
  ed.switchToBuffer(b);
  return b;
}

void moveLines(Editor& ed, long long count) {
  DiredState& st = require(ed);
  Buffer& b = ed.working();
  const LineNo target = std::clamp<LineNo>(b.currentLine() + count, 1, std::max<LineNo>(1, entryCount(st)));
  gotoLine(ed, b, target);
}

// 印を付ける・外す（count 回。次の行へ）
void mark(Editor& ed, long long count, bool flag) {
  DiredState& st = require(ed);
  Buffer& b = ed.working();
  LineNo line = b.currentLine();
  for (long long n = 0; n < std::max<long long>(count, 1); ++n) {
    const LineNo i = line - 1;
    if (i < 0 || i >= entryCount(st)) break;
    DiredEntry& e = st.entries[static_cast<size_t>(i)];
    if (!flag || e.name != L"..") e.flagged = flag;
    if (line < entryCount(st)) ++line;
  }
  render(ed, b, st, line);
}

std::vector<std::wstring> flaggedNames(const DiredState& st) {
  std::vector<std::wstring> names;
  for (const auto& e : st.entries)
    if (e.flagged) names.push_back(e.name);
  return names;
}

std::wstring copySourceName(Editor& ed) {
  DiredState& st = require(ed);
  const long long i = indexAtPoint(ed.working(), st);
  if (i < 0 || st.entries[static_cast<size_t>(i)].name == L"..") throw NemError(L"写すファイルの行で使います");
  return st.entries[static_cast<size_t>(i)].name;
}

// dired-mode の色付け（nem.mac の Dired.swift と同じ 3 つ。見出しは Windows のドライブ文字のパスにも当てる）
void defineDiredSyntax(Editor& ed) {
  auto* highlighter = dynamic_cast<SyntaxHighlighter*>(ed.highlighter());
  if (!highlighter) return;
  auto rule = [](const wchar_t* match, long long group, const wchar_t* face) {
    return Value::obj({{L"match", Value::string(match)}, {L"group", Value::integer(group)}, {L"face", Value::string(face)}});
  };
  const Value spec = Value::obj(
      {{L"numbers", Value::boolean(false)},
       {L"patterns", Value::array({rule(L"^  (?:[/~\\\\]|[A-Za-z]:).*:$", 0, L"keyword"),
                                   rule(L"^[ D] d.{38}(.+)$", 1, L"function-name"), rule(L"^D.*$", 0, L"error")})}});
  const Status status = highlighter->define(L"dired-mode", spec);
  if (!status.isOk()) {
    ed.message(L"dired-mode: " + status.message);
    return;
  }
  // 登録簿（--dump-registry）の syntax に数える
  const auto previous = ed.modeDeclInfo;
  ed.modeDeclInfo = [previous](const std::wstring& mode) {
    Value info = previous ? previous(mode) : Value::null();
    if (mode == L"dired-mode") info.set(L"syntax", Value::boolean(true));
    return info;
  };
}

std::wstring askDirectoryInitial(Editor& ed) {
  std::wstring d = displayPath(ed.working().directory);
  if (!d.empty() && !isSep(d.back())) d += L'\\';
  return d;
}

}  // namespace

void registerDired(Editor& ed) {
  Editor* e = &ed;

  defineDiredSyntax(ed);
  ed.openDirectory = [e](const std::wstring& dir) -> Buffer& { return openBuffer(*e, dir); };

  auto askDirectory = [e](const std::wstring& prompt) {
    return [e, prompt] {
      MinibufferRequest r;
      r.prompt = prompt;
      r.initial = askDirectoryInitial(*e);
      r.history = L"file";
      r.complete = e->fileCompleter();
      r.completingFiles = true;
      return r;
    };
  };

  Command& d = ed.implement(L"dired", [e](const CallContext& c) { return Value::string(diredCommand(*e, c.string(L"directory")).name); });
  d.collect = ed.askString(L"directory", askDirectory(L"Dired (directory): "));

  Command& df = ed.implement(L"dired-other-frame", [e](const CallContext& c) {
    const std::wstring dir = e->expandPath(substituteTypedPath(c.string(L"directory")));
    if (!isDirectory(dir)) throw NemError(L"ディレクトリではありません: " + c.string(L"directory"));
    e->makeFrame();
    return Value::string(diredCommand(*e, dir).name);
  });
  df.collect = ed.askString(L"directory", askDirectory(L"Dired in other frame (directory): "));

  Command& dw = ed.implement(L"dired-other-window", [e](const CallContext& c) {
    const std::wstring dir = e->expandPath(substituteTypedPath(c.string(L"directory")));
    if (!isDirectory(dir)) throw NemError(L"ディレクトリではありません: " + c.string(L"directory"));
    BufferId existing{};
    for (Buffer* x : e->bufferList()) {
      DiredState* st = stateOf(*x);
      if (st && samePath(st->directory, dir)) { existing = x->id; break; }
    }
    Window& w = e->otherWindowForDisplay(existing);
    e->selectWindow(w.id);
    return Value::string(diredCommand(*e, dir).name);
  });
  dw.collect = ed.askString(L"directory", askDirectory(L"Dired in other window (directory): "));

  ed.implement(L"dired-list", [e](const CallContext&) {
    const DiredState& st = require(*e);
    std::vector<Value> list;
    for (const auto& x : st.entries) {
      list.push_back(Value::obj({{L"name", Value::string(x.name)},
                                 {L"dir", Value::boolean(x.dir)},
                                 {L"size", Value::integer(static_cast<long long>(x.size))},
                                 {L"modified", Value::string(formatTime(x.modifiedUnix, true))},
                                 {L"flagged", Value::boolean(x.flagged)}}));
    }
    return Value::obj({{L"directory", Value::string(st.directory)}, {L"entries", Value::array(std::move(list))}});
  });

  ed.implement(L"dired-next-line", [e](const CallContext& c) {
    moveLines(*e, c.integer(L"count", 1));
    return Value::null();
  });
  ed.implement(L"dired-previous-line", [e](const CallContext& c) {
    moveLines(*e, -c.integer(L"count", 1));
    return Value::null();
  });
  ed.implement(L"dired-flag-file-deletion", [e](const CallContext& c) {
    mark(*e, c.integer(L"count", 1), true);
    return Value::null();
  });
  ed.implement(L"dired-unmark", [e](const CallContext& c) {
    mark(*e, c.integer(L"count", 1), false);
    return Value::null();
  });

  ed.implement(L"dired-find-file", [e](const CallContext&) {
    DiredState& st = require(*e);
    const long long i = indexAtPoint(e->working(), st);
    if (i < 0) throw NemError(L"ファイルの行で使います");
    const DiredEntry& x = st.entries[static_cast<size_t>(i)];
    const std::wstring path = e->expandPath(joinPath(st.directory, x.name));  // `..` は親になる
    if (x.dir) e->switchToBuffer(openBuffer(*e, path));
    else e->findFile(path);
    return Value::null();
  });

  ed.implement(L"dired-up-directory", [e](const CallContext&) {
    const std::wstring dir = require(*e).directory;
    const std::optional<std::wstring> parent = parentDir(dir);
    if (!parent) return Value::null();
    Buffer& up = openBuffer(*e, *parent);
    e->switchToBuffer(up);
    if (DiredState* st = stateOf(up)) gotoLine(*e, up, lineOfName(*st, lastName(dir), defaultLine(*st)));
    return Value::null();
  });

  ed.implement(L"dired-sort-toggle-or-edit", [e](const CallContext&) {
    DiredState& st = require(*e);
    Buffer& b = e->working();
    st.byDate = !st.byDate;
    refresh(*e, b, st);
    e->modes().setLighterSuffix(b.id, st.byDate ? L" by date" : L" by name");
    return Value::null();
  });

  Command& del = ed.implement(L"dired-do-flagged-delete", [e](const CallContext& c) {
    DiredState& st = require(*e);
    Buffer& b = e->working();
    const std::vector<std::wstring> names = flaggedNames(st);
    if (!c.boolean(L"confirm", false)) throw NemError(L"confirm: true で消す");
    if (names.empty()) {
      e->message(L"(No deletions requested)");
      return Value::integer(0);
    }
    const bool trash = e->optionBool(L"delete-by-moving-to-trash", true);
    long long done = 0;
    std::wstring failed;
    long long failures = 0;
    for (const auto& n : names) {
      const std::wstring p = joinPath(st.directory, n);
      bool ok = false;
      if (trash) {
        try {
          moveToTrash(p);
          ok = !exists(p);
        } catch (const NemError&) {
        }
      } else {
        ok = deleteRecursive(p);
      }
      if (ok) {
        ++done;
      } else {
        failed += (failed.empty() ? L"" : L", ") + n;
        ++failures;
      }
    }
    refresh(*e, b, st);  // 消せなかったものは印が残る
    if (failed.empty()) e->message((trash ? L"Moved to Trash " : L"Deleted ") + std::to_wstring(done) + (done == 1 ? L" file" : L" files"));
    else e->message(std::to_wstring(done) + L" 件を消し、" + std::to_wstring(failures) + L" 件は消せませんでした: " + failed);
    return Value::integer(done);
  });
  del.collect = [e](const std::optional<long long>&, Value args, const std::function<void(Value)>& proceed) {
    const Value* c = args.get(L"confirm");
    std::vector<std::wstring> names = flaggedNames(require(*e));
    if (c && c->isBool() && c->b) {
      proceed(std::move(args));
      return;
    }
    if (names.empty()) {  // 対話で印が無ければ尋ねずに終える
      e->message(L"(No deletions requested)");
      return;
    }
    const std::wstring verb = e->optionBool(L"delete-by-moving-to-trash", true) ? L"Move to Trash " : L"Delete ";
    const std::wstring what = names.size() == 1 ? names[0] : std::to_wstring(names.size()) + L" files";
    MinibufferRequest r;
    r.prompt = verb + what + L"? (yes or no) ";
    auto cont = proceed;
    r.done = [args, cont](const std::wstring& input) mutable {
      if (!input.empty() && (input[0] == L'y' || input[0] == L'Y')) {
        args.set(L"confirm", Value::boolean(true));
        cont(args);
      }
    };
    e->read(std::move(r));
  };

  Command& cp = ed.implement(L"dired-do-copy", [e](const CallContext& c) {
    DiredState& st = require(*e);
    Buffer& b = e->working();
    const std::wstring name = copySourceName(*e);
    const std::wstring from = joinPath(st.directory, name);
    std::wstring dest = absolutePath(substituteTypedPath(c.string(L"to")), st.directory);
    if (isDirectory(dest)) dest = joinPath(dest, name);
    if (exists(dest)) throw NemError(L"既にあります: " + dest);
    if (isDirectory(from) && dest.size() > from.size() && isSep(dest[from.size()]) &&
        _wcsnicmp(dest.c_str(), from.c_str(), from.size()) == 0)
      throw NemError(L"写せません: 自分の中へは写せません: " + dest);
    if (!copyRecursive(from, dest)) throw NemError(L"写せません: " + dest);
    refresh(*e, b, st);
    e->message(L"Copied " + name + L" → " + displayPath(dest));
    return Value::null();
  });
  cp.collect = [e](const std::optional<long long>& prefix, Value args, const std::function<void(Value)>& proceed) {
    if (args.get(L"to")) {
      proceed(std::move(args));
      return;
    }
    const std::wstring name = copySourceName(*e);  // ファイルの行でなければ尋ねる前に誤り
    e->askString(L"to", [e, name] {
      MinibufferRequest r;
      r.prompt = L"Copy " + name + L" to: ";
      r.initial = askDirectoryInitial(*e);
      r.history = L"file";
      r.complete = e->fileCompleter();
      r.completingFiles = true;
      return r;
    })(prefix, std::move(args), proceed);
  };
}

}  // namespace nem::core
