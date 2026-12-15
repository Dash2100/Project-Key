#include "ZhuyinComposer.h"

#include <algorithm>
#include <chrono>
#include <unordered_map>
#include <unordered_set>

#include "../FileReads.h"
#include "../InputMacro.h"
#include "../Utf8.h"

#ifdef __GLIBC__
#include <malloc.h>
#elif defined(__APPLE__)
#include <malloc/malloc.h>
#endif

namespace ProjectKey {

using Formosa::Gramambular2::LanguageModel;
using Formosa::Gramambular2::ReadingGrid;
using Formosa::Mandarin::BopomofoKeyboardLayout;
using Formosa::Mandarin::BopomofoReadingBuffer;
using Formosa::Mandarin::BopomofoSyllable;

namespace {

constexpr char kSeparator = '-';
constexpr char kLiteral[] = "_literal_";
constexpr double kFuzzyPenalty = 1.5;
constexpr size_t kMaxFuzzyReadings = 16;
constexpr std::pair<std::string_view, std::string_view> kFuzzyInitials[] = {{"ㄓ", "ㄗ"}, {"ㄔ", "ㄘ"}, {"ㄕ", "ㄙ"}};
constexpr std::pair<std::string_view, std::string_view> kFuzzyFinals[] = {{"ㄣ", "ㄥ"}, {"ㄢ", "ㄤ"}};

double Now() {
  return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

std::string_view StripToneMarker(std::string_view syllable) {
  for (std::string_view tone : {"ˊ", "ˇ", "ˋ", "˙"}) {
    if (syllable.ends_with(tone)) return syllable.substr(0, syllable.size() - tone.size());
  }
  return syllable;
}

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
      if (!from.empty()) {
        alternatives.push_back(alternatives[i].substr(0, alternatives[i].size() - from.size()) + std::string(from == a ? b : a));
      }
    }
  }
  for (std::string& alternative : alternatives) alternative += tail;
  return alternatives;
}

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
  readings.erase(readings.begin());
  return readings;
}

std::string AnyTone(const std::string& reading) {
  std::string result;
  for (size_t start = 0;;) {
    size_t end = reading.find(kSeparator, start);
    std::string syllable = reading.substr(start, end - start);
    if (syllable.empty() || syllable.back() != IComposer::kAnyTone) {
      for (const std::string tone : {"ˊ", "ˇ", "ˋ", "˙"}) {
        if (syllable.ends_with(tone)) syllable.erase(syllable.size() - tone.size());
      }
      syllable += IComposer::kAnyTone;
    }
    if (start > 0) result += kSeparator;
    result += syllable;
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return result;
}

// Pure Zhuyin language-model wrapper supporting toneless (*), abbreviated lone symbols,
// fuzzy sounds (翹舌 / 前後鼻音), and learned new words from UserChoices.
class ZhuyinModel : public LanguageModel {
 public:
  ZhuyinModel(std::shared_ptr<Lexicon> lm, bool abbreviated, bool fuzzy)
      : lm_(std::move(lm)), abbreviated_(abbreviated), fuzzy_(fuzzy) {}

  std::vector<Unigram> getUnigrams(const std::string& reading) override {
    if (!fuzzy_ || reading.empty() || reading[0] == '_') return lookup(reading);
    auto cached = fuzzyCache_.find(reading);
    if (cached != fuzzyCache_.end()) return cached->second;
    std::vector<Unigram> unigrams = lookup(reading);
    std::unordered_set<std::string> values;
    for (const Unigram& unigram : unigrams) values.insert(unigram.value());
    for (const std::string& variant : FuzzyReadings(reading)) {
      for (const Unigram& unigram : lookup(variant)) {
        if (values.insert(unigram.value()).second) {
          unigrams.emplace_back(unigram.value(), unigram.score() - kFuzzyPenalty, unigram.rawValue());
        }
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
    if (reading.find(IComposer::kAnyTone) == std::string::npos || reading[0] == '_') {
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
      if (values.insert(unigram.value()).second) unigrams.push_back(unigram);
    }
    if (cache_.size() >= kCacheSize) cache_.clear();
    return cache_.emplace(reading, std::move(unigrams)).first->second;
  }

  const std::vector<std::pair<std::string, Unigram>>& matches(const std::string& reading) {
    auto cached = matchCache_.find(reading);
    if (cached != matchCache_.end()) return cached->second;
    std::vector<Typed> typed;
    for (size_t start = 0;;) {
      size_t end = reading.find(kSeparator, start);
      typed.push_back(Typed::Of(reading.substr(start, end - start), abbreviated_));
      if (end == std::string::npos) break;
      start = end + 1;
    }
    std::vector<std::pair<std::string, Unigram>> found;
    std::string_view previous;
    for (std::string_view row : lm_->rowsStartingWith(reading.substr(0, reading.find(IComposer::kAnyTone)))) {
      std::string_view key = row.substr(0, row.find(' '));
      if (key == previous) continue;
      previous = key;
      if (!Matches(typed, key)) continue;
      std::string toned(key);
      for (Unigram& unigram : lm_->getUnigrams(toned)) {
        if (unigram.value() != toned) found.emplace_back(toned, std::move(unigram));
      }
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.second.score() > b.second.score(); });
    if (matchCache_.size() >= kCacheSize) matchCache_.clear();
    if (std::any_of(found.begin(), found.end(), [](const auto& match) { return IsMacro(match.second); })) {
      macroReadings_.push_back(reading);
    }
    return matchCache_.emplace(reading, std::move(found)).first->second;
  }

  bool hasUnigrams(const std::string& reading) override {
    if (!fuzzy_ && reading.find(IComposer::kAnyTone) == std::string::npos) {
      if (lm_->hasUnigrams(reading)) return true;
      return userChoices_ && !reading.empty() && reading[0] != '_' && !userChoices_->newWordsFor(reading).empty();
    }
    return !getUnigrams(reading).empty();
  }

  void clearLookups() {
    fuzzyCache_.clear();
    cache_.clear();
    matchCache_.clear();
    macroReadings_.clear();
  }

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
  static bool IsMacro(const Unigram& unigram) { return unigram.rawValue().starts_with(kMacroPrefix); }

  struct Typed {
    std::string symbols;
    bool anyTone = false, anySyllable = false;

    static Typed Of(const std::string& syllable, bool abbreviated) {
      if (syllable.empty() || syllable.back() != IComposer::kAnyTone) return {syllable};
      std::string symbols = syllable.substr(0, syllable.size() - 1);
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
  bool abbreviated_, fuzzy_;
  std::unordered_map<std::string, std::vector<Unigram>> fuzzyCache_;
  std::unordered_map<std::string, std::vector<Unigram>> cache_;
  std::unordered_map<std::string, std::vector<std::pair<std::string, Unigram>>> matchCache_;
  std::vector<std::string> macroReadings_;
};

struct KeepMemo {
  explicit KeepMemo(bool& flag) : flag_(flag), was_(flag) { flag_ = true; }
  ~KeepMemo() { flag_ = was_; }
  bool& flag_;
  bool was_;
};

}  // namespace

ZhuyinComposer::ZhuyinComposer(std::shared_ptr<Lexicon> lm, std::shared_ptr<const Bigram> bigram,
                               std::shared_ptr<McBopomofo::UserOverrideModel> userModel,
                               double contextWeight, double trigramWeight,
                               std::shared_ptr<const CharModel> chars, double charWeight,
                               std::shared_ptr<const PersonalModel> personal,
                               bool abbreviated, bool omitTones, bool fuzzy,
                               const BopomofoKeyboardLayout* layout)
    : lm_(lm),
      dictionary_(std::make_shared<ZhuyinModel>(lm, abbreviated, fuzzy)),
      bigram_(bigram && bigram->isLoaded() ? bigram : nullptr),
      chars_(bigram_ && chars && chars->isLoaded() ? chars : nullptr),
      userModel_(userModel),
      decoder_(lm, bigram_, userModel, contextWeight, trigramWeight, chars_, charWeight, std::move(personal)),
      abbreviated_(abbreviated),
      omitTones_(omitTones),
      fuzzy_(fuzzy),
      grid_(dictionary_),
      reading_(layout) {}

IComposer::KeyResult ZhuyinComposer::typeReadingKey(char key, bool singleSyllable) {
  KeepMemo keep(keepMemo_);
  if (!reading_.isValidKey(key)) return KeyResult::kInvalid;
  undoableChoices_.clear();
  bool shown = readingShown_;
  if ((readingShown_ || !abbreviated_) && !reading_.isEmpty() && startsSyllable(key)) {
    if (singleSyllable) return KeyResult::kInvalid;
    if (!readingShown_) showReading(/*ending=*/true);
    shown = shown || readingShown_;
    endReading();
  }
  BopomofoReadingBuffer untoned = reading_;
  hideReading();
  reading_.combineKey(key);
  if (reading_.hasToneMarker() && !reading_.hasToneMarkerOnly()) return insertPendingSyllable(untoned);
  showReading();
  if (shown || readingShown_) walk();
  return KeyResult::kHandled;
}

IComposer::KeyResult ZhuyinComposer::completeWithFirstTone() {
  KeepMemo keep(keepMemo_);
  if (reading_.isEmpty()) return KeyResult::kInvalid;
  BopomofoReadingBuffer untoned = reading_;
  hideReading();
  return insertPendingSyllable(untoned);
}

IComposer::KeyResult ZhuyinComposer::insertPendingSyllable(const BopomofoReadingBuffer& untoned) {
  std::string syllable = reading_.composedString();
  if (joinPrevious(reading_.syllable())) {
    reading_.clear();
    walk();
    return KeyResult::kHandled;
  }
  reading_.clear();
  bool inserted = insertReading(syllable);
  if (!inserted && syllable.ends_with("ˊ")) {
    std::string tone3 = std::string(StripToneMarker(syllable)) + "ˇ";
    inserted = insertReading(tone3);
  }
  if (!inserted && syllable.ends_with("˙") && grid_.cursor() > 0) {
    std::string anyBase = std::string(StripToneMarker(syllable)) + kAnyTone;
    inserted = insertReading(anyBase);
  }
  if (!inserted) {
    reading_ = untoned;
    showReading();
    if (!readingShown_ && abbreviated_) reading_.clear();
  }
  walk();
  return inserted ? KeyResult::kHandled : KeyResult::kInvalid;
}

bool ZhuyinComposer::joinPrevious(const BopomofoSyllable& toned) {
  if (abbreviated_) return false;
  auto hasWord = [this](const std::string& reading) {
    for (const auto& unigram : dictionary_->getUnigrams(reading)) {
      if (unigram.value() != reading) return true;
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
      fits = previous.size() > 1 && previous.back() == kAnyTone && previous[0] != '_' &&
             previous.find(kSeparator) == std::string::npos;
      if (!fits) break;
      BopomofoSyllable symbols = BopomofoSyllable::FromComposedString(previous.substr(0, previous.size() - 1));
      fits = !(symbols.hasConsonant() && joined.hasConsonant()) &&
             !(symbols.hasMiddleVowel() && joined.hasMiddleVowel()) &&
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

bool ZhuyinComposer::startsSyllable(char key) const {
  if (!abbreviated_ && !dictionary_->hasUnigrams(reading_.syllable().composedString() + kAnyTone)) return false;
  const BopomofoKeyboardLayout* layout = reading_.keyboardLayout();
  BopomofoSyllable open = reading_.syllable();
  BopomofoSyllable joined = layout->syllableFromKeySequence(layout->keySequenceFromSyllable(open) + key);
  if (joined.hasToneMarker()) return false;
  BopomofoSyllable typed = layout->syllableFromKeySequence(std::string(1, key));
  auto lastPlace = [](const BopomofoSyllable& s) { return s.hasVowel() ? 3 : s.hasMiddleVowel() ? 2 : s.hasConsonant() ? 1 : 0; };
  if (!abbreviated_ && !omitTones_ && lastPlace(typed) == lastPlace(open)) return false;
  if (lastPlace(typed) <= lastPlace(open)) return true;
  return !dictionary_->hasUnigrams(joined.composedString() + kAnyTone);
}

void ZhuyinComposer::showReading(bool ending) {
  bool early = abbreviated_ || openWord_ || ending;
  if (reading_.hasToneMarker() || !early) return;
  std::string reading;
  if (!reading_.syllable().isEmpty()) {
    reading = reading_.composedString() + kAnyTone;
  }
  readingShown_ = !reading.empty() && dictionary_->hasUnigrams(reading) && insertReading(reading);
}

bool ZhuyinComposer::insertReading(const std::string& reading, const std::string& letters) {
  size_t at = grid_.cursor();
  if (!grid_.insertReading(reading)) return false;
  typed_.insert(typed_.begin() + static_cast<std::ptrdiff_t>(at), letters);
  return true;
}

void ZhuyinComposer::deleteReadingBeforeCursor() {
  size_t at = grid_.cursor();
  if (!grid_.deleteReadingBeforeCursor()) return;
  typed_.erase(typed_.begin() + static_cast<std::ptrdiff_t>(at - 1));
}

bool ZhuyinComposer::deleteReadingAfterCursor() {
  size_t at = grid_.cursor();
  if (!grid_.deleteReadingAfterCursor()) return false;
  typed_.erase(typed_.begin() + static_cast<std::ptrdiff_t>(at));
  return true;
}

void ZhuyinComposer::hideReading() {
  if (readingShown_) deleteReadingBeforeCursor();
  readingShown_ = false;
}

void ZhuyinComposer::endReading() {
  readingShown_ = false;
  reading_.clear();
}

void ZhuyinComposer::showSymbols() {
  if (!readingShown_) return;
  hideReading();
  walk();
}

void ZhuyinComposer::setCursor(size_t cursor) {
  endReading();
  grid_.setCursor(std::min(cursor, grid_.length()));
}

void ZhuyinComposer::clearPendingReading() {
  bool shown = readingShown_;
  hideReading();
  reading_.clear();
  if (shown) walk();
}

void ZhuyinComposer::endOpenSyllable() {
  if (readingShown_ || reading_.isEmpty()) return;
  showReading(/*ending=*/true);
  if (!readingShown_) return;
  endReading();
  walk();
}

std::string ZhuyinComposer::punctuationReading(char key, bool control) const {
  if (control && key != '?' && key != ':') {
    std::string reading = "_ctrl_punctuation_" + std::string(1, key);
    return lm_->hasUnigrams(reading) ? reading : "";
  }
  for (const std::string& prefix : {"_punctuation_" + reading_.keyboardLayout()->name() + "_", std::string("_punctuation_")}) {
    if (lm_->hasUnigrams(prefix + std::string(1, key))) return prefix + std::string(1, key);
  }
  return "";
}

bool ZhuyinComposer::insertPunctuation(char key, bool control) {
  std::string reading = punctuationReading(key, control);
  return !reading.empty() && insertSymbols(reading);
}

bool ZhuyinComposer::insertLiteral(const std::string& text) { return insertSymbols(kLiteral + text); }

bool ZhuyinComposer::insertSymbols(const std::string& reading, const std::string& letters) {
  if (!lm_->hasUnigrams(reading)) return false;
  if (!readingShown_) showReading(/*ending=*/true);
  endReading();
  insertReading(reading, letters);
  undoableChoices_.clear();
  walk();
  return true;
}

bool ZhuyinComposer::isSyllableKeys(const std::string& keys) const {
  if (keys.empty()) return false;
  std::string typed = keys.back() == ' ' ? keys.substr(0, keys.size() - 1) : keys;
  if (typed.empty() || typed.find(' ') != std::string::npos) return false;
  const BopomofoKeyboardLayout* layout = reading_.keyboardLayout();
  BopomofoSyllable syllable = layout->syllableFromKeySequence(typed);
  bool hasTone = syllable.hasToneMarker(), space = keys.back() == ' ';
  if (hasTone && space) return false;
  if (!hasTone && !space && typed.size() == 1) return false;
  std::string reading = syllable.composedString() + (hasTone || space ? "" : std::string(1, kAnyTone));
  return layout->keySequenceFromSyllable(syllable) == typed && dictionary_->hasUnigrams(reading);
}

bool ZhuyinComposer::isToneKey(char key) const {
  std::vector<BopomofoSyllable::Component> components = reading_.keyboardLayout()->keyToComponents(key);
  return components.size() == 1 && BopomofoSyllable(components[0]).hasToneMarker();
}

size_t ZhuyinComposer::overflow(size_t limit) const {
  size_t count = 0;
  for (size_t i = 0; i + 1 < segments_.size() && grid_.length() - count > limit; i++) {
    count = segments_[i].start + segments_[i].length;
  }
  return count;
}

std::string ZhuyinComposer::popFront(size_t count) {
  std::string text;
  for (const Segment& segment : segments_) {
    if (segment.start < count) text += segment.text;
  }
  size_t cursor = grid_.cursor();
  grid_.setCursor(count);
  while (grid_.cursor() > 0) deleteReadingBeforeCursor();
  grid_.setCursor(cursor - count);
  recentSinglePicks_.clear();
  undoableChoices_.clear();
  setTextBefore(decoder_.hanBefore() + text);
  walk();
  return text;
}

std::optional<size_t> ZhuyinComposer::undoChoice() {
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
  recentSinglePicks_.clear();
  walk();
  return choice.start;
}

bool ZhuyinComposer::backspace() {
  if (!reading_.isEmpty()) {
    bool shown = readingShown_;
    hideReading();
    reading_.backspace();
    showReading();
    if (shown || readingShown_) walk();
    return true;
  }
  if (grid_.length() == 0) return false;
  deleteReadingBeforeCursor();
  walk();
  return true;
}

bool ZhuyinComposer::deleteForward() {
  if (!deleteReadingAfterCursor()) return false;
  walk();
  return true;
}

void ZhuyinComposer::setTextBefore(const std::string& text) {
  decoder_.setTextBefore(text);
  walk();
}

void ZhuyinComposer::setSentenceModel(std::shared_ptr<const SentenceModel> sentences) {
  sentences_ = sentences && sentences->isLoaded() ? sentences : nullptr;
  decoder_.setSentenceModel(sentences_);
  walk();
}

bool ZhuyinComposer::refine() {
  if (!decoder_.refinePending()) return false;
  std::string before = text();
  refining_ = keepMemo_ = true;
  walk();
  refining_ = keepMemo_ = false;
  return text() != before;
}

void ZhuyinComposer::setUserChoices(std::shared_ptr<UserChoices> userChoices) {
  userChoices_ = std::move(userChoices);
  static_cast<ZhuyinModel&>(*dictionary_).setUserChoices(userChoices_);
  decoder_.setUserChoices(userChoices_);
  walk();
}

void ZhuyinComposer::clear() {
  recentSinglePicks_.clear();
  undoableChoices_.clear();
  endReading();
  grid_.clear();
  typed_.clear();
  segments_.clear();
  segmentWords_.clear();
  sentenceAlternatives_.clear();
  static_cast<ZhuyinModel&>(*dictionary_).clearLookups();
  if (bigram_) bigram_->releasePages();
  if (chars_) chars_->releasePages();
  if (sentences_) sentences_->releasePages();
  if (lm_) lm_->releasePages();
  FileReads::DropCache();
  decoder_.clearMemory();
#ifdef __GLIBC__
  malloc_trim(0);
#elif defined(__APPLE__)
  malloc_zone_pressure_relief(nullptr, 0);
#endif
}

std::string ZhuyinComposer::text() const {
  std::string result;
  for (const Segment& segment : segments_) result += segment.text;
  return result;
}

void ZhuyinComposer::walk() {
  if (lm_) lm_->releasePages();
  if (grid_.length() == 0) static_cast<ZhuyinModel&>(*dictionary_).forgetMacros();
  const std::vector<ReadingGrid::Span>& spans = grid_.spans();
  Lattice lattice;
  lattice.length = spans.size();
  lattice.unitReadings = grid_.readings();
  lattice.allowPickExtension = true;
  lattice.allowSandhi = true;
  lattice.markDoubtful = true;
  lattice.softSingleToneless = true;
  lattice.isRomanized = false;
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

std::optional<Segment> ZhuyinComposer::segmentFrom(size_t start) const {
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

std::vector<std::pair<size_t, ReadingGrid::Candidate>> ZhuyinComposer::choices(const Segment& segment, bool fromEnd) {
  std::vector<std::pair<size_t, ReadingGrid::Candidate>> found;
  const std::vector<std::string>& readings = grid_.readings();
  auto add = [&](size_t from, size_t to, const ReadingGrid::Candidate* skip = nullptr) {
    std::string typed = readings[from];
    for (size_t i = from + 1; i < to; i++) typed += grid_.readingSeparator() + readings[i];
    std::vector<ReadingGrid::Candidate> own;
    for (const ReadingGrid::Candidate& candidate : grid_.candidatesAt(from)) {
      if (candidate.reading != typed) continue;
      if (skip && candidate.reading == skip->reading && candidate.value == skip->value) continue;
      own.push_back(candidate);
    }
    std::vector<ptrdiff_t> ranks(own.size(), 0);
    for (size_t i = 0; i < segments_.size(); i++) {
      if (segments_[i].start != from || segments_[i].start + segments_[i].length != to) continue;
      const std::vector<std::string>& order = segmentWords_[i];
      for (size_t k = 0; k < own.size(); k++) ranks[k] = std::find(order.begin(), order.end(), own[k].value) - order.begin();
    }
    std::vector<size_t> byRank(own.size());
    for (size_t k = 0; k < own.size(); k++) byRank[k] = k;
    std::stable_sort(byRank.begin(), byRank.end(), [&](size_t a, size_t b) { return ranks[a] < ranks[b]; });
    for (size_t k = 0; k < byRank.size(); k++) found.emplace_back(from, own[byRank[k]]);
    std::string anyTone = AnyTone(typed);
    if (typed.find('_') != std::string::npos || anyTone == typed) return;
    for (const auto& [reading, unigram] : static_cast<ZhuyinModel&>(*dictionary_).matches(anyTone)) {
      if (reading != typed) found.emplace_back(from, ReadingGrid::Candidate(reading, unigram.value(), unigram.rawValue()));
    }
  };
  size_t end = segment.start + segment.length;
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
      if (matchIdx == 0) continue;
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
    injectSentenceAlternatives();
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
  injectSentenceAlternatives();
  return found;
}

void ZhuyinComposer::replaceReadings(size_t start, size_t length, const std::string& reading) {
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
  if (cursor >= start + length) cursor = cursor - length + (grid_.length() - before);
  grid_.setCursor(std::min(cursor, grid_.length()));
}

std::vector<std::string> ZhuyinComposer::candidates(const Segment& segment, bool fromEnd) {
  std::vector<std::string> values;
  std::unordered_set<std::string> seen;
  for (const auto& [at, candidate] : choices(segment, fromEnd)) {
    if (seen.insert(candidate.value).second) values.push_back(candidate.value);
  }
  return values;
}

std::optional<std::pair<std::string, std::string>> ZhuyinComposer::wordIn(size_t from, size_t to) const {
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
    std::string own = ownReading(typed, segment.text);
    if (own.empty()) return std::nullopt;
    if (fuzzy_) {
      auto words = lm_->getUnigrams(own);
      if (std::none_of(words.begin(), words.end(), [&](const auto& unigram) { return unigram.value() == segment.text; })) {
        return std::nullopt;
      }
    }
    std::vector<std::string> syllables;
    for (size_t at = 0;;) {
      size_t end = own.find(separator, at);
      syllables.push_back(own.substr(at, end - at));
      if (end == std::string::npos) break;
      at = end + separator.size();
    }
    if (syllables.size() != segment.length) return std::nullopt;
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

std::string ZhuyinComposer::ownReading(const std::string& reading, const std::string& word,
                                       std::vector<std::string>*) const {
  if (reading.find(kAnyTone) == std::string::npos) return reading;
  auto& dictionary = static_cast<ZhuyinModel&>(*dictionary_);
  for (const auto& [toned, unigram] : dictionary.matches(reading)) {
    if (unigram.value() == word) return toned;
  }
  return "";
}

std::string ZhuyinComposer::readingOf(const Segment& segment, const std::string& value, bool fromEnd) {
  for (const auto& [start, candidate] : choices(segment, fromEnd)) {
    if (candidate.value != value) continue;
    if (fuzzy_) {
      auto own = lm_->getUnigrams(candidate.reading);
      if (std::none_of(own.begin(), own.end(), [&](const auto& unigram) { return unigram.value() == value; })) return "";
    }
    return candidate.reading;
  }
  return "";
}

void ZhuyinComposer::reloadWords() {
  std::vector<std::string> readings = grid_.readings();
  size_t cursor = grid_.cursor();
  auto model = std::make_shared<ZhuyinModel>(lm_, abbreviated_, fuzzy_);
  model->setUserChoices(userChoices_);
  dictionary_ = std::move(model);
  grid_ = ReadingGrid(dictionary_);
  std::vector<std::string> typed = std::move(typed_);
  typed_.clear();
  size_t kept = 0;
  for (size_t i = 0; i < readings.size(); i++) {
    if (insertReading(readings[i], typed[i]) && i < cursor) kept++;
  }
  grid_.setCursor(kept);
  walk();
}

bool ZhuyinComposer::forgetLearnedWord(const Segment& segment, const std::string& value, bool fromEnd) {
  if (!userChoices_) return false;
  std::string reading = readingOf(segment, value, fromEnd);
  if (reading.empty()) reading = segment.reading;
  if (!userChoices_->forget(reading, value)) return false;
  walk();
  return true;
}

bool ZhuyinComposer::choose(const Segment& segment, const std::string& value, bool fromEnd) {
  std::string displaced = segment.text;
  for (const auto& [start, candidate] : choices(segment, fromEnd)) {
    if (candidate.value != value) continue;
    size_t length = std::count(candidate.reading.begin(), candidate.reading.end(), kSeparator) + 1;
    std::string typed = grid_.readings()[start];
    for (size_t i = start + 1; i < start + length; i++) typed += grid_.readingSeparator() + grid_.readings()[i];
    Choice undo{start, length, {}, {}};
    for (size_t i = start; i < start + length; i++) {
      undo.readings.push_back(grid_.readings()[i]);
      undo.letters.push_back(typedLetters(i));
    }
    if (typed != candidate.reading) replaceReadings(start, length, candidate.reading);
    if (grid_.overrideCandidate(start, candidate)) {
      undoableChoices_.push_back(std::move(undo));
      endReading();
      walk();
      std::string previousReading, previousValue, hanContext = decoder_.hanBefore();
      for (const Segment& before : segments_) {
        if (before.start + before.length <= start) hanContext += before.text;
        if (before.start + before.length == start) {
          previousReading = before.reading;
          previousValue = before.text;
        }
      }
      if (candidate.reading[0] == '_') return true;
      bool isDefaultPick = (start == segment.start && length == segment.length && value == displaced);
      if (isDefaultPick) return true;
      if (userModel_) {
        userModel_->observe(LatticeDecoder::UserKey(previousReading, previousValue, candidate.reading), value, Now());
      }
      if (userChoices_) {
        const auto& gridR = grid_.readings();
        std::string nextSyl = (start + length < gridR.size()) ? gridR[start + length] : "";
        userChoices_->observe(hanContext, nextSyl, candidate.reading, value, displaced);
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
