// 登録簿（nem-registry/1。conformance.md §1）を組み立てる。docs/spec/generated/registry.json（共通仕様の写し）と scripts/iface-diff.ps1 の registry 系で比べる。
// 中身は中核を起こして同梱の JS を読み込んだ後の登録簿。中核のスレッドで呼ぶ。
#include "nem/core/RegistryDump.h"

#include <cstdio>

#include "nem/core/Editor.h"
#include "nem_version.h"

namespace nem::core {

namespace {

Value bindingsValue(const Keymap* m) {
  Value arr = Value::array();
  if (!m) return arr;
  for (const auto& en : m->entries()) {
    Value e = Value::obj();
    e.set(L"key", Value::string(en.key));
    e.set(L"command", en.pass ? Value::null() : Value::string(en.command));  // null: 下位へ譲る印（ad1-commands §5.2・§9 段 4）
    if (!en.when.empty()) e.set(L"when", Value::string(en.when));  // 任意（ad1-commands §5.2）。条件つきの行だけ
    arr.list.push_back(std::move(e));
  }
  return arr;
}

Value colorValue(const view::Color& c) {
  Value v = Value::obj();
  switch (c.kind) {
    case view::Color::Kind::Indexed:
      v.set(L"indexed", Value::integer(c.index));
      return v;
    case view::Color::Kind::Named:
      v.set(L"named", Value::string(c.name));
      return v;
    case view::Color::Kind::Rgb: {
      wchar_t b[8];
      swprintf_s(b, L"#%06x", c.rgb & 0xFFFFFF);
      return Value::string(b);
    }
    default:
      return Value::null();
  }
}

Value styleValue(const view::FaceStyle& s) {
  Value v = Value::obj();
  if (s.fg.kind != view::Color::Kind::Default) v.set(L"fg", colorValue(s.fg));
  if (s.bg.kind != view::Color::Kind::Default) v.set(L"bg", colorValue(s.bg));
  if (s.bold) v.set(L"bold", Value::boolean(true));
  if (s.italic) v.set(L"italic", Value::boolean(true));
  if (s.underline) v.set(L"underline", Value::boolean(true));
  if (s.strike) v.set(L"strike", Value::boolean(true));
  if (s.dim) v.set(L"dim", Value::boolean(true));
  if (s.inverse) v.set(L"inverse", Value::boolean(true));
  return v;
}

}  // namespace

Value fullRegistry(Editor& ed) {
  Value root = Value::obj();
  root.set(L"format", Value::string(L"nem-registry/1"));
  root.set(L"specVersion", Value::string(L"" NEM_SPEC_VERSION));  // docs/spec/VERSION のビルド時の値（conformance.md §1）
  root.set(L"implementation", Value::string(L"nem.win"));
  root.set(L"commands", ed.commands().registryCommands());

  Value options = Value::array();
  for (const auto& n : ed.options().names()) {
    const OptionDecl* d = ed.options().find(n);
    if (!d) continue;
    Value o = Value::obj();
    o.set(L"name", Value::string(d->name));
    o.set(L"type", Value::string(d->type));
    o.set(L"default", d->def);
    o.set(L"doc", Value::string(d->doc));
    o.set(L"scope", Value::string(OptionDecl::scopeName(d->scope)));
    o.set(L"group", Value::string(d->group));
    options.list.push_back(std::move(o));
  }
  root.set(L"options", options);

  Value majors = Value::array();
  for (const auto& n : ed.modes().majorNames()) {
    const MajorModeDecl* d = ed.modes().findMajor(n);
    if (!d) continue;
    Value m = Value::obj();
    m.set(L"name", Value::string(d->name));
    if (!d->parent.empty()) m.set(L"parent", Value::string(d->parent));
    m.set(L"lighter", Value::string(d->lighter));
    m.set(L"doc", Value::string(d->doc));
    m.set(L"readOnly", Value::boolean(d->readOnly));
    Value patterns = Value::array();
    for (const auto& p : d->filePatterns) patterns.list.push_back(Value::string(p));
    m.set(L"filePatterns", patterns);
    Value defaults = Value::obj();
    for (const auto& [key, value] : d->optionDefaults) defaults.set(key, value);
    m.set(L"optionDefaults", defaults);
    m.set(L"keymap", bindingsValue(ed.modes().majorKeymap(n)));
    const Value info = ed.modeDeclInfo ? ed.modeDeclInfo(n) : Value::null();
    auto flag = [&](const wchar_t* key) {
      const Value* v = info.get(key);
      return Value::boolean(v && v->isBool() && v->b);
    };
    m.set(L"indent", flag(L"indent"));
    m.set(L"syntax", flag(L"syntax"));
    m.set(L"preview", flag(L"preview"));
    Value electric = Value::array();
    if (const Value* e = info.get(L"electric"); e && e->isString())
      for (const wchar_t c : e->s) electric.list.push_back(Value::string(std::wstring(1, c)));
    m.set(L"electricChars", electric);
    majors.list.push_back(std::move(m));
  }
  root.set(L"majorModes", majors);

  Value minors = Value::array();
  for (const auto& n : ed.modes().minorNames()) {
    const MinorModeDecl* d = ed.modes().findMinor(n);
    if (!d) continue;
    Value m = Value::obj();
    m.set(L"name", Value::string(d->name));
    m.set(L"lighter", Value::string(d->lighter));
    m.set(L"doc", Value::string(d->doc));
    m.set(L"global", Value::boolean(d->global));
    m.set(L"derived", Value::boolean(static_cast<bool>(d->isEnabled)));
    m.set(L"keymap", bindingsValue(ed.modes().minorKeymap(n)));
    minors.list.push_back(std::move(m));
  }
  root.set(L"minorModes", minors);

  Value keymaps = Value::obj();
  for (const std::wstring& n : ed.keymaps().names()) keymaps.set(n, bindingsValue(ed.keymaps().find(n)));
  root.set(L"keymaps", keymaps);

  Value faces = Value::array();
  for (const auto& s : ed.faces()) {
    if (s.name.find(L'+') != std::wstring::npos || s.name.starts_with(L"term:")) continue;  // 内部の顔（重ね合わせ・端末の色）
    Value f = Value::obj();
    f.set(L"name", Value::string(s.name));
    f.set(L"style", styleValue(s));
    faces.list.push_back(std::move(f));
  }
  root.set(L"faces", faces);

  Value hooks = Value::array();
  for (const auto& n : ed.hooks().declaredNames()) hooks.list.push_back(Value::string(n));
  root.set(L"hooks", hooks);

  Value read = Value::array(), never = Value::array();
  for (const auto& n : ed.commands().names()) {
    const Command* c = ed.commands().find(n);
    if (!c) continue;
    if (c->remote == L"read") read.list.push_back(Value::string(n));
    else if (c->remote == L"never") never.list.push_back(Value::string(n));
  }
  Value remote = Value::obj();
  remote.set(L"read", read);
  remote.set(L"never", never);
  root.set(L"remote", remote);
  return root;
}

}  // namespace nem::core
