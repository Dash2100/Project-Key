// Pure polymorphic interface shared by all independent composition engines
// (ZhuyinComposer, PinyinComposer, JapaneseComposer).
// Keeps Controller and external front ends decoupled from language-specific
// buffer, segmentation, and lattice-building internals.
#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "common/Client.h"
#include "model/LatticeDecoder.h"
#include "model/SentenceModel.h"
#include "model/UserChoices.h"

namespace ProjectKey {

class IComposer {
 public:
  using Profile = DecodeProfile;
  static constexpr char kAnyTone = LatticeDecoder::kAnyTone;

  enum class KeyResult { kHandled, kInvalid };

  virtual ~IComposer() = default;

  // Engine capabilities / mode semantics.
  virtual bool isRomanized() const { return false; }
  virtual bool isJapanese() const { return false; }

  // State queries.
  virtual bool isEmpty() const = 0;
  virtual bool hasPendingReading() const = 0;
  virtual bool isReadingKey(char key) const = 0;
  virtual bool isToneKey(char key) const = 0;
  virtual bool isSyllableKeys(const std::string& keys) const = 0;

  // Editing operations.
  virtual KeyResult typeReadingKey(char key, bool singleSyllable = false) = 0;
  virtual KeyResult completeWithFirstTone() = 0;
  virtual bool insertPunctuation(char key, bool control = false) = 0;
  virtual bool hasPunctuation(char key, bool control = false) const = 0;
  virtual bool insertSymbols(const std::string& reading, const std::string& letters = "") = 0;
  virtual bool insertLiteral(const std::string& text) = 0;
  virtual bool backspace() = 0;
  virtual bool deleteForward() = 0;
  virtual size_t overflow(size_t limit) const = 0;
  virtual std::string popFront(size_t count) = 0;
  virtual std::optional<size_t> undoChoice() = 0;

  // Cursor & open syllable lifecycle.
  virtual size_t cursor() const = 0;
  virtual size_t readingCount() const = 0;
  virtual void setCursor(size_t cursor) = 0;
  virtual void clearPendingReading() = 0;
  virtual void showSymbols() = 0;
  virtual void endOpenSyllable() = 0;

  // Context & model configuration.
  virtual void setTextBefore(const std::string& text) = 0;
  virtual void clear() = 0;
  virtual void setSentenceModel(std::shared_ptr<const SentenceModel> sentences) = 0;
  virtual void setDeferredRerank(bool deferred) = 0;
  virtual void setOpenWord(bool openWord) = 0;
  virtual bool refinePending() const = 0;
  virtual bool refine() = 0;
  virtual void setUserChoices(std::shared_ptr<UserChoices> userChoices) = 0;
  virtual bool forgetLearnedWord(const Segment& segment, const std::string& value, bool fromEnd = false) = 0;
  virtual void setProfile(Profile profile) = 0;

  // Composition output & preedit inspection.
  virtual const std::vector<Segment>& segments() const = 0;
  virtual std::string pendingReading() const = 0;
  virtual std::string shownReading() const = 0;
  virtual std::string openSpelling() const = 0;
  virtual std::string text() const = 0;
  virtual std::string typedLetters(size_t index) const = 0;
  virtual std::vector<std::string> candidateSpelling(const Segment& segment, const std::string& word,
                                                     bool fromEnd = false) const {
    (void)segment;
    (void)word;
    (void)fromEnd;
    return {};
  }

  // Dictionary & candidate selection.
  virtual std::optional<std::pair<std::string, std::string>> wordIn(size_t from, size_t to) const = 0;
  virtual std::string ownReading(const std::string& reading, const std::string& word,
                                 std::vector<std::string>* spelling = nullptr) const = 0;
  virtual std::optional<Segment> segmentFrom(size_t start) const = 0;
  virtual std::vector<std::string> candidates(const Segment& segment, bool fromEnd = false) = 0;
  virtual std::string readingOf(const Segment& segment, const std::string& value, bool fromEnd = false) = 0;
  virtual void reloadWords() = 0;
  virtual bool choose(const Segment& segment, const std::string& value, bool fromEnd = false) = 0;

  // Mode-specific input hooks (used by JapaneseComposer for romaji/kana/JIS-kana and F6-F10 forms,
  // and ZhuyinComposer for inline English/mixed-word decoding).
  virtual void setLeadingCapital(char capital) { (void)capital; }
  virtual bool trailingPureEnglish() const { return false; }
  virtual bool insertEnglishSpace() { return false; }
  virtual bool typeModeKey(const KeyEvent& event, char asciiKey) {
    (void)event;
    (void)asciiKey;
    return false;
  }
  virtual void flushPendingInput() {}
  virtual bool supportsKanaForm(Key key) const {
    (void)key;
    return false;
  }
  virtual std::string convertKanaForm(Key key) const {
    (void)key;
    return "";
  }
  virtual char mapPunctuationKey(char key) const { return key; }
};

}  // namespace ProjectKey
