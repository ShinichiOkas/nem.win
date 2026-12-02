// 起動の順（js-api §5・packages §2.2）: コアの設定項目とモード（Registry.cpp）→ custom.json → built-in package（同梱の JS）
// → user package（user-scripts-directory の JS）→ init.js → コマンドラインのファイル。-q では custom.json・user package・init.js を読まない。
#include <windows.h>

#include <algorithm>
#include <filesystem>

#include "nem/core/Editor.h"
#include "nem/core/Packages.h"
#include "nem/core/Persist.h"
#include "nem/StartupTrace.h"
#include "nem_version.h"


#define NEM_WIDE2(s) L##s
#define NEM_WIDE(s) NEM_WIDE2(s)
#define NEM_VERSION_WIDE NEM_WIDE(NEM_VERSION)

namespace nem::core {
namespace {

namespace fs = std::filesystem;

// user-scripts-directory の値を絶対パスにする（~/.nem は NEM_HOME に従う。相対は ~/.nem からの相対。/ も \ も受ける）
std::wstring resolveScriptsDirectory(std::wstring p) {
  std::replace(p.begin(), p.end(), L'/', L'\\');
  const std::wstring nem = nemDirectory();
  const std::wstring dot = L"~\\.nem";
  if (p.compare(0, dot.size(), dot) == 0 && (p.size() == dot.size() || p[dot.size()] == L'\\')) p = nem + p.substr(dot.size());
  return absolutePath(p, nem);
}

// 直下の *.js をファイル名の順（バイトの順）に。.・#・~ で始まる名前（エディタの一時ファイル）は飛ばす。ディレクトリが無ければ空
std::vector<fs::path> listScripts(const std::wstring& dir, bool skipTemporary) {
  std::vector<fs::path> files;
  std::error_code ec;
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    const fs::path& p = it->path();
    if (p.extension() != L".js") continue;
    std::error_code e2;
    if (!it->is_regular_file(e2)) continue;
    const std::wstring name = p.filename().wstring();
    if (skipTemporary && (name[0] == L'.' || name[0] == L'#' || name[0] == L'~')) continue;
    files.push_back(p);
  }
  std::sort(files.begin(), files.end(),
            [](const fs::path& a, const fs::path& b) { return a.filename().u8string() < b.filename().u8string(); });
  return files;
}

// UTF-8 の中身（BOM は外す）。読めない・UTF-8 でないなら false（黙って飛ばす・§5）
bool readSource(const fs::path& path, std::wstring& out) {
  try {
    const auto bytes = readFileBytes(path.wstring());
    if (!bytes) return false;
    std::string u8(bytes->begin(), bytes->end());
    if (u8.rfind("\xEF\xBB\xBF", 0) == 0) u8.erase(0, 3);
    out = utf8ToWide(u8);
    return wideToUtf8(out) == u8;
  } catch (const NemError&) {
    return false;
  }
}

}  // namespace

std::wstring Editor::userScriptsDirectory() {
  return resolveScriptsDirectory(optionString(L"user-scripts-directory", L"~/.nem/scripts"));
}

// built-in package → user package → init.js を読む（起動と、JS の中断・時間切れの後の回復〔recoverJs〕が使う）。
// 誤りは others に足す。bindings.js（割り当ての宣言）を読めたら declarationsLoaded を、faces.js（顔の既定の宣言）を読めたら facesLoaded を真にする
void Editor::loadJsPackages(std::vector<std::wstring>& others, bool& declarationsLoaded, bool& facesLoaded) {
  // 顔の既定の宣言（faces.js）の直後に走る物（onFaceDefaultsDeclared。customize が既定の顔を控え、custom.json の @faces を当てる。
  // ad1-commands §5.5・js-api §5）。faces.js が無い・読まない起動では、同梱の JS の後か、この関数の終わりに 1 度だけ。recoverJs の読み直しでは走らせない
  auto runFaceHooks = [&] {
    if (faceHooksRan_) return;
    faceHooksRan_ = true;
    for (const auto& hook : onFaceDefaultsDeclared) hook();
  };
  if (js && config.loadStartup) {
    // 撮影の起動は利用者の ~/.nem を読まない（files-state §1.1）。NEM_HOME で置き場を分けた撮影は、場面を作る init.js を読む
    const bool userFiles = config.loadUserFiles && (!isSnapshotLaunch() || GetEnvironmentVariableW(L"NEM_HOME", nullptr, 0) > 0);
    std::wstring init;
    try {
      if (userFiles && !config.quick) init = stateFilePath(StateFile::InitJs);
    } catch (const NemError&) {
    }
    packages.clear();
    std::vector<std::wstring> errors;  // 「<ファイル名>: <誤り>」
    bool dead = false;
    const std::wstring spec = packages::specVersionOf(NEM_VERSION_WIDE);
    auto asSlash = [](std::wstring p) {
      std::replace(p.begin(), p.end(), L'\\', L'/');
      return p;
    };
    // 1 本を（要求を確かめてから）読んで表に足す。disabledReason があれば中身は読まず disabled で足す（-q・package-load-list）
    auto load = [&](const fs::path& path, const wchar_t* origin, const std::wstring& disabledReason) {
      packages::PackageEntry e;
      e.name = path.stem().wstring();
      e.file = asSlash(path.wstring());
      e.origin = origin;
      if (!disabledReason.empty()) {
        e.status = L"disabled";
        e.reason = disabledReason;
        packages.push_back(std::move(e));
        return;
      }
      std::wstring source;
      if (!readSource(path, source)) return;
      const packages::Header h = packages::parseHeader(source);
      packages::fillFromHeader(e, h);
      if (h.requiresBroken) {
        e.status = L"skipped";
        e.reason = L"Package-Requires の形が読めない: " + h.requiresRaw.substr(0, 40) + (h.requiresRaw.size() > 40 ? L"…" : L"");
      } else if (const std::wstring why = packages::unmetReason(h.needs, spec, packages::featureTable()); !why.empty()) {
        e.status = L"skipped";
        e.reason = why;
      } else {
        keymaps_.declaringOrigin = std::wstring(origin) + L": " + path.filename().wstring();
        const auto r = js->loadStartupSource(path.wstring(), source);
        keymaps_.declaringOrigin.clear();
        startupTrace(("js." + wideToUtf8(path.filename().wstring())).c_str());
        if (r.error.empty() && std::wstring(origin) == L"built-in" &&path.filename() == L"bindings.js") declarationsLoaded = true;
        if (std::wstring(origin) == L"built-in" && path.filename() == L"faces.js") {
          facesLoaded = r.error.empty();
          runFaceHooks();  // custom.json の @faces は顔の既定の宣言の直後に当てる（他の同梱の JS・user package・init.js より前）
        }
        e.status = r.error.empty() ? L"loaded" : L"error";
        if (!r.error.empty()) {
          e.reason = r.error;
          errors.push_back(path.filename().wstring() + L": " + r.error);
        }
        dead = r.dead;
      }
      packages.push_back(std::move(e));
    };

    const std::wstring builtinDir = config.resourceDirectory + L"\\scripts";
    std::vector<fs::path> builtin = listScripts(builtinDir, false);
    // 割り当ての宣言（bindings.js）・顔の既定の宣言（faces.js）はこの順に built-in の最初に読む（ad1-commands §5.5 の 6）。ほかの built-in や
    // init.js の nem.bindKey・モードの keys・setFace が、宣言の後に読まれて付け替えが勝つ
    std::stable_sort(builtin.begin(), builtin.end(), [](const fs::path& a, const fs::path& b) {
      auto rank = [](const fs::path& p) { return p.filename() == L"bindings.js" ? 0 : p.filename() == L"faces.js" ? 1 : 2; };
      return rank(a) < rank(b);
    });
    if (builtin.empty()) {
      std::wstring m = L"built-in の JS がありません: " + builtinDir;
      std::error_code ec;
      if (fs::is_directory(config.resourceDirectory + L"\\modes", ec)) m += L"（旧い nem-resources\\modes は読まない。install.bat で入れ直す）";
      errors.push_back(std::move(m));
    }
    for (const fs::path& p : builtin) {
      if (dead) break;
      load(p, L"built-in", L"");
    }
    runFaceHooks();  // faces.js が無かった・JS の host が止まった場合

    if (userFiles && !dead) {
      std::vector<std::wstring> loadList = {L"all"};
      if (const Value v = option(L"package-load-list"); v.isList()) {
        loadList.clear();
        for (const Value& x : v.list)
          if (x.isString()) loadList.push_back(x.s);
      }
      for (const fs::path& p : listScripts(userScriptsDirectory(), true)) {
        if (dead) break;
        std::wstring why;
        if (config.quick) why = L"-q で起動しているので読まない";
        else packages::loadListAllows(loadList, p.stem().wstring(), why);
        load(p, L"user", why);
      }
    }
    if (!init.empty() && !dead) {
      std::error_code ec;
      std::wstring source;
      if (fs::is_regular_file(init, ec) && readSource(init, source)) {
        keymaps_.declaringOrigin = L"init.js";
        const auto r = js->loadStartupSource(init, source);
        keymaps_.declaringOrigin.clear();
        startupTrace("js.init.js");
        if (!r.error.empty()) errors.push_back(fs::path(init).filename().wstring() + L": " + r.error);
      }
    }
    if (!errors.empty()) {
      std::wstring m = L"JS の読み込みで誤り: ";
      for (std::size_t i = 0; i < errors.size(); ++i) m += (i ? L" / " : L"") + errors[i];
      others.push_back(m);
    }
    // 読まなかったパッケージ（要求を満たさない物。-q・package-load-list で意図して読まなかった物は出さない・§3.3）
    std::wstring skipped;
    for (const auto& e : packages)
      if (e.status == L"skipped") skipped += (skipped.empty() ? L"" : L", ") + e.name + L"（" + e.reason + L"）";
    if (!skipped.empty()) others.push_back(L"パッケージを読み込まなかった: " + skipped);
  }
  runFaceHooks();  // JS を読まない起動（config.loadStartup が偽・JS の host が無い）
}

void Editor::startup() {
  // *scratch* の初期の本文（ポイントは末尾。変更の印なし・取り消しの記録なし）
  if (Buffer* scratch = findBuffer(L"*scratch*"); scratch && scratch->size() == 0 && !config.scratchText.empty()) {
    scratch->setContent(config.scratchText);
    scratch->setPoint(scratch->size());
  }
  std::vector<std::wstring> problems;
  // 覚えている物（history.json ほか）→ 利用者の設定
  for (const auto& load : onStartupLoad) {
    try {
      load(problems);
    } catch (const NemError& e) {
      problems.push_back(e.message);
    }
  }
  // 起動の知らせは決まった順に 1 つにまとめる（files-state §1.3）:
  //   読めなかったもの → custom.json の飛ばした値 → JS の誤り → 宣言の時点で捨てた値
  const std::wstring kUnreadable = L"読めなかったもの: ";
  std::vector<std::wstring> unreadable, others;
  auto sortProblem = [&](const std::wstring& m) {
    if (m.rfind(kUnreadable, 0) == 0) unreadable.push_back(m.substr(kUnreadable.size()));
    else others.push_back(m);
  };
  for (const auto& m : problems) sortProblem(m);
  if (config.quick) options_.customFileRefusal = L"-q で起動しているので custom.json に保存しません";
  if (config.loadUserFiles && !config.quick) try {
    options_.customFilePath = stateFilePath(StateFile::CustomJson);
    for (const auto& m : options_.loadCustomJsonFile()) sortProblem(m);
  } catch (const NemError& e) {
    others.push_back(e.message);
  }
  startupTrace("core.state");
  // built-in package → user package → init.js（利用者の ~/.nem は読むだけ）
  // 割り当ての宣言（built-in の bindings.js）を最後まで読めたか。global に 1 行でもあるか（packages.js の <f1> P など別の built-in が
  // 足す）では決めない（ad1-commands §5.5 の 5）
  bool declarationsLoaded = false, facesLoaded = false;
  loadJsPackages(others, declarationsLoaded, facesLoaded);
  // キーの割り当ては built-in の宣言（bindings.js）だけが入れる（コアに最小の表は残さない）。読めなければ起動の誤り。
  // メニュー（F10・マウス）と窓の閉じるはコマンドを名前で呼ぶので動き、利用者は終了できる
  if (config.loadStartup && !declarationsLoaded) {
    const std::wstring m = L"built-in の宣言（bindings.js）を読めない。インストールの破損。nem を入れ直してください";
    others.insert(others.begin(), m);
    if (platform.showError) platform.showError(L"nem", m);
  }
  // 顔の既定も同じ形（コアに最小の顔の表は残さない）。顔の表が空でも描画は落ちない（見た目の無い顔）
  if (config.loadStartup && !facesLoaded) {
    const std::wstring m = L"built-in の宣言（faces.js）を読めない。インストールの破損。nem を入れ直してください";
    others.insert(others.begin() + (declarationsLoaded ? 0 : 1), m);
    if (platform.showError) platform.showError(L"nem", m);
  }
  for (const auto& after : onStartupAfterJs) after(others);
  startupTrace("core.js");
  std::vector<std::wstring> parts;
  auto join = [](const std::vector<std::wstring>& list, const wchar_t* sep) {
    std::wstring s;
    for (std::size_t i = 0; i < list.size(); ++i) s += (i ? sep : L"") + list[i];
    return s;
  };
  if (!unreadable.empty()) parts.push_back(kUnreadable + join(unreadable, L", "));
  for (auto& m : others) parts.push_back(std::move(m));
  if (!options_.droppedValues().empty()) parts.push_back(L"型の合わない設定の値を捨てました: " + join(options_.droppedValues(), L", "));
  if (!parts.empty()) message(join(parts, L"／"));
  for (const auto& f : config.openFiles) {
    try {
      call(L"find-file", Value::obj({{L"path", Value::string(f)}}));  // コマンドラインのファイルも名前で開く（AD-1）
    } catch (const NemError& e) {
      message(e.message);
    }
  }
}

void Editor::recoverJs() {
  if (!js || jsRecoveryGivenUp || !js->recoverable()) return;
  const std::wstring why = js->unusableReason();
  const Status st = js->resetRealm();
  if (!st.isOk()) {
    jsRecoveryGivenUp = true;
    message(why + L"。JS を作り直せません: " + st.message);
    return;
  }
  std::vector<std::wstring> others;
  bool declarationsLoaded = false, facesLoaded = false;
  // 読み直しは faces.js も評価し直すので、顔の表（利用者の customize・custom.json・JS の変更を含む今の状態）は読み直す前の物へ戻す
  const std::vector<view::FaceStyle> facesBefore = faces_;
  loadJsPackages(others, declarationsLoaded, facesLoaded);
  faces_ = facesBefore;
  dirty = true;
  if (!js->unusableReason().empty()) {  // 読み直しの最中にまた止まった: 続けても同じなので諦める（JS は使えないまま）
    jsRecoveryGivenUp = true;
    message(why + L"。読み直しでも止まったので、JS を使えないままにします");
    return;
  }
  std::wstring m = why + L"。JS を読み込み直しました";
  for (const auto& o : others) m += L"／" + o;
  message(m);
}

}  // namespace nem::core
