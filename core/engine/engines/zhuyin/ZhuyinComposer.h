// Pure Zhuyin (Bopomofo) composition engine: BopomofoReadingBuffer + ReadingGrid +
// toneless/abbreviated/fuzzy lookup feeding the shared LatticeDecoder.
// Zero dependencies on pinyin/ or japanese/.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "model/Bigram.h"
#include "model/CharModel.h"
#include "engines/IComposer.h"
#include "model/LatticeDecoder.h"
#include "model/Lexicon.h"
#include "model/MixedWords.h"
#include "model/PersonalModel.h"
#include "model/SentenceModel.h"
#include "model/UserChoices.h"
#include "Mandarin/Mandarin.h"
#include "UserOverrideModel.h"
#include "gramambular2/reading_grid.h"

namespace ProjectKey {

struct ZhuyinMixedConfig {
  std::shared_ptr<const MixedWords> mixedWords;
  std::function<bool(const std::string&)> isEnglish;
  bool englishEnabled = false;
  bool englishPhraseFirst = false;
};

class ZhuyinComposer final : public IComposer {
 public:
  ZhuyinComposer(std::shared_ptr<Lexicon> lm, std::shared_ptr<const Bigram> bigram = nullptr,
                 std::shared_ptr<McBopomofo::UserOverrideModel> userModel = nullptr,
                 double contextWeight = LatticeDecoder::kContextWeight,
                 double trigramWeight = LatticeDecoder::kTrigramWeight,
                 std::shared_ptr<const CharModel> chars = nullptr,
                 double charWeight = LatticeDecoder::kCharWeight,
                 std::shared_ptr<const PersonalModel> personal = nullptr,
                 bool abbreviated = true, bool omitTones = false, bool fuzzy = false,
                 const Formosa::Mandarin::BopomofoKeyboardLayout* layout =
                     Formosa::Mandarin::BopomofoKeyboardLayout::StandardLayout());

  bool isEmpty() const override { return grid_.length() == 0 && reading_.isEmpty() && pendingKeys_.empty(); }
  bool hasPendingReading() const override { return !reading_.isEmpty(); }
  bool isReadingKey(char key) const override { return reading_.isValidKey(key); }
  bool isToneKey(char key) const override;
  bool isSyllableKeys(const std::string& keys) const override;

  KeyResult typeReadingKey(char key, bool singleSyllable = false) override;
  KeyResult completeWithFirstTone() override;
  bool insertPunctuation(char key, bool control = false) override;
  bool hasPunctuation(char key, bool control = false) const override { return !punctuationReading(key, control).empty(); }
  bool insertSymbols(const std::string& reading, const std::string& letters = "") override;
  bool insertLiteral(const std::string& text) override;
  bool backspace() override;
  bool deleteForward() override;

  size_t overflow(size_t limit) const override;
  std::string popFront(size_t count) override;
  std::optional<size_t> undoChoice() override;

  size_t cursor() const override { return grid_.cursor(); }
  size_t readingCount() const override { return grid_.length(); }
  void setCursor(size_t cursor) override;
  void clearPendingReading() override;
  void showSymbols() override;
  void endOpenSyllable() override;

  void setTextBefore(const std::string& text) override;
  void clear() override;
  void setSentenceModel(std::shared_ptr<const SentenceModel> sentences) override;
  void setDeferredRerank(bool deferred) override { decoder_.setDeferredRerank(deferred); }
  void setOpenWord(bool openWord) override { openWord_ = openWord; }
  bool refinePending() const override { return decoder_.refinePending(); }
  bool refine() override;
  void setUserChoices(std::shared_ptr<UserChoices> userChoices) override;
  bool forgetLearnedWord(const Segment& segment, const std::string& value, bool fromEnd = false) override;
  void setProfile(Profile profile) override { decoder_.setProfile(profile); }
  void setMixedConfig(ZhuyinMixedConfig config);
  void setLeadingCapital(char capital) override;
  bool trailingPureEnglish() const override;
  bool insertEnglishSpace() override;

  const std::vector<Segment>& segments() const override { return segments_; }
  std::string pendingReading() const override { return readingShown_ ? "" : reading_.composedString(); }
  std::string shownReading() const override { return readingShown_ ? reading_.composedString() : ""; }
  std::string openSpelling() const override { return reading_.composedString(); }
  std::string text() const override;
  std::string typedLetters(size_t index) const override { return index < typed_.size() ? typed_[index] : ""; }

  std::optional<std::pair<std::string, std::string>> wordIn(size_t from, size_t to) const override;
  std::string ownReading(const std::string& reading, const std::string& word,
                         std::vector<std::string>* spelling = nullptr) const override;
  std::optional<Segment> segmentFrom(size_t start) const override;
  std::vector<std::string> candidates(const Segment& segment, bool fromEnd = false) override;
  std::string readingOf(const Segment& segment, const std::string& value, bool fromEnd = false) override;
  void reloadWords() override;
  bool choose(const Segment& segment, const std::string& value, bool fromEnd = false) override;

 private:
  struct MixedSlot {
    std::string display;           // shown in preedit (strips leadingCapital_ when hasLeadingCapital)
    std::string candidateDisplay;  // shown in candidates (full form, e.g. GitHub, Hello, CP值)
    std::string rawKeys;           // typed keys for this span (excluding leadingCapital_)
    std::vector<std::string> alternatives;
    std::string mergePrevWord;     // e.g. "up next" when slot is "next" after space-closed "up "
    std::string splitFirstKeys;    // e.g. "up " when slot is "up next"
    std::string splitFirstWord;    // e.g. "因"
    std::string splitSecondWord;   // e.g. "next"
    bool pureEnglish = false;
    bool hasLeadingCapital = false;
    bool locked = false;
  };

  struct SlotMeta {
    std::string rawKeys;  // empty for punctuation/emoji/literal barriers
    bool toned = false;
    bool overwritten = false;
    bool locked = false;
    bool isMixed = false;
    MixedSlot mixed;
  };

  struct RunnerUpOffer {
    size_t slotStart = 0;
    size_t slotCount = 0;
    bool includesOpen = false;
    MixedSlot mixed;
  };

  std::string punctuationReading(char key, bool control) const;
  KeyResult insertPendingSyllable(const Formosa::Mandarin::BopomofoReadingBuffer& untoned,
                                  const std::string& sylKeys, bool sylOverwritten);
  bool startsSyllable(char key) const;
  bool joinPrevious(const Formosa::Mandarin::BopomofoSyllable& toned,
                    const std::string& sylKeys, bool sylOverwritten);
  void showReading(bool ending = false);
  void hideReading();
  void endReading();
  void replaceReadings(size_t start, size_t length, const std::string& reading);
  bool insertReading(const std::string& reading, const std::string& letters = "");
  bool insertReading(const std::string& reading, const std::string& letters, SlotMeta meta);
  void deleteReadingBeforeCursor();
  bool deleteReadingAfterCursor();
  std::vector<std::pair<size_t, Formosa::Gramambular2::ReadingGrid::Candidate>> choices(const Segment& segment, bool fromEnd);
  void walk();

  bool mixedActive() const;
  bool cachedIsEnglish(const std::string& text) const;
  std::optional<std::string> englishOf(const std::string& typed, char cap) const;
  bool isZhuyinOnly(const std::string& keys) const;
  std::string decodeSyllableReading(const std::string& keys) const;
  std::string decodeSyllableWord(const std::string& keys) const;
  std::vector<std::string> zhuyinFallbackCandidates(const std::string& rawKeys, bool includeMultiSegment) const;
  void applyMixedAlternatives(MixedSlot& slot, char cap) const;
  void recordMixedChoice(const MixedSlot& slot, const std::string& chosen) const;
  void clearMixedSlotDisplay(size_t index);
  void reparseActiveRun();

  std::shared_ptr<Lexicon> lm_;
  std::shared_ptr<Formosa::Gramambular2::LanguageModel> dictionary_;
  std::shared_ptr<const Bigram> bigram_;
  std::shared_ptr<const CharModel> chars_;
  std::shared_ptr<McBopomofo::UserOverrideModel> userModel_;
  std::shared_ptr<UserChoices> userChoices_;
  std::shared_ptr<const SentenceModel> sentences_;
  LatticeDecoder decoder_;

  bool refining_ = false;
  bool openWord_ = false;
  bool abbreviated_;
  bool omitTones_;
  bool fuzzy_;
  Formosa::Gramambular2::ReadingGrid grid_;
  std::vector<std::string> typed_;
  std::vector<SlotMeta> meta_;
  Formosa::Mandarin::BopomofoReadingBuffer reading_;
  bool readingShown_ = false;
  std::string pendingKeys_;
  bool pendingOverwritten_ = false;
  bool pendingSoftSpace_ = false;
  char leadingCapital_ = 0;
  uint64_t nextMixedId_ = 0;
  ZhuyinMixedConfig mixedConfig_;
  std::vector<RunnerUpOffer> runnerUps_;
  mutable std::unordered_map<std::string, bool> englishCache_;

  struct Choice {
    size_t start = 0, length = 0;
    std::vector<std::string> readings, letters;
    std::vector<SlotMeta> metas;
  };
  std::vector<Choice> undoableChoices_;

  struct SinglePick {
    size_t pos = 0;
    std::string reading;
    std::string word;
  };
  std::vector<SinglePick> recentSinglePicks_;
  std::vector<Segment> segments_;
  std::vector<std::vector<std::string>> segmentWords_;
  std::vector<SentenceAlternative> sentenceAlternatives_;
  bool keepMemo_ = false;
};

}  // namespace ProjectKey
