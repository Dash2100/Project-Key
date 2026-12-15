// Pure Zhuyin (Bopomofo) composition engine: BopomofoReadingBuffer + ReadingGrid +
// toneless/abbreviated/fuzzy lookup feeding the shared LatticeDecoder.
// Zero dependencies on pinyin/ or japanese/.
#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../Bigram.h"
#include "../CharModel.h"
#include "../IComposer.h"
#include "../LatticeDecoder.h"
#include "../Lexicon.h"
#include "../PersonalModel.h"
#include "../SentenceModel.h"
#include "../UserChoices.h"
#include "Mandarin/Mandarin.h"
#include "UserOverrideModel.h"
#include "gramambular2/reading_grid.h"

namespace ProjectKey {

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

  bool isEmpty() const override { return grid_.length() == 0 && reading_.isEmpty(); }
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
  std::string punctuationReading(char key, bool control) const;
  KeyResult insertPendingSyllable(const Formosa::Mandarin::BopomofoReadingBuffer& untoned);
  bool startsSyllable(char key) const;
  bool joinPrevious(const Formosa::Mandarin::BopomofoSyllable& toned);
  void showReading(bool ending = false);
  void hideReading();
  void endReading();
  void replaceReadings(size_t start, size_t length, const std::string& reading);
  bool insertReading(const std::string& reading, const std::string& letters = "");
  void deleteReadingBeforeCursor();
  bool deleteReadingAfterCursor();
  std::vector<std::pair<size_t, Formosa::Gramambular2::ReadingGrid::Candidate>> choices(const Segment& segment, bool fromEnd);
  void walk();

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
  Formosa::Mandarin::BopomofoReadingBuffer reading_;
  bool readingShown_ = false;

  struct Choice {
    size_t start = 0, length = 0;
    std::vector<std::string> readings, letters;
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
