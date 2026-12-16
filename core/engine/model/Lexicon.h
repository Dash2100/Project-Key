// Shared dictionary layer wrapping McBopomofoLM with user/excluded phrase loading,
// emoji lists, polyphone reading priors, page release, and lazy Pinyin toneless index.
#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "common/FileReads.h"
#include "McBopomofoLM.h"
#include "MemoryMappedFile.h"
#include "ParselessPhraseDB.h"
#include "engines/pinyin/Reading.h"

namespace ProjectKey {

class TonelessIndex;

class Lexicon : public McBopomofo::McBopomofoLM {
 public:
  // With McBopomofo's input macros (InputMacro.h) as the local date and time they stand for.
  Lexicon();
  // Hides McBopomofoLM's own, which loads only the exact lookups.
  void loadLanguageModel(const char* path);
  // The user's own words, one "word reading" line each (小鍵 ㄒㄧㄠˇ-ㄐㄧㄢˋ), '#' starting a
  // comment; they win over the dictionary's words of the same reading. The words of the excluded
  // file, in the same form, are never offered. A missing file has none. With a romanization, a reading
  // may be spelled in it instead (xiao3-jian4), a syllable without a tone digit standing for any tone.
  void loadUserPhrases(const std::string& path, const std::string& excludedPath,
                       Romanization romanization = Romanization::kNone);
  // What is wrong with the first line of those files that has no effect, for the user; empty for none.
  const std::string& userPhrasesProblem() const { return userPhrasesProblem_; }
  // The emoji (core/data/emoji.txt; a missing file has none): each word's reading offers its emoji
  // after the dictionary's words, and the table's groups stand for the readings _emoji_groups (what
  // ~ types, ～, then the groups' names) and _emoji_list_<n> (the n-th group's emoji), which ~ opens.
  void loadEmoji(const std::string& path);
  // Optional themed phrase packs (core/data/packs/*.txt): "word reading [score]" lines overlaid below
  // user phrases and subject to excluded phrases. Passing an empty vector clears active packs.
  void loadPhrasePacks(const std::vector<std::string>& paths);
  std::string emojiGroupName(size_t group) const { return group < emojiGroups_.size() ? emojiGroups_[group].first : ""; }
  size_t emojiGroupCount() const { return emojiGroups_.size(); }
  std::vector<Formosa::Gramambular2::LanguageModel::Unigram> getUnigrams(const std::string& key) override;
  bool hasUnigrams(const std::string& key) override;
  // The "reading word score" rows whose reading starts with `prefix`, then the user's
  // readings that do, each a row of the reading alone.
  std::vector<std::string_view> rowsStartingWith(const std::string& prefix) const;
  // Whether `value` is one of the user's own words (loadUserPhrases) for the exact `reading`.
  bool isUserPhrase(const std::string& reading, const std::string& value);
  // Whether `value` is in an enabled themed phrase pack (loadPhrasePacks) for the exact `reading`.
  bool isPackPhrase(const std::string& reading, const std::string& value) const;
  // Suffixes of enabled themed phrase-pack words starting with `prefix` (and matching `prefixReadings`
  // when non-empty), excluding excluded phrases, for AssociatedPhrases prediction after commit.
  std::vector<std::string> associatedPackPhrases(std::string_view prefix,
                                                 const std::vector<std::string>& prefixReadings);
  // Log10 reading-prior penalty (<= 0) for a single-character polyphone secondary reading,
  // normalized per syllable with multi-char reading-mass estimation and sandhi exemptions.
  struct ReadingPrior {
    double penalty = 0;
    bool rare = false;  // uncommon both alone and across phrases, e.g. 說 read ㄕㄨㄟˋ
  };
  ReadingPrior readingPrior(const std::string& reading, const std::string& value) const;
  double readingPenalty(const std::string& reading, const std::string& value) const {
    return readingPrior(reading, value).penalty;
  }
  // The lexicon is 日's, its readings kana: each word's reading is offered after its words as hiragana and as
  // katakana, and the reading penalties are not Mandarin's but the file's (japanese.py).
  void setJapanese(const std::string& penaltiesPath = "");
  bool isJapanese() const { return japanese_; }
  // 主體 (Setting::kJuche): each date and year of a Japanese era is followed by North Korea's (InputMacro.h).
  void setJuche(bool on) { juche_ = on; }
  // Unmaps the pages lookups have read, as Bigram::releasePages.
  void releasePages() const;
  // Lazily-built compact toneless syllable-ID trie for the independent Pinyin composer (0 RAM for Zhuyin).
  std::shared_ptr<const TonelessIndex> tonelessIndex() const;

 private:
  friend class TonelessIndex;
  void ensureReadingPriors() const;
  struct EmojiEntry {
    uint32_t keyOff = 0;
    uint32_t keyLen = 0;
    uint32_t valOff = 0;
    uint32_t valLen = 0;
  };
  struct PackEntry {
    uint32_t readingOff = 0;
    uint32_t readingLen = 0;
    uint32_t wordOff = 0;
    uint32_t wordLen = 0;
    float score = -5.2f;
  };
  struct PackedPrior {
    uint64_t key = 0;  // bit 63: rare, bits [21..41]: syllable id, bits [0..20]: Han code point
    float penalty = 0;
  };
  std::string_view emojiSlice(uint32_t off, uint32_t len) const {
    return std::string_view(emojiData_.data() + off, len);
  }
  std::string_view packSlice(uint32_t off, uint32_t len) const {
    return std::string_view(packData_.data() + off, len);
  }
  const EmojiEntry* findEmoji(std::string_view reading) const;
  bool isExcludedPhrase(const std::string& reading, const std::string& value);

  McBopomofo::MemoryMappedFile file_;
  FileReads pages_;
  std::unique_ptr<McBopomofo::ParselessPhraseDB> rows_;
  std::string userPhrasesText_;
  std::string excludedPhrasesText_;
  std::vector<std::string> userReadings_;
  std::string userPhrasesProblem_;
  std::string packData_;
  std::vector<PackEntry> packEntries_;      // sorted by reading, then descending score
  std::vector<std::string> packReadings_;   // sorted unique readings for prefix lookup
  std::unordered_set<std::string> packWords_;  // enabled pack words, for O(1) wildcard-reading checks
  std::vector<std::pair<std::string, std::vector<std::string>>> emojiGroups_;
  std::string emojiData_;
  std::vector<EmojiEntry> emojiEntries_;  // sorted by key
  bool japanese_ = false;
  bool juche_ = false;
  mutable bool readingPriorsBuilt_ = false;
  mutable std::string priorSyllablePool_;
  mutable std::vector<uint32_t> priorSyllableOffsets_;  // sorted syllables: [offsets[i], offsets[i+1])
  mutable std::vector<PackedPrior> readingPriors_;      // sorted by (key & kPriorKeyMask)
  mutable std::vector<std::pair<std::string, float>> japanesePriors_;  // sorted, Japanese mode only
  mutable std::shared_ptr<const TonelessIndex> tonelessIndex_;
};

}  // namespace ProjectKey
