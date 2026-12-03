# scripts\ad1-check.ps1 の変異試験（検査自体の再実行できる試験。docs\spec\ad1-commands.md §3・#57）
#   pwsh -File tests\ad1-check\run.ps1
# 一時フォルダに小さな木（src・include）を作り、違反を足して ad1-check.ps1 -Root <木> が失敗することを確かめる。
# 良い例（コメント・キー名でない比較・許す呼び元）は通ることも確かめる。製品の木は書き換えない。
# 基線つきの合成の木（実際の木の行・基線に依存しない）では、基線と同じ規則・同じファイルに別の違反を足して失敗すること、基線の行を消して失敗すること（古い基線）も確かめる。
$ErrorActionPreference = "Stop"
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$repo = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$check = Join-Path $repo "scripts\ad1-check.ps1"
$ps = if (Get-Command pwsh -ErrorAction SilentlyContinue) { "pwsh" } else { "powershell" }
$utf8 = New-Object System.Text.UTF8Encoding($false)
$work = Join-Path ([System.IO.Path]::GetTempPath()) ("nem-ad1-mut-" + $PID)
New-Item -ItemType Directory -Force -Path $work | Out-Null
$script:total = 0
$script:failed = 0
$script:n = 0

function New-Tree([hashtable]$files, [string]$baseline = $null) {
    $script:n++
    $root = Join-Path $work ("t" + $script:n)
    New-Item -ItemType Directory -Force -Path (Join-Path $root "scripts") | Out-Null
    foreach ($k in $files.Keys) {
        $p = Join-Path $root $k
        New-Item -ItemType Directory -Force -Path (Split-Path $p -Parent) | Out-Null
        [System.IO.File]::WriteAllText($p, $files[$k], $utf8)
    }
    if ($null -ne $baseline) { [System.IO.File]::WriteAllText((Join-Path $root "scripts\ad1-baseline.txt"), $baseline, $utf8) }
    return $root
}
function Run-Check([string]$root, [string[]]$extra = @()) {
    $out = (& $ps -NoProfile -File $check -Root $root @extra 2>&1 | Out-String)
    return [pscustomobject]@{ Exit = $LASTEXITCODE; Out = $out }
}
function Expect([string]$name, $r, [int]$exit, [string]$rule, [string]$file) {
    $script:total++
    $ok = ($r.Exit -eq $exit)
    if ($ok -and $rule) { $ok = $r.Out.Contains("$file") -and ($r.Out -match ("\b" + $rule + ":")) }
    if ($ok) { Write-Host "PASS $name" }
    else { $script:failed++; Write-Host ("FAIL {0}（終了コード {1}・期待 {2} {3} {4}）" -f $name, $r.Exit, $exit, $rule, $file); Write-Host $r.Out }
}
# 1 ファイルの木を作って走らせる。$expect は "R1" などの規則（失敗を期待）か "pass"（通ることを期待）
function Case([string]$name, [string]$file, [string]$code, [string]$expect) {
    $root = New-Tree @{ $file = $code }
    $r = Run-Check $root
    if ($expect -eq "pass") { Expect $name $r 0 "" "" } else { Expect $name $r 1 $expect $file }
}
$ctx = "struct KeyReader;`n"   # キーを扱うファイルの目印（1 字の比較・case も数える）

try {
    # ---- R1: キー名・1 字の直接比較
    $f = "src/core/Foo.cpp"
    Case "R1 キー列（空白を含む）==" $f 'void f(const std::wstring& k) { if (k == L"C-x C-z") {} }' "R1"
    Case "R1 キー列 !=" $f 'void f(const std::wstring& seq) { if (seq != L"C-x C-s") {} }' "R1"
    Case "R1 compare" $f 'void f(const std::wstring& k) { if (k.compare(L"C-x") == 0) {} }' "R1"
    Case "R1 starts_with" $f 'void f(const std::wstring& k) { if (k.starts_with(L"C-x")) {} }' "R1"
    Case "R1 rfind の接頭辞" $f 'void f(const std::wstring& k) { if (k.rfind(L"M-", 0) == 0) {} }' "R1"
    Case "R1 compare(0, 2, ...) の接頭辞" $f 'void f(const std::wstring& k) { if (k.compare(0, 2, L"S-") == 0) {} }' "R1"
    Case "R1 find(S-)" $f 'void f(const Ev& e) { if (e.modifiers.find(L"S-") != std::wstring::npos) {} }' "R1"
    Case "R1 リテラルが左" $f 'void f(const std::wstring& x) { if (L"RET" == x) {} }' "R1"
    Case "R1 L`"C-x`"s == k" $f 'void f(const std::wstring& k) { if (L"C-x"s == k) {} }' "R1"
    Case "R1 std::wstring(...) との比較" $f 'void f(const std::wstring& k) { if (std::wstring(L"C-x") == k) {} }' "R1"
    Case "R1 2 行にまたがる比較" $f "void f(const std::wstring& k) {`n  if (k ==`n      L`"RET`") {}`n}" "R1"
    Case "R1 行頭の /* */ のあとの比較" $f 'void f(const std::wstring& k) {
  /* c */ if (k == L"RET") {}
}' "R1"
    Case "R1 #if 0 の中" $f 'void f(const std::wstring& k) {
#if 0
  if (k == L"C-x") {}
#endif
}' "R1"
    Case "R1 <f1>" $f 'void f(const std::wstring& key) { if (key == L"<f1>") {} }' "R1"
    Case "R1 S-<insert>" $f 'void f(const std::wstring& rawKey) { if (rawKey == L"S-<insert>") {} }' "R1"
    Case "R1 変数名が k でない 1 字（キーを扱うファイル）" $f ($ctx + 'void f(const std::wstring& name) { if (name == L"q") {} }') "R1"
    Case "R1 text == L`"y`"（キーを扱うファイル）" $f ($ctx + 'void f(const std::wstring& text) { if (text == L"y") {} }') "R1"
    Case "R1 key 変数の 1 字" $f 'void f(const std::wstring& keyName) { if (keyName == L"q") {} }' "R1"
    Case "R1 switch の case（キーを扱うファイル）" $f ($ctx + 'void f(wchar_t c) { switch (c) { case L''q'': break; } }') "R1"
    Case "R1 k[0] == L'C'（キーを扱うファイル）" $f ($ctx + 'void f(const std::wstring& k) { if (k[0] == L''C'') {} }') "R1"
    Case "R1 key[0] == L'C'" $f 'void f(const std::wstring& key) { if (key[0] == L''C'') {} }' "R1"
    Case "R1 キー名の表（std::map）" $f 'static const std::map<std::wstring, int> kTable = {{L"C-x", 1}, {L"C-c", 2}};' "R1"
    Case "R1 キー名の表（static const の配列）" $f 'static const wchar_t* const kKeys[] = {L"C-x", L"M-x"};' "R1"
    Case "R1 キー名の定数" $f 'static const wchar_t* kQuit = L"C-g";' "R1"
    Case "R1 .cxx の新しいファイル" "src/core/Bar.cxx" 'void f(const std::wstring& k) { if (k == L"C-x") {} }' "R1"
    Case "R1 .inl の新しいファイル" "include/nem/core/Bar.inl" 'inline bool g(const std::wstring& k) { return k == L"C-x"; }' "R1"
    Case "R1 .hpp の新しいファイル" "include/nem/core/Bar.hpp" 'inline bool g(const std::wstring& k) { return k != L"RET"; }' "R1"
    Case "R1 shell の層でも" "src/shell/Foo.cpp" 'void f(const std::wstring& k) { if (k == L"C-x") {} }' "R1"
    Case "R1 検査の実行器（Drive.cpp）は R1 だけ免除" "src/app/Drive.cpp" 'void f(const std::wstring& k) { if (k == L"C-x") {} }' "pass"
    Case "R1 キーの翻訳層（Keymap.cpp）は免除" "src/core/Keymap.cpp" 'void f(const std::wstring& k) { if (k == L"C-x") {} }' "pass"
    # 通ること（偽陽性）
    Case "良 コメントの中" $f '// if (k == L"C-x") {}
/* if (k == L"RET") {} */
void f() {}' "pass"
    Case "良 キー名でない比較" $f 'void f(const std::wstring& n, int k) { if (n == L"term:" || k == 3 || n == L".") {} }' "pass"
    Case "良 メッセージの文字列" $f 'void f(Editor& ed) { ed.message(L"C-x C-f で開く"); }' "pass"
    Case "良 キーを扱わないファイルの 1 字の比較" $f 'void f(const std::wstring& n) { if (n == L".") {} if (n == L"/") {} }' "pass"
    Case "良 環境変数の比較（キーを扱うファイル）" $f ($ctx + 'void f() { bool b = envValue(L"X") == L"1"; }') "pass"

    # ---- R2: キーの入口の実装
    Case "R2 KeyReader の派生と onKey" $f 'class X final : public KeyReader { public: bool onKey(Editor& ed, const std::wstring& k) override { return false; } };' "R2"
    Case "R2 KeyReader の派生だけ" $f 'class Y : public KeyReader {};' "R2"
    Case "R2 auto onKey(...) -> bool" $f 'struct Z { auto onKey(Editor& ed, const std::wstring& k) -> bool override { return false; } };' "R2"
    Case "R2 onText の override" $f 'struct Z { bool onText(Editor& ed, const std::wstring& t) override { return false; } };' "R2"
    Case "R2 CellSource の key" $f 'struct T { bool key(Editor& ed, const std::wstring& rawKey) override { return false; } };' "R2"
    Case "R2 CellSource の text" $f 'struct T { bool text(Editor& ed, const std::wstring& s) override { return false; } };' "R2"
    # 段 3: 1 打を値として読む入力待ち（read-char・read-key-sequence）の基底は KeyValueReader（別の名前・入口は take）。R2 の対象外
    Case "良 R2 KeyValueReader の派生と take（read-char の基底は対象外）" $f 'class One final : public KeyValueReader { public: void take(Editor& ed, const std::wstring& k) override { done_(k); } };' "pass"
    Case "R1 KeyValueReader の take でもキー名の比較は数える" $f 'class One final : public KeyValueReader { public: void take(Editor& ed, const std::wstring& k) override { if (k == L"C-x C-s") return; } };' "R1"
    Case "R1 KeyValueReader のファイルでは 1 字の比較も数える" $f 'class One final : public KeyValueReader { public: void take(Editor& ed, const std::wstring& x) override { if (x == L"q") return; } };' "R1"
    Case "R2 KeyValueReader を装っても KeyReader の派生と onKey は数える" $f 'class One final : public KeyReader { public: bool onKey(Editor& ed, const std::wstring& k) override { return true; } }; // KeyValueReader' "R2"

    # ---- R3: handleKey
    Case "R3 コマンドが handleKey(L`"C-u`")" $f 'void f(Editor* e) { e->handleKey(L"C-u"); }' "R3"
    Case "R3 handleKey(k)（リテラルでない呼び出し）" $f 'void f(Editor& e, const std::wstring& k) { e.handleKey(k); }' "R3"
    Case "R3 handleKey(std::wstring(L`"..`"))" "src/core/NemApi.cpp" 'void f(Editor& e) { e.handleKey(std::wstring(L"C-u")); }' "R3"
    Case "R3 免除でない呼び元（Run.cpp）が呼ぶ" "src/core/Run.cpp" 'void f(Editor& e, const std::wstring& s) { e.handleKey(s); }' "R3"
    Case "R3 検査の実行器（Drive.cpp）に handleKey(L`"C-u`")" "src/app/Drive.cpp" 'void f(Editor& ed) { ed.handleKey(L"C-u"); }' "R3"
    Case "R3 Conformance.cpp に handleKey(L`"C-u`")" "src/app/Conformance.cpp" 'void f(Editor& ed) { ed.handleKey(L"C-u"); }' "R3"
    # ---- R3: handleEvent（位置つきの事象。窓の事象を中核へ渡す層と検査用の実行器だけが呼べる。ad1-commands §8.1）
    Case "R3 コマンドが handleEvent(ev) を呼ぶ" $f 'void f(Editor* e, const Editor::PositionedEvent& ev) { e->handleEvent(ev); }' "R3"
    Case "R3 View.cpp（翻訳の層）が handleEvent を呼ぶ" "src/core/View.cpp" 'void f(Editor& e, const Editor::PositionedEvent& ev) { e.handleEvent(ev); }' "R3"
    Case "R3 シェルが handleEvent を呼ぶ" "src/shell/Shell.cpp" 'void f(Editor& e, const Editor::PositionedEvent& ev) { e.handleEvent(ev); }' "R3"
    Case "良 R3 Core.cpp の handleEvent" "src/core/Core.cpp" 'void f(Editor& e, const Editor::PositionedEvent& ev) { e.handleEvent(ev); }' "pass"
    Case "良 R3 Conformance.cpp の handleEvent" "src/app/Conformance.cpp" 'void f(Editor& e, const Editor::PositionedEvent& ev) { e.handleEvent(ev); }' "pass"
    Case "良 R3 handleEvent の定義（void Editor::handleEvent）" "src/core/View.cpp" 'void Editor::handleEvent(const PositionedEvent& ev) {}' "pass"
    Case "良 許す呼び元（Core.cpp）の handleKey(x)" "src/core/Core.cpp" 'void f(Editor& e, const std::wstring& x) { e.handleKey(x); }' "pass"
    Case "良 許す呼び元（Drive.cpp）の handleKey(key)" "src/app/Drive.cpp" 'void f(Editor& ed, const std::wstring& key) { ed.handleKey(key); }' "pass"
    Case "良 handleKey の定義・宣言" "src/core/Run.cpp" 'void Editor::handleKey(const std::wstring& rawKey) {}
struct E { void handleKey(const std::wstring& key); };' "pass"

    # ---- R5: 窓・OS の層がバッファを直に変える
    foreach ($d in @("src/shell/A.cpp", "src/app/A.cpp", "src/jshost/A.cpp", "src/boundary/A.cpp")) {
        Case ("R5 setPoint（$d）") $d 'void f(Buffer* b) { b->setPoint(0); }' "R5"
    }
    Case "R5 deleteRegion" "src/shell/A.cpp" 'void f(Editor& ed) { ed.deleteRegion(); }' "R5"
    Case "R5 killNew" "src/app/A.cpp" 'void f(Editor& ed) { ed.killNew(L"x"); }' "R5"
    Case "R5 setContent" "src/jshost/A.cpp" 'void f(Buffer& b) { b.setContent(L"x"); }' "R5"
    Case "良 中核の層の setPoint" "src/features/edit/A.cpp" 'void f(Buffer* b) { b->setPoint(0); }' "pass"

    # ---- R6: 窓・OS の事象の入口
    foreach ($w in @("selectWindow(1);", "scrollRows(a, 3);", "scrollColumns(a, 4);", "findFile(L`"b`");", "setWindowPoint(w, 3);", "leaveMinibuffer(2);", "selectMinibuffer();", "b->setPoint(3);", "b->setMark(3);")) {
        Case ("R6 View.cpp の接頭辞なし/あり: " + $w) "src/core/View.cpp" ("void Editor::handleMouse(int e) { " + $w + " }") "R6"
    }
    Case "R6 Startup.cpp の findFile" "src/core/Startup.cpp" 'void f(Editor& ed) { findFile(L"b"); }' "R6"
    Case "R6 Startup.cpp の ed.findFile" "src/core/Startup.cpp" 'void f(Editor& ed) { ed.findFile(L"b"); }' "R6"
    Case "R6 Core.cpp の deleteFrame" "src/core/Core.cpp" 'void f(Editor& editor) { editor.deleteFrame(1); }' "R6"
    Case "R6 OpenRequest.cpp の findFile" "src/features/os/OpenRequest.cpp" 'void f(Editor& ed) { ed.findFile(L"b"); }' "R6"
    Case "良 Startup.cpp の *scratch* の初期化（setPoint）" "src/core/Startup.cpp" 'void f(Buffer* s) { s->setPoint(1); }' "pass"
    Case "良 Core.cpp の selectFrame（フォーカスの通知）" "src/core/Core.cpp" 'void f(Editor& editor) { editor.selectFrame(1); }' "pass"
    Case "良 View.cpp の定義（Editor::selectWindow）" "src/core/View.cpp" 'void Editor::selectWindow(WindowId id) {}' "pass"

    # ---- R7: キー名とコマンド名の組の表（AD-5: キーの割り当ては JS の宣言）
    Case "R7 {キー列, コマンド名} の表" $f 'static const Binding kDefaults[] = {{L"C-x C-s", L"save-buffer"}, {L"C-f", L"forward-char"}};' "R7"
    Case "R7 bind(キー, コマンド)" $f 'void f(Keymap& t) { t.bind(L"C-c C-c", L"terminal-interrupt"); }' "R7"
    Case "R7 1 字のキー（モードの表）" $f 'auto keys = {{L"d", L"dired-flag-file-deletion"}};' "R7"
    Case "R7 名前つきのキー" $f 'auto keys = {{L"RET", L"dired-find-file"}, {L"<f1> k", L"describe-key"}};' "R7"
    Case "R7 2 行にまたがる表" $f "auto keys = {`n    {L`"C-n`",`n     L`"next-line`"}};" "R7"
    Case "良 キーでない文字列の組" $f 'auto m = {{L"foo", L"bar-baz"}, {L"a", L"b"}, {L"name", L"value-x"}};' "pass"
    Case "良 三項演算子の t と nil" $f 'const wchar_t* g(bool b) { return b ? L"t" : L"nil"; }' "pass"
    # ---- 再レビューで見つかった穴（#57）: 狭い文字列・別の書き方・全テキストファイル・別名・関数ポインタ・Editor の書き換え口
    Case "R1 狭い文字列の比較" $f 'void f(const std::string& k) { if (k == "C-x C-s") {} }' "R1"
    Case "R1 u8 の文字列" $f 'void f(const std::string& k) { if (k != u8"RET") {} }' "R1"
    Case "R1 定数にしてから比べる（std::wstring want = L`"C-x`"）" $f 'void f(const std::wstring& k) { std::wstring want = L"C-x"; if (k == want) {} }' "R1"
    Case "R1 #define QUITKEY 経由" $f '#define QUITKEY L"C-g"
void f(const std::wstring& k) { if (k == QUITKEY) {} }' "R1"
    Case "R1 .def（C/C++ 以外の拡張子）" "src/core/Table.def" 'if (k == L"C-x") {}' "R1"
    Case "R1 .inc" "include/nem/core/Keys.inc" 'static const wchar_t* kQuit = L"C-g";' "R1"
    Case "R7 狭い文字列の表" $f 'static const Binding kDefaults[] = {{"C-x C-s", "save-buffer"}};' "R7"
    Case "R7 m[キー] = コマンド" $f 'void f(std::map<std::wstring, std::wstring>& m) { m[L"C-x C-s"] = L"save-buffer"; }' "R7"
    Case "R7 addBinding(...)" $f 'void f(Registry& r) { r.addBinding(L"C-x C-s", L"save-buffer"); }' "R7"
    Case "R7 emplace_back(キー, コマンド)" $f 'void f(std::vector<std::pair<std::wstring, std::wstring>>& v) { v.emplace_back(L"C-x", L"save-buffer"); }' "R7"
    Case "R7 コロン対（JSON 風）" $f 'static const char* kJson = "x"; auto j = {"C-x C-s": "save-buffer"};' "R7"
    Case "R7 raw 文字列の表" $f "static const wchar_t* kTable = LR`"(`nC-x C-s save-buffer`nC-f forward-char`n)`";" "R7"
    Case "R7 .tbl" "src/core/Keys.tbl" 'auto t = {{L"C-x C-s", L"save-buffer"}};' "R7"
    Case "R2 別名（using KR = KeyReader）と派生" $f 'using KR = KeyReader;
struct Y : KR { bool onKey(Editor& ed, const std::wstring& k) override { return false; } };' "R2"
    Case "R2 別名の派生（別ファイル）" "src/core/Other.cpp" 'struct Z : KR {};' "pass"
    $rt = New-Tree @{ "include/nem/core/Alias.h" = 'using KR = KeyReader;'; "src/core/Other.cpp" = 'struct Z : KR {};' }
    $r = Run-Check $rt; Expect "R2 別名を別ファイルで派生" $r 1 "R2" "src/core/Other.cpp"
    Case "R2 nem::Editor& を取る key" $f 'struct T { bool key(nem::Editor& ed, const std::wstring& rawKey) override { return false; } };' "R2"
    Case "R2 onKeyDown" $f 'struct W { void onKeyDown(Frame& f, int k) {} };' "R2"
    Case "R3 メンバ関数ポインタ（&Editor::handleKey）" $f 'void f() { auto p = &Editor::handleKey; }' "R3"
    Case "R5 ed.insert（Editor の書き換え口）" "src/shell/A.cpp" 'void f(Editor& ed) { ed.insert(0, L"x"); }' "R5"
    Case "R5 b->erase" "src/app/A.cpp" 'void f(Buffer* b) { b->erase(0, 1); }' "R5"
    Case "R5 appendOutput" "src/jshost/A.cpp" 'void f(Buffer& b) { b.appendOutput(L"x"); }' "R5"
    Case "R5 setModified" "src/boundary/A.cpp" 'void f(Buffer& b) { b.setModified(true); }' "R5"
    Case "良 shell の std 容器の insert・erase" "src/shell/A.cpp" 'void f(std::vector<int>& v, std::wstring& s) { v.insert(v.begin(), 1); s.erase(0, 1); s.replace(0, 1, L"x"); }' "pass"
    Case "R6 switchToBuffer" "src/core/View.cpp" 'void Editor::handleMouse(int e) { switchToBuffer(*b); }' "R6"
    Case "R6 splitWindow" "src/core/View.cpp" 'void Editor::handleMouse(int e) { splitWindow(*w, true); }' "R6"

    # ---- 再々レビューで見つかった穴: R3 のメンバ関数ポインタ・R2 の戻り値の型・R7 の項数と順序・R5 の窓操作
    Case "R3 (ed.*fn)(k)（メンバ関数ポインタの呼び出し）" $f ($ctx + 'void f(Editor& ed, void (Editor::*fn)(const std::wstring&), const std::wstring& k) { (ed.*fn)(k); }') "R3"
    Case "R3 (p->*fn)(k)" $f ($ctx + 'void f(Editor* p, void (Editor::*fn)(const std::wstring&), const std::wstring& k) { (p->*fn)(k); }') "R3"
    Case "良 R3 乗算 p.x*2" $f ($ctx + 'int g(P p) { return p.x*2; }') "pass"
    Case "良 R3 キーを扱わないファイルの pointer-to-member" $f 'int g(N& n, int N::* member) { return n.*member; }' "pass"
    Case "良 R3 文字列の中の .*（正規表現）" $f ($ctx + 'auto r = L"^ .*:$";') "pass"
    Case "R2 LRESULT onKeyDown" $f 'struct W { LRESULT onKeyDown(Frame& f, int k, long lp) { return 0; } };' "R2"
    Case "R2 int onKeyDown" $f 'struct W { int onKeyDown(Frame& f, int k) { return 0; } };' "R2"
    Case "R2 LRESULT Foo::onKeyDown（外の定義）" $f 'LRESULT Foo::onKeyDown(Frame& f, int k) { return 0; }' "R2"
    Case "R2 std::function の onKey メンバ" $f 'struct H { std::function<bool(Editor&, const std::wstring&)> onKey; };' "R2"
    Case "良 R2 onKey の呼び出し（return・else）" $f 'bool g(Editor& ed, const std::wstring& k) { return onKey(ed, k); }' "pass"
    Case "R2 名前つきの免除（Shell.cpp の onKeyDown）は通る" "src/shell/Shell.cpp" 'struct W { void onKeyDown(Frame& f, int k) {} };' "pass"
    Case "R2 免除は Shell.cpp の onKeyDown だけ（ほかのファイルは失敗）" "src/shell/Other.cpp" 'struct W { void onKeyDown(Frame& f, int k) {} };' "R2"
    Case "R7 3 項目 {キー, コマンド, doc}" $f 'auto t = {{L"C-x", L"save-buffer", L"doc text"}};' "R7"
    Case "R7 Binding b{key, cmd, doc}" $f 'void f() { Binding b{L"C-x C-s", L"save-buffer", L"d"}; }' "R7"
    Case "R7 逆順 {コマンド, キー}" $f 'auto t = {{L"save-buffer", L"C-x C-s"}};' "R7"
    Case "R7 bindKey(コマンド, キー)" $f 'void f(R& r) { r.bindKey(L"save-buffer", L"C-x C-s"); }' "R7"
    Case "良 R7 逆順の偽陽性（コマンドらしい語と 1 字）" $f 'auto t = {{L"foo-bar", L"x"}};' "pass"
    foreach ($w in @("ed.selectWindow(1);", "ed.splitWindow(w, true);", "ed.deleteFrame(1);", "ed.findFile(L`"a`");", "ed.switchToBuffer(b);")) {
        Case ("R5 shell 層の窓操作: " + $w) "src/shell/A.cpp" ("void f(Editor& ed) { " + $w + " }") "R5"
    }

    # ---- 基線の作り（件数でなく場所を見る）
    $v1 = 'void f(const std::wstring& k) {
  if (k == L"C-x") {}
}'
    $h = "src/core/Foo.cpp"
    $line = "if (k == L`"C-x`") {}"
    $bl = "# 試験用`n" + $h + "`t2`tR1`t" + $line + "`t理由あり。段 1 で直す`n"
    $r = Run-Check (New-Tree @{ $h = $v1 } $bl); Expect "基線 基線にある違反は通る" $r 0 "" ""
    $v2 = 'void f(const std::wstring& k) {
  if (k == L"C-x") {}
  if (k == L"C-z") {}
}'
    $r = Run-Check (New-Tree @{ $h = $v2 } $bl); Expect "基線 同じファイル・同じ規則の別の違反を足すと失敗" $r 1 "R1" $h
    $v3 = 'void f(const std::wstring& k) {
  if (k == L"C-x") {}
  if (k == L"C-x") {}
}'
    $r = Run-Check (New-Tree @{ $h = $v3 } $bl); Expect "基線 同じ内容の行をもう 1 つ足すと失敗（数で数える）" $r 1 "R1" $h
    $v4 = 'void f(const std::wstring& k) {

  // 行がずれた

  if (k == L"C-x") {}
}'
    $r = Run-Check (New-Tree @{ $h = $v4 } $bl); Expect "基線 行がずれても内容で追える" $r 0 "" ""
    # 長い行: 要約を切らない（行全体で照合）。基線済みの長い行の末尾に別の割り当てを足すと失敗する
    $longPad = ("x" * 130)
    $longLine = "if (k == L`"C-x`") { int $longPad = 0; }"
    $vLong = "void f(const std::wstring& k) {`n  $longLine`n}"
    $blLong = "# 試験用`n" + $h + "`t2`tR1`t" + $longLine + "`t理由あり。段 1 で直す`n"
    $r = Run-Check (New-Tree @{ $h = $vLong } $blLong); Expect "基線 長い行（110 字超）は基線のとおりなら通る" $r 0 "" ""
    $vLong2 = "void f(const std::wstring& k) {`n  if (k == L`"C-x`") { int $longPad = 0; } if (k == L`"C-z`") {}`n}"
    $r = Run-Check (New-Tree @{ $h = $vLong2 } $blLong); Expect "基線 長い行の末尾に別の比較を足すと失敗（要約を切らない）" $r 1 "R1" $h
    $r = Run-Check (New-Tree @{ $h = 'void f() {}' } $bl); Expect "基線 直したのに基線に残っていると失敗（古い基線）" $r 1 "" ""
    $blNoReason = "$h`t2`tR1`t$line`t未記入`n"
    $r = Run-Check (New-Tree @{ $h = $v1 } $blNoReason); Expect "基線 理由が未記入だと失敗" $r 1 "" ""
    $blEmptyReason = "$h`t2`tR1`t$line`t`n"
    $r = Run-Check (New-Tree @{ $h = $v1 } $blEmptyReason); Expect "基線 理由が空だと失敗" $r 1 "" ""
    $blPerm = "$h`t2`tR1`t$line`t恒久: AD-5 のコアのままでよいと判断（過去の整理）`n"
    $r = Run-Check (New-Tree @{ $h = $v1 } $blPerm); Expect "基線 理由が「恒久」で始まると失敗（恒久の例外は無い）" $r 1 "" ""
    $root = New-Tree @{ $h = $v1 } "# 空`n"
    $r = Run-Check $root @("-Update", "-Reason", "恒久: 過去の整理"); Expect "基線 -Update は「恒久」の理由を拒否" $r 1 "" ""
    $r = Run-Check $root @("-Update")
    $bt = [System.IO.File]::ReadAllText((Join-Path $root "scripts\ad1-baseline.txt"), $utf8)
    Expect "基線 -Update は理由が無いと拒否（書き換えない）" $r 1 "" ""
    $script:total++
    if ($bt -eq "# 空`n") { Write-Host "PASS 基線 -Update の拒否で基線が変わらない" } else { $script:failed++; Write-Host "FAIL 基線 -Update が拒否のとき基線を書き換えた" }
    $r = Run-Check $root @("-Update", "-Reason", "試験の理由"); Expect "基線 -Update -Reason は書く" $r 0 "" ""
    $r = Run-Check $root; Expect "基線 -Update のあとは通る" $r 0 "" ""
    $script:total++
    if ([System.IO.File]::ReadAllText((Join-Path $root "scripts\ad1-baseline.txt"), $utf8).Contains("試験の理由")) { Write-Host "PASS 基線 理由が基線に入った" } else { $script:failed++; Write-Host "FAIL 基線に理由が入らない" }

    # ---- 基線つきの木（合成）: 実際の木のファイル名・規則と同じ置き場に、基線に載る違反を 1 件ずつ置く。
    # 実際の木の行・基線には依存しない（是正のたびに基線が減っても、行がずれても、この試験は変わらない）。
    # 基線は、違反を置いた木に ad1-check.ps1 -Update -Reason を走らせて作る（基線の作り方も確かめる）
    $synth = @{
        "src/core/SearchCommands.cpp" = "void a(const std::wstring& k) { if (k == L`"C-x`") {} }`n"
        "src/core/View.cpp"           = "void Editor::handleMouse(int e) { selectWindow(1); }`n"
        "src/core/Startup.cpp"        = "void a(Editor& ed) { findFile(L`"a`"); }`n"
        "src/core/Keymap.cpp"         = "static const Binding kA[] = {{L`"C-x C-y`", L`"suspend-frame`"}};`n"
        "src/app/Drive.cpp"           = "void a(Editor& ed, const std::wstring& key) { ed.handleKey(key); }`n"
    }
    $copy = New-Tree $synth "# 空`n"
    $r = Run-Check $copy @("-Update", "-Reason", "合成の木の基線（試験）"); Expect "合成木 基線を作る（-Update -Reason）" $r 0 "" ""
    $r = Run-Check $copy; Expect "合成木 基線のとおりなら通る" $r 0 "" ""
    $script:total++
    $blText = [System.IO.File]::ReadAllText((Join-Path $copy "scripts\ad1-baseline.txt"), $utf8)
    if (($blText -split "`n" | Where-Object { $_ -and -not $_.StartsWith("#") }).Count -ge 4) { Write-Host "PASS 合成木 基線に違反の行が入った" } else { $script:failed++; Write-Host "FAIL 合成木 基線に違反の行が入らない: $blText" }
    $sc = Join-Path $copy "src\core\SearchCommands.cpp"
    $orig = [System.IO.File]::ReadAllText($sc, $utf8)
    [System.IO.File]::WriteAllText($sc, $orig + "`nvoid zzz(const std::wstring& k) { if (k == L`"C-x C-z`") {} }`n", $utf8)
    $r = Run-Check $copy; Expect "合成木 基線済みのファイル・同じ規則に別の違反を足すと失敗" $r 1 "R1" "src/core/SearchCommands.cpp"
    [System.IO.File]::WriteAllText($sc, $orig, $utf8)
    $vw = Join-Path $copy "src\core\View.cpp"
    $origV = [System.IO.File]::ReadAllText($vw, $utf8)
    [System.IO.File]::WriteAllText($vw, $origV + "`nvoid Editor::zzz() { selectWindow(1); scrollRows(*this, *w, *b, 0, 3); findFile(L`"b`"); }`n", $utf8)
    $r = Run-Check $copy; Expect "合成木 View.cpp に接頭辞なしの selectWindow・scrollRows・findFile を足すと失敗" $r 1 "R6" "src/core/View.cpp"
    [System.IO.File]::WriteAllText($vw, $origV, $utf8)
    $st = Join-Path $copy "src\core\Startup.cpp"
    $origS = [System.IO.File]::ReadAllText($st, $utf8)
    [System.IO.File]::WriteAllText($st, $origS + "`nvoid zzz(Editor& ed) { findFile(L`"b`"); }`n", $utf8)
    $r = Run-Check $copy; Expect "合成木 Startup.cpp に findFile を足すと失敗（基線は 1 件だけ）" $r 1 "R6" "src/core/Startup.cpp"
    [System.IO.File]::WriteAllText($st, $origS, $utf8)
    $dr = Join-Path $copy "src\app\Drive.cpp"
    $origD = [System.IO.File]::ReadAllText($dr, $utf8)
    [System.IO.File]::WriteAllText($dr, $origD + "`nvoid zzz(Editor& ed) { ed.handleKey(L`"C-u`"); }`n", $utf8)
    $r = Run-Check $copy; Expect "合成木 Drive.cpp に handleKey(L`"C-u`") を足すと失敗" $r 1 "R3" "src/app/Drive.cpp"
    [System.IO.File]::WriteAllText($dr, $origD, $utf8)
    # 基線の行が指す違反を直した（違反の行を消した）→ 古い基線で失敗
    [System.IO.File]::WriteAllText($sc, "void a() {}`n", $utf8)
    $r = Run-Check $copy; Expect "合成木 直した違反の基線が残っていると失敗" $r 1 "" ""
    [System.IO.File]::WriteAllText($sc, $orig, $utf8)
    $km = Join-Path $copy "src\core\Keymap.cpp"
    $origK = [System.IO.File]::ReadAllText($km, $utf8)
    [System.IO.File]::WriteAllText($km, $origK + "`nstatic const Binding kMore[] = {{L`"C-x C-z`", L`"suspend-frame`"}};`n", $utf8)
    $r = Run-Check $copy; Expect "合成木 Keymap.cpp に表の行を足すと失敗（基線済みのファイル・同じ規則）" $r 1 "R7" "src/core/Keymap.cpp"
    [System.IO.File]::WriteAllText($km, $origK, $utf8)
    $r = Run-Check $copy; Expect "合成木 戻すと通る" $r 0 "" ""

    # ---- R4: 登録簿（-Exe）。偽の exe が固定の registry.json を書く
    $cmd = [ordered]@{ name = "a"; doc = "d"; implemented = $true; interactive = $true; recordable = $true; remote = "write"; params = @(); returnType = "null" }
    function Run-R4([string]$name, $reg, [int]$exit, [string]$expectText) {
        $dir = Join-Path $work ("r4-" + $name.GetHashCode())
        New-Item -ItemType Directory -Force -Path $dir | Out-Null
        $json = Join-Path $dir "registry.json"
        [System.IO.File]::WriteAllText($json, ($reg | ConvertTo-Json -Depth 8), $utf8)
        $bat = Join-Path $dir "fake.cmd"
        [System.IO.File]::WriteAllText($bat, "@echo off`r`ncopy /y `"$json`" `"%~2`" >nul`r`n", (New-Object System.Text.UTF8Encoding($false)))
        $root = New-Tree @{ "src/core/Foo.cpp" = "void f() {}" } "# 空`n"
        Copy-Item -Force (Join-Path $repo "scripts\lock.ps1") (Join-Path $root "scripts\lock.ps1")
        Copy-Item -Force $check (Join-Path $root "scripts\ad1-check.ps1")
        $out = (& $ps -NoProfile -File (Join-Path $root "scripts\ad1-check.ps1") -Root $root -Exe $bat 2>&1 | Out-String)
        $code = $LASTEXITCODE
        $script:total++
        if ($code -eq $exit -and ((-not $expectText) -or $out.Contains($expectText))) { Write-Host "PASS $name" } else { $script:failed++; Write-Host "FAIL $name（終了コード $code・期待 $exit $expectText）"; Write-Host $out }
    }
    function Mut([hashtable]$over) { $c = [ordered]@{}; foreach ($k in $cmd.Keys) { $c[$k] = $cmd[$k] }; foreach ($k in $over.Keys) { if ($null -eq $over[$k] -or $over[$k] -eq "__remove__") { $c.Remove($k) } else { $c[$k] = $over[$k] } }; return $c }
    function Reg($c, $maps) { return [ordered]@{ commands = @($c); keymaps = $maps } }
    $okMaps = [ordered]@{ global = @([ordered]@{ key = "C-a"; command = "a" }) }
    Run-R4 "R4 良い登録簿は通る" (Reg $cmd $okMaps) 0 ""
    Run-R4 "R4 doc が空" (Reg (Mut @{ doc = "" }) $okMaps) 1 "doc が空"
    Run-R4 "R4 remote が不正" (Reg (Mut @{ remote = "maybe" }) $okMaps) 1 "remote"
    Run-R4 "R4 rec が無い" (Reg (Mut @{ recordable = "__remove__" }) $okMaps) 1 "rec"
    Run-R4 "R4 int が無い" (Reg (Mut @{ interactive = "__remove__" }) $okMaps) 1 "int"
    Run-R4 "R4 params が無い" (Reg (Mut @{ params = "__remove__" }) $okMaps) 1 "引数"
    Run-R4 "R4 引数の doc が無い" (Reg (Mut @{ params = @([ordered]@{ name = "x"; type = "string"; required = $true }) }) $okMaps) 1 "name・type・doc"
    Run-R4 "R4 returnType が無い" (Reg (Mut @{ returnType = "__remove__" }) $okMaps) 1 "戻り値"
    Run-R4 "R4 戻り値の説明が無い" (Reg (Mut @{ returnType = "string" }) $okMaps) 1 "returns"
    Run-R4 "R4 keymaps が指すコマンドが無い" (Reg $cmd ([ordered]@{ global = @([ordered]@{ key = "C-a"; command = "nothing" }) })) 1 "登録簿にコマンドが無い"
}
finally {
    Remove-Item -Recurse -Force -LiteralPath $work -ErrorAction SilentlyContinue
}
Write-Host ("ad1-check 変異試験: {0} 件中 {1} 件が失敗" -f $script:total, $script:failed)
# 全件が走ったことの確かめ（0 件・途中で終わった走りを合格にしない）。下限は固定値でなく、この試験自身の定義をその場で数えた値（構文木）:
# Case・Expect の呼びの場所（関数 Case・Expect の定義の中は除く）と、関数 Expect の外の `$script:total++` の場所は、どれも 1 回は走る。ループの回数は含めない（実走の件数 >= 定義の件数）。
# 場面を足せば下限は自動で上がり、場面を消せば自動で下がる。途中で終われば実走が定義の数を下回って失敗になる
$selfTk = $null; $selfEr = $null
$selfAst = [System.Management.Automation.Language.Parser]::ParseFile($PSCommandPath, [ref]$selfTk, [ref]$selfEr)
$defRanges = @($selfAst.FindAll({ param($n) $n -is [System.Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -in @("Case", "Expect") }, $true) | ForEach-Object { , @($_.Extent.StartOffset, $_.Extent.EndOffset) })
$outsideDefs = { param($n) -not (@($defRanges | Where-Object { $n.Extent.StartOffset -ge $_[0] -and $n.Extent.EndOffset -le $_[1] }).Count) }
$siteCalls = @($selfAst.FindAll({ param($n) $n -is [System.Management.Automation.Language.CommandAst] -and $n.GetCommandName() -in @("Case", "Expect") }, $true) | Where-Object { & $outsideDefs $_ })
$siteIncs = @($selfAst.FindAll({ param($n) $n -is [System.Management.Automation.Language.UnaryExpressionAst] -and $n.TokenKind -eq "PostfixPlusPlus" -and $n.Child.Extent.Text -eq '$script:total' }, $true) | Where-Object { & $outsideDefs $_ })
$mutationFloor = $siteCalls.Count + $siteIncs.Count
if ($selfEr -and $selfEr.Count) { Write-Host "FAIL ad1-check 試験自身を構文木にできない"; exit 1 }
if ($mutationFloor -lt 100) { Write-Host ("FAIL ad1-check 定義の数え方が壊れている（{0} 件。Case・Expect の呼びが読めていない）" -f $mutationFloor); exit 1 }
Write-Host ("ad1-check 変異試験の定義の数 {0} 件（下限）・実走 {1} 件" -f $mutationFloor, $script:total)
if ($script:total -lt $mutationFloor) { Write-Host ("FAIL ad1-check 変異試験が {0} 件しか走っていない（下限 {1}。途中で終わった・場面が抜けた）" -f $script:total, $mutationFloor); exit 1 }exit $(if ($script:failed) { 1 } else { 0 })
