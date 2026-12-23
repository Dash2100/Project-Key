// The search in every settings window (docs/settings-search.md): which settings a query means. Each
// window lists the settings it shows; what matches, how loosely and in what order is decided here only.
#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "common/InterfaceMessages.h"
#include "common/Utf8.h"

namespace ProjectKey {
namespace SettingsSearch {

// Text without case, width, spacing or punctuation. `starts` marks where a word begins.
struct Folded {
  std::u32string text;
  std::vector<bool> starts;
};

inline bool Latin(char32_t c) { return c < 0x80; }

inline Folded Fold(std::string_view source) {
  Folded out;
  bool apart = true;
  auto add = [&](char32_t c) {
    out.starts.push_back(apart || Latin(c) != Latin(out.text.back()));
    out.text += c;
    apart = false;
  };
  for (size_t i = 0; i < source.size();) {
    char32_t c = NextCodePoint(source, i);
    if (c >= 0xff01 && c <= 0xff5e) c -= 0xfee0;  // full width
    if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    if (c >= 0x30a1 && c <= 0x30f6) c -= 0x60;  // katakana
    if (c == U'臺') c = U'台';  // written either way, as 全形 and 全型
    if (c == U'型') c = U'形';
    // macOS writes its keys as symbols.
    const char* key = c == U'⇧' ? "shift" : c == U'⌃' ? "ctrl" : c == U'⌥' ? "option" : c == U'⌘' ? "command"
                    : c == U'⇥' ? "tab" : c == U'⇪' ? "capslock" : c == U'⌦' ? "delete" : nullptr;
    if (key) {
      apart = true;
      for (; *key; key++) add(static_cast<unsigned char>(*key));
      apart = true;
      continue;
    }
    // \ and ~ are keys with settings of their own.
    bool symbol = c < 0x80 ? !(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '\\' && c != '~'
                           : c == 0xa0 || c == 0xb7 || (c >= 0x2000 && c <= 0x206f) || (c >= 0x3000 && c <= 0x303f && c != U'々');
    if (symbol) apart = true;
    else add(c);
  }
  return out;
}

// How well text has the word as typed: 3 is all of it, 2 begins it, 1 begins a word, 0 is within one, -1 lacks it.
// One or two letters are within too many words to count there.
inline int Literal(const std::u32string& word, const Folded& in) {
  int best = -1;
  for (size_t at = in.text.find(word); at != in.text.npos; at = in.text.find(word, at + 1)) {
    int found = at == 0 ? (word.size() == in.text.size() ? 3 : 2) : in.starts[at] ? 1 : 0;
    if (found == 0 && word.size() <= 2 && Latin(word[0])) continue;
    best = std::max(best, found);
  }
  return best;
}

// What the word may differ by: 1 for each character it leaves out, 2 for a wrong, extra or swapped one.
// A Han character says as much as several letters, so fewer of them stand a difference.
inline int Allowance(const std::u32string& word) {
  if (std::all_of(word.begin(), word.end(), [](char32_t c) { return c >= '0' && c <= '9'; })) return 0;
  size_t size = word.size();
  auto letter = [](char32_t c) { return Latin(c) || (c >= 0x3041 && c <= 0x30ff); };  // a kana says little more
  if (std::all_of(word.begin(), word.end(), letter)) return size < 4 ? 0 : size < 8 ? 2 : 4;
  return size < 2 ? 0 : size == 2 ? 1 : size < 5 ? 2 : 4;
}

// The least the word differs by from any stretch of text; past the allowance, -1. Edit distance whose
// first row is free wherever a stretch may start: anywhere in Han, at a word's start in letters.
inline int Difference(const std::u32string& word, const Folded& in) {
  const int allowed = Allowance(word), never = 1000;
  if (allowed == 0) return -1;
  const size_t n = in.text.size();
  std::vector<int> before, last(n + 1), row(n + 1);
  for (size_t j = 0; j <= n; j++) last[j] = !Latin(word[0]) || (j < n && in.starts[j]) ? 0 : never;
  for (size_t i = 1; i <= word.size(); i++) {
    row[0] = last[0] + 2;
    for (size_t j = 1; j <= n; j++) {
      row[j] = std::min({last[j - 1] + (word[i - 1] == in.text[j - 1] ? 0 : 2), last[j] + 2, row[j - 1] + 1});
      if (i > 1 && j > 1 && word[i - 1] == in.text[j - 2] && word[i - 2] == in.text[j - 1]) row[j] = std::min(row[j], before[j - 2] + 2);
    }
    before = last;
    last.swap(row);
  }
  int least = *std::min_element(last.begin(), last.end());
  return least <= allowed ? least : -1;
}

}  // namespace SettingsSearch

// The settings a query means, best first, as their lines' numbers. A line of `settings` is one setting:
// its title, then what else it says (page, group, detail, options), separated by tabs, as the Traditional
// Chinese the interface messages have. Every language of the interface matches, whichever one shows.
inline std::vector<size_t> FindSettings(std::string_view query, std::string_view settings) {
  using namespace SettingsSearch;
  std::vector<std::u32string> words;
  bool apart = true;
  for (size_t i = 0; i < query.size();) {
    size_t from = i;
    NextCodePoint(query, i);
    std::u32string part = Fold(query.substr(from, i - from)).text;  // empty for what separates words
    if (!part.empty()) {
      if (apart) words.emplace_back();
      words.back() += part;
    }
    apart = part.empty();
  }
  if (words.empty()) return {};

  struct Match {
    size_t line;
    int score;
  };
  std::vector<Match> literal, close;
  size_t line = 0;
  while (!settings.empty()) {
    std::string_view rest = settings.substr(0, settings.find('\n'));
    settings.remove_prefix(std::min(settings.size(), rest.size() + 1));
    std::vector<int> best(words.size(), -1), nearest(words.size(), -1);
    for (bool title = true; !rest.empty(); title = false) {
      std::string source(rest.substr(0, rest.find('\t')));
      rest.remove_prefix(std::min(rest.size(), source.size() + 1));
      for (int language = 0; language < 4; language++) {
        const char* shown = Interface::Translate(source.c_str(), language);
        if (language > 0 && shown == source.c_str()) continue;
        Folded text = Fold(shown);
        for (size_t i = 0; i < words.size(); i++) {
          if (int found = Literal(words[i], text); found >= 0) best[i] = std::max(best[i], found + (title ? 20 : 10));
          else if (int off = Difference(words[i], text); off >= 0) nearest[i] = std::max(nearest[i], (title ? 9 : 4) - off);
        }
      }
    }
    int exact = 0, loose = 0;
    bool all = true, any = true;
    for (size_t i = 0; i < words.size(); i++) {
      all = all && best[i] >= 0;
      any = any && std::max(best[i], nearest[i]) >= 0;
      exact += best[i];
      loose += std::max(best[i], nearest[i]);
    }
    if (all) literal.push_back({line, exact});
    else if (any) close.push_back({line, loose});
    line++;
  }
  // A loose match is a guess, worth showing only where nothing has the words as typed.
  std::vector<Match>& found = literal.empty() ? close : literal;
  std::stable_sort(found.begin(), found.end(), [](const Match& a, const Match& b) { return a.score > b.score; });
  std::vector<size_t> lines;
  for (const Match& match : found) lines.push_back(match.line);
  return lines;
}

}  // namespace ProjectKey
