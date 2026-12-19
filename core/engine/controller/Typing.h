// What Controller's source files share about keys and the text they type.
#pragma once

#include <string>

#include "common/Client.h"
#include "engines/IComposer.h"

namespace ProjectKey {

inline std::string Lowercase(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

// The single ASCII character a key types, or 0.
inline char SingleCharacter(const KeyEvent& event) {
  return event.characters.size() == 1 && static_cast<unsigned char>(event.characters[0]) < 128 ? event.characters[0] : 0;
}

// The keys at the end of `run` that are whole Zhuyin syllables, and how many spaces follow them; empty when none are.
inline std::string ZhuyinAtEnd(const IComposer& composer, const std::string& run, size_t* trailingSpaces) {
  size_t spaces = 0;
  while (spaces < run.size() && run[run.size() - 1 - spaces] == ' ') spaces++;
  if (trailingSpaces) *trailingSpaces = spaces;
  // Syllables end at a tone key, or at a space for the first tone (the last may have none); walk back
  // from the end while they are whole.
  std::string body = run.substr(0, run.size() - spaces);
  size_t start = body.size();
  while (start > 0) {
    size_t begin = start - 1;
    while (begin > 0 && body[begin - 1] != ' ' && !composer.isToneKey(body[begin - 1])) begin--;
    if (!composer.isSyllableKeys(body.substr(begin, start - begin))) break;
    start = begin;
  }
  return body.substr(start);
}

// The full-width form of a printable ASCII character: U+FF01 to U+FF5E, and U+3000 for the space.
inline std::string FullWidth(char c) {
  if (c == ' ') return "\xe3\x80\x80";
  char32_t cp = 0xff01 + (c - '!');
  return {static_cast<char>(0xe0 | cp >> 12), static_cast<char>(0x80 | (cp >> 6 & 0x3f)), static_cast<char>(0x80 | (cp & 0x3f))};
}

// 半形標點's form of a mark: the ASCII of U+FF01 to U+FF5E, and . for 。; empty for one without (「 、 —).
inline std::string HalfWidthPunctuation(const std::string& mark) {
  if (mark == "\xe3\x80\x82") return ".";  // 。
  if (mark.size() != 3 || static_cast<unsigned char>(mark[0]) != 0xef) return "";
  char32_t cp = (mark[0] & 0x0f) << 12 | (mark[1] & 0x3f) << 6 | (mark[2] & 0x3f);
  if (cp < 0xff01 || cp > 0xff5e) return "";
  return std::string(1, static_cast<char>('!' + (cp - 0xff01)));
}

}  // namespace ProjectKey
