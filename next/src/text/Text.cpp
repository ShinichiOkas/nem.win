// 本文（行の木）。段 4 の役の持ち場。いまは骨組みだけで、書き換えは「未実装」を返す。
#include "nem/Text.h"

namespace nem::text {

struct Text::Impl {
  Version version = 0;
  std::vector<Change> changes;
};

Text::Text() : impl_(std::make_unique<Impl>()) {}
Text::Text(std::wstring_view) : impl_(std::make_unique<Impl>()) {}
Text::~Text() = default;
Text::Text(Text&&) noexcept = default;
Text& Text::operator=(Text&&) noexcept = default;

Pos Text::size() const { return 0; }
U16 Text::sizeU16() const { return 0; }
LineNo Text::lineCount() const { return 1; }
Version Text::version() const { return impl_->version; }

LineNo Text::lineOf(Pos) const { return 0; }
Pos Text::lineStart(LineNo) const { return 0; }
Pos Text::lineEnd(LineNo) const { return 0; }
Pos Text::column(Pos) const { return 0; }
U16 Text::toU16(Pos) const { return 0; }
Pos Text::fromU16(U16, Snap) const { return 0; }
Pos Text::clamp(Pos) const { return 0; }

std::wstring Text::lineText(LineNo) const { return {}; }
std::wstring Text::substring(Pos, Pos) const { return {}; }
Chunk Text::chunkAt(U16) const { return {}; }
void Text::lines(LineNo, LineNo, std::vector<std::wstring>& texts, std::vector<Pos>& starts) const {
  texts.clear();
  starts.clear();
}

Status Text::insert(Pos, std::wstring_view) { return Status::unimplemented(L"Text::insert"); }
Status Text::erase(Pos, Pos) { return Status::unimplemented(L"Text::erase"); }
Status Text::replace(Pos, Pos, std::wstring_view) { return Status::unimplemented(L"Text::replace"); }
void Text::resetContent(std::wstring_view) {}

MarkerId Text::addMarker(Pos, InsertionType) { return {}; }
void Text::removeMarker(MarkerId) {}
Pos Text::markerPos(MarkerId) const { return 0; }
void Text::setMarker(MarkerId, Pos) {}

void Text::undoBoundary() {}
void Text::setUndoRecording(bool) {}
bool Text::canUndo() const { return false; }
Result<Pos> Text::undoOnce() { return Result<Pos>::unimplemented(L"Text::undoOnce"); }

std::span<const Change> Text::changesSince(Version, bool& truncated) const {
  truncated = true;
  return {};
}

Pos graphemeCount(std::wstring_view) { return 0; }

Result<std::optional<Match>> search(const Text&, const SearchSpec&, Pos, Pos) {
  return Result<std::optional<Match>>::unimplemented(L"text::search");
}
Result<std::vector<Match>> searchAll(const Text&, const SearchSpec&, Pos, Pos) {
  return Result<std::vector<Match>>::unimplemented(L"text::searchAll");
}

}  // namespace nem::text
