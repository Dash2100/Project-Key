#include "engines/japanese/JapaneseComposer.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <iterator>
#include <string_view>
#include <unordered_set>

#include "common/Utf8.h"

#ifdef __GLIBC__
#include <malloc.h>
#elif defined(__APPLE__)
#include <malloc/malloc.h>
#endif

namespace ProjectKey {

namespace {

constexpr char kSeparator = '-';
constexpr char kLiteral[] = "_literal_";

double Now() {
  using namespace std::chrono;
  return duration<double>(system_clock::now().time_since_epoch()).count();
}

bool IsHiragana(std::string_view text) {
  std::string value(text);
  bool hiragana = !value.empty();
  for (size_t at = 0; at < value.size();) {
    char32_t c = NextCodePoint(value, at);
    hiragana = hiragana && ((c >= U'ぁ' && c <= U'ゖ') || c == U'ー');
  }
  return hiragana;
}

std::string Join(const std::vector<std::string>& units, size_t count) {
  std::string joined;
  for (size_t i = 0; i < count; i++) joined += units[i];
  return joined;
}

// The Zhuyin that writes a romaji spelling's sounds (shi: ㄒㄧ, tsu: ㄘㄨ, kya: ㄎㄧㄚ, -: ㄦ),
// with ㄒㄧㄚ beside ㄒㄚ for sha and ㄩ beside ㄧㄨ; none for a spelling with other letters.
std::vector<std::string> ZhuyinSpellings(const std::string& romaji) {
  static const std::pair<std::string, const char*> kSounds[] = {
      {"sh", "ㄒ"}, {"ch", "ㄑ"}, {"ts", "ㄘ"}, {"k", "ㄎ"}, {"g", "ㄍ"}, {"s", "ㄙ"}, {"z", "ㄗ"},
      {"t", "ㄊ"},  {"d", "ㄉ"},  {"n", "ㄋ"},  {"h", "ㄏ"}, {"b", "ㄅ"}, {"p", "ㄆ"}, {"m", "ㄇ"},
      {"r", "ㄌ"},  {"f", "ㄈ"},  {"j", "ㄐ"},  {"w", "ㄨ"}, {"y", "ㄧ"}, {"a", "ㄚ"}, {"i", "ㄧ"},
      {"u", "ㄨ"},  {"e", "ㄝ"},  {"o", "ㄛ"},  {"-", "ㄦ"}};
  std::string zhuyin;
  for (size_t at = 0; at < romaji.size();) {
    auto sound = std::find_if(std::begin(kSounds), std::end(kSounds),
                              [&](const auto& s) { return romaji.compare(at, s.first.size(), s.first) == 0; });
    if (sound == std::end(kSounds)) return {};
    zhuyin += sound->second;
    at += sound->first.size();
  }
  std::vector<std::string> spellings{zhuyin};
  constexpr size_t kSymbol = 3;  // bytes
  bool palatal = zhuyin.starts_with("ㄒ") || zhuyin.starts_with("ㄑ") || zhuyin.starts_with("ㄐ");
  if (palatal && zhuyin.size() > kSymbol && zhuyin.compare(kSymbol, kSymbol, "ㄧ") != 0 &&
      zhuyin.compare(kSymbol, kSymbol, "ㄝ") != 0) {
    spellings.push_back(zhuyin.substr(0, kSymbol) + "ㄧ" + zhuyin.substr(kSymbol));
  }
  for (size_t i = 0, count = spellings.size(); i < count; i++) {
    if (size_t at = spellings[i].find("ㄧㄨ"); at != std::string::npos) {
      spellings.push_back(std::string(spellings[i]).replace(at, 2 * kSymbol, "ㄩ"));
    }
  }
  return spellings;
}

// JIS かな on a US keyboard, as Mozc's ibus key_translator has it: what each character types.
constexpr std::pair<char, std::string_view> kKanaKeys[] = {
    {'`', "ろ"},  {'1', "ぬ"}, {'2', "ふ"}, {'3', "あ"}, {'4', "う"}, {'5', "え"}, {'6', "お"}, {'7', "や"},
    {'8', "ゆ"},  {'9', "よ"}, {'0', "わ"}, {'-', "ほ"}, {'=', "へ"}, {'q', "た"}, {'w', "て"}, {'e', "い"},
    {'r', "す"},  {'t', "か"}, {'y', "ん"}, {'u', "な"}, {'i', "に"}, {'o', "ら"}, {'p', "せ"}, {'[', "゛"},
    {']', "゜"},  {'\\', "む"}, {'a', "ち"}, {'s', "と"}, {'d', "し"}, {'f', "は"}, {'g', "き"}, {'h', "く"},
    {'j', "ま"},  {'k', "の"}, {'l', "り"}, {';', "れ"}, {'\'', "け"}, {'z', "つ"}, {'x', "さ"}, {'c', "そ"},
    {'v', "ひ"},  {'b', "こ"}, {'n', "み"}, {'m', "も"}, {',', "ね"}, {'.', "る"}, {'/', "め"}, {'~', "ろ"},
    {'!', "ぬ"},  {'@', "ふ"}, {'#', "ぁ"}, {'$', "ぅ"}, {'%', "ぇ"}, {'^', "ぉ"}, {'&', "ゃ"}, {'*', "ゅ"},
    {'(', "ょ"},  {')', "を"}, {'_', "ー"}, {'+', "へ"}, {'{', "゛"}, {':', "れ"}, {'"', "け"},
};

// The marks after a kana, as Mozc's kana.tsv joins them.
constexpr std::string_view kVoicedKana[][2] = {
    {"う゛", "ゔ"}, {"か゛", "が"}, {"き゛", "ぎ"}, {"く゛", "ぐ"}, {"け゛", "げ"}, {"こ゛", "ご"}, {"さ゛", "ざ"},
    {"し゛", "じ"}, {"す゛", "ず"}, {"せ゛", "ぜ"}, {"そ゛", "ぞ"}, {"た゛", "だ"}, {"ち゛", "ぢ"}, {"つ゛", "づ"},
    {"て゛", "で"}, {"と゛", "ど"}, {"は゛", "ば"}, {"ひ゛", "び"}, {"ふ゛", "ぶ"}, {"へ゛", "べ"}, {"ほ゛", "ぼ"},
    {"は゜", "ぱ"}, {"ひ゜", "ぴ"}, {"ふ゜", "ぷ"}, {"へ゜", "ぺ"}, {"ほ゜", "ぽ"},
};

// Half-width katakana conversion tables for F6-F10.
constexpr std::u32string_view kFullKana =
    U"ァアィイゥウェエォオカキクケコサシスセソタチッツテトナニヌネノハヒフヘホマミムメモャヤュユョヨラリルレロワヲンー。「」、・";
constexpr std::u32string_view kHalfKana = U"ｧｱｨｲｩｳｪｴｫｵｶｷｸｹｺｻｼｽｾｿﾀﾁｯﾂﾃﾄﾅﾆﾇﾈﾉﾊﾋﾌﾍﾎﾏﾐﾑﾒﾓｬﾔｭﾕｮﾖﾗﾘﾙﾚﾛﾜｦﾝｰ｡｢｣､･";
constexpr std::u32string_view kVoiced = U"ガギグゲゴザジズゼゾダヂヅデドバビブベボヴ";
constexpr std::u32string_view kVoicedBase = U"カキクケコサシスセソタチツテトハヒフヘホウ";
constexpr std::u32string_view kSemiVoiced = U"パピプペポ";
constexpr std::u32string_view kSemiVoicedBase = U"ハヒフヘホ";

std::map<std::string, std::string> BuildKanaTable(const Lexicon* mandarinLm, int mode) {
  std::map<std::string, std::string> table;
  if (mode == 3) {
    for (const auto& [key, kana] : kKanaKeys) table.emplace(kana, kana);
    for (const std::string_view kana : {"ぃ", "っ"}) table.emplace(kana, kana);
    for (const auto& voiced : kVoicedKana) table.emplace(voiced[0], voiced[1]);
    return table;
  }
  if (!mandarinLm) return table;
  constexpr size_t kPrefix = sizeof("_kana_") - 1;
  for (std::string_view row : mandarinLm->rowsStartingWith("_kana_")) {
    size_t space = row.find(' '), end = row.find(' ', space + 1);
    if (space == std::string_view::npos || end == std::string_view::npos) continue;
    std::string spelling(row.substr(kPrefix, space - kPrefix));
    std::string_view value = row.substr(space + 1, end - space - 1);
    if (!IsHiragana(value)) continue;
    if (mode == 1) {
      table.emplace(spelling, value);
    } else {
      for (const std::string& zhuyin : ZhuyinSpellings(spelling)) table.emplace(zhuyin, value);
    }
  }
  if (mode != 1) table.emplace("ㄣ", "ん");
  return table;
}

std::string LookupKana(const std::map<std::string, std::string>& table, const std::string& spelling) {
  auto found = table.find(spelling);
  return found == table.end() ? "" : found->second;
}

bool SpellKanaWithTable(const std::map<std::string, std::string>& table,
                        std::vector<std::string>& open, std::string& kana,
                        const std::string& unit) {
  open.push_back(unit);
  while (!open.empty()) {
    std::string spelling = Join(open, open.size());
    auto next = table.upper_bound(spelling);
    if (next != table.end() && next->first.starts_with(spelling)) return true;
    if (std::string whole = LookupKana(table, spelling); !whole.empty()) {
      kana += whole;
      open.clear();
      return true;
    }
    std::string head = LookupKana(table, Join(open, open.size() - 1));
    if (!head.empty()) {
      kana += head;
      open.erase(open.begin(), open.end() - 1);
    } else if (open.size() >= 2 && open[0] == open[1]) {
      kana += "っ";
      open.erase(open.begin());
    } else {
      open.pop_back();
      return false;
    }
  }
  return true;
}

const std::map<std::string, std::string>& CachedRomajiTable(const std::shared_ptr<Lexicon>& mandarinLm) {
  thread_local std::weak_ptr<Lexicon> cachedLm;
  thread_local std::map<std::string, std::string> cachedTable;
  if (!mandarinLm) {
    cachedLm.reset();
    cachedTable.clear();
    return cachedTable;
  }
  if (cachedLm.lock().get() != mandarinLm.get()) {
    cachedTable = BuildKanaTable(mandarinLm.get(), 1);
    cachedLm = mandarinLm;
  }
  return cachedTable;
}

}  // namespace

JapaneseComposer::JapaneseComposer(std::shared_ptr<Lexicon> japaneseLm,
                                   std::shared_ptr<Lexicon> mandarinLm,
                                   std::shared_ptr<const Bigram> bigram,
                                   std::shared_ptr<McBopomofo::UserOverrideModel> userModel,
                                   int japaneseMode,
                                   const Formosa::Mandarin::BopomofoKeyboardLayout* zhuyinLayout)
    : lm_(std::move(japaneseLm)),
      mandarinLm_(std::move(mandarinLm)),
      bigram_(std::move(bigram)),
      userModel_(std::move(userModel)),
      decoder_(lm_, bigram_, userModel_, LatticeDecoder::kContextWeight, LatticeDecoder::kTrigramWeight,
               nullptr, LatticeDecoder::kCharWeight, nullptr),
      japaneseMode_(japaneseMode),
      zhuyinLayout_(zhuyinLayout ? zhuyinLayout : Formosa::Mandarin::BopomofoKeyboardLayout::StandardLayout()),
      grid_(lm_) {
  loadKanaTable();
}

void JapaneseComposer::loadKanaTable() {
  kana_ = BuildKanaTable(mandarinLm_.get(), japaneseMode_);
}

std::optional<std::string> JapaneseComposer::RomajiToKana(const std::shared_ptr<Lexicon>& mandarinLm,
                                                          const std::string& keys) {
  if (keys.size() < 2 || !mandarinLm) return std::nullopt;
  const auto& table = CachedRomajiTable(mandarinLm);
  std::vector<std::string> open;
  std::string kana;
  for (char key : keys) {
    bool letter = (key >= 'a' && key <= 'z') || key == '-' ||
                  (key == '\'' && open == std::vector<std::string>{"n"});
    if (!letter || !SpellKanaWithTable(table, open, kana, std::string(1, key))) return std::nullopt;
  }
  if (open.empty()) return kana;
  std::string end = LookupKana(table, Join(open, open.size()));  // n: ん
  return end.empty() ? std::nullopt : std::optional(kana + end);
}

bool JapaneseComposer::HasJapaneseWords(Lexicon& japaneseLm, const std::string& kana) {
  std::vector<std::string> units;
  for (size_t at = 0; at < kana.size();) {
    size_t start = at;
    NextCodePoint(kana, at);
    units.push_back(kana.substr(start, at - start));
  }
  // Every kana is a word by itself in the lexicon, so a lone one counts only as a particle after a longer word.
  static const std::unordered_set<std::string> kParticles = {
      "は", "が", "を", "に", "で", "と", "も", "の", "へ", "や", "か", "ね", "よ"};
  size_t n = units.size();
  std::vector<char> reached(n + 1), afterWord(n + 1);
  reached[0] = 1;
  for (size_t i = 0; i < n; i++) {
    if (!reached[i]) continue;
    if (afterWord[i] && kParticles.contains(units[i])) reached[i + 1] = 1;
    std::string reading = units[i];
    for (size_t j = i + 1; j < n && j - i < 8; j++) {  // ReadingGrid's longest span
      reading += '-' + units[j];
      if (japaneseLm.hasUnigrams(reading)) reached[j + 1] = afterWord[j + 1] = 1;
    }
  }
  return n >= 2 && reached[n];
}

std::string JapaneseComposer::ConvertKanaText(std::shared_ptr<Lexicon> japaneseLm,
                                              std::shared_ptr<const Bigram> japaneseBigram,
                                              const std::string& kana) {
  JapaneseComposer composer(std::move(japaneseLm), nullptr, std::move(japaneseBigram));
  InsertKana(composer, kana);
  return composer.text();
}

void JapaneseComposer::InsertKana(IComposer& composer, const std::string& kana, std::string letters) {
  for (size_t at = 0; at < kana.size();) {
    size_t start = at;
    NextCodePoint(kana, at);
    std::string one = kana.substr(start, at - start);
    if (composer.insertSymbols(one, letters)) {
      letters.clear();
    } else {
      composer.insertLiteral(one);
    }
  }
}

bool JapaneseComposer::isReadingKey(char key) const {
  return Formosa::Mandarin::BopomofoReadingBuffer(zhuyinLayout_).isValidKey(key);
}

bool JapaneseComposer::isToneKey(char key) const {
  auto components = zhuyinLayout_->keyToComponents(key);
  return components.size() == 1 && Formosa::Mandarin::BopomofoSyllable(components[0]).hasToneMarker();
}

std::string JapaneseComposer::kanaUnit(const KeyEvent& event, char key) const {
  if (japaneseMode_ == 3) {
    bool letter = std::isalpha(static_cast<unsigned char>(key));
    char lower = static_cast<char>(std::tolower(static_cast<unsigned char>(key)));
    if (letter && (event.shift || (key != lower && !event.capsLock))) {
      if (lower == 'e') return "ぃ";
      if (lower == 'z') return "っ";
    }
    auto found = std::find_if(std::begin(kKanaKeys), std::end(kKanaKeys),
                              [&](const auto& k) { return k.first == (letter ? lower : key); });
    return found == std::end(kKanaKeys) ? "" : std::string(found->second);
  }
  if (event.shift) return "";
  if (japaneseMode_ == 1) {
    bool letter = (key >= 'a' && key <= 'z') || key == '-' ||
                  (key == '\'' && romaji_ == std::vector<std::string>{"n"});
    return letter ? std::string(1, key) : "";
  }
  std::vector<Formosa::Mandarin::BPMF::Component> components = zhuyinLayout_->keyToComponents(key);
  return components.empty() ? "" : Formosa::Mandarin::BPMF(components[0]).composedString();
}

std::string JapaneseComposer::kanaOf(const std::string& spelling) const {
  return LookupKana(kana_, spelling);
}

void JapaneseComposer::insertKanaInternal(const std::string& kana, std::string letters) {
  for (size_t at = 0; at < kana.size();) {
    size_t start = at;
    NextCodePoint(kana, at);
    std::string one = kana.substr(start, at - start);
    if (lm_ && lm_->hasUnigrams(one)) {
      insertReading(one, letters);
      letters.clear();
    } else {
      insertReading(kLiteral + one);
    }
  }
}

void JapaneseComposer::putKana(size_t units, const std::string& kana) {
  for (size_t i = 0; i < romaji_.size(); i++) deleteReadingBeforeCursor();
  insertKanaInternal(kana, japaneseMode_ == 1 ? Join(romaji_, units) : "");
  romaji_.erase(romaji_.begin(), romaji_.begin() + units);
  for (const std::string& unit : romaji_) insertReading(kLiteral + unit);
  undoableChoices_.clear();
  walk();
}

void JapaneseComposer::typeKana(const std::string& unit) {
  if (isEmpty()) romaji_.clear();
  std::vector<std::string> open = romaji_;
  std::string kana;
  std::string typed = Join(romaji_, romaji_.size()) + unit, kept;
  while (!SpellKanaWithTable(kana_, open, kana, unit)) {
    std::string first = open.empty() ? unit : open.front();
    kana += first;
    kept += first;
    if (open.empty()) break;
    open.erase(open.begin());
  }
  for (size_t i = 0; i < romaji_.size(); i++) deleteReadingBeforeCursor();
  std::string letters = japaneseMode_ == 1
                            ? typed.substr(kept.size(), typed.size() - kept.size() - Join(open, open.size()).size())
                            : "";
  insertKanaInternal(kana, letters);
  for (const std::string& rest : open) insertReading(kLiteral + rest);
  romaji_ = std::move(open);
  undoableChoices_.clear();
  walk();
}

bool JapaneseComposer::typeModeKey(const KeyEvent& event, char asciiKey) {
  std::string unit = kanaUnit(event, asciiKey);
  if (unit.empty()) return false;
  typeKana(unit);
  return true;
}

void JapaneseComposer::flushPendingInput() {
  if (isEmpty()) romaji_.clear();
  if (romaji_.empty()) return;
  if (std::string kana = kanaOf(Join(romaji_, romaji_.size())); !kana.empty()) {
    putKana(romaji_.size(), kana);
  }
  romaji_.clear();
}

bool JapaneseComposer::supportsKanaForm(Key key) const {
  return key >= Key::kF6 && key <= Key::kF10 && (japaneseMode_ == 1 || key < Key::kF9);
}

std::string JapaneseComposer::convertKanaForm(Key key) const {
  std::u32string out;
  for (const Segment& segment : segments_) {
    std::string part;
    if (key == Key::kF9 || key == Key::kF10) {
      for (size_t i = segment.start; i < segment.start + segment.length; i++) part += typedLetters(i);
    } else if (!segment.reading.empty() && segment.reading[0] != '_') {
      std::copy_if(segment.reading.begin(), segment.reading.end(), std::back_inserter(part),
                   [](char c) { return c != '-'; });
    }
    if (part.empty()) part = segment.text;
    for (size_t at = 0; at < part.size();) {
      char32_t c = NextCodePoint(part, at);
      bool hiragana = c >= U'ぁ' && c <= U'ゖ';
      bool katakana = c >= U'ァ' && c <= U'ヶ';
      if (key == Key::kF6 && katakana) c -= 0x60;
      if ((key == Key::kF7 || key == Key::kF8) && hiragana) c += 0x60;
      if (key == Key::kF8) {
        if (size_t i = kVoiced.find(c); i != std::u32string_view::npos) {
          c = kVoicedBase[i];
          out += kHalfKana[kFullKana.find(c)];
          c = U'ﾞ';
        } else if (size_t j = kSemiVoiced.find(c); j != std::u32string_view::npos) {
          out += kHalfKana[kFullKana.find(kSemiVoicedBase[j])];
          c = U'ﾟ';
        } else if (size_t k = kFullKana.find(c); k != std::u32string_view::npos) {
          c = kHalfKana[k];
        }
      }
      if (key == Key::kF9 && c > U' ' && c < 0x7f) c += 0xfee0;
      out += c;
    }
  }
  std::string utf8;
  for (char32_t c : out) {
    if (c < 0x80) {
      utf8 += static_cast<char>(c);
    } else if (c < 0x800) {
      utf8 += {static_cast<char>(0xc0 | c >> 6), static_cast<char>(0x80 | (c & 0x3f))};
    } else if (c < 0x10000) {
      utf8 += {static_cast<char>(0xe0 | c >> 12), static_cast<char>(0x80 | (c >> 6 & 0x3f)),
               static_cast<char>(0x80 | (c & 0x3f))};
    } else {
      utf8 += {static_cast<char>(0xf0 | c >> 18), static_cast<char>(0x80 | (c >> 12 & 0x3f)),
               static_cast<char>(0x80 | (c >> 6 & 0x3f)), static_cast<char>(0x80 | (c & 0x3f))};
    }
  }
  return utf8;
}

char JapaneseComposer::mapPunctuationKey(char key) const {
  if (japaneseMode_ != 3) return key;
  switch (key) {
    case '<': return ',';
    case '>': return '.';
    case '?': return '/';
    case '}': return '[';
    case '|': return ']';
    default: return key;
  }
}

std::string JapaneseComposer::punctuationReading(char key, bool control) const {
  if (!lm_) return "";
  if (control && key != '?' && key != ':') {
    std::string reading = "_ctrl_punctuation_" + std::string(1, key);
    return lm_->hasUnigrams(reading) ? reading : "";
  }
  for (const std::string& prefix :
       {"_punctuation_" + zhuyinLayout_->name() + "_", std::string("_punctuation_")}) {
    if (lm_->hasUnigrams(prefix + std::string(1, key))) return prefix + std::string(1, key);
  }
  return "";
}

bool JapaneseComposer::insertPunctuation(char key, bool control) {
  std::string reading = punctuationReading(key, control);
  return !reading.empty() && insertSymbols(reading);
}

bool JapaneseComposer::insertLiteral(const std::string& text) {
  return insertSymbols(kLiteral + text);
}

bool JapaneseComposer::insertSymbols(const std::string& reading, const std::string& letters) {
  if (!lm_ || !lm_->hasUnigrams(reading)) return false;
  insertReading(reading, letters);
  undoableChoices_.clear();
  walk();
  return true;
}

bool JapaneseComposer::insertReading(const std::string& reading, const std::string& letters) {
  size_t at = grid_.cursor();
  if (!grid_.insertReading(reading)) return false;
  typed_.insert(typed_.begin() + at, letters);
  return true;
}

void JapaneseComposer::deleteReadingBeforeCursor() {
  size_t at = grid_.cursor();
  if (grid_.deleteReadingBeforeCursor() && at > 0 && at <= typed_.size()) {
    typed_.erase(typed_.begin() + at - 1);
  }
}

bool JapaneseComposer::deleteReadingAfterCursor() {
  size_t at = grid_.cursor();
  if (!grid_.deleteReadingAfterCursor()) return false;
  if (at < typed_.size()) typed_.erase(typed_.begin() + at);
  return true;
}

bool JapaneseComposer::backspace() {
  if (grid_.length() == 0) return false;
  if (!romaji_.empty()) romaji_.pop_back();
  deleteReadingBeforeCursor();
  walk();
  return true;
}

bool JapaneseComposer::deleteForward() {
  if (!deleteReadingAfterCursor()) return false;
  walk();
  return true;
}

size_t JapaneseComposer::overflow(size_t limit) const {
  size_t count = 0;
  for (size_t i = 0; i + 1 < segments_.size() && grid_.length() - count > limit; i++) {
    count = segments_[i].start + segments_[i].length;
  }
  return count;
}

std::string JapaneseComposer::popFront(size_t count) {
  std::string out;
  for (const Segment& segment : segments_) {
    if (segment.start < count) out += segment.text;
  }
  size_t cursor = grid_.cursor();
  grid_.setCursor(count);
  while (grid_.cursor() > 0) deleteReadingBeforeCursor();
  grid_.setCursor(cursor - count);
  undoableChoices_.clear();
  setTextBefore(decoder_.hanBefore() + out);
  walk();
  return out;
}

std::optional<size_t> JapaneseComposer::undoChoice() {
  if (undoableChoices_.empty()) return std::nullopt;
  Choice choice = std::move(undoableChoices_.back());
  undoableChoices_.pop_back();
  auto word = std::find_if(segments_.begin(), segments_.end(), [&](const Segment& segment) {
    return segment.chosen && segment.start == choice.start && segment.length == choice.length;
  });
  if (word == segments_.end()) return std::nullopt;
  size_t cursor = grid_.cursor();
  grid_.setCursor(choice.start + choice.length);
  for (size_t i = 0; i < choice.length; i++) deleteReadingBeforeCursor();
  for (size_t i = 0; i < choice.readings.size(); i++) insertReading(choice.readings[i], choice.letters[i]);
  if (cursor >= choice.start + choice.length) cursor = cursor - choice.length + choice.readings.size();
  grid_.setCursor(std::min(cursor, grid_.length()));
  walk();
  return choice.start;
}

void JapaneseComposer::setCursor(size_t cursor) {
  grid_.setCursor(std::min(cursor, grid_.length()));
}

void JapaneseComposer::setTextBefore(const std::string& text) {
  decoder_.setTextBefore(text);
  walk();
}

void JapaneseComposer::setUserChoices(std::shared_ptr<UserChoices> userChoices) {
  userChoices_ = std::move(userChoices);
  decoder_.setUserChoices(userChoices_);
  walk();
}

void JapaneseComposer::clear() {
  romaji_.clear();
  undoableChoices_.clear();
  grid_.clear();
  typed_.clear();
  segments_.clear();
  segmentWords_.clear();
  if (bigram_) bigram_->releasePages();
  if (lm_) lm_->releasePages();
  FileReads::DropCache();
  decoder_.clearMemory();
#ifdef __GLIBC__
  malloc_trim(0);
#elif defined(__APPLE__)
  malloc_zone_pressure_relief(nullptr, 0);
#endif
}

std::string JapaneseComposer::text() const {
  std::string result;
  for (const Segment& segment : segments_) result += segment.text;
  return result;
}

std::optional<std::pair<std::string, std::string>> JapaneseComposer::wordIn(size_t from, size_t to) const {
  const std::vector<std::string>& readings = grid_.readings();
  if (from >= to || to > readings.size()) return std::nullopt;
  for (size_t i = from; i < to; i++) {
    if (readings[i][0] == '_') return std::nullopt;
  }
  const std::string& separator = grid_.readingSeparator();
  std::string word, reading;
  for (const Segment& segment : segments_) {
    if (segment.start + segment.length <= from || segment.start >= to) continue;
    std::string typed;
    for (size_t i = segment.start; i < segment.start + segment.length; i++) {
      typed += (i > segment.start ? separator : "") + readings[i];
    }
    if (typed.empty()) return std::nullopt;
    std::vector<std::string> syllables;
    for (size_t at = 0;;) {
      size_t end = typed.find(separator, at);
      syllables.push_back(typed.substr(at, end - at));
      if (end == std::string::npos) break;
      at = end + separator.size();
    }
    if (syllables.size() != segment.length) return std::nullopt;
    // Japanese words do not map one character per kana (漢字 = か-ん-じ), so whole-segment selection takes the whole word.
    if (segment.start >= from && segment.start + segment.length <= to) {
      word += segment.text;
      reading += (reading.empty() ? "" : separator) + typed;
      continue;
    }
    std::vector<size_t> starts;
    for (size_t at = 0; at < segment.text.size();) {
      starts.push_back(at);
      NextCodePoint(segment.text, at);
    }
    starts.push_back(segment.text.size());
    if (starts.size() - 1 != segment.length) return std::nullopt;
    size_t first = std::max(from, segment.start) - segment.start;
    size_t last = std::min(to, segment.start + segment.length) - segment.start;
    word += segment.text.substr(starts[first], starts[last] - starts[first]);
    for (size_t i = first; i < last; i++) reading += (reading.empty() ? "" : separator) + syllables[i];
  }
  return std::make_pair(word, reading);
}

std::optional<Segment> JapaneseComposer::segmentFrom(size_t start) const {
  for (const Segment& segment : segments_) {
    if (segment.start == start) return segment;
  }
  return std::nullopt;
}

std::vector<std::pair<size_t, Formosa::Gramambular2::ReadingGrid::Candidate>> JapaneseComposer::choices(
    const Segment& segment, bool fromEnd) {
  using Formosa::Gramambular2::ReadingGrid;
  std::vector<std::pair<size_t, ReadingGrid::Candidate>> found;
  const std::vector<std::string>& readings = grid_.readings();
  auto add = [&](size_t from, size_t to, const ReadingGrid::Candidate* skip = nullptr) {
    std::string typed = readings[from];
    for (size_t i = from + 1; i < to; i++) typed += grid_.readingSeparator() + readings[i];
    std::vector<ReadingGrid::Candidate> at = grid_.candidatesAt(from);
    if (from == segment.start && to == segment.start + segment.length) {
      auto ordered = std::find_if(segments_.begin(), segments_.end(),
                                  [&](const Segment& s) { return s.start == segment.start; });
      if (ordered != segments_.end()) {
        const std::vector<std::string>& words = segmentWords_[ordered - segments_.begin()];
        for (const std::string& value : words) {
          for (const ReadingGrid::Candidate& candidate : at) {
            if (candidate.reading == typed && candidate.value == value &&
                !(skip && candidate.value == skip->value && candidate.reading == skip->reading)) {
              found.emplace_back(from, candidate);
              break;
            }
          }
        }
      }
    }
    for (const ReadingGrid::Candidate& candidate : at) {
      if (candidate.reading == typed &&
          !(skip && candidate.value == skip->value && candidate.reading == skip->reading)) {
        found.emplace_back(from, candidate);
      }
    }
  };
  size_t end = segment.start + segment.length;
  const std::vector<ReadingGrid::Span>& spans = grid_.spans();
  const auto node = segment.start < spans.size() ? spans[segment.start].nodeOf(segment.length) : nullptr;
  if (!fromEnd) {
    size_t maxEnd = std::min(readings.size(), segment.start + ReadingGrid::kMaximumSpanLength);
    bool leadChosen = end < maxEnd && !segment.text.empty() && !segment.reading.empty() &&
                      segment.reading[0] != '_' && !(node && node->isOverridden());
    std::optional<ReadingGrid::Candidate> chosen;
    if (leadChosen) {
      std::string typed = readings[segment.start];
      for (size_t i = segment.start + 1; i < end; i++) typed += grid_.readingSeparator() + readings[i];
      for (const ReadingGrid::Candidate& candidate : grid_.candidatesAt(segment.start)) {
        if (candidate.reading == typed && candidate.value == segment.text) {
          chosen.emplace(candidate);
          found.emplace_back(segment.start, candidate);
          break;
        }
      }
    }
    for (size_t to = maxEnd; to > end; to--) add(segment.start, to);
    for (size_t to = end; to > segment.start; to--) {
      add(segment.start, to, to == end && chosen ? &*chosen : nullptr);
    }
    return found;
  }
  size_t longest = end > ReadingGrid::kMaximumSpanLength ? end - ReadingGrid::kMaximumSpanLength : 0;
  bool leadChosen = longest < segment.start && !segment.text.empty() && !segment.reading.empty() &&
                    segment.reading[0] != '_' && !(node && node->isOverridden());
  std::optional<ReadingGrid::Candidate> chosen;
  if (leadChosen) {
    std::string typed = readings[segment.start];
    for (size_t i = segment.start + 1; i < end; i++) typed += grid_.readingSeparator() + readings[i];
    for (const ReadingGrid::Candidate& candidate : grid_.candidatesAt(segment.start)) {
      if (candidate.reading == typed && candidate.value == segment.text) {
        chosen.emplace(candidate);
        found.emplace_back(segment.start, candidate);
        break;
      }
    }
  }
  for (size_t from = longest; from < segment.start; from++) add(from, end);
  for (size_t from = segment.start; from < end; from++) {
    add(from, end, from == segment.start && chosen ? &*chosen : nullptr);
  }
  return found;
}

std::vector<std::string> JapaneseComposer::candidates(const Segment& segment, bool fromEnd) {
  std::vector<std::string> values;
  std::unordered_set<std::string> seen;
  for (const auto& [at, candidate] : choices(segment, fromEnd)) {
    if (seen.insert(candidate.value).second) values.push_back(candidate.value);
  }
  return values;
}

std::string JapaneseComposer::readingOf(const Segment& segment, const std::string& value, bool fromEnd) {
  for (const auto& [start, candidate] : choices(segment, fromEnd)) {
    if (candidate.value == value) return candidate.reading;
  }
  return "";
}

void JapaneseComposer::reloadWords() {
  std::vector<std::string> readings = grid_.readings();
  size_t cursor = grid_.cursor();
  grid_ = Formosa::Gramambular2::ReadingGrid(lm_);
  std::vector<std::string> typed = std::move(typed_);
  typed_.clear();
  size_t kept = 0;
  for (size_t i = 0; i < readings.size(); i++) {
    if (insertReading(readings[i], typed[i]) && i < cursor) kept++;
  }
  grid_.setCursor(kept);
  walk();
}

bool JapaneseComposer::forgetLearnedWord(const Segment& segment, const std::string& value, bool fromEnd) {
  if (!userChoices_) return false;
  std::string reading = readingOf(segment, value, fromEnd);
  if (reading.empty()) reading = segment.reading;
  if (!userChoices_->forget(reading, value)) return false;
  walk();
  return true;
}

bool JapaneseComposer::choose(const Segment& segment, const std::string& value, bool fromEnd) {
  std::string displaced = segment.text;
  for (const auto& [start, candidate] : choices(segment, fromEnd)) {
    if (candidate.value != value) continue;
    size_t length = std::count(candidate.reading.begin(), candidate.reading.end(), kSeparator) + 1;
    Choice undo{start, length, {}, {}};
    for (size_t i = start; i < start + length; i++) {
      undo.readings.push_back(grid_.readings()[i]);
      undo.letters.push_back(typedLetters(i));
    }
    if (grid_.overrideCandidate(start, candidate)) {
      undoableChoices_.push_back(std::move(undo));
      walk();
      std::string previousReading, previousValue, hanContext = decoder_.hanBefore();
      for (const Segment& before : segments_) {
        if (before.start + before.length <= start) hanContext += before.text;
        if (before.start + before.length == start) {
          previousReading = before.reading;
          previousValue = before.text;
        }
      }
      if (!candidate.reading.empty() && candidate.reading[0] == '_') return true;
      bool isDefaultPick = (start == segment.start && length == segment.length && value == displaced);
      if (isDefaultPick) return true;
      if (userModel_) {
        userModel_->observe(LatticeDecoder::UserKey(previousReading, previousValue, candidate.reading), value, Now());
      }
      if (userChoices_) {
        const auto& gridR = grid_.readings();
        std::string nextSyl = (start + length < gridR.size()) ? gridR[start + length] : "";
        userChoices_->observe(hanContext, nextSyl, candidate.reading, value, displaced);
      }
      return true;
    }
  }
  return false;
}

void JapaneseComposer::walk() {
  if (lm_) lm_->releasePages();
  segments_.clear();
  segmentWords_.clear();
  const size_t length = grid_.length();
  if (length == 0) return;

  Lattice lattice;
  lattice.length = length;
  lattice.unitReadings = grid_.readings();
  lattice.allowSandhi = false;
  lattice.allowPickExtension = true;
  lattice.markDoubtful = true;

  const std::vector<Formosa::Gramambular2::ReadingGrid::Span>& spans = grid_.spans();
  for (size_t at = 0; at < length; at++) {
    for (size_t spanLen = 1; spanLen <= spans[at].maxLength(); spanLen++) {
      auto node = spans[at].nodeOf(spanLen);
      if (!node || node->unigrams().empty()) continue;

      LatticeNode lnode;
      lnode.start = at;
      lnode.length = spanLen;
      lnode.unitCount = spanLen;
      lnode.reading = node->reading();
      lnode.punctuation = !lnode.reading.empty() && lnode.reading[0] == '_';
      lnode.overridden = node->isOverridden();
      if (lnode.overridden) {
        lnode.overrideValue = node->value();
        lnode.overrideScore = node->score();
      }
      lnode.unigramsRef = &node->unigrams();
      lattice.nodes.push_back(std::move(lnode));
    }
  }

  DecodeResult decoded = decoder_.decode(lattice);
  segments_ = std::move(decoded.segments);
  segmentWords_ = std::move(decoded.segmentWords);
}

}  // namespace ProjectKey
