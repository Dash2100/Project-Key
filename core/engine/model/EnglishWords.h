// The English words letters typed among Zhuyin are taken for (core/data/english-words.txt, SCOWL's en_US list),
// the same on every platform, whatever spelling dictionaries the system has.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace ProjectKey {

class EnglishWords {
 public:
  EnglishWords() = default;
  EnglishWords(const EnglishWords&) = delete;  // words_ point into text_
  EnglishWords& operator=(const EnglishWords&) = delete;

  // A lowercase word a line; lines starting with # are comments.
  bool load(const std::string& path);

  // Whether each word of `text`, words separated by spaces, is one, in any case (ok, OK).
  bool contains(std::string_view text) const;

 private:
  std::string text_;
  std::vector<std::string_view> words_;  // sorted
};

}  // namespace ProjectKey
