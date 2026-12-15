// Independent Japanese (romaji / Zhuyin-kana / JIS kana) composition engine.
// Owns kana spelling tables, open romaji buffer, F6-F10 form conversion, and
// kana-grid decoding via the shared LatticeDecoder.
// Zero dependencies on zhuyin/ or pinyin/.
#pragma once

#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "model/Bigram.h"
#include "engines/IComposer.h"
#include "model/LatticeDecoder.h"
#include "model/Lexicon.h"
#include "model/SentenceModel.h"
#include "model/UserChoices.h"
#include "Mandarin/Mandarin.h"
#include "UserOverrideModel.h"
#include "gramambular2/reading_grid.h"

namespace ProjectKey {

class JapaneseComposer final : public IComposer {
 public:
  // japaneseMode: 1 = romaji, 2 = Zhuyin-kana, 3 = JIS kana.
  // mandarinLm provides McBopomofo's _kana_ romaji table (used by modes 1 and 2).
  JapaneseComposer(std::shared_ptr<Lexicon> japaneseLm,
                   std::shared_ptr<Lexicon> mandarinLm = nullptr,
                   std::shared_ptr<const Bigram> bigram = nullptr,
                   std::shared_ptr<McBopomofo::UserOverrideModel> userModel = nullptr,
                   int japaneseMode = 1,
                   const Formosa::Mandarin::BopomofoKeyboardLayout* zhuyinLayout =
                       Formosa::Mandarin::BopomofoKeyboardLayout::StandardLayout());

  // Cross-mode helpers used by Controller for Tab-offer detection/preview.
  static std::optional<std::string> RomajiToKana(const std::shared_ptr<Lexicon>& mandarinLm,
                                                 const std::string& keys);
  static bool HasJapaneseWords(Lexicon& japaneseLm, const std::string& kana);
  static std::string ConvertKanaText(std::shared_ptr<Lexicon> japaneseLm,
                                     std::shared_ptr<const Bigram> japaneseBigram,
                                     const std::string& kana);
  static void InsertKana(IComposer& composer, const std::string& kana, std::string letters = "");

  bool isJapanese() const override { return true; }

  bool isEmpty() const override { return grid_.length() == 0; }
  bool hasPendingReading() const override { return false; }
  bool isReadingKey(char key) const override;
  bool isToneKey(char key) const override;
  bool isSyllableKeys(const std::string& keys) const override {
    (void)keys;
    return false;
  }

  KeyResult typeReadingKey(char key, bool singleSyllable = false) override {
    (void)key;
    (void)singleSyllable;
    return KeyResult::kInvalid;
  }
  KeyResult completeWithFirstTone() override { return KeyResult::kInvalid; }
  bool insertPunctuation(char key, bool control = false) override;
  bool hasPunctuation(char key, bool control = false) const override {
    return !punctuationReading(key, control).empty();
  }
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
  void clearPendingReading() override { romaji_.clear(); }
  void showSymbols() override {}
  void endOpenSyllable() override {}

  void setTextBefore(const std::string& text) override;
  void clear() override;
  void setSentenceModel(std::shared_ptr<const SentenceModel> sentences) override {
    (void)sentences;
  }
  void setDeferredRerank(bool deferred) override { decoder_.setDeferredRerank(deferred); }
  void setOpenWord(bool openWord) override { (void)openWord; }
  bool refinePending() const override { return false; }
  bool refine() override { return false; }
  void setUserChoices(std::shared_ptr<UserChoices> userChoices) override;
  bool forgetLearnedWord(const Segment& segment, const std::string& value, bool fromEnd = false) override;
  void setProfile(Profile profile) override { decoder_.setProfile(profile); }

  const std::vector<Segment>& segments() const override { return segments_; }
  std::string pendingReading() const override { return ""; }
  std::string shownReading() const override { return ""; }
  std::string openSpelling() const override { return ""; }
  std::string text() const override;
  std::string typedLetters(size_t index) const override {
    return index < typed_.size() ? typed_[index] : "";
  }

  std::optional<std::pair<std::string, std::string>> wordIn(size_t from, size_t to) const override;
  std::string ownReading(const std::string& reading, const std::string& word,
                         std::vector<std::string>* spelling = nullptr) const override {
    (void)word;
    (void)spelling;
    return reading;
  }
  std::optional<Segment> segmentFrom(size_t start) const override;
  std::vector<std::string> candidates(const Segment& segment, bool fromEnd = false) override;
  std::string readingOf(const Segment& segment, const std::string& value, bool fromEnd = false) override;
  void reloadWords() override;
  bool choose(const Segment& segment, const std::string& value, bool fromEnd = false) override;

  // Mode-specific Japanese input hooks.
  bool typeModeKey(const KeyEvent& event, char asciiKey) override;
  void flushPendingInput() override;
  bool supportsKanaForm(Key key) const override;
  std::string convertKanaForm(Key key) const override;
  char mapPunctuationKey(char key) const override;

 private:
  void loadKanaTable();
  std::string kanaUnit(const KeyEvent& event, char key) const;
  std::string kanaOf(const std::string& spelling) const;
  void putKana(size_t units, const std::string& kana);
  void typeKana(const std::string& unit);
  void insertKanaInternal(const std::string& kana, std::string letters);
  std::string punctuationReading(char key, bool control) const;
  bool insertReading(const std::string& reading, const std::string& letters = "");
  void deleteReadingBeforeCursor();
  bool deleteReadingAfterCursor();
  std::vector<std::pair<size_t, Formosa::Gramambular2::ReadingGrid::Candidate>> choices(
      const Segment& segment, bool fromEnd);
  void walk();

  std::shared_ptr<Lexicon> lm_;
  std::shared_ptr<Lexicon> mandarinLm_;
  std::shared_ptr<const Bigram> bigram_;
  std::shared_ptr<McBopomofo::UserOverrideModel> userModel_;
  std::shared_ptr<UserChoices> userChoices_;
  LatticeDecoder decoder_;

  int japaneseMode_ = 1;
  const Formosa::Mandarin::BopomofoKeyboardLayout* zhuyinLayout_ = nullptr;
  std::map<std::string, std::string> kana_;
  std::vector<std::string> romaji_;

  Formosa::Gramambular2::ReadingGrid grid_;
  std::vector<std::string> typed_;

  struct Choice {
    size_t start = 0, length = 0;
    std::vector<std::string> readings, letters;
  };
  std::vector<Choice> undoableChoices_;
  std::vector<Segment> segments_;
  std::vector<std::vector<std::string>> segmentWords_;
};

}  // namespace ProjectKey
