// 色付けの本体を中核につなぐ（モードの親をたどって規則を引く・コードブロックの背景を重ねた顔を作る・nem.highlight のクラス名）。
#include <algorithm>
#include <map>
#include <set>

#include "nem/Highlight.h"
#include "nem/core/SyntaxHighlighter.h"

namespace nem::core {
namespace {

bool sameColor(const view::Color& a, const view::Color& b) {
  return a.kind == b.kind && a.index == b.index && a.rgb == b.rgb && a.name == b.name;
}
bool sameLook(const view::FaceStyle& a, const view::FaceStyle& b) {
  return sameColor(a.fg, b.fg) && sameColor(a.bg, b.bg) && a.bold == b.bold && a.italic == b.italic && a.underline == b.underline &&
         a.inverse == b.inverse && a.dim == b.dim && a.strike == b.strike;
}

class SyntaxHighlighterImpl final : public SyntaxHighlighter {
 public:
  Status define(const std::wstring& mode, const Value& spec) override {
    const Status s = table_.define(mode, spec);
    if (s.isOk()) caches_.clear();  // 埋め込みの言語の規則も変わりうるので全部やり直す
    return s;
  }
  Status check(const Value& spec) const override {
    if (spec.isNull()) return Status::ok();
    std::shared_ptr<const text::Syntax> unused;
    return text::compileSyntax(spec, unused);
  }

  void spans(Editor& ed, Buffer& b, LineNo first, LineNo count, std::vector<std::vector<HighlightSpan>>& out,
             const std::vector<std::pair<Pos, Pos>>* clip) override {
    out.assign(static_cast<std::size_t>(std::max<LineNo>(count, 0)), {});
    const BufferModeState* state = ed.modes().findState(b.id);
    if (!state || state->terminal) return;
    const auto syntax = syntaxOf(ed, state->major);
    if (!syntax) {
      caches_.erase(b.id);
      return;
    }
    engine_.setLookup(lookup(ed));
    std::vector<std::vector<text::ColorSpan>> raw;
    caches_[b.id].lines(engine_, b.text, syntax, first, count, raw, clip);
    std::set<std::wstring> made;
    for (std::size_t i = 0; i < raw.size() && i < out.size(); ++i) {
      out[i].reserve(raw[i].size());
      for (auto& s : raw[i]) {
        std::wstring face = s.block.empty() ? std::move(s.face) : layered(ed, s.face, s.block, made);
        out[i].push_back({s.start, s.end, std::move(face)});
      }
    }
  }
  void invalidate(BufferId id) override { caches_.erase(id); }
  void forget(BufferId id) override { caches_.erase(id); }

  std::optional<text::SyntaxInfo> info(Editor& ed, const std::wstring& mode) override {
    const auto syntax = syntaxOf(ed, mode);
    if (!syntax) return std::nullopt;
    return text::syntaxInfo(*syntax);
  }

  bool inCodeBlock(Editor& ed, Buffer& b, LineNo n) override {
    const BufferModeState* state = ed.modes().findState(b.id);
    if (!state || state->terminal) return false;
    const auto syntax = syntaxOf(ed, state->major);
    if (!syntax) return false;
    engine_.setLookup(lookup(ed));
    return caches_[b.id].entryState(engine_, b.text, syntax, n) >= 2;
  }
  std::uint64_t generation() const override { return table_.generation(); }

  std::wstring html(Editor& ed, const std::wstring& code, const std::wstring& lang) override {
    engine_.setLookup(lookup(ed));
    return engine_.toHtml(code, lang, [&ed](const std::wstring& face) -> std::wstring {
      const view::FaceStyle* own = ed.findFace(face);
      if (!own) return {};
      const view::FaceStyle look = *own;
      if (sameLook(look, view::FaceStyle{})) return {};  // 見た目の無い顔は塗っていないのと同じ（Highlight.swift の id 0）
      std::wstring best = face;
      for (const auto& f : ed.faces())
        if (!f.name.empty() && f.name.find(L'+') == std::wstring::npos && !f.name.starts_with(L"term:") && f.name < best && sameLook(f, look)) best = f.name;
      return best;
    });
  }

 private:
  // 子から親へたどって最初の規則（options-modes §2.2）
  std::shared_ptr<const text::Syntax> syntaxOf(Editor& ed, const std::wstring& mode) const {
    const std::vector<std::wstring> chain = ed.modes().chain(mode);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it)
      if (auto s = table_.find(*it)) return s;
    return table_.find(mode);
  }
  text::ModeLookup lookup(Editor& ed) const {
    text::ModeLookup l;
    l.syntaxOf = [this, &ed](const std::wstring& mode) { return syntaxOf(ed, mode); };
    l.modeForFileName = [&ed](const std::wstring& name) { return ed.modes().modeForFileName(name); };
    l.hasMode = [&ed](const std::wstring& mode) { return ed.modes().findMajor(mode) != nullptr; };
    return l;
  }
  // 中の顔に block の顔の背景を重ねた顔（名前は「中+block」）。元の顔が変わっていれば作り直す。
  static std::wstring layered(Editor& ed, const std::wstring& face, const std::wstring& block, std::set<std::wstring>& made) {
    const std::wstring name = face + L"+" + block;
    if (!made.insert(name).second) return name;
    view::FaceStyle s;
    if (const view::FaceStyle* f = face.empty() ? nullptr : ed.findFace(face)) s = *f;
    if (const view::FaceStyle* b = ed.findFace(block)) {
      if (b->bg.kind != view::Color::Kind::Default) s.bg = b->bg;
      if (s.fg.kind == view::Color::Kind::Default) s.fg = b->fg;
    }
    s.name = name;
    const view::FaceStyle* old = ed.findFace(name);
    if (!old || !sameLook(*old, s)) ed.setFace(s);
    return name;
  }

  text::SyntaxTable table_;
  text::HighlightEngine engine_;
  std::map<BufferId, text::HighlightCache> caches_;
};

}  // namespace

std::unique_ptr<SyntaxHighlighter> makeSyntaxHighlighter() { return std::make_unique<SyntaxHighlighterImpl>(); }

}  // namespace nem::core
