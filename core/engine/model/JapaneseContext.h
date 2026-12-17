#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "MemoryMappedFile.h"
#include "ParselessPhraseDB.h"
#include "common/Utf8.h"

namespace ProjectKey {

// Read-only Mozc metadata. The file contains a square byte-cost matrix
// followed by sorted (64-bit fingerprint, packed POS and category) records.
class JapaneseContext {
 public:
  struct Entry {
    uint32_t left = 0, right = 0, names = 0;
    bool known = false;
    int lexical = 0;
  };

  bool loaded() const { return size_ != 0; }

  void load(const std::string& path) {
    postal_.close();
    postal_.open(Utf8(Path(path).parent_path() / "japanese-postal.txt").c_str());
    file_.close();
    size_ = 0;
    if (!file_.open(path.c_str()) || file_.length() < 12) return;
    auto magic = std::string_view(file_.data(), 4);
    if (magic != "JPC1" && magic != "JPC2") return;
    stride_ = magic == "JPC1" ? 12 : 14;
    uint64_t size = read(4, 4);
    count_ = read(8, 4);
    uint64_t offset = 12 + size * size + stride_ * count_;
    if (size > 4096 || offset > file_.length()) return;
    longOffset_ = offset;
    size_ = size;
  }

  bool hasLongPrefix(const std::string& kana) const {
    if (!loaded() || longOffset_ >= file_.length()) return false;
    McBopomofo::ParselessPhraseDB rows(file_.data() + longOffset_, file_.length() - longOffset_);
    return rows.findFirstMatchingLine(kana) != nullptr;
  }

  std::vector<std::string> longWords(std::string reading) const {
    std::vector<std::string> result;
    if (!loaded() || longOffset_ >= file_.length() || reading.size() < 9) return result;
    std::erase(reading, '-');
    reading += '\t';
    McBopomofo::ParselessPhraseDB rows(file_.data() + longOffset_, file_.length() - longOffset_);
    for (auto row : rows.findRows(reading)) result.emplace_back(row.substr(reading.size()));
    return result;
  }

  std::vector<std::string> addresses(const std::string& digits) const {
    std::vector<std::string> results;
    if (digits.size() != 7 || !postal_.data()) return results;
    McBopomofo::ParselessPhraseDB rows(postal_.data(), postal_.length());
    for (auto row : rows.findRows(digits + " ")) results.emplace_back(row.substr(8));
    return results;
  }

  bool hasLexicalCosts() const { return loaded() && stride_ == 14; }

  Entry lookup(std::string_view reading, std::string_view word) const {
    Entry first;
    visit(reading, word, [&](Entry e) { if (!first.known) first = e; });
    return first;
  }

  template<class Visitor>
  void visit(std::string_view reading, std::string_view word, Visitor visitor) const {
    if (!size_) return;
    uint64_t hash = 14695981039346656037ULL;
    for (auto part : {reading, std::string_view(" "), word}) {
      for (unsigned char c : part) hash = (hash ^ c) * 1099511628211ULL;
    }
    size_t start = 12 + size_ * size_;
    size_t lo = 0, hi = count_;
    while (lo < hi) {
      size_t mid = lo + (hi - lo) / 2;
      if (read(start + stride_ * mid, 8) < hash) lo = mid + 1;
      else hi = mid;
    }
    for (; lo < count_; ++lo) {
      size_t offset = start + lo * stride_;
      if (read(offset, 8) != hash) break;
      uint32_t data = read(offset + 8, 4);
      Entry entry{data & 4095, (data >> 12) & 4095, data >> 24, true};
      if (entry.left >= size_ || entry.right >= size_) continue;
      if (hasLexicalCosts()) entry.lexical = static_cast<int16_t>(read(offset + 12, 2));
      visitor(entry);
    }
  }

  int edge(uint32_t right, uint32_t left) const {
    return cost({0, right, 0, true}, {left, 0, 0, true}) * 64 - 4096;
  }

  // Mozc dictionary_oss/id.def: noun prefixes and verbal nouns (サ変).
  // Single-character prefixes are undercounted in segmented corpus text.
  double transition(uint32_t right, uint32_t left) const {
    auto connection = cost({0, right, 0, true}, {left, 0, 0, true});
    double bonus = right >= 2600 && right <= 2637 && left >= 1841 && left <= 1849 ? 1.25 : 0.0;
    return bonus + std::clamp((128.0 - connection) / 200.0, -0.25, 0.25);
  }

  int cost(Entry previous, Entry next) const {
    if (!previous.known || !next.known || previous.right >= size_ || next.left >= size_) return 0;
    return static_cast<unsigned char>(file_.data()[12 + previous.right * size_ + next.left]);
  }

 private:
  uint64_t read(size_t offset, unsigned length) const {
    uint64_t n = 0;
    while (length) n = (n << 8) | static_cast<unsigned char>(file_.data()[offset + --length]);
    return n;
  }
  McBopomofo::MemoryMappedFile file_, postal_;
  size_t size_ = 0, count_ = 0, stride_ = 0, longOffset_ = 0;
};

}  // namespace ProjectKey
