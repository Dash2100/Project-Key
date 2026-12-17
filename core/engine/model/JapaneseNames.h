#pragma once

#include <string>
#include <vector>
#include "MemoryMappedFile.h"
#include "ParselessPhraseDB.h"

namespace ProjectKey {

// Independent of the decoder's span limit. String views never escape the mapping.
class JapaneseNames {
 public:
  struct Name { std::string text, types; };

  void load(const std::string& path) {
    file_.close();
    if (!path.empty()) file_.open(path.c_str());
  }

  bool hasPrefix(const std::string& kana) const {
    if (!file_.data()) return false;
    McBopomofo::ParselessPhraseDB rows(file_.data(), file_.length());
    return rows.findFirstMatchingLine(kana) != nullptr;
  }

  std::vector<Name> lookup(std::string reading) const {
    std::vector<Name> names;
    if (!file_.data() || reading.empty() || reading.starts_with('_')) return names;
    std::erase(reading, '-');
    reading += '\t';
    McBopomofo::ParselessPhraseDB rows(file_.data(), file_.length());
    for (auto row : rows.findRows(reading)) {
      row.remove_prefix(reading.size());
      auto tab = row.find('\t');
      if (tab != row.npos && tab) names.push_back({std::string(row.substr(0, tab)), std::string(row.substr(tab + 1))});
    }
    return names;
  }

 private:
  McBopomofo::MemoryMappedFile file_;
};

}  // namespace ProjectKey
