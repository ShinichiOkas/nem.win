// 行を葉にまとめた B+ 木。節に行の数・書記素の数・UTF-16 の長さの合計を持つ。
// 行は改行（"\n"）を含めて持つ。最後の行だけ改行を持たない（空でもよい）。行は常に 1 つ以上。
#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "Graphemes.h"
#include "nem/Base.h"

namespace nem::text::detail {

struct Line {
  std::wstring s;
  std::uint32_t graphemes = 0;
  std::vector<std::uint32_t> bounds;  // 空なら 1 単位 = 1 書記素

  Line() = default;
  explicit Line(std::wstring text) : s(std::move(text)) { measure(); }
  void measure() {
    if (isSimple(s)) {
      graphemes = static_cast<std::uint32_t>(s.size());
      bounds.clear();
      bounds.shrink_to_fit();
      return;
    }
    boundaries(s, bounds);
    graphemes = static_cast<std::uint32_t>(bounds.size() - 1);
  }
  // 行の中の書記素の位置 → UTF-16 の位置
  std::size_t u16At(Pos g) const {
    if (bounds.empty()) return static_cast<std::size_t>(g);
    return bounds[static_cast<std::size_t>(g)];
  }
  // 行の中の UTF-16 の位置 → 書記素の位置（途中なら next で次の頭、そうでなければ前の頭）
  Pos graphemeAt(std::size_t u, bool next) const {
    if (bounds.empty()) return static_cast<Pos>(u);
    auto it = std::lower_bound(bounds.begin(), bounds.end(), static_cast<std::uint32_t>(u));
    if (it == bounds.end()) return static_cast<Pos>(graphemes);
    Pos i = static_cast<Pos>(it - bounds.begin());
    if (*it != u && !next) --i;
    return i;
  }
  bool endsWithNewline() const { return !s.empty() && s.back() == L'\n'; }
  // 改行（LF か CRLF）を除いた UTF-16 の長さ
  std::size_t bodyLength() const {
    if (!endsWithNewline()) return s.size();
    std::size_t n = s.size() - 1;
    if (n > 0 && s[n - 1] == L'\r') --n;
    return n;
  }
};

struct Sum {
  std::int64_t lines = 0;
  std::int64_t graphemes = 0;
  std::int64_t u16 = 0;
  void add(const Sum& o) { lines += o.lines; graphemes += o.graphemes; u16 += o.u16; }
};

// 行 1 つと、その手前までの合計
struct Found {
  const Line* line = nullptr;
  LineNo number = 0;
  Pos start = 0;
  U16 startU16 = 0;
};

class LineTree {
 public:
  static constexpr std::size_t kMaxLeaf = 64;
  static constexpr std::size_t kMaxKids = 32;

  LineTree() { reset({}); }

  void reset(std::vector<Line> lines) {
    if (lines.empty()) lines.emplace_back();
    root_ = std::make_unique<Node>();
    std::vector<std::unique_ptr<Node>> extra = insertAt(*root_, 0, lines);
    grow(std::move(extra));
  }

  const Sum& sum() const { return root_->sum; }

  Found byLine(LineNo n) const { return find(n, [](const Sum& s) { return s.lines; }, [](const Line&) { return std::int64_t{1}; }); }
  Found byGrapheme(Pos p) const {
    return find(p, [](const Sum& s) { return s.graphemes; }, [](const Line& l) { return static_cast<std::int64_t>(l.graphemes); });
  }
  Found byU16(U16 u) const {
    return find(u, [](const Sum& s) { return s.u16; }, [](const Line& l) { return static_cast<std::int64_t>(l.s.size()); });
  }

  // 行 [first, first+count) を順に渡す
  template <class F>
  void forEach(LineNo first, LineNo count, F&& f) const {
    if (count > 0) walk(*root_, first, count, f);
  }

  // 行 [first, first+removeCount) を lines に置き換える
  void splice(LineNo first, LineNo removeCount, std::vector<Line> lines) {
    if (removeCount == 1 && lines.size() == 1) {
      replaceOne(*root_, first, std::move(lines[0]));
      return;
    }
    if (removeCount > 0) erase(*root_, first, removeCount);
    collapse();
    if (!lines.empty()) grow(insertAt(*root_, first, lines));
  }

 private:
  struct Node {
    bool leaf = true;
    Sum sum;
    std::vector<std::unique_ptr<Node>> kids;
    std::vector<Line> lines;
    std::size_t width() const { return leaf ? lines.size() : kids.size(); }
    void recount() {
      sum = {};
      if (leaf) {
        for (const auto& l : lines) {
          sum.lines += 1;
          sum.graphemes += l.graphemes;
          sum.u16 += static_cast<std::int64_t>(l.s.size());
        }
      } else {
        for (const auto& k : kids) sum.add(k->sum);
      }
    }
  };

  // key（行番号・書記素・UTF-16 のどれか）を含む行。末尾以上なら最後の行。
  template <class SumKey, class LineKey>
  Found find(std::int64_t key, SumKey sumKey, LineKey lineKey) const {
    Found r;
    const Node* n = root_.get();
    while (!n->leaf) {
      std::size_t i = 0;
      for (; i + 1 < n->kids.size(); ++i) {
        const Sum& s = n->kids[i]->sum;
        const std::int64_t w = sumKey(s);
        if (key < w) break;
        key -= w;
        r.number += s.lines;
        r.start += s.graphemes;
        r.startU16 += s.u16;
      }
      n = n->kids[i].get();
    }
    std::size_t i = 0;
    for (; i + 1 < n->lines.size(); ++i) {
      const Line& l = n->lines[i];
      const std::int64_t w = lineKey(l);
      if (key < w) break;
      key -= w;
      r.number += 1;
      r.start += l.graphemes;
      r.startU16 += static_cast<std::int64_t>(l.s.size());
    }
    r.line = &n->lines[i];
    return r;
  }

  template <class F>
  static void walk(const Node& n, LineNo& first, LineNo& count, F& f) {
    if (n.leaf) {
      for (std::size_t i = static_cast<std::size_t>(first); i < n.lines.size() && count > 0; ++i, --count) f(n.lines[i]);
      first = 0;
      return;
    }
    for (const auto& k : n.kids) {
      if (count <= 0) return;
      if (first >= k->sum.lines) { first -= k->sum.lines; continue; }
      walk(*k, first, count, f);
    }
  }

  static void replaceOne(Node& n, LineNo at, Line line) {
    if (n.leaf) {
      Line& dst = n.lines[static_cast<std::size_t>(at)];
      n.sum.graphemes += static_cast<std::int64_t>(line.graphemes) - dst.graphemes;
      n.sum.u16 += static_cast<std::int64_t>(line.s.size()) - static_cast<std::int64_t>(dst.s.size());
      dst = std::move(line);
      return;
    }
    for (auto& k : n.kids) {
      if (at >= k->sum.lines) { at -= k->sum.lines; continue; }
      replaceOne(*k, at, std::move(line));
      break;
    }
    n.recount();
  }

  static void erase(Node& n, LineNo first, LineNo count) {
    if (n.leaf) {
      auto b = n.lines.begin() + static_cast<std::ptrdiff_t>(first);
      n.lines.erase(b, b + static_cast<std::ptrdiff_t>(count));
      n.recount();
      return;
    }
    LineNo off = first;
    std::size_t i = 0;
    while (i < n.kids.size() && off >= n.kids[i]->sum.lines) { off -= n.kids[i]->sum.lines; ++i; }
    while (count > 0 && i < n.kids.size()) {
      const LineNo have = n.kids[i]->sum.lines;
      const LineNo take = std::min(count, have - off);
      if (off == 0 && take == have) {
        n.kids.erase(n.kids.begin() + static_cast<std::ptrdiff_t>(i));
      } else {
        erase(*n.kids[i], off, take);
        ++i;
      }
      count -= take;
      off = 0;
    }
    mergeSmall(n);
    n.recount();
  }

  // 小さくなった子を隣とまとめる
  static void mergeSmall(Node& n) {
    for (std::size_t i = 0; i + 1 < n.kids.size();) {
      Node& a = *n.kids[i];
      Node& b = *n.kids[i + 1];
      const std::size_t cap = a.leaf ? kMaxLeaf : kMaxKids;
      if ((a.width() < cap / 4 || b.width() < cap / 4) && a.width() + b.width() <= cap) {
        if (a.leaf)
          std::move(b.lines.begin(), b.lines.end(), std::back_inserter(a.lines));
        else
          std::move(b.kids.begin(), b.kids.end(), std::back_inserter(a.kids));
        a.recount();
        n.kids.erase(n.kids.begin() + static_cast<std::ptrdiff_t>(i + 1));
      } else {
        ++i;
      }
    }
  }

  // 大きくなりすぎた並びを分ける。先頭の塊は n に残し、残りを兄弟として返す。
  template <class Vec>
  static std::vector<std::unique_ptr<Node>> split(Node& n, Vec Node::*member, std::size_t cap) {
    std::vector<std::unique_ptr<Node>> out;
    Vec& v = n.*member;
    if (v.size() > cap) {
      const std::size_t total = v.size();
      const std::size_t target = cap * 3 / 4;
      const std::size_t pieces = (total + target - 1) / target;
      for (std::size_t p = 1; p < pieces; ++p) {
        const std::size_t from = total * p / pieces, to = total * (p + 1) / pieces;
        auto sib = std::make_unique<Node>();
        sib->leaf = n.leaf;
        Vec& dst = (*sib).*member;
        dst.reserve(to - from);
        std::move(v.begin() + static_cast<std::ptrdiff_t>(from), v.begin() + static_cast<std::ptrdiff_t>(to), std::back_inserter(dst));
        sib->recount();
        out.push_back(std::move(sib));
      }
      v.erase(v.begin() + static_cast<std::ptrdiff_t>(total / pieces), v.end());
      v.shrink_to_fit();
    }
    n.recount();
    return out;
  }

  static std::vector<std::unique_ptr<Node>> insertAt(Node& n, LineNo at, std::vector<Line>& lines) {
    if (n.leaf) {
      n.lines.insert(n.lines.begin() + static_cast<std::ptrdiff_t>(at), std::make_move_iterator(lines.begin()),
                     std::make_move_iterator(lines.end()));
      return split(n, &Node::lines, kMaxLeaf);
    }
    std::size_t i = 0;
    for (; i + 1 < n.kids.size(); ++i) {
      if (at <= n.kids[i]->sum.lines) break;
      at -= n.kids[i]->sum.lines;
    }
    auto extra = insertAt(*n.kids[i], at, lines);
    n.kids.insert(n.kids.begin() + static_cast<std::ptrdiff_t>(i + 1), std::make_move_iterator(extra.begin()),
                  std::make_move_iterator(extra.end()));
    return split(n, &Node::kids, kMaxKids);
  }

  void grow(std::vector<std::unique_ptr<Node>> extra) {
    while (!extra.empty()) {
      auto top = std::make_unique<Node>();
      top->leaf = false;
      top->kids.push_back(std::move(root_));
      std::move(extra.begin(), extra.end(), std::back_inserter(top->kids));
      root_ = std::move(top);
      extra = split(*root_, &Node::kids, kMaxKids);
    }
  }

  void collapse() {
    while (!root_->leaf && root_->kids.size() == 1) {
      auto only = std::move(root_->kids[0]);
      root_ = std::move(only);
    }
    if (!root_->leaf && root_->kids.empty()) root_ = std::make_unique<Node>();
  }

  std::unique_ptr<Node> root_;
};

}  // namespace nem::text::detail
