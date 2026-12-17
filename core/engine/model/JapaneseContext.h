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
  };

  bool loaded() const { return size_ != 0; }

  void load(const std::string& path) {
    postal_.close();
    postal_.open(Utf8(Path(path).parent_path() / "japanese-postal.txt").c_str());
    file_.close();
    size_ = 0;
    if (!file_.open(path.c_str()) || file_.length() < 12 || std::string_view(file_.data(), 4) != "JPC1") return;
    uint64_t size = read(4, 4);
    count_ = read(8, 4);
    if (size > 4096 || 12 + size * size + 12ULL * count_ != file_.length()) return;
    size_ = size;
  }

  std::vector<std::string> addresses(const std::string& digits) const {
    std::vector<std::string> results;
    if (digits.size() != 7 || !postal_.data()) return results;
    McBopomofo::ParselessPhraseDB rows(postal_.data(), postal_.length());
    for (auto row : rows.findRows(digits + " ")) results.emplace_back(row.substr(8));
    return results;
  }

  Entry lookup(std::string_view reading, std::string_view word) const {
    if (!size_) return {};
    uint64_t hash = 14695981039346656037ULL;
    for (auto part : {reading, std::string_view(" "), word}) {
      for (unsigned char c : part) hash = (hash ^ c) * 1099511628211ULL;
    }
    size_t start = 12 + size_ * size_;
    size_t lo = 0, hi = count_;
    while (lo < hi) {
      size_t mid = lo + (hi - lo) / 2;
      uint64_t key = read(start + 12 * mid, 8);
      if (key == hash) {
        uint32_t data = read(start + 12 * mid + 8, 4);
        Entry entry{data & 4095, (data >> 12) & 4095, data >> 24, true};
        if (entry.left >= size_ || entry.right >= size_) return {};
        return entry;
      }
      if (key < hash) lo = mid + 1;
      else hi = mid;
    }
    return {};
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
  size_t size_ = 0, count_ = 0;
};

}  // namespace ProjectKey
