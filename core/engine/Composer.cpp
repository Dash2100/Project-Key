#include "Composer.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>

#include <sys/mman.h>
#ifdef __GLIBC__
#include <malloc.h>  // malloc_trim
#elif defined(__APPLE__)
#include <malloc/malloc.h>  // malloc_zone_pressure_relief
#endif

#include "InputMacro.h"
#include "PinyinComposer.h"
#include "PinyinIndex.h"
#include "Utf8.h"

namespace ProjectKey {

using Formosa::Gramambular2::LanguageModel;
using Formosa::Gramambular2::ReadingGrid;
using Formosa::Mandarin::BopomofoKeyboardLayout;
using Formosa::Mandarin::BopomofoSyllable;

namespace {
constexpr double kReadingFloorScore = -6.5;       // McBopomofo's rare-reading floor is -6.8
constexpr double kReadingDeadzone = -1.5;         // protect co-primary Taiwan readings (e.g. 和 ㄏㄜˊ/ㄏㄢˋ)
constexpr double kReadingMassWeight = 0.5;
// A reading at the floor is rare (Lexicon::readingPrior) when the words with it weigh this much less (log10) than
// those of the character's commonest: 說 read ㄕㄨㄟˋ -1.9 and 樂 read ㄧㄠˋ -2.4, 著 read ㄓㄠˊ -0.8, 長 read ㄓㄤˇ 0.
constexpr double kRareMassRatio = -1.5;

bool IsSandhiExemptReading(std::string_view reading, std::string_view word) {
  return (word == "一" && (reading == "ㄧˊ" || reading == "ㄧˋ")) || (word == "不" && reading == "ㄅㄨˊ");
}

std::string_view StripToneMarker(std::string_view syllable) {
  for (std::string_view tone : {"ˊ", "ˇ", "ˋ", "˙"}) {
    if (syllable.ends_with(tone)) return syllable.substr(0, syllable.size() - tone.size());
  }
  return syllable;
}

double Now() {
  return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

// The user model's key: the word before (empty at the start) and the reading.
std::string UserKey(const std::string& previousReading, const std::string& previousValue, const std::string& reading) {
  return (previousReading.empty() ? "" : "(" + previousReading + "," + previousValue + ")") + "|" + reading;
}
constexpr char kSeparator = '-';  // ReadingGrid's default

// Sounds some speakers do not tell apart: 翹舌 (ㄓㄗ, ㄔㄘ, ㄕㄙ) and 前後鼻音 (ㄣㄥ, ㄢㄤ).
// A word that needs one swapped is offered, below the words of the sound as typed.
constexpr double kFuzzyPenalty = 1.5;  // log10: the sound as typed is about 30 times likelier
constexpr size_t kMaxFuzzyReadings = 16;
// 簡拼's split of a whole syllable (TonelessModel::initialSplits): the syllable as typed is likelier.
constexpr double kInitialSplitPenalty = 1.5;
constexpr std::pair<std::string_view, std::string_view> kFuzzyInitials[] = {{"ㄓ", "ㄗ"}, {"ㄔ", "ㄘ"}, {"ㄕ", "ㄙ"}};
constexpr std::pair<std::string_view, std::string_view> kFuzzyFinals[] = {{"ㄣ", "ㄥ"}, {"ㄢ", "ㄤ"}};

// A syllable, with each swap made or not, tone (or kAnyTone) kept.
std::vector<std::string> FuzzySyllables(const std::string& syllable) {
  size_t cut = syllable.size();
  for (const std::string_view tone : {"ˊ", "ˇ", "ˋ", "˙", "*"}) {
    if (syllable.ends_with(tone)) cut -= tone.size();
  }
  std::string tail = syllable.substr(cut);
  std::vector<std::string> alternatives{syllable.substr(0, cut)};
  for (const auto& [a, b] : kFuzzyInitials) {
    for (size_t i = 0, n = alternatives.size(); i < n; i++) {
      std::string_view from = alternatives[i].starts_with(a) ? a : alternatives[i].starts_with(b) ? b : "";
      if (!from.empty()) alternatives.push_back(std::string(from == a ? b : a) + alternatives[i].substr(from.size()));
    }
  }
  for (const auto& [a, b] : kFuzzyFinals) {
    for (size_t i = 0, n = alternatives.size(); i < n; i++) {
      std::string_view from = alternatives[i].ends_with(a) ? a : alternatives[i].ends_with(b) ? b : "";
      if (!from.empty()) alternatives.push_back(alternatives[i].substr(0, alternatives[i].size() - from.size()) + std::string(from == a ? b : a));
    }
  }
  for (std::string& alternative : alternatives) alternative += tail;
  return alternatives;
}

// The grid reading with some of its syllables swapped for their near sounds, not itself. None
// when there are more than kMaxFuzzyReadings of them: a long run of such syllables is no word.
std::vector<std::string> FuzzyReadings(const std::string& reading) {
  std::vector<std::vector<std::string>> syllables;
  size_t count = 1;
  for (size_t start = 0;;) {
    size_t end = reading.find(kSeparator, start);
    syllables.push_back(FuzzySyllables(reading.substr(start, end - start)));
    count *= syllables.back().size();
    if (end == std::string::npos) break;
    start = end + 1;
  }
  if (count == 1 || count > kMaxFuzzyReadings) return {};
  std::vector<std::string> readings{""};
  for (size_t i = 0; i < syllables.size(); i++) {
    std::vector<std::string> next;
    for (const std::string& prefix : readings) {
      for (const std::string& syllable : syllables[i]) next.push_back(i ? prefix + kSeparator + syllable : syllable);
    }
    readings = std::move(next);
  }
  readings.erase(readings.begin());  // the first is the reading as typed
  return readings;
}

// The readings a grid reading with Reading::kOr in it stands for, each syllable's alternatives with
// its tone (ㄐㄧㄥ/ㄑㄧㄥ* for ㄐㄧㄥ* and ㄑㄧㄥ*); only the first kMaxAlternatives of them.
constexpr size_t kMaxAlternatives = 64;
std::vector<std::string> Alternatives(const std::string& reading) {
  std::vector<std::string> readings{""};
  for (size_t start = 0;;) {
    size_t end = reading.find(kSeparator, start);
    std::string syllable = reading.substr(start, end - start);
    // The tone (or kAnyTone) follows the last alternative and is all of theirs.
    size_t tail = syllable.size();
    if (tail > 0 && syllable[tail - 1] == Composer::kAnyTone) {
      tail -= syllable.ends_with(Reading::kInitialSuffix) ? 2 : 1;
    } else if (tail >= 2 && static_cast<unsigned char>(syllable[tail - 2]) == 0xcb) {
      tail -= 2;  // ˊ ˇ ˋ ˙ (U+02C7 to U+02D9) are two bytes, 0xcb first
    }
    std::string tone = syllable.substr(tail);
    std::vector<std::string> next;
    for (size_t from = 0; from <= tail;) {
      size_t to = std::min(syllable.find(Reading::kOr, from), tail);
      for (const std::string& prefix : readings) {
        if (next.size() < kMaxAlternatives) next.push_back(prefix + (start ? std::string(1, kSeparator) : "") + syllable.substr(from, to - from) + tone);
      }
      from = to + 1;
    }
    readings = std::move(next);
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return readings;
}

// The dictionary, reading a syllable that ends in Composer::kAnyTone as any of its tones,
// and a lone Zhuyin symbol as a prefix when abbreviated. Romanized initials carry a second
// wildcard so that r (ㄖ**) and the complete ri (ㄖ*) have distinct grid and cache keys.
class TonelessModel : public LanguageModel {
 public:
  TonelessModel(std::shared_ptr<Lexicon> lm, bool abbreviated, bool fuzzy, Romanization romanization)
      : lm_(std::move(lm)), abbreviated_(abbreviated), fuzzy_(fuzzy), romanized_(romanization != Romanization::kNone), romanization_(romanization) {}

  std::vector<Unigram> getUnigrams(const std::string& reading) override {
    // A symbol's reading is never split: _punctuation_/ is the / key's, not either of two.
    if (IsSpelledEither(reading)) return either(reading);
    if (!fuzzy_ || reading.empty() || reading[0] == '_') return lookup(reading);
    auto cached = fuzzyCache_.find(reading);
    if (cached != fuzzyCache_.end()) return cached->second;
    std::vector<Unigram> unigrams = lookup(reading);
    std::unordered_set<std::string> values;
    for (const Unigram& unigram : unigrams) values.insert(unigram.value());
    for (const std::string& variant : FuzzyReadings(reading)) {
      for (const Unigram& unigram : lookup(variant)) {
        if (values.insert(unigram.value()).second) unigrams.emplace_back(unigram.value(), unigram.score() - kFuzzyPenalty, unigram.rawValue());
      }
    }
    std::stable_sort(unigrams.begin(), unigrams.end(), [](const Unigram& a, const Unigram& b) { return a.score() > b.score(); });
    if (fuzzyCache_.size() >= kCacheSize) fuzzyCache_.clear();
    if (std::any_of(unigrams.begin(), unigrams.end(), IsMacro)) macroReadings_.push_back(reading);
    return fuzzyCache_.emplace(reading, std::move(unigrams)).first->second;
  }

  void setUserChoices(std::shared_ptr<UserChoices> choices) {
    userChoices_ = std::move(choices);
    fuzzyCache_.clear();
    cache_.clear();
    matchCache_.clear();
  }

  std::vector<Unigram> lookup(const std::string& reading) {
    // Punctuation readings such as _punctuation_* are not syllables.
    if (reading.find(Composer::kAnyTone) == std::string::npos || reading[0] == '_') {
      std::vector<Unigram> unigrams = lm_->getUnigrams(reading);
      if (userChoices_ && !reading.empty() && reading[0] != '_') {
        constexpr double kLearnedNewWordScore = -1.0;
        std::vector<std::string> learnedWords = userChoices_->newWordsFor(reading);
        for (auto it = learnedWords.rbegin(); it != learnedWords.rend(); ++it) {
          bool exists = std::any_of(unigrams.begin(), unigrams.end(), [&](const Unigram& u) { return u.value() == *it; });
          if (!exists) unigrams.emplace(unigrams.begin(), *it, kLearnedNewWordScore);
        }
      }
      return unigrams;
    }
    auto cached = cache_.find(reading);
    if (cached != cache_.end()) return cached->second;
    std::vector<Unigram> unigrams;
    std::unordered_set<std::string> values;
    for (const auto& [key, unigram] : matches(reading)) {
      if (values.insert(unigram.value()).second) unigrams.push_back(unigram);  // the best, as matches() comes best first
    }
    // 簡拼: a syllable typed whole without a tone, with more of the word after it, also stands for a shorter one
    // and the next one's initial (bangs: ban g s for 辦公室, as well as bang s for 幫手), below it as typed.
    size_t asTyped = unigrams.size();
    for (const auto& split : initialSplits(reading)) {
      for (const auto& [key, unigram] : matches(split.reading)) {
        if (!values.insert(unigram.value()).second) continue;
        unigrams.emplace_back(unigram.value(), unigram.score() - kInitialSplitPenalty, unigram.rawValue());
        if (IsMacro(unigram)) macroReadings_.push_back(reading);
      }
    }
    if (unigrams.size() > asTyped) {
      std::stable_sort(unigrams.begin(), unigrams.end(), [](const Unigram& a, const Unigram& b) { return a.score() > b.score(); });
    }
    if (cache_.size() >= kCacheSize) cache_.clear();
    return cache_.emplace(reading, std::move(unigrams)).first->second;
  }

  // The words of every reading a reading with Reading::kOr in it stands for, best first.
  std::vector<Unigram> either(const std::string& reading) {
    auto cached = cache_.find(reading);
    if (cached != cache_.end()) return cached->second;
    std::vector<Unigram> unigrams;
    for (const std::string& alternative : Alternatives(reading)) {
      for (Unigram& unigram : getUnigrams(alternative)) unigrams.push_back(std::move(unigram));
    }
    std::stable_sort(unigrams.begin(), unigrams.end(), [](const Unigram& a, const Unigram& b) { return a.score() > b.score(); });
    std::unordered_set<std::string> values;
    std::erase_if(unigrams, [&](const Unigram& unigram) { return !values.insert(unigram.value()).second; });
    if (cache_.size() >= kCacheSize) cache_.clear();
    return cache_.emplace(reading, std::move(unigrams)).first->second;
  }

  // Every dictionary word that a reading with kAnyTone in it matches, with the word's own
  // reading, best first.
  const std::vector<std::pair<std::string, Unigram>>& matches(const std::string& reading) {
    auto cached = matchCache_.find(reading);
    if (cached != matchCache_.end()) return cached->second;
    if (reading.find(Reading::kOr) != std::string::npos) {
      std::vector<std::pair<std::string, Unigram>> found;
      for (const std::string& alternative : Alternatives(reading)) {
        const auto& own = matches(alternative);
        found.insert(found.end(), own.begin(), own.end());
      }
      std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.second.score() > b.second.score(); });
      if (matchCache_.size() >= kCacheSize) matchCache_.clear();
      return matchCache_.emplace(reading, std::move(found)).first->second;
    }
    std::vector<Typed> typed;
    for (size_t start = 0;;) {
      size_t end = reading.find(kSeparator, start);
      typed.push_back(Typed::Of(reading.substr(start, end - start), abbreviated_, romanized_));
      if (end == std::string::npos) break;
      start = end + 1;
    }
    std::vector<std::pair<std::string, Unigram>> found;
    std::string_view previous;
    // Every match starts with what was typed before the first kAnyTone; a reading's rows are adjacent.
    for (std::string_view row : lm_->rowsStartingWith(reading.substr(0, reading.find(Composer::kAnyTone)))) {
      std::string_view key = row.substr(0, row.find(' '));
      if (key == previous) continue;
      previous = key;
      if (!Matches(typed, key)) continue;
      std::string toned(key);
      for (Unigram& unigram : lm_->getUnigrams(toned)) {
        // The dictionary also lists each lone symbol as itself (ㄉ for ㄉ), which is no syllable;
        // the candidates offer the Zhuyin anyway.
        if (unigram.value() != toned) found.emplace_back(toned, std::move(unigram));
      }
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.second.score() > b.second.score(); });
    if (matchCache_.size() >= kCacheSize) matchCache_.clear();
    if (std::any_of(found.begin(), found.end(), [](const auto& match) { return IsMacro(match.second); })) macroReadings_.push_back(reading);
    return matchCache_.emplace(reading, std::move(found)).first->second;
  }

  bool hasUnigrams(const std::string& reading) override {
    if (!fuzzy_ && reading.find(Composer::kAnyTone) == std::string::npos && !IsSpelledEither(reading)) {
      if (lm_->hasUnigrams(reading)) return true;
      return userChoices_ && !reading.empty() && reading[0] != '_' && !userChoices_->newWordsFor(reading).empty();
    }
    return !getUnigrams(reading).empty();
  }

  // `reading` with one of its syllables but the last split as Reading::InitialSplits splits it (ㄅㄤ*-ㄙ* as
  // ㄅㄢ*-ㄍ*-ㄙ*): only a whole syllable typed without a tone, which the letters after it ended; 簡拼 only.
  struct Split {
    std::string reading;
    size_t index;
    std::string letters;
    size_t cut;
  };
  std::vector<Split> initialSplits(const std::string& reading) const {
    std::vector<Split> splits;
    if (!abbreviated_) return splits;
    for (size_t start = 0, index = 0;; index++) {
      size_t end = reading.find(kSeparator, start);
      if (end == std::string::npos) break;
      std::string syllable = reading.substr(start, end - start);
      if (syllable.size() > 1 && syllable.back() == Composer::kAnyTone && syllable[0] != '_' && syllable.find(Reading::kOr) == std::string::npos) {
        syllable.pop_back();
        for (const auto& [first, initials, letters, cut] : Reading::InitialSplits(romanization_, syllable)) {
          auto key = reading.substr(0, start) + first + Composer::kAnyTone + kSeparator + initials + Reading::kInitialSuffix + reading.substr(end);
          splits.push_back({std::move(key), index, letters, cut});
        }
      }
      start = end + 1;
    }
    return splits;
  }

  void clearLookups() {
    fuzzyCache_.clear();
    cache_.clear();
    matchCache_.clear();
    macroReadings_.clear();
  }

  // The grid can also become empty through Backspace. Refresh time-dependent macros then.
  void forgetMacros() {
    for (const std::string& reading : macroReadings_) {
      fuzzyCache_.erase(reading);
      cache_.erase(reading);
      matchCache_.erase(reading);
    }
    macroReadings_.clear();
  }

 private:
  static constexpr size_t kCacheSize = 4096;

  static bool IsSpelledEither(const std::string& reading) {
    return !reading.empty() && reading[0] != '_' && reading.find(Reading::kOr) != std::string::npos;
  }

  static bool IsMacro(const Unigram& unigram) { return unigram.rawValue().starts_with(kMacroPrefix); }

  // A grid reading's syllable: exact, without a tone, or a lone symbol without a tone.
  struct Typed {
    std::string symbols;
    bool anyTone = false, anySyllable = false;

    static Typed Of(const std::string& syllable, bool abbreviated, bool romanized) {
      if (syllable.empty() || syllable.back() != Composer::kAnyTone) return {syllable};
      std::string symbols = syllable.substr(0, syllable.size() - 1);
      if (romanized) {
        bool prefix = syllable.ends_with(Reading::kInitialSuffix);
        if (prefix) symbols.pop_back();
        return {symbols, true, abbreviated && prefix};
      }
      BopomofoSyllable parsed = BopomofoSyllable::FromComposedString(symbols);
      int parts = !!parsed.consonantComponent() + !!parsed.middleVowelComponent() + !!parsed.vowelComponent();
      return {symbols, true, abbreviated && parts == 1};
    }

    bool matches(std::string_view syllable) const {
      if (!anyTone) return syllable == symbols;
      if (syllable.substr(0, symbols.size()) != symbols) return false;
      std::string_view rest = syllable.substr(symbols.size());
      return anySyllable || rest.empty() || rest == "ˊ" || rest == "ˇ" || rest == "ˋ" || rest == "˙";
    }
  };

  // Whether the dictionary reading `key` has the typed syllables, one for one.
  static bool Matches(const std::vector<Typed>& typed, std::string_view key) {
    size_t start = 0;
    for (size_t i = 0; i < typed.size(); i++) {
      size_t end = key.find(kSeparator, start);
      bool last = i + 1 == typed.size();
      if ((end == std::string_view::npos) != last) return false;
      if (!typed[i].matches(key.substr(start, last ? std::string_view::npos : end - start))) return false;
      start = end + 1;
    }
    return true;
  }

  std::shared_ptr<Lexicon> lm_;
  std::shared_ptr<UserChoices> userChoices_;
  bool abbreviated_, fuzzy_, romanized_;
  Romanization romanization_;
  std::unordered_map<std::string, std::vector<Unigram>> fuzzyCache_;
  std::unordered_map<std::string, std::vector<Unigram>> cache_;
  std::unordered_map<std::string, std::vector<std::pair<std::string, Unigram>>> matchCache_;
  std::vector<std::string> macroReadings_;
};

// A grid reading with each syllable in any tone: ㄨㄟˇ-ㄗㄠˋ as ㄨㄟ*-ㄗㄠ*.
std::string AnyTone(const std::string& reading) {
  std::string result;
  for (size_t start = 0;;) {
    size_t end = reading.find(kSeparator, start);
    std::string syllable = reading.substr(start, end - start);
    if (syllable.empty() || syllable.back() != Composer::kAnyTone) {
      for (const std::string tone : {"ˊ", "ˇ", "ˋ", "˙"}) {
        if (syllable.ends_with(tone)) syllable.erase(syllable.size() - tone.size());
      }
      syllable += Composer::kAnyTone;
    }
    if (start > 0) result += kSeparator;
    result += syllable;
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return result;
}


}  // namespace

Lexicon::Lexicon() {
  setMacroConverter([](const std::string& value) { return ConvertMacro(value); });
}

void Lexicon::loadLanguageModel(const char* path) {
  if (!path) return;
  // McBopomofo's lookups and rowsStartingWith read one mapping of the file, not one each.
  McBopomofo::MemoryMappedFile file;
  bool opened = file.open(path);
  auto database = [&] {
    return opened ? std::make_unique<McBopomofo::ParselessPhraseDB>(file.data(), file.length(), /*validate_pragma=*/true)
                  : nullptr;
  };
  McBopomofoLM::loadLanguageModel(database());  // none closes the one before
  rows_ = database();
  file_ = std::move(file);  // the old mapping goes once nothing reads it
  pages_.open(path, file_.data());
  readingPriorsBuilt_ = false;
  readingPriors_.clear();
  tonelessIndex_.reset();
}

void Lexicon::ensureReadingPriors() const {
  if (readingPriorsBuilt_) return;
  readingPriorsBuilt_ = true;
  readingPriors_.clear();
  if (!file_.data() || file_.length() == 0) return;

  // Most Han characters have only one reading. Keep its single-character score
  // and accumulated phrase mass together, without two hash tables per character.
  struct Prior {
    std::string reading;
    double single = -std::numeric_limits<double>::infinity();
    double mass = 0;
  };
  std::unordered_map<uint32_t, std::vector<Prior>> scores;
  auto prior = [&](uint32_t cp, std::string_view reading) -> Prior& {
    auto& entries = scores[cp];
    for (auto& entry : entries) {
      if (entry.reading == reading) return entry;
    }
    return entries.emplace_back(std::string(reading));
  };

  std::string_view content(file_.data(), file_.length());
  size_t pos = 0;
#if defined(__linux__) || defined(__APPLE__)
  size_t released = 0;
#endif
  std::vector<uint32_t> cps;
  std::vector<std::string_view> syls;
  while (pos < content.size()) {
#if defined(__linux__) || defined(__APPLE__)
    // No views into earlier lines escape the loop. Drop complete MiB chunks
    // instead of keeping the entire dictionary resident until the scan ends.
    constexpr size_t chunk = 1 << 20;
    if (pos - released >= chunk) {
      pages_.release(released, chunk);
      released += chunk;
    }
#endif
    size_t eol = content.find('\n', pos);
    std::string_view line = content.substr(pos, eol == std::string_view::npos ? std::string_view::npos : eol - pos);
    pos = eol == std::string_view::npos ? content.size() : eol + 1;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty() || line[0] == '#' || line[0] == '_') continue;
    size_t sp1 = line.find(' ');
    if (sp1 == std::string_view::npos) continue;
    size_t sp2 = line.find(' ', sp1 + 1);
    if (sp2 == std::string_view::npos) continue;
    std::string_view reading = line.substr(0, sp1);
    std::string_view word = line.substr(sp1 + 1, sp2 - sp1 - 1);
    std::string_view scoreStr = line.substr(sp2 + 1);
    if (reading.empty() || word.empty() || scoreStr.empty() || scoreStr.size() >= 32) continue;
    char scoreBuf[32];
    std::memcpy(scoreBuf, scoreStr.data(), scoreStr.size());
    scoreBuf[scoreStr.size()] = '\0';
    double score = std::strtod(scoreBuf, nullptr);
    if (!std::isfinite(score)) continue;

    if (reading.find(kSeparator) == std::string_view::npos) {
      size_t idx = 0;
      uint32_t cp = NextCodePoint(word, idx);
      if (idx == word.size() && CharModel::IsHan(cp)) {
        auto& entry = prior(cp, reading);
        entry.single = std::max(entry.single, score);
      }
    } else {
      cps.clear();
      for (size_t idx = 0; idx < word.size();) cps.push_back(NextCodePoint(word, idx));
      syls.clear();
      for (size_t s = 0;;) {
        size_t d = reading.find(kSeparator, s);
        syls.push_back(reading.substr(s, d == std::string_view::npos ? std::string_view::npos : d - s));
        if (d == std::string_view::npos) break;
        s = d + 1;
      }
      if (syls.size() == cps.size() && syls.size() >= 2) {
        double mass = std::pow(10.0, score);
        for (size_t i = 0; i < cps.size(); i++) {
          if (CharModel::IsHan(cps[i])) prior(cps[i], syls[i]).mass += mass;
        }
      }
    }
  }

  // Raw penalty per (reading, char) plus per-syllable maximum for zero-normalization.
  std::unordered_map<std::string, std::vector<std::pair<std::string, ReadingPrior>>> bySyllable;
  for (const auto& [cp, readings] : scores) {
    if (readings.size() <= 1) continue;
    size_t singles = 0;
    double bestSingle = -std::numeric_limits<double>::infinity();
    double bestMass = 0;
    for (const auto& entry : readings) {
      if (std::isfinite(entry.single)) ++singles;
      bestSingle = std::max(bestSingle, entry.single);
      bestMass = std::max(bestMass, entry.mass);
    }
    if (singles <= 1) continue;

    // Encode single Han code point back to UTF-8 for key matching.
    std::string utf8;
    if (cp < 0x10000) {
      utf8 = {static_cast<char>(0xE0 | (cp >> 12)), static_cast<char>(0x80 | ((cp >> 6) & 0x3F)),
              static_cast<char>(0x80 | (cp & 0x3F))};
    } else {
      utf8 = {static_cast<char>(0xF0 | (cp >> 18)), static_cast<char>(0x80 | ((cp >> 12) & 0x3F)),
              static_cast<char>(0x80 | ((cp >> 6) & 0x3F)), static_cast<char>(0x80 | (cp & 0x3F))};
    }

    for (const auto& [r, s, myMass] : readings) {
      if (!std::isfinite(s)) continue;
      bool rare = false;
      double penalty = 0.0;
      if (!IsSandhiExemptReading(r, utf8)) {
        double raw = s - bestSingle;
        if (raw <= kReadingDeadzone || s <= kReadingFloorScore) {
          penalty = raw;
          if (bestMass > 0.0) {
            double massRatio = myMass > 0.0 ? std::log10(myMass / bestMass) : -Composer::kReadingCap;
            if (s <= kReadingFloorScore) penalty = std::min(penalty, kReadingMassWeight * massRatio);
            // Leave 的得地 to the sentence model's grammatical particle proposals.
            rare = s <= kReadingFloorScore && raw <= -Composer::kReadingCap && massRatio <= kRareMassRatio &&
                   std::string_view("的得地").find(utf8) == std::string_view::npos;
          }
        }
      }
      bySyllable[r].emplace_back(utf8, ReadingPrior{std::min(0.0, penalty), rare});
    }
  }

  // Per-syllable zero normalization: shift all entries of syllable r so the best entry reaches 0.
  for (const auto& [syllable, entries] : bySyllable) {
    double maxPen = -std::numeric_limits<double>::infinity();
    for (const auto& [word, prior] : entries) maxPen = std::max(maxPen, prior.penalty);
    double shift = maxPen < 0.0 ? -maxPen : 0.0;
    for (const auto& [word, prior] : entries) {
      double norm = std::min(0.0, prior.penalty + shift);
      if (norm < -1e-4 || prior.rare) readingPriors_.emplace(syllable + '\t' + word, ReadingPrior{norm, prior.rare});
    }
  }
  releasePages();  // the scan read every page; lookups read back the few they need
}

void Lexicon::setJapanese(const std::string& penaltiesPath) {
  readingPriorsBuilt_ = japanese_ = true;
  readingPriors_.clear();
  std::ifstream file(Path(penaltiesPath), std::ios::binary);
  for (std::string line; !penaltiesPath.empty() && std::getline(file, line);) {
    size_t tab = line.rfind('\t');
    if (tab != std::string::npos && tab > 0) readingPriors_[line.substr(0, tab)].penalty = std::atof(line.c_str() + tab + 1);
  }
}

void Lexicon::releasePages() const {
  pages_.release(0, file_.length());
}

std::shared_ptr<const TonelessIndex> Lexicon::tonelessIndex() const {
  if (!tonelessIndex_) tonelessIndex_ = TonelessIndex::Build(*this);
  return tonelessIndex_;
}

Lexicon::ReadingPrior Lexicon::readingPrior(const std::string& reading, const std::string& value) const {
  if (reading.empty() || value.empty() || reading[0] == '_' || (!japanese_ && reading.find(kSeparator) != std::string::npos)) return {};
  ensureReadingPriors();
  thread_local std::string key;
  key.clear();
  key.append(reading);
  key.push_back('\t');
  key.append(value);
  auto it = readingPriors_.find(key);
  return it != readingPriors_.end() ? it->second : ReadingPrior{};
}

namespace {
// Read, not mapped as McBopomofo maps it: on Windows a mapped file cannot be saved over, so the
// user could not edit it while Project Key runs.
// A byte order mark, which some editors start a UTF-8 file with, would join the first word.
std::string ReadUserFile(const std::string& path) {
  std::ifstream file(Path(path), std::ios::binary);
  std::string text(std::istreambuf_iterator<char>(file), {});
  if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);
  return text;
}

// ASCII only: a locale's isalpha may take a byte of ㄒ's UTF-8 for a letter.
bool IsRomanized(const std::string& reading) {
  char first = reading.empty() ? 0 : reading[0];
  return (first >= 'a' && first <= 'z') || (first >= 'A' && first <= 'Z');
}

// A user file's romanized reading (xiao3-jian4) as the grid takes it typed: each syllable's symbols, split by
// Reading::kOr when its spelling stands for several, then its tone, or Composer::kAnyTone without a digit
// (ㄒㄧㄠˇ-ㄐㄧㄢ*). 雙拼 reads 漢語拼音's, as Reading::Spell shows it. Empty when a syllable spells none.
std::string GridReading(Romanization romanization, std::string reading) {
  if (romanization == Romanization::kNone) return "";
  if (romanization >= Romanization::kMicrosoft) romanization = Romanization::kHanyu;
  for (char& c : reading) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;  // Taiwan
  std::string grid;
  std::istringstream syllables(reading);
  for (std::string letters; std::getline(syllables, letters, '-');) {
    char last = letters.empty() ? 0 : letters.back();
    bool toned = last == '1' || Reading::ToneOf(last);
    if (toned) letters.pop_back();
    Reading probe(nullptr, romanization);
    for (char key : letters) {
      if ((!probe.isEmpty() && !probe.continues(key)) || !probe.combineKey(key)) return "";
    }
    if (!probe.isWhole() || (toned && probe.spelled())) return "";
    std::string tone = toned ? Reading::ToneMark(Reading::ToneOf(last)) : probe.spelled() ? "" : std::string(1, Composer::kAnyTone);
    grid += (grid.empty() ? "" : "-") + probe.symbols() + tone;
  }
  return grid;
}

// The first line of a user file whose reading McBopomofo cannot use, which it would skip without
// a word: a lookalike such as 一 for ㄧ, or more syllables than a word can span. Empty for none.
std::string FirstBadLine(const std::string& text, const std::string& name, Romanization romanization) {
  std::istringstream lines(text);
  std::string line;
  for (int number = 1; std::getline(lines, line); number++) {
    std::istringstream columns(line);
    std::string word, reading;
    if (!(columns >> word >> reading) || word[0] == '#' || reading[0] == '_') continue;  // _punctuation_# and the like
    std::istringstream syllables(reading);
    size_t count = 0;
    bool valid = true;
    for (std::string syllable; valid && std::getline(syllables, syllable, '-'); count++) {
      valid = !syllable.empty() && Formosa::Mandarin::BopomofoSyllable::FromComposedString(syllable).composedString() == syllable;
    }
    if (count > Formosa::Gramambular2::ReadingGrid::kMaximumSpanLength) {
      return name + "第 " + std::to_string(number) + " 行超過 " +
             std::to_string(Formosa::Gramambular2::ReadingGrid::kMaximumSpanLength) + " 個字，不會出現";
    }
    std::string where = name + "第 " + std::to_string(number) + " 行的";
    if (IsRomanized(reading)) {
      if (romanization == Romanization::kNone) return where + "拼音「" + reading + "」用注音時不會出現";
      if (GridReading(romanization, reading).empty()) return where + "拼音「" + reading + "」無法辨識，不會出現";
    } else if (!valid) {
      return where + "注音「" + reading + "」無法辨識，不會出現";
    }
  }
  return "";
}
}  // namespace

void Lexicon::loadUserPhrases(const std::string& path, const std::string& excludedPath, Romanization romanization) {
  // McBopomofo reads Zhuyin: a romanized line goes to it as a line for each reading it stands for, a syllable
  // without a tone digit in each tone the dictionary has it in.
  auto inZhuyin = [&](const std::string& text) {
    if (romanization == Romanization::kNone) return text;
    std::istringstream lines(text);
    std::string zhuyin;
    for (std::string line; std::getline(lines, line);) {
      std::istringstream columns(line);
      std::string word, reading;
      std::string grid = columns >> word >> reading && word[0] != '#' && IsRomanized(reading) ? GridReading(romanization, reading) : "";
      if (grid.empty()) {
        zhuyin += line + '\n';
        continue;
      }
      // shortcut: a line's first kMaxUserReadings readings only, which a long one without tones outgrows (4 tones
      // over 6 syllables); typing it without tones still finds it, with tones it may not. Index the tones if it matters.
      constexpr size_t kMaxUserReadings = 1024;
      for (const std::string& alternative : Alternatives(grid)) {
        std::vector<std::string> readings{""};
        std::istringstream syllables(alternative);
        for (std::string syllable; std::getline(syllables, syllable, kSeparator);) {
          std::vector<std::string> toned;
          if (syllable.back() == Composer::kAnyTone) {
            syllable.pop_back();
            for (const char* mark : {"", "ˊ", "ˇ", "ˋ", "˙"}) {
              if (languageModel_.hasUnigrams(syllable + mark)) toned.push_back(syllable + mark);
            }
          }
          if (toned.empty()) toned.push_back(syllable);
          std::vector<std::string> next;
          for (const std::string& before : readings) {
            for (const std::string& one : toned) {
              if (next.size() < kMaxUserReadings) next.push_back(before.empty() ? one : before + kSeparator + one);
            }
          }
          readings = std::move(next);
        }
        for (const std::string& one : readings) zhuyin += word + ' ' + one + '\n';
      }
    }
    return zhuyin;
  };
  std::string phrases = ReadUserFile(path), excluded = ReadUserFile(excludedPath);
  std::string phrasesText = inZhuyin(phrases), excludedText = inZhuyin(excluded);
  // McBopomofo's dictionaries are keyed by views into the texts, and MSVC's unordered_map hashes its keys again as
  // it clears: they let go of the texts before these are freed.
  userPhrases_.close();
  excludedPhrases_.close();
  userPhrasesText_ = std::move(phrasesText);
  McBopomofoLM::loadUserPhrases(userPhrasesText_.data(), userPhrasesText_.size());  // which keeps pointing into the text
  excludedPhrasesText_ = std::move(excludedText);
  McBopomofoLM::loadExcludedPhrases(excludedPhrasesText_.data(), excludedPhrasesText_.size());
  if (!japanese_) {
    userPhrasesProblem_ = FirstBadLine(phrases, "自訂詞", romanization);
    if (userPhrasesProblem_.empty()) userPhrasesProblem_ = FirstBadLine(excluded, "排除詞", romanization);
  }
  userReadings_.clear();
  std::istringstream lines(userPhrasesText_);
  std::string line;
  while (std::getline(lines, line)) {
    std::istringstream columns(line);
    std::string word, reading;
    if (!(columns >> word >> reading) || word[0] == '#') continue;
    userReadings_.push_back(reading);
  }
  std::sort(userReadings_.begin(), userReadings_.end());
  userReadings_.erase(std::unique(userReadings_.begin(), userReadings_.end()), userReadings_.end());
  tonelessIndex_.reset();
}

namespace {
// Below any word of the dictionary, so an emoji is offered but never the default.
constexpr double kEmojiScore = -10;
// The groups alone, for a key of the platform's own that opens them (KeyEvent::emojiList): it typed no ～.
constexpr char kEmojiGroups[] = "_emoji_groups", kEmojiGroupsAlone[] = "_emoji_groups_alone", kEmojiList[] = "_emoji_list_";
// Text no reading spells, such as German's ü, is its own word.
constexpr char kLiteral[] = "_literal_";
// One reading of it, not a span that begins with one: the readings after it are words of their own.
bool IsLiteral(const std::string& key) {
  if (key.rfind(kLiteral, 0) != 0 || key.size() < sizeof(kLiteral)) return false;
  std::string_view text = std::string_view(key).substr(sizeof(kLiteral) - 1);
  return text == "-" || text.find('-') == std::string_view::npos;
}

std::vector<std::string> Split(const std::string& text, char separator) {
  std::vector<std::string> parts;
  std::istringstream stream(text);
  std::string part;
  while (std::getline(stream, part, separator)) parts.push_back(part);
  return parts;
}
}  // namespace

void Lexicon::loadEmoji(const std::string& path) {
  emojiGroups_.clear();
  emojiByReading_.clear();
  std::istringstream lines(ReadUserFile(path));
  std::string line;
  while (std::getline(lines, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();  // a file checked out or saved on Windows
    std::vector<std::string> fields = Split(line, '\t');
    if (fields.size() != 3) continue;
    if (fields[0] == "G") emojiGroups_.emplace_back(fields[1], Split(fields[2], ' '));
    if (fields[0] == "K") emojiByReading_[fields[1]] = Split(fields[2], ' ');
  }
  tonelessIndex_.reset();
}

std::vector<Formosa::Gramambular2::LanguageModel::Unigram> Lexicon::getUnigrams(const std::string& key) {
  using Unigram = Formosa::Gramambular2::LanguageModel::Unigram;
  std::vector<Unigram> unigrams;
  // The table's lists, in their order: a score that falls by a little each.
  auto list = [&unigrams](const std::vector<std::string>& values) {
    for (size_t i = 0; i < values.size(); i++) unigrams.emplace_back(values[i], -1e-4 * static_cast<double>(i));
    return unigrams;
  };
  if (key == kEmojiGroups || key == kEmojiGroupsAlone) {
    // What ~ types without the list (～) goes first, as the list takes its key.
    std::vector<std::string> names;
    if (key == kEmojiGroups) {
      for (const Unigram& symbol : McBopomofoLM::getUnigrams("_punctuation_~")) names.push_back(symbol.value());
    }
    for (const auto& group : emojiGroups_) names.push_back(group.first);
    return list(names);
  }
  if (key.rfind(kEmojiList, 0) == 0) {
    size_t group = std::strtoul(key.c_str() + sizeof(kEmojiList) - 1, nullptr, 10);
    return group < emojiGroups_.size() ? list(emojiGroups_[group].second) : unigrams;
  }
  if (IsLiteral(key)) return {Unigram(key.substr(sizeof(kLiteral) - 1), 0)};
  unigrams = McBopomofoLM::getUnigrams(key);
  for (size_t i = 0; juche_ && i < unigrams.size(); i++) {
    const std::string& raw = unigrams[i].rawValue();
    if (!raw.starts_with(kMacroPrefix) || !(raw.ends_with("_MEDIUM_JAPANESE") || raw.ends_with("_YEAR_JAPANESE"))) continue;
    std::string macro = raw.substr(0, raw.size() - std::string_view("JAPANESE").size()) + "JUCHE";
    std::string value = convertMacro(macro);
    if (value == macro) continue;
    Unigram juche(value, unigrams[i].score(), macro);
    unigrams.insert(unigrams.begin() + static_cast<ptrdiff_t>(++i), std::move(juche));
  }
  if (japanese_ && !unigrams.empty() && key[0] != '_') {
    // What a word's reading is itself, in hiragana and in katakana, is always there to pick, after the words.
    std::string hiragana, katakana;
    for (size_t at = 0; at < key.size();) {
      char32_t c = NextCodePoint(key, at);
      if (c == U'-') continue;
      for (std::string* form : {&hiragana, &katakana}) {
        char32_t kana = form == &katakana && c >= U'ぁ' && c <= U'ゖ' ? c + 0x60 : c;  // every kana is three bytes
        *form += {static_cast<char>(0xe0 | kana >> 12), static_cast<char>(0x80 | (kana >> 6 & 0x3f)), static_cast<char>(0x80 | (kana & 0x3f))};
      }
    }
    for (const std::string& form : {hiragana, katakana}) {
      bool known = std::any_of(unigrams.begin(), unigrams.end(), [&form](const Unigram& unigram) { return unigram.value() == form; });
      if (!known) unigrams.emplace_back(form, kEmojiScore);
    }
  }
  auto offered = emojiByReading_.find(key);
  if (offered == emojiByReading_.end()) return unigrams;
  for (const std::string& emoji : offered->second) {
    bool known = std::any_of(unigrams.begin(), unigrams.end(), [&emoji](const Unigram& unigram) { return unigram.value() == emoji; });
    if (!known) unigrams.emplace_back(emoji, kEmojiScore);
  }
  return unigrams;
}

bool Lexicon::isUserPhrase(const std::string& reading, const std::string& value) {
  auto own = userPhrases_.getUnigrams(reading);
  return std::any_of(own.begin(), own.end(), [&](const auto& unigram) { return unigram.value() == value; });
}

bool Lexicon::hasUnigrams(const std::string& key) {
  if (key == kEmojiGroups || key == kEmojiGroupsAlone) return !emojiGroups_.empty();
  if (key.rfind(kEmojiList, 0) == 0) return std::strtoul(key.c_str() + sizeof(kEmojiList) - 1, nullptr, 10) < emojiGroups_.size();
  if (key.rfind(kLiteral, 0) == 0) return IsLiteral(key);
  return McBopomofoLM::hasUnigrams(key) || emojiByReading_.count(key);
}

std::vector<std::string_view> Lexicon::rowsStartingWith(const std::string& prefix) const {
  std::vector<std::string_view> rows = rows_ ? rows_->findRows(prefix) : std::vector<std::string_view>{};
  for (auto it = std::lower_bound(userReadings_.begin(), userReadings_.end(), prefix);
       it != userReadings_.end() && it->compare(0, prefix.size(), prefix) == 0; ++it) {
    rows.push_back(*it);
  }
  return rows;
}

Composer::Composer(std::shared_ptr<Lexicon> lm, std::shared_ptr<const Bigram> bigram,
                   std::shared_ptr<McBopomofo::UserOverrideModel> userModel, double contextWeight,
                   double trigramWeight, std::shared_ptr<const CharModel> chars,
                   double charWeight, std::shared_ptr<const PersonalModel> personal, bool abbreviated, bool omitTones, bool fuzzy,
                   const BopomofoKeyboardLayout* layout, Romanization romanization)
    : lm_(lm),
      dictionary_(std::make_shared<TonelessModel>(lm, abbreviated, fuzzy, romanization)),
      bigram_(bigram && bigram->isLoaded() ? bigram : nullptr),
      chars_(bigram_ && chars && chars->isLoaded() ? chars : nullptr),
      userModel_(userModel),
      decoder_(lm, bigram_, userModel, contextWeight, trigramWeight, chars_, charWeight, personal),
      abbreviated_(abbreviated),
      omitTones_(omitTones),
      fuzzy_(fuzzy),
      grid_(dictionary_),
      reading_(layout, romanization) {
  if (romanization != Romanization::kNone && std::getenv("PK_LEGACY_PINYIN") == nullptr) {
    pinyin_ = std::make_unique<PinyinComposer>(lm, bigram_, userModel, contextWeight, trigramWeight, chars_,
                                               charWeight, std::move(personal), abbreviated, fuzzy, romanization);
  }
}

Composer::~Composer() = default;
Composer::Composer(Composer&&) noexcept = default;
Composer& Composer::operator=(Composer&&) noexcept = default;

bool Composer::isEmpty() const { return pinyin_ ? pinyin_->isEmpty() : (grid_.length() == 0 && reading_.isEmpty()); }
bool Composer::hasPendingReading() const { return pinyin_ ? pinyin_->hasPendingReading() : !reading_.isEmpty(); }
bool Composer::isReadingKey(char key) const { return pinyin_ ? pinyin_->isReadingKey(key) : reading_.isValidKey(key); }
bool Composer::hasPunctuation(char key, bool control) const {
  return pinyin_ ? pinyin_->hasPunctuation(key, control) : !punctuationReading(key, control).empty();
}
size_t Composer::cursor() const { return pinyin_ ? pinyin_->cursor() : grid_.cursor(); }
size_t Composer::readingCount() const { return pinyin_ ? pinyin_->readingCount() : grid_.length(); }
void Composer::setDeferredRerank(bool deferred) {
  if (pinyin_) pinyin_->setDeferredRerank(deferred);
  else decoder_.setDeferredRerank(deferred);
}
void Composer::setOpenWord(bool openWord) {
  openWord_ = openWord;
  if (pinyin_) pinyin_->setOpenWord(openWord);
}
bool Composer::refinePending() const { return pinyin_ ? pinyin_->refinePending() : decoder_.refinePending(); }
void Composer::setProfile(Profile profile) {
  if (pinyin_) pinyin_->setProfile(profile);
  else decoder_.setProfile(profile);
}
const std::vector<Segment>& Composer::segments() const { return pinyin_ ? pinyin_->segments() : segments_; }
std::string Composer::pendingReading() const { return pinyin_ ? pinyin_->pendingReading() : (readingShown_ ? "" : reading_.composedString()); }
std::string Composer::shownReading() const { return pinyin_ ? pinyin_->shownReading() : (readingShown_ ? reading_.composedString() : ""); }
std::string Composer::typedLetters(size_t index) const {
  return pinyin_ ? pinyin_->typedLetters(index) : (index < typed_.size() ? typed_[index] : "");
}
std::vector<std::string> Composer::candidateSpelling(const Segment& segment, const std::string& word, bool fromEnd) const {
  return pinyin_ ? pinyin_->candidateSpelling(segment, word, fromEnd) : std::vector<std::string>{};
}

// A typing key's walks keep the states of the walk before (walk()'s memo_); every other walk starts over.
struct KeepMemo {
  explicit KeepMemo(bool& flag) : flag_(flag), was_(flag) { flag_ = true; }
  ~KeepMemo() { flag_ = was_; }
  bool& flag_;
  bool was_;
};

Composer::KeyResult Composer::typeReadingKey(char key, bool singleSyllable) {
  if (pinyin_) {
    return pinyin_->typeReadingKey(key, singleSyllable) == PinyinComposer::KeyResult::kHandled ? KeyResult::kHandled
                                                                                               : KeyResult::kInvalid;
  }
  KeepMemo keep(keepMemo_);
  // Ahead of the check below: a letter that begins no syllable may still end one cut anew (the i of zu ai).
  if (!singleSyllable && resplit(key)) {
    undoableChoices_.clear();
    return KeyResult::kHandled;
  }
  if (!reading_.isValidKey(key)) return KeyResult::kInvalid;
  undoableChoices_.clear();
  if (reading_.romanized() && key == '1') return completeWithFirstTone();
  if (reading_.romanized() && key == '\'' && !reading_.continues(key)) {
    // Ends the syllable without a tone, as a key that cannot go on spelling would (xi'an for 西安, not xian).
    bool shown = readingShown_;
    if (!shown) showReading(/*ending=*/true);
    if (!readingShown_) return KeyResult::kInvalid;
    endReading();
    afterApostrophe_ = true;
    apostropheCursor_ = grid_.cursor();
    if (!shown) walk();
    return KeyResult::kHandled;
  }
  bool shown = readingShown_;
  // A romanization's letter that cannot go on spelling always begins the next syllable (nihao for 你好).
  if ((readingShown_ || !abbreviated_ || reading_.romanized()) && !reading_.isEmpty() && startsSyllable(key)) {
    if (singleSyllable) return KeyResult::kInvalid;
    if (moveInitialForward(key)) {
      shown = true;
    } else {
      if (!readingShown_) showReading(/*ending=*/true);  // without abbreviated, the syllable goes in as its word now
      if (!readingShown_ && reading_.romanized()) return KeyResult::kInvalid;  // letters that make no word yet stay
      shown = shown || readingShown_;
      endReading();
    }
  }
  Reading untoned = reading_;
  hideReading();
  reading_.combineKey(key);
  // A tone spelled in the letters (國語羅馬字's bar for ㄅㄚˊ) keeps the syllable open: barn goes on.
  if (reading_.hasToneMarker() && !reading_.hasToneMarkerOnly() && !reading_.spelled()) return insertPendingSyllable(untoned);
  showReading();
  if (shown || readingShown_) walk();
  if (!singleSyllable) settleBoundary();
  return KeyResult::kHandled;
}

Composer::KeyResult Composer::completeWithFirstTone() {
  if (pinyin_) {
    return pinyin_->completeWithFirstTone() == PinyinComposer::KeyResult::kHandled ? KeyResult::kHandled
                                                                                   : KeyResult::kInvalid;
  }
  KeepMemo keep(keepMemo_);
  if (reading_.isEmpty()) return KeyResult::kInvalid;
  Reading untoned = reading_;
  hideReading();
  return insertPendingSyllable(untoned);
}

// `untoned` is the reading before its tone: when the dictionary lacks that tone, a whole
// syllable or a lone symbol goes back as it was, still shown as its word; anything else is
// dropped, except without abbreviated, where the symbols stay to be fixed.
Composer::KeyResult Composer::insertPendingSyllable(const Reading& untoned) {
  std::string syllable = reading_.symbols();
  if (joinPrevious(reading_.syllable())) {
    reading_.clear();
    walk();
    return KeyResult::kHandled;
  }
  reading_.clear();
  std::string letters = lettersOf(untoned);  // and the digit of a tone typed after them
  for (int digit = 2; !letters.empty() && !untoned.spelled() && digit <= 5; digit++) {
    if (syllable.ends_with(Reading::ToneMark(digit))) letters += static_cast<char>('0' + digit);
  }
  bool inserted = insertReading(syllable, letters);
  if (!inserted && syllable.ends_with("ˊ")) {
    // Tone-3 sandhi typed as tone-2 when that tone-2 syllable has no dictionary entry (e.g. ㄨㄛˊ -> ㄨㄛˇ).
    std::string tone3 = std::string(StripToneMarker(syllable)) + "ˇ";
    inserted = insertReading(tone3, letters);
  }
  if (!inserted && syllable.ends_with("˙") && grid_.cursor() > 0) {
    // Colloquial neutral tone after a preceding syllable: fall back to base syllable in any tone.
    std::string anyBase = std::string(StripToneMarker(syllable)) + kAnyTone;
    inserted = insertReading(anyBase, letters);
  }
  if (!inserted) {
    reading_ = untoned;
    showReading();
    if (!readingShown_ && abbreviated_) reading_.clear();
  }
  walk();
  return inserted ? KeyResult::kHandled : KeyResult::kInvalid;
}

// Symbols typed out of order, without abbreviated (ㄧㄚㄐ for ㄐㄧㄚ, ㄛㄨㄗˋ for ㄗㄨㄛˋ): a whole syllable
// ends the open one before a symbol that goes before its own, so each of these began a syllable. When
// the tone comes, the toneless syllables just before it (at most two, as a syllable has three places)
// join the toned one, if their symbols fill different places and together make a syllable with words
// (ㄜㄓˋ is 這, as fast typing swaps symbols, though 遏制 is a word too). With tones omitted, only if as
// typed they make no word (ㄨㄗˋ stays 污漬). Not on each key, which would undo toneless typing (ㄖㄣㄨㄟ).
bool Composer::joinPrevious(const BopomofoSyllable& toned) {
  if (abbreviated_ || reading_.romanized()) return false;  // a romanization's letters are in order
  auto hasWord = [this](const std::string& reading) {
    for (const auto& unigram : dictionary_->getUnigrams(reading)) {
      if (unigram.value() != reading) return true;  // the dictionary's lone symbols list themselves
    }
    return false;
  };
  const std::vector<std::string>& readings = grid_.readings();
  size_t cursor = grid_.cursor();
  for (size_t count = std::min<size_t>(2, cursor); count > 0; count--) {
    BopomofoSyllable joined = toned;
    std::string typed = toned.composedString();
    bool fits = true;
    for (size_t i = cursor; fits && i > cursor - count; i--) {
      const std::string& previous = readings[i - 1];
      fits = previous.size() > 1 && previous.back() == kAnyTone && previous[0] != '_' && previous.find(kSeparator) == std::string::npos;
      if (!fits) break;
      BopomofoSyllable symbols = BopomofoSyllable::FromComposedString(previous.substr(0, previous.size() - 1));
      fits = !(symbols.hasConsonant() && joined.hasConsonant()) && !(symbols.hasMiddleVowel() && joined.hasMiddleVowel()) &&
             !(symbols.hasVowel() && joined.hasVowel());
      joined = symbols + joined;
      typed = previous + kSeparator + typed;
    }
    if (!fits || (omitTones_ && hasWord(typed)) || !hasWord(joined.composedString())) continue;
    for (size_t i = 0; i < count; i++) deleteReadingBeforeCursor();
    return insertReading(joined.composedString());
  }
  return false;
}

// With a whole syllable open and no tone typed, whether `key` begins the next syllable:
// it goes before the symbol the syllable ends in (the order is consonant, medial, vowel), or
// in its place if tones are omitted, or it makes a syllable the dictionary lacks.
bool Composer::startsSyllable(char key) const {
  // A romanization's letters end where a key cannot go on spelling (nih is no spelling: ni, then h).
  if (reading_.romanized()) return !Reading::ToneOf(key) && !reading_.continues(key);
  // Without abbreviated, only once the open syllable is a whole one (ㄖㄣ, not ㄅ): until then
  // each key edits it (ㄅ then ㄆ is ㄆ).
  if (!abbreviated_ && !dictionary_->hasUnigrams(reading_.syllable().composedString() + kAnyTone)) return false;
  const BopomofoKeyboardLayout* layout = reading_.keyboardLayout();
  BopomofoSyllable open = reading_.syllable();
  // The open syllable with the key, as the reading would take it: in 許氏 and 倚天 26 鍵 a key's
  // symbol depends on the others (j is ㄓ alone, ㄐ before ㄧ, ˋ after a whole syllable).
  BopomofoSyllable joined = layout->syllableFromKeySequence(layout->keySequenceFromSyllable(open) + key);
  if (joined.hasToneMarker()) return false;
  BopomofoSyllable typed = layout->syllableFromKeySequence(std::string(1, key));
  auto lastPlace = [](const BopomofoSyllable& s) { return s.hasVowel() ? 3 : s.hasMiddleVowel() ? 2 : s.hasConsonant() ? 1 : 0; };
  // In the place the syllable ends in, as an ordinary Zhuyin input method: it replaces what is there.
  if (!abbreviated_ && !omitTones_ && lastPlace(typed) == lastPlace(open)) return false;
  if (lastPlace(typed) <= lastPlace(open)) return true;
  return !dictionary_->hasUnigrams(joined.composedString() + kAnyTone);
}

std::optional<Reading> Composer::spell(const std::string& letters) const {
  Reading probe = reading_;
  probe.clear();
  for (char c : letters) {
    if ((!probe.isEmpty() && !probe.continues(c)) || !probe.combineKey(c)) return std::nullopt;
  }
  return probe;
}

std::string Composer::wholeReading(const std::string& letters) const {
  std::optional<Reading> syllable = spell(letters);
  return syllable && syllable->isWhole() ? syllable->symbols() + kAnyTone : std::string();
}

bool Composer::cutsByLetters() const {
  Romanization romanization = reading_.romanization();
  return romanization != Romanization::kNone && romanization != Romanization::kGwoyeu && romanization < Romanization::kMicrosoft;
}

bool Composer::asTyped(size_t at) const {
  const std::string& letters = typed_[at];
  return !letters.empty() && std::all_of(letters.begin(), letters.end(), [](unsigned char c) { return std::isalpha(c); }) &&
         grid_.readings()[at].back() == kAnyTone;
}

bool Composer::chosenAt(size_t at) const {
  return std::any_of(segments_.begin(), segments_.end(), [&](const Segment& segment) {
    return segment.chosen && at >= segment.start && at < segment.start + segment.length;
  });
}

std::vector<std::pair<std::string, std::string>> Composer::shiftedCuts(const std::string& first, const std::string& second) const {
  std::vector<std::pair<std::string, std::string>> cuts;
  auto offer = [&](const std::string& head, const std::string& tail) {
    // Words excluded may leave a syllable with none, which the grid would not take.
    auto goesIn = [this](const std::string& letters) {
      const std::string reading = wholeReading(letters);
      return !reading.empty() && dictionary_->hasUnigrams(reading);
    };
    if (goesIn(head) && goesIn(tail)) cuts.emplace_back(head, tail);
  };
  if (movesBetweenSyllables(first.back())) offer(first.substr(0, first.size() - 1), first.back() + second);
  if (movesBetweenSyllables(second.front())) offer(first + second.front(), second.substr(1));
  return cuts;
}

std::vector<std::string> Composer::shiftedReadings(size_t at) const {
  std::vector<std::string> readings;
  // Only the last ' is remembered, so nothing before it moves.
  if (!cutsByLetters() || at < apostropheCursor_ || !asTyped(at) || !asTyped(at + 1)) return readings;
  for (const auto& [head, tail] : shiftedCuts(typed_[at], typed_[at + 1])) {
    readings.push_back(wholeReading(head) + kSeparator + wholeReading(tail));
  }
  return readings;
}

// How likely two syllables are, as the walk weighs them: their word's score, or their best words' together.
double Composer::likelihood(const std::string& first, const std::string& second) const {
  constexpr double kNoWord = -std::numeric_limits<double>::infinity();
  auto best = [&](const std::string& reading) {
    double score = kNoWord;
    for (const auto& unigram : dictionary_->getUnigrams(reading)) score = std::max(score, unigram.score());
    return score;
  };
  return std::max(best(first + kSeparator + second), best(first) + best(second));
}

void Composer::retype(size_t before, const std::vector<std::string>& cut) {
  hideReading();
  for (size_t i = 0; i < before; i++) deleteReadingBeforeCursor();
  for (size_t i = 0; i < cut.size(); i++) {
    reading_ = *spell(cut[i]);
    bool last = i + 1 == cut.size();
    showReading(/*ending=*/!last);
    if (!last) endReading();
  }
  walk();
}

void Composer::settleBoundary() {
  if (!cutsByLetters() || !readingShown_ || afterApostrophe_ || grid_.cursor() < 2) return;
  size_t previous = grid_.cursor() - 2;
  if (previous < apostropheCursor_ || chosenAt(previous) || !asTyped(previous)) return;
  const std::string first = typed_[previous], second = reading_.composedString();
  const std::string firstReading = wholeReading(first), secondReading = wholeReading(second);
  if (firstReading.empty() || secondReading.empty()) return;
  double best = likelihood(firstReading, secondReading);
  std::vector<std::string> better;
  for (const auto& [head, tail] : shiftedCuts(first, second)) {
    double score = likelihood(wholeReading(head), wholeReading(tail));
    if (score <= best) continue;
    best = score;
    better = {head, tail};
  }
  if (!better.empty()) retype(/*before=*/1, better);
}
// A romanization's open syllable that `key` cannot go on spelling, after a whole one typed without a tone, may
// have begun with that one's last letters instead (bang o, then n: ban gon, as bangong is 辦公). They move to it
// when that way `key` goes on spelling, and the syllable left is whole; fangan stays fang an, which goes on.
bool Composer::resplit(char key) {
  constexpr size_t kSyllablesBefore = 2, kLongestSpelling = 7;
  if (!cutsByLetters() || reading_.isEmpty() || afterApostrophe_ || !std::isalpha(static_cast<unsigned char>(key))) return false;
  if (reading_.continues(key)) return false;  // tia may be on its way to tian

  // The syllables before the open one that are still as typed: no tone, not chosen, no punctuation.
  std::vector<std::string> pieces;
  for (size_t at = grid_.cursor() - (readingShown_ ? 1 : 0); at > apostropheCursor_ && pieces.size() < kSyllablesBefore; at--) {
    if (chosenAt(at - 1) || !asTyped(at - 1)) break;
    pieces.insert(pieces.begin(), typed_[at - 1]);
  }
  size_t before = pieces.size();

  // What a cut costs: its syllables short of whole, then its syllables.
  using Cost = std::pair<size_t, size_t>;
  auto cost = [&](const std::string& piece, bool last) -> std::optional<Cost> {
    std::optional<Reading> syllable = spell(piece);
    if (!syllable) return std::nullopt;
    if (syllable->isWhole()) {
      if (!last && !dictionary_->hasUnigrams(syllable->symbols() + kAnyTone)) return std::nullopt;
      return Cost{0, 1};
    }
    // Before the last, only an initial alone stands short of a whole syllable.
    if (!last && !(abbreviated_ && dictionary_->hasUnigrams(syllable->symbols() + Reading::kInitialSuffix))) return std::nullopt;
    return Cost{1, 1};
  };

  const std::string open = reading_.composedString();
  std::vector<std::string> greedy = pieces;
  greedy.insert(greedy.end(), {open, std::string(1, key)});
  std::string letters;
  for (const std::string& piece : greedy) letters += piece;

  Cost unreachable{letters.size() + 1, 0};
  Cost greedyCost{0, 0};
  for (size_t i = 0; i < greedy.size(); i++) {
    std::optional<Cost> piece = cost(greedy[i], i + 1 == greedy.size());
    if (!piece) {
      greedyCost = unreachable;
      break;
    }
    greedyCost = {greedyCost.first + piece->first, greedyCost.second + piece->second};
  }
  // The cheapest cut of the letters from each place to the end, longer syllables first among equals.
  std::vector<Cost> best(letters.size() + 1, unreachable);
  std::vector<size_t> next(letters.size() + 1, 0);
  best[letters.size()] = {0, 0};
  for (size_t from = letters.size(); from-- > 0;) {
    for (size_t length = std::min(kLongestSpelling, letters.size() - from); length > 0; length--) {
      size_t to = from + length;
      if (best[to] == unreachable) continue;
      std::optional<Cost> piece = cost(letters.substr(from, length), to == letters.size());
      if (!piece) continue;
      Cost total{piece->first + best[to].first, piece->second + best[to].second};
      if (total < best[from]) {
        best[from] = total;
        next[from] = to;
      }
    }
  }
  if (!(best[0] < greedyCost)) return false;

  std::vector<std::string> cut;
  for (size_t from = 0; from < letters.size(); from = next[from]) cut.push_back(letters.substr(from, next[from] - from));
  retype(before, cut);
  return true;
}
bool Composer::moveInitialForward(char key) {
  Romanization romanization = reading_.romanization();
  if (romanization == Romanization::kNone || romanization == Romanization::kGwoyeu || romanization >= Romanization::kMicrosoft) return false;
  if (afterApostrophe_) return false;  // the syllables were cut where ' said
  size_t open = readingShown_ ? 1 : 0;
  if (grid_.cursor() < open + 1) return false;
  size_t previous = grid_.cursor() - open - 1;
  const std::string& before = grid_.readings()[previous];
  const std::string letters = typed_[previous];  // a copy: the syllable goes out of typed_ below
  // Letters as the composer spells them: each goes on spelling the syllable, which is `whole` at the end.
  auto spell = [romanization](const std::string& keys, bool whole) -> std::optional<Reading> {
    Reading probe(nullptr, romanization);
    for (char k : keys) {
      if ((!probe.isEmpty() && !probe.continues(k)) || !probe.combineKey(k)) return std::nullopt;
    }
    if (whole && !probe.isWhole()) return std::nullopt;
    return probe;
  };
  std::optional<Reading> typed = spell(letters, true);
  if (!typed || typed->symbols() + kAnyTone != before) return false;  // typed with a tone, or not as these letters spell
  for (size_t cut = letters.size() - 1; cut > 0; cut--) {
    std::optional<Reading> rest = spell(letters.substr(0, cut), true);
    if (!rest || !spell(letters.substr(cut) + reading_.composedString() + key, false)) continue;
    std::string reading = rest->symbols() + kAnyTone;
    if (!dictionary_->hasUnigrams(reading)) continue;
    std::string moved = letters.substr(cut) + reading_.composedString();
    hideReading();
    deleteReadingBeforeCursor();
    insertReading(reading, letters.substr(0, cut));
    reading_.clear();
    for (char k : moved) reading_.combineKey(k);
    return true;
  }
  return false;
}

// Puts the open syllable in the grid, toneless, when the dictionary has it, so its word shows.
// Without abbreviated or openWord_ only when `ending` it: until then it shows as its symbols, as the
// word and its candidates would change with each key. A romanization's goes in anyway: its letters show
// in the composition regardless, and it is mostly typed without tones.
void Composer::showReading(bool ending) {
  bool early = abbreviated_ || openWord_ || ending || reading_.romanized();
  if ((reading_.hasToneMarker() && !reading_.spelled()) || !early) return;
  std::string reading;
  bool partial = reading_.romanized() && !reading_.isWhole();
  if (!reading_.syllable().isEmpty()) {
    reading = reading_.symbols();
    if (!reading_.spelled()) reading += partial && abbreviated_ ? Reading::kInitialSuffix : "*";
  }
  // Letters that spell no syllable yet (tia), or an initial alone that abbreviated does not stand for,
  // stand for the syllables they begin, as Rime completes them: the word and the candidates stay
  // rather than going back to letters until the next key.
  if (partial && !(abbreviated_ && !reading.empty() && dictionary_->hasUnigrams(reading))) {
    std::string completions = Reading::Completions(reading_.romanization(), reading_.composedString());
    reading = completions.empty() ? "" : completions + kAnyTone;
  }
  readingShown_ = !reading.empty() && dictionary_->hasUnigrams(reading) && insertReading(reading, lettersOf(reading_));
}

bool Composer::insertReading(const std::string& reading, const std::string& letters) {
  size_t at = grid_.cursor();
  if (!grid_.insertReading(reading)) return false;
  if (at < apostropheCursor_) apostropheCursor_++;
  typed_.insert(typed_.begin() + static_cast<std::ptrdiff_t>(at), letters);
  return true;
}

void Composer::deleteReadingBeforeCursor() {
  size_t at = grid_.cursor();
  if (!grid_.deleteReadingBeforeCursor()) return;
  typed_.erase(typed_.begin() + static_cast<std::ptrdiff_t>(at - 1));
  if (at <= apostropheCursor_) apostropheCursor_--;
}

bool Composer::deleteReadingAfterCursor() {
  size_t at = grid_.cursor();
  if (!grid_.deleteReadingAfterCursor()) return false;
  typed_.erase(typed_.begin() + static_cast<std::ptrdiff_t>(at));
  if (at < apostropheCursor_) apostropheCursor_--;
  return true;
}

std::string Composer::lettersOf(const Reading& reading) const {
  return reading.romanized() && reading.romanization() < Romanization::kMicrosoft ? reading.composedString() : "";
}

std::string Composer::openSpelling() const {
  if (pinyin_) return pinyin_->openSpelling();
  std::string letters = reading_.composedString();
  if (reading_.romanization() < Romanization::kMicrosoft || letters.empty()) return letters;
  // A lone initial's symbols (ㄕ) would spell its whole syllable (shi) without the suffix.
  std::string spelled = Reading::Spell(reading_.romanization(), reading_.symbols() + (reading_.isWhole() ? "" : Reading::kInitialSuffix));
  return spelled.empty() ? letters : spelled;
}

// Takes the open syllable out of the grid, to change it.
void Composer::hideReading() {
  if (readingShown_) deleteReadingBeforeCursor();
  readingShown_ = false;
}

// Closes the open syllable; a shown one stays in the grid without a tone.
void Composer::endReading() {
  readingShown_ = false;
  afterApostrophe_ = false;
  reading_.clear();
}

void Composer::showSymbols() {
  if (pinyin_) return pinyin_->showSymbols();
  if (!readingShown_) return;
  hideReading();  // the symbols stay open, so pendingReading() has them
  walk();
}

void Composer::setCursor(size_t cursor) {
  if (pinyin_) return pinyin_->setCursor(cursor);
  endReading();
  grid_.setCursor(std::min(cursor, grid_.length()));
}

void Composer::clearPendingReading() {
  if (pinyin_) return pinyin_->clearPendingReading();
  bool shown = readingShown_;
  hideReading();
  reading_.clear();
  if (shown) walk();
}

void Composer::endOpenSyllable() {
  if (pinyin_) return pinyin_->endOpenSyllable();
  if (readingShown_ || reading_.isEmpty()) return;
  showReading(/*ending=*/true);
  if (!readingShown_) return;  // symbols that make no syllable stay as they are
  endReading();
  walk();
}

std::string Composer::punctuationReading(char key, bool control) const {
  // McBopomofo's Ctrl readings are every layout's. Microsoft 注音's Ctrl+Shift+/ and Ctrl+Shift+; type ？ and ：,
  // which are what those keys type with Shift alone.
  if (control && key != '?' && key != ':') {
    std::string reading = "_ctrl_punctuation_" + std::string(1, key);
    return lm_->hasUnigrams(reading) ? reading : "";
  }
  // The layout's own first, as McBopomofo: its Zhuyin keys leave other keys for punctuation.
  for (const std::string& prefix : {"_punctuation_" + reading_.keyboardLayout()->name() + "_", std::string("_punctuation_")}) {
    if (lm_->hasUnigrams(prefix + std::string(1, key))) return prefix + std::string(1, key);
  }
  return "";
}

bool Composer::insertPunctuation(char key, bool control) {
  if (pinyin_) return pinyin_->insertPunctuation(key, control);
  std::string reading = punctuationReading(key, control);
  return !reading.empty() && insertSymbols(reading);
}

bool Composer::insertLiteral(const std::string& text) {
  if (pinyin_) return pinyin_->insertLiteral(text);
  return insertSymbols(kLiteral + text);
}

bool Composer::insertSymbols(const std::string& reading, const std::string& letters) {
  if (pinyin_) return pinyin_->insertSymbols(reading, letters);
  if (!lm_->hasUnigrams(reading)) return false;
  if (!readingShown_) showReading(/*ending=*/true);  // the open syllable goes in as its word
  endReading();
  insertReading(reading, letters);
  undoableChoices_.clear();
  walk();
  return true;
}

bool Composer::isSyllableKeys(const std::string& keys) const {
  if (pinyin_) return pinyin_->isSyllableKeys(keys);
  if (keys.empty()) return false;
  std::string typed = keys.back() == ' ' ? keys.substr(0, keys.size() - 1) : keys;
  if (typed.empty() || typed.find(' ') != std::string::npos) return false;
  if (reading_.romanized()) {
    // Letters that split into whole syllables as typing splits them (women is ㄨㄛ ㄇㄣ), then a
    // tone digit, a space or neither for the last.
    char last = typed.back();
    bool toned = last == '1' || Reading::ToneOf(last);
    if (toned && keys.back() == ' ') return false;
    Reading probe(nullptr, reading_.romanization());
    std::vector<std::string> readings;
    for (char key : toned ? typed.substr(0, typed.size() - 1) : typed) {
      if (!probe.isEmpty() && !probe.continues(key)) {
        if (!probe.isWhole()) return false;
        readings.push_back(probe.symbols() + (probe.spelled() ? "" : std::string(1, kAnyTone)));
        probe.clear();
      }
      if (!probe.isValidKey(key) || Reading::ToneOf(key) || key == '1') return false;
      probe.combineKey(key);
    }
    if (!probe.isWhole() || (toned && probe.spelled())) return false;
    std::string tone = toned ? Reading::ToneMark(Reading::ToneOf(last)) : probe.spelled() || keys.back() == ' ' ? "" : std::string(1, kAnyTone);
    readings.push_back(probe.symbols() + tone);
    return std::all_of(readings.begin(), readings.end(), [&](const std::string& reading) { return dictionary_->hasUnigrams(reading); });
  }
  const BopomofoKeyboardLayout* layout = reading_.keyboardLayout();
  BopomofoSyllable syllable = layout->syllableFromKeySequence(typed);
  bool hasTone = syllable.hasToneMarker(), space = keys.back() == ' ';
  if (hasTone && space) return false;  // a tone key ends it, a space for the first tone, or neither for any tone
  if (!hasTone && !space && typed.size() == 1) return false;  // a lone symbol only stands for a syllable
  std::string reading = syllable.composedString() + (hasTone || space ? "" : std::string(1, kAnyTone));
  return layout->keySequenceFromSyllable(syllable) == typed && dictionary_->hasUnigrams(reading);
}

bool Composer::isToneKey(char key) const {
  if (pinyin_) return pinyin_->isToneKey(key);
  if (reading_.romanized()) return key >= '1' && key <= '5';
  std::vector<BopomofoSyllable::Component> components = reading_.keyboardLayout()->keyToComponents(key);
  return components.size() == 1 && BopomofoSyllable(components[0]).hasToneMarker();
}

size_t Composer::overflow(size_t limit) const {
  if (pinyin_) return pinyin_->overflow(limit);
  size_t count = 0;
  for (size_t i = 0; i + 1 < segments_.size() && grid_.length() - count > limit; i++) {
    count = segments_[i].start + segments_[i].length;
  }
  return count;
}

std::string Composer::popFront(size_t count) {
  if (pinyin_) return pinyin_->popFront(count);
  std::string text;
  for (const Segment& segment : segments_) {
    if (segment.start < count) text += segment.text;
  }
  size_t cursor = grid_.cursor();
  grid_.setCursor(count);
  while (grid_.cursor() > 0) deleteReadingBeforeCursor();
  grid_.setCursor(cursor - count);
  recentSinglePicks_.clear();  // their positions were counted from the words taken out
  undoableChoices_.clear();
  setTextBefore(decoder_.hanBefore() + text);
  walk();
  return text;
}

std::optional<size_t> Composer::undoChoice() {
  if (pinyin_) return pinyin_->undoChoice();
  if (undoableChoices_.empty()) return std::nullopt;
  Choice choice = std::move(undoableChoices_.back());
  undoableChoices_.pop_back();
  auto word = std::find_if(segments_.begin(), segments_.end(), [&](const Segment& segment) {
    return segment.chosen && segment.start == choice.start && segment.length == choice.length;
  });
  if (word == segments_.end()) return std::nullopt;  // deleted or changed since it was chosen
  size_t cursor = grid_.cursor();
  grid_.setCursor(choice.start + choice.length);
  for (size_t i = 0; i < choice.length; i++) deleteReadingBeforeCursor();
  for (size_t i = 0; i < choice.readings.size(); i++) insertReading(choice.readings[i], choice.letters[i]);
  if (cursor >= choice.start + choice.length) cursor = cursor - choice.length + choice.readings.size();
  grid_.setCursor(std::min(cursor, grid_.length()));
  recentSinglePicks_.clear();
  walk();
  return choice.start;
}

bool Composer::backspace() {
  if (pinyin_) return pinyin_->backspace();
  if (!reading_.isEmpty()) {
    bool shown = readingShown_;
    hideReading();
    reading_.backspace();
    showReading();
    if (shown || readingShown_) walk();
    return true;
  }
  if (grid_.length() == 0) return false;
  afterApostrophe_ = false;  // the syllable spelled again open follows no '
  // A romanization's syllable, shown as its letters, loses its last one: hao3 becomes hao, then ha.
  // A word picked from the candidates, shown as itself, goes whole.
  std::string letters;
  size_t before = grid_.cursor() - 1;
  if (reading_.romanized() && before < grid_.readings().size()) {
    auto segment = std::find_if(segments_.begin(), segments_.end(),
                                [&](const Segment& s) { return before >= s.start && before < s.start + s.length; });
    if (segment != segments_.end() && !segment->chosen && segment->reading[0] != '_') {
      const std::string& reading = grid_.readings()[before];
      Romanization romanization = reading_.romanization();
      if (!typed_[before].empty()) {
        letters = typed_[before];
      } else if (romanization < Romanization::kMicrosoft) {
        letters = Reading::Spell(romanization, reading);
      } else if (!reading.ends_with(Reading::kInitialSuffix)) {  // a lone initial was one key, and goes whole
        // 雙拼's spelling is 漢語拼音's, which its keys do not type: its own keys, then the tone typed, 1 for
        // a syllable with neither a mark nor kAnyTone. The keys of the first syllable they stand for (lr:
        // ㄌㄨㄢ/ㄌㄩㄢ) are those of all. shortcut: of a syllable's several keys (微軟's oa and aa for a), the
        // first, not necessarily those typed; keep the typed keys in typed_ if that matters.
        bool anyTone = reading.ends_with(kAnyTone);
        std::string spelled = Reading::Spell(romanization, reading);
        std::string first = reading.substr(0, anyTone ? reading.size() - 1 : reading.size());
        letters = Reading::inputSpelling(romanization, first.substr(0, first.find(Reading::kOr)));
        if (!letters.empty() && !anyTone) letters += !spelled.empty() && Reading::ToneOf(spelled.back()) ? spelled.back() : '1';
      }
    }
  }
  deleteReadingBeforeCursor();
  if (!letters.empty()) {
    letters.pop_back();
    for (char key : letters) typeReadingKey(key);  // spelled again, open
  }
  walk();
  return true;
}

bool Composer::deleteForward() {
  if (pinyin_) return pinyin_->deleteForward();
  if (!deleteReadingAfterCursor()) return false;
  walk();
  return true;
}

void Composer::setTextBefore(const std::string& text) {
  if (pinyin_) return pinyin_->setTextBefore(text);
  decoder_.setTextBefore(text);
  walk();
}

void Composer::setSentenceModel(std::shared_ptr<const SentenceModel> sentences) {
  sentences_ = sentences && sentences->isLoaded() ? sentences : nullptr;
  if (pinyin_) return pinyin_->setSentenceModel(sentences_);
  decoder_.setSentenceModel(sentences_);
  walk();
}

bool Composer::refine() {
  if (pinyin_) return pinyin_->refine();
  if (!decoder_.refinePending()) return false;
  std::string before = text();
  refining_ = keepMemo_ = true;
  walk();
  refining_ = keepMemo_ = false;
  return text() != before;
}

void Composer::setUserChoices(std::shared_ptr<UserChoices> userChoices) {
  userChoices_ = std::move(userChoices);
  if (pinyin_) return pinyin_->setUserChoices(userChoices_);
  static_cast<TonelessModel&>(*dictionary_).setUserChoices(userChoices_);
  decoder_.setUserChoices(userChoices_);
  walk();
}

void Composer::clear() {
  if (pinyin_) return pinyin_->clear();
  recentSinglePicks_.clear();
  undoableChoices_.clear();
  apostropheCursor_ = 0;
  endReading();
  grid_.clear();
  typed_.clear();
  segments_.clear();
  segmentWords_.clear();
  sentenceAlternatives_.clear();
  static_cast<TonelessModel&>(*dictionary_).clearLookups();
  // A composition reads pages all over the models; the next one reads its own.
  if (bigram_) bigram_->releasePages();
  if (chars_) chars_->releasePages();
  if (sentences_) sentences_->releasePages();
  if (auto* lexicon = dynamic_cast<Lexicon*>(lm_.get())) lexicon->releasePages();
  FileReads::DropCache();
  // Likewise its working memory, which every input context would otherwise keep: the sentence model's states
  // (10 MB), and on glibc what was freed, which stays in the process until asked back.
  decoder_.clearMemory();
#ifdef __GLIBC__
  malloc_trim(0);
#elif defined(__APPLE__)
  malloc_zone_pressure_relief(nullptr, 0);
#endif
}

std::string Composer::text() const {
  if (pinyin_) return pinyin_->text();
  std::string result;
  for (const Segment& segment : segments_) result += segment.text;
  return result;
}

void Composer::walk() {
  // Every page of data.txt a lookup reads stays in the process until clear(), and the lookups of one long
  // composition read nearly all of it (17 MB): what the keys before read goes back at every walk.
  if (auto* lexicon = dynamic_cast<Lexicon*>(lm_.get())) lexicon->releasePages();
  // Backspaced away, the composition ends as clear() ends it.
  if (grid_.length() == 0) static_cast<TonelessModel&>(*dictionary_).forgetMacros();
  const std::vector<ReadingGrid::Span>& spans = grid_.spans();
  Lattice lattice;
  lattice.length = spans.size();
  lattice.unitReadings = grid_.readings();
  lattice.allowPickExtension = !reading_.romanized();
  lattice.allowSandhi = !reading_.romanized();
  lattice.markDoubtful = !reading_.romanized();
  lattice.softSingleToneless = true;
  lattice.isRomanized = reading_.romanized();
  lattice.readingShown = readingShown_;
  lattice.keepMemo = keepMemo_;
  lattice.refining = refining_;
  lattice.nodes.reserve(spans.size() * 3);
  for (size_t start = 0; start < spans.size(); start++) {
    for (size_t length = 1; length <= spans[start].maxLength(); length++) {
      const ReadingGrid::NodePtr& node = spans[start].nodeOf(length);
      if (!node) continue;
      LatticeNode ln;
      ln.start = start;
      ln.length = length;
      ln.unitCount = length;
      ln.reading = node->reading();
      ln.punctuation = !ln.reading.empty() && ln.reading[0] == '_';
      ln.overridden = node->isOverridden();
      if (ln.overridden) {
        ln.overrideValue = node->value();
        ln.overrideScore = node->score();
        ln.overrideLift = node->score() - node->currentUnigram().score();
      } else {
        ln.unigramsRef = &node->unigrams();
      }
      lattice.nodes.push_back(std::move(ln));
    }
  }
  DecodeResult res = decoder_.decode(lattice);
  segments_ = std::move(res.segments);
  segmentWords_ = std::move(res.segmentWords);
  sentenceAlternatives_ = std::move(res.sentenceAlternatives);
}

std::optional<Segment> Composer::segmentFrom(size_t start) const {
  if (pinyin_) return pinyin_->segmentFrom(start);
  for (const Segment& segment : segments_) {
    if (start < segment.start || start >= segment.start + segment.length) continue;
    if (start == segment.start) return segment;
    std::string reading = segment.reading;
    for (size_t skip = start - segment.start; skip > 0; skip--) {
      reading.erase(0, reading.find(grid_.readingSeparator()) + grid_.readingSeparator().size());
    }
    return Segment{"", reading, start, segment.start + segment.length - start, false};
  }
  return std::nullopt;
}

std::vector<std::pair<size_t, ReadingGrid::Candidate>> Composer::choices(const Segment& segment, bool fromEnd) {
  std::vector<std::pair<size_t, ReadingGrid::Candidate>> found;
  const std::vector<std::string>& readings = grid_.readings();
  // The words for readings [from, to): the grid's for what was typed, then the dictionary's for
  // the same syllables in other tones (偽造 for ㄨㄟˇ-ㄗㄠˋ), which the walk never takes on its own.
  auto add = [&](size_t from, size_t to, const ReadingGrid::Candidate* skip = nullptr) {
    std::string typed = readings[from];
    for (size_t i = from + 1; i < to; i++) typed += grid_.readingSeparator() + readings[i];
    std::vector<ReadingGrid::Candidate> own;
    for (const ReadingGrid::Candidate& candidate : grid_.candidatesAt(from)) {
      if (candidate.reading != typed) continue;
      if (skip && candidate.reading == skip->reading && candidate.value == skip->value) continue;
      own.push_back(candidate);
    }
    // A segment's own words come as the walk ranked them in context, the rest after them as before.
    std::vector<ptrdiff_t> ranks(own.size(), 0);
    for (size_t i = 0; i < segments_.size(); i++) {
      if (segments_[i].start != from || segments_[i].start + segments_[i].length != to) continue;
      const std::vector<std::string>& order = segmentWords_[i];
      for (size_t k = 0; k < own.size(); k++) ranks[k] = std::find(order.begin(), order.end(), own[k].value) - order.begin();
    }
    std::vector<size_t> byRank(own.size());
    for (size_t k = 0; k < own.size(); k++) byRank[k] = k;
    std::stable_sort(byRank.begin(), byRank.end(), [&](size_t a, size_t b) { return ranks[a] < ranks[b]; });
    // A syllable typed without a tone that also splits in two offers the split's words next to its
    // own best (餘額 beside 月 for yue), as ' would have typed them.
    auto addSplits = [&] {
      if (to != from + 1 && to != from + 2) return;
      for (const std::string& reading : to == from + 1 ? splitsOf(typed) : shiftedReadings(from)) {
        for (const auto& [toned, unigram] : static_cast<TonelessModel&>(*dictionary_).matches(reading)) {
          found.emplace_back(from, ReadingGrid::Candidate(toned, unigram.value(), unigram.rawValue()));
        }
      }
    };
    if (skip || byRank.empty()) addSplits();
    for (size_t k = 0; k < byRank.size(); k++) {
      found.emplace_back(from, own[byRank[k]]);
      if (!skip && k == 0) addSplits();
    }
    std::string anyTone = AnyTone(typed);
    if (typed.find('_') != std::string::npos || anyTone == typed) return;  // punctuation, or already in any tone
    for (const auto& [reading, unigram] : static_cast<TonelessModel&>(*dictionary_).matches(anyTone)) {
      if (reading != typed) found.emplace_back(from, ReadingGrid::Candidate(reading, unigram.value(), unigram.rawValue()));
    }
  };
  size_t end = segment.start + segment.length;
  // Promote competing sentence-level runner-up span right after the chosen segment (position #2)
  // when its length differs or it aligns with the segment, so cross-word ambiguities (e.g. 垃圾 vs 拉機)
  // are one keystroke away.
  auto injectSentenceAlternatives = [&] {
    if (sentenceAlternatives_.empty() || found.empty()) return;
    std::vector<std::pair<size_t, ReadingGrid::Candidate>> promoted;
    std::vector<bool> taken(found.size(), false);
    for (const SentenceAlternative& alt : sentenceAlternatives_) {
      bool matchesAnchor = fromEnd ? (alt.start + alt.length == end) : (alt.start == segment.start);
      if (!matchesAnchor || alt.text == segment.text) continue;
      size_t matchIdx = found.size();
      for (size_t i = 0; i < found.size(); i++) {
        if (found[i].first == alt.start && found[i].second.value == alt.text) {
          matchIdx = i;
          break;
        }
      }
      if (matchIdx == 0) continue;  // already #1
      if (matchIdx < found.size()) {
        if (!taken[matchIdx]) {
          taken[matchIdx] = true;
          promoted.emplace_back(found[matchIdx].first, found[matchIdx].second);
        }
      } else {
        promoted.emplace_back(alt.start, ReadingGrid::Candidate(alt.reading, alt.text, alt.text));
      }
    }
    if (promoted.empty()) return;
    std::vector<std::pair<size_t, ReadingGrid::Candidate>> reordered;
    reordered.reserve(found.size() + promoted.size());
    reordered.emplace_back(found[0].first, found[0].second);
    for (const auto& item : promoted) reordered.emplace_back(item.first, item.second);
    for (size_t i = 1; i < found.size(); i++) {
      if (!taken[i]) reordered.emplace_back(found[i].first, found[i].second);
    }
    found.swap(reordered);
  };
  if (!fromEnd) {
    const std::vector<ReadingGrid::Span>& spans = grid_.spans();
    size_t maxEnd = std::min(readings.size(), segment.start + ReadingGrid::kMaximumSpanLength);
    const auto node = segment.start < spans.size() ? spans[segment.start].nodeOf(segment.length) : nullptr;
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
    injectSentenceAlternatives();
    return found;
  }
  // Before the cursor: when the engine chose this segment itself (not a user override), lead with
  // its chosen word so the default highlight is #1; then the longer words that end where the
  // segment ends, longest first; then the segment's remaining words and the shorter ones, as ㄗˋ
  // of ㄉㄚˇ-ㄗˋ.
  size_t longest = end > ReadingGrid::kMaximumSpanLength ? end - ReadingGrid::kMaximumSpanLength : 0;
  const std::vector<ReadingGrid::Span>& spans = grid_.spans();
  const auto node = segment.start < spans.size() ? spans[segment.start].nodeOf(segment.length) : nullptr;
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
  injectSentenceAlternatives();
  return found;
}

// Puts `reading` in the grid in place of readings [start, start + length), as a word read in
// other tones than were typed is chosen.
void Composer::replaceReadings(size_t start, size_t length, const std::string& reading) {
  size_t cursor = grid_.cursor();
  grid_.setCursor(start + length);
  for (size_t i = 0; i < length; i++) deleteReadingBeforeCursor();
  size_t before = grid_.length();
  const std::string& separator = grid_.readingSeparator();
  for (size_t from = 0;;) {
    size_t to = reading.find(separator, from);
    insertReading(reading.substr(from, to - from));
    if (to == std::string::npos) break;
    from = to + separator.size();
  }
  // A cursor after them moves with the readings after them, which a split syllable has one more of.
  if (cursor >= start + length) cursor = cursor - length + (grid_.length() - before);
  grid_.setCursor(std::min(cursor, grid_.length()));  // a syllable with no words of its own does not go in
}

std::vector<std::string> Composer::splitsOf(const std::string& reading) const {
  std::vector<std::string> readings;
  if (!reading_.romanized() || reading.size() < 2 || reading.back() != kAnyTone || reading.find(kSeparator) != std::string::npos ||
      reading.find(Reading::kOr) != std::string::npos || reading[0] == '_') {
    return readings;
  }
  for (const auto& [first, second] : Reading::Splits(reading_.romanization(), reading.substr(0, reading.size() - 1))) {
    readings.push_back(first + kAnyTone + kSeparator + second + kAnyTone);
  }
  return readings;
}

std::vector<std::string> Composer::candidates(const Segment& segment, bool fromEnd) {
  if (pinyin_) return pinyin_->candidates(segment, fromEnd);
  std::vector<std::string> values;
  std::unordered_set<std::string> seen;
  for (const auto& [at, candidate] : choices(segment, fromEnd)) {
    if (seen.insert(candidate.value).second) values.push_back(candidate.value);
  }
  return values;
}

std::optional<std::pair<std::string, std::string>> Composer::wordIn(size_t from, size_t to) const {
  if (pinyin_) return pinyin_->wordIn(from, to);
  const std::vector<std::string>& readings = grid_.readings();
  if (from >= to || to > readings.size()) return std::nullopt;
  for (size_t i = from; i < to; i++) {
    if (readings[i][0] == '_') return std::nullopt;  // punctuation (_punctuation_…) is no part of a word
  }
  const std::string& separator = grid_.readingSeparator();
  std::string word, reading;
  for (const Segment& segment : segments_) {
    if (segment.start + segment.length <= from || segment.start >= to) continue;
    std::string typed;
    for (size_t i = segment.start; i < segment.start + segment.length; i++) typed += (i > segment.start ? separator : "") + readings[i];
    std::string own = ownReading(typed, segment.text);
    if (own.empty()) return std::nullopt;
    if (fuzzy_) {  // a word of a near sound is listed under what was typed, which is not its reading
      std::vector<Formosa::Gramambular2::LanguageModel::Unigram> words = lm_->getUnigrams(own);
      if (std::none_of(words.begin(), words.end(), [&](const auto& unigram) { return unigram.value() == segment.text; })) return std::nullopt;
    }
    std::vector<std::string> syllables;
    for (size_t at = 0;;) {
      size_t end = own.find(separator, at);
      syllables.push_back(own.substr(at, end - at));
      if (end == std::string::npos) break;
      at = end + separator.size();
    }
    if (syllables.size() != segment.length) return std::nullopt;
    // 日's words do not stand one character to a kana (漢字, か-ん-じ), so they go whole, when wholly selected.
    auto* lexicon = dynamic_cast<const Lexicon*>(lm_.get());
    if (lexicon && lexicon->isJapanese() && segment.start >= from && segment.start + segment.length <= to) {
      word += segment.text;
      reading += (reading.empty() ? "" : separator) + own;
      continue;
    }
    std::vector<size_t> starts;  // where each character begins
    for (size_t at = 0; at < segment.text.size();) {
      starts.push_back(at);
      NextCodePoint(segment.text, at);
    }
    starts.push_back(segment.text.size());
    if (starts.size() - 1 != segment.length) return std::nullopt;
    size_t first = std::max(from, segment.start) - segment.start, last = std::min(to, segment.start + segment.length) - segment.start;
    word += segment.text.substr(starts[first], starts[last] - starts[first]);
    for (size_t i = first; i < last; i++) reading += (reading.empty() ? "" : separator) + syllables[i];
  }
  return std::make_pair(word, reading);
}

std::string Composer::ownReading(const std::string& reading, const std::string& word, std::vector<std::string>* spelling) const {
  if (pinyin_) return pinyin_->ownReading(reading, word, spelling);
  if (reading.find(kAnyTone) == std::string::npos && reading.find(Reading::kOr) == std::string::npos) return reading;
  auto& dictionary = static_cast<TonelessModel&>(*dictionary_);
  for (const auto& [toned, unigram] : dictionary.matches(reading)) {
    if (unigram.value() == word) return toned;  // the likeliest, as matches() comes best first
  }
  for (const auto& split : dictionary.initialSplits(reading)) {
    if (spelling && (split.index >= spelling->size() || (*spelling)[split.index] != split.letters)) continue;
    for (const auto& [toned, unigram] : dictionary.matches(split.reading)) {
      if (unigram.value() != word) continue;
      // Keep the grid and cursor intact. Only the displayed spelling gains a space (bang → ban g).
      if (spelling) (*spelling)[split.index].insert(split.cut, 1, ' ');
      return toned;
    }
  }
  return "";
}

std::string Composer::readingOf(const Segment& segment, const std::string& value, bool fromEnd) {
  if (pinyin_) return pinyin_->readingOf(segment, value, fromEnd);
  for (const auto& [start, candidate] : choices(segment, fromEnd)) {
    if (candidate.value != value) continue;
    if (fuzzy_) {  // a word of a near sound is listed under what was typed, which is not its reading
      std::vector<Formosa::Gramambular2::LanguageModel::Unigram> own = lm_->getUnigrams(candidate.reading);
      if (std::none_of(own.begin(), own.end(), [&](const auto& unigram) { return unigram.value() == value; })) return "";
    }
    return candidate.reading;
  }
  return "";
}

void Composer::reloadWords() {
  if (pinyin_) return pinyin_->reloadWords();
  std::vector<std::string> readings = grid_.readings();
  size_t cursor = grid_.cursor();
  // A new dictionary, as the old one keeps the words it looked up.
  auto toneless = std::make_shared<TonelessModel>(std::static_pointer_cast<Lexicon>(lm_), abbreviated_, fuzzy_, reading_.romanization());
  toneless->setUserChoices(userChoices_);
  dictionary_ = std::move(toneless);
  grid_ = Formosa::Gramambular2::ReadingGrid(dictionary_);
  std::vector<std::string> typed = std::move(typed_);
  typed_.clear();
  size_t apostrophe = std::exchange(apostropheCursor_, 0);  // the same readings go back in
  // A syllable whose every word was just excluded does not go back in, so the cursor counts those that do.
  size_t kept = 0;
  for (size_t i = 0; i < readings.size(); i++) {
    if (insertReading(readings[i], typed[i]) && i < cursor) kept++;
  }
  grid_.setCursor(kept);
  apostropheCursor_ = std::min(apostrophe, grid_.length());
  walk();
}

bool Composer::forgetLearnedWord(const Segment& segment, const std::string& value, bool fromEnd) {
  if (pinyin_) return pinyin_->forgetLearnedWord(segment, value, fromEnd);
  if (!userChoices_) return false;
  std::string reading = readingOf(segment, value, fromEnd);
  if (reading.empty()) reading = segment.reading;
  if (!userChoices_->forget(reading, value)) return false;
  walk();
  return true;
}

bool Composer::choose(const Segment& segment, const std::string& value, bool fromEnd) {
  if (pinyin_) return pinyin_->choose(segment, value, fromEnd);
  // Found before walk() rebuilds segments_, which `segment` may belong to.
  std::string displaced = segment.text;
  for (const auto& [start, candidate] : choices(segment, fromEnd)) {
    if (candidate.value != value) continue;
    size_t length = std::count(candidate.reading.begin(), candidate.reading.end(), kSeparator) + 1;
    // A word of a syllable split in two (餘額 for yue) takes that one syllable's place.
    std::vector<std::string> splits = splitsOf(grid_.readings()[start]);
    size_t typedLength = std::find(splits.begin(), splits.end(), AnyTone(candidate.reading)) != splits.end() ? 1 : length;
    std::string typed = grid_.readings()[start];
    for (size_t i = start + 1; i < start + typedLength; i++) typed += grid_.readingSeparator() + grid_.readings()[i];
    Choice undo{start, length, {}, {}};
    for (size_t i = start; i < start + typedLength; i++) {
      undo.readings.push_back(grid_.readings()[i]);
      undo.letters.push_back(typedLetters(i));
    }
    if (typed != candidate.reading) replaceReadings(start, typedLength, candidate.reading);
    if (grid_.overrideCandidate(start, candidate)) {
      undoableChoices_.push_back(std::move(undo));
      endReading();  // a word chosen ends the syllable being typed
      walk();
      std::string previousReading, previousValue, hanContext = decoder_.hanBefore();
      for (const Segment& before : segments_) {
        if (before.start + before.length <= start) hanContext += before.text;
        if (before.start + before.length == start) {
          previousReading = before.reading;
          previousValue = before.text;
        }
      }
      if (candidate.reading[0] == '_') return true;  // punctuation picked is not learned
      // Confirming the engine's already-predicted word on the same span is not a correction signal.
      bool isDefaultPick = (start == segment.start && typedLength == segment.length && value == displaced);
      if (isDefaultPick) return true;
      if (userModel_) {
        userModel_->observe(UserKey(previousReading, previousValue, candidate.reading), value, Now());
      }
      if (userChoices_) {
        const auto& gridR = grid_.readings();
        std::string nextSyl = (start + length < gridR.size()) ? gridR[start + length] : "";
        userChoices_->observe(hanContext, nextSyl, candidate.reading, value, displaced);
        // Track consecutive single-char user picks (2-4 chars) for automatic new-word learning.
        if (length == 1 && CharModel::CodePoints(value).size() == 1) {
          if (!recentSinglePicks_.empty() && recentSinglePicks_.back().pos + 1 != start) {
            recentSinglePicks_.clear();
          }
          recentSinglePicks_.push_back({start, candidate.reading, value});
          if (recentSinglePicks_.size() > 4) recentSinglePicks_.erase(recentSinglePicks_.begin());
          if (recentSinglePicks_.size() >= 2) {
            std::string joinedReading, joinedWord;
            for (size_t i = 0; i < recentSinglePicks_.size(); i++) {
              if (i > 0) joinedReading += kSeparator;
              joinedReading += recentSinglePicks_[i].reading;
              joinedWord += recentSinglePicks_[i].word;
            }
            bool strongDict = false;
            for (const auto& u : lm_->getUnigrams(joinedReading)) {
              if (u.score() > -4.5) {
                strongDict = true;
                break;
              }
            }
            userChoices_->learnNewWord(joinedReading, joinedWord, strongDict);
          }
        } else {
          recentSinglePicks_.clear();
        }
      }
      return true;
    }
  }
  return false;
}

}  // namespace ProjectKey
