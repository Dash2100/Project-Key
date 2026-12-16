#include "model/EnglishWords.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>

#include "common/Utf8.h"

namespace ProjectKey {

bool EnglishWords::load(const std::string& path) {
  std::ifstream file(Path(path), std::ios::binary);
  if (!file) return false;
  text_.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  words_.clear();
  for (size_t start = 0; start < text_.size();) {
    size_t end = std::min(text_.find('\n', start), text_.size());
    std::string_view line(text_.data() + start, end - start);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (!line.empty() && line[0] != '#') words_.push_back(line);
    start = end + 1;
  }
  std::sort(words_.begin(), words_.end());
  return !words_.empty();
}

bool EnglishWords::contains(std::string_view text) const {
  bool any = false;
  std::string word;
  for (size_t start = 0; start <= text.size();) {
    size_t end = std::min(text.find(' ', start), text.size());
    if (end > start) {
      word.assign(text.substr(start, end - start));
      for (char& c : word) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      if (!std::binary_search(words_.begin(), words_.end(), std::string_view(word))) return false;
      any = true;
    }
    start = end + 1;
  }
  return any;
}

}  // namespace ProjectKey
