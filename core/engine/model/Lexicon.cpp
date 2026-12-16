#include "model/Lexicon.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <unordered_set>

#include "model/Big5.h"
#include "model/CharModel.h"
#include "model/InputMacro.h"
#include "model/LatticeDecoder.h"
#include "Mandarin/Mandarin.h"
#include "common/Utf8.h"
#include "gramambular2/reading_grid.h"
#include "engines/pinyin/PinyinIndex.h"

namespace ProjectKey {

namespace {

constexpr char kSeparator = '-';
constexpr double kReadingFloorScore = -6.5;
constexpr double kReadingDeadzone = -1.5;
constexpr double kReadingMassWeight = 0.5;
constexpr double kRareMassRatio = -1.5;
constexpr double kEmojiScore = -10.0;
constexpr char kEmojiGroups[] = "_emoji_groups";
constexpr char kEmojiGroupsAlone[] = "_emoji_groups_alone";
constexpr char kEmojiList[] = "_emoji_list_";
constexpr char kLiteral[] = "_literal_";
constexpr size_t kMaxAlternatives = 64;

bool IsSandhiExemptReading(std::string_view reading, std::string_view word) {
  return (word == "一" && (reading == "ㄧˊ" || reading == "ㄧˋ")) || (word == "不" && reading == "ㄅㄨˊ");
}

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

std::string ReadUserFile(const std::string& path) {
  std::ifstream file(Path(path), std::ios::binary);
  std::string text(std::istreambuf_iterator<char>(file), {});
  if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);
  return text;
}

bool IsRomanized(const std::string& reading) {
  char first = reading.empty() ? 0 : reading[0];
  return (first >= 'a' && first <= 'z') || (first >= 'A' && first <= 'Z');
}

std::vector<std::string> ExpandAlternatives(const std::string& reading) {
  std::vector<std::string> readings{""};
  for (size_t start = 0;;) {
    size_t end = reading.find(kSeparator, start);
    std::string syllable = reading.substr(start, end - start);
    size_t tail = syllable.size();
    if (tail > 0 && syllable[tail - 1] == LatticeDecoder::kAnyTone) {
      tail -= syllable.ends_with(Reading::kInitialSuffix) ? 2 : 1;
    } else if (tail >= 2 && static_cast<unsigned char>(syllable[tail - 2]) == 0xcb) {
      tail -= 2;
    }
    std::string tone = syllable.substr(tail);
    std::vector<std::string> next;
    for (size_t from = 0; from <= tail;) {
      size_t to = std::min(syllable.find(Reading::kOr, from), tail);
      for (const std::string& prefix : readings) {
        if (next.size() < kMaxAlternatives) {
          next.push_back(prefix + (start ? std::string(1, kSeparator) : "") + syllable.substr(from, to - from) + tone);
        }
      }
      from = to + 1;
    }
    readings = std::move(next);
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return readings;
}

std::pair<int, std::string> FirstBadLine(const std::string& text, const std::string& name, Romanization romanization) {
  std::istringstream lines(text);
  std::string line;
  for (int number = 1; std::getline(lines, line); number++) {
    std::istringstream columns(line);
    std::string word, reading;
    if (!(columns >> word >> reading) || word[0] == '#' || reading[0] == '_') continue;
    std::istringstream syllables(reading);
    size_t count = 0;
    bool valid = true;
    for (std::string syllable; valid && std::getline(syllables, syllable, '-'); count++) {
      valid = !syllable.empty() && Formosa::Mandarin::BopomofoSyllable::FromComposedString(syllable).composedString() == syllable;
    }
    if (count > Formosa::Gramambular2::ReadingGrid::kMaximumSpanLength) {
      return {number, name + "第 " + std::to_string(number) + " 行超過 " +
                          std::to_string(Formosa::Gramambular2::ReadingGrid::kMaximumSpanLength) + " 個字，不會出現"};
    }
    std::string where = name + "第 " + std::to_string(number) + " 行的";
    if (IsRomanized(reading)) {
      if (romanization == Romanization::kNone) return {number, where + "拼音「" + reading + "」用注音時不會出現"};
      if (Reading::ToGridReading(romanization, reading).empty()) return {number, where + "拼音「" + reading + "」無法辨識，不會出現"};
    } else if (!valid) {
      return {number, where + "注音「" + reading + "」無法辨識，不會出現"};
    }
  }
  return {0, ""};
}

struct Utf8Char {
  std::string_view bytes;
  uint32_t cp = 0;
};

std::vector<Utf8Char> SplitUtf8Chars(std::string_view text) {
  std::vector<Utf8Char> chars;
  for (size_t i = 0; i < text.size();) {
    size_t start = i;
    uint32_t cp = NextCodePoint(text, i);
    chars.push_back({text.substr(start, i - start), cp});
  }
  return chars;
}

struct BestPhrase {
  size_t charCount = 0;
  double score = -std::numeric_limits<double>::infinity();
  std::string reading;
};

// Resolves word-only lines ("林曉楓") in user phrase files by inferring Zhuyin readings from the
// dictionary via multi-character sub-phrase DP (disambiguating polyphones) with single-character
// unigram/mass fallback. Scans `lexiconContent` on demand (zero persistent RAM) only when at least
// one word-only line is present.
void ResolveWordOnlyFiles(std::string& phrases, std::string& excluded, std::string_view lexiconContent,
                          const FileReads& pages, std::pair<int, std::string>& phrasesErr,
                          std::pair<int, std::string>& excludedErr) {
  constexpr size_t kMaxSpan = Formosa::Gramambular2::ReadingGrid::kMaximumSpanLength;
  std::unordered_map<std::string, BestPhrase> bestPhrases;
  std::unordered_set<uint32_t> neededChars;
  size_t maxWordBytes = 0;
  bool hasWordOnly = false;

  auto collect = [&](const std::string& text) {
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
      std::istringstream columns(line);
      std::string word, reading;
      if (!(columns >> word) || word[0] == '#' || (columns >> reading)) continue;
      hasWordOnly = true;
      auto chars = SplitUtf8Chars(word);
      if (chars.empty() || chars.size() > kMaxSpan) continue;
      for (size_t i = 0; i < chars.size(); i++) {
        if (CharModel::IsHan(chars[i].cp)) neededChars.insert(chars[i].cp);
        std::string sub;
        for (size_t j = i; j < chars.size(); j++) {
          sub.append(chars[j].bytes);
          auto [it, inserted] = bestPhrases.try_emplace(sub);
          if (inserted) {
            it->second.charCount = j - i + 1;
            maxWordBytes = std::max(maxWordBytes, sub.size());
          }
        }
      }
    }
  };
  collect(phrases);
  collect(excluded);
  if (!hasWordOnly) return;

  std::unordered_map<uint32_t, std::unordered_map<std::string, double>> fallbackMass;
  if (!bestPhrases.empty() && !lexiconContent.empty()) {
    std::string lookupKey;
    std::vector<uint32_t> cps;
    std::vector<std::string_view> syls;
    size_t pos = 0;
#if defined(__linux__) || defined(__APPLE__)
    size_t released = 0;
#endif
    while (pos < lexiconContent.size()) {
#if defined(__linux__) || defined(__APPLE__)
      constexpr size_t chunk = 1 << 20;
      if (pos - released >= chunk) {
        pages.release(released, chunk);
        released += chunk;
      }
#endif
      size_t eol = lexiconContent.find('\n', pos);
      std::string_view line = lexiconContent.substr(pos, eol == std::string_view::npos ? std::string_view::npos : eol - pos);
      pos = eol == std::string_view::npos ? lexiconContent.size() : eol + 1;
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

      bool checkPhrase = word.size() <= maxWordBytes;
      bool checkMass = !neededChars.empty() && reading.find(kSeparator) != std::string_view::npos;
      if (!checkPhrase && !checkMass) continue;

      char scoreBuf[32];
      std::memcpy(scoreBuf, scoreStr.data(), scoreStr.size());
      scoreBuf[scoreStr.size()] = '\0';
      double score = std::strtod(scoreBuf, nullptr);
      if (!std::isfinite(score)) continue;

      if (checkPhrase) {
        lookupKey.assign(word);
        auto it = bestPhrases.find(lookupKey);
        if (it != bestPhrases.end()) {
          size_t sylCount = static_cast<size_t>(std::count(reading.begin(), reading.end(), kSeparator)) + 1;
          if (sylCount == it->second.charCount && score > it->second.score) {
            it->second.score = score;
            it->second.reading.assign(reading);
          }
        }
      }
      if (checkMass) {
        cps.clear();
        bool anyNeeded = false;
        for (size_t idx = 0; idx < word.size();) {
          uint32_t cp = NextCodePoint(word, idx);
          cps.push_back(cp);
          if (neededChars.count(cp)) anyNeeded = true;
        }
        if (anyNeeded) {
          syls.clear();
          for (size_t s = 0;;) {
            size_t d = reading.find(kSeparator, s);
            syls.push_back(reading.substr(s, d == std::string_view::npos ? std::string_view::npos : d - s));
            if (d == std::string_view::npos) break;
            s = d + 1;
          }
          if (syls.size() == cps.size()) {
            double mass = std::pow(10.0, score);
            for (size_t i = 0; i < cps.size(); i++) {
              if (neededChars.count(cps[i])) fallbackMass[cps[i]][std::string(syls[i])] += mass;
            }
          }
        }
      }
    }
    pages.release(0, lexiconContent.size());
  }

  auto resolveOne = [&](std::string& text, const std::string& name, std::pair<int, std::string>& err) {
    std::istringstream lines(text);
    std::string out;
    std::string line;
    for (int number = 1; std::getline(lines, line); number++) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      std::istringstream columns(line);
      std::string word, reading;
      if (!(columns >> word) || word[0] == '#' || (columns >> reading)) {
        out += line + '\n';
        continue;
      }
      auto chars = SplitUtf8Chars(word);
      if (chars.empty()) {
        out += line + '\n';
        continue;
      }
      if (chars.size() > kMaxSpan) {
        if (err.first == 0) {
          err = {number, name + "第 " + std::to_string(number) + " 行超過 " + std::to_string(kMaxSpan) + " 個字，不會出現"};
        }
        out += '\n';
        continue;
      }
      size_t n = chars.size();
      std::vector<double> dp(n + 1, -std::numeric_limits<double>::infinity());
      std::vector<size_t> prev(n + 1, 0);
      std::vector<std::string> segReading(n + 1);
      dp[0] = 0.0;
      for (size_t i = 0; i < n; i++) {
        if (!std::isfinite(dp[i])) continue;
        std::string sub;
        for (size_t j = i; j < n; j++) {
          sub.append(chars[j].bytes);
          auto it = bestPhrases.find(sub);
          std::string foundReading;
          double foundScore = -std::numeric_limits<double>::infinity();
          if (it != bestPhrases.end() && !it->second.reading.empty()) {
            foundReading = it->second.reading;
            foundScore = it->second.score;
          } else if (j == i) {
            auto mit = fallbackMass.find(chars[i].cp);
            if (mit != fallbackMass.end() && !mit->second.empty()) {
              double bestMass = -1.0;
              for (const auto& [syl, mass] : mit->second) {
                if (mass > bestMass) {
                  bestMass = mass;
                  foundReading = syl;
                }
              }
              foundScore = -10.0;
            }
          }
          if (!foundReading.empty()) {
            // Prefer multi-character dictionary sub-phrases over independent single characters.
            size_t len = j - i + 1;
            double cand = dp[i] + foundScore + (len > 1 ? 2.0 * static_cast<double>(len - 1) : 0.0);
            if (cand > dp[j + 1]) {
              dp[j + 1] = cand;
              prev[j + 1] = i;
              segReading[j + 1] = std::move(foundReading);
            }
          }
        }
      }
      if (!std::isfinite(dp[n])) {
        if (err.first == 0) {
          size_t furthest = 0;
          for (size_t i = n; i > 0; i--) {
            if (std::isfinite(dp[i])) {
              furthest = i;
              break;
            }
          }
          err = {number, name + "第 " + std::to_string(number) + " 行的「" + std::string(chars[furthest].bytes) +
                             "」查不到讀音，請手動附上注音，否則不會出現"};
        }
        out += '\n';
        continue;
      }
      std::vector<std::string> parts;
      for (size_t cur = n; cur > 0; cur = prev[cur]) parts.push_back(segReading[cur]);
      std::reverse(parts.begin(), parts.end());
      std::string inferred;
      for (size_t i = 0; i < parts.size(); i++) {
        if (i > 0) inferred += kSeparator;
        inferred += parts[i];
      }
      out += word + ' ' + inferred + '\n';
    }
    text = std::move(out);
  };
  resolveOne(phrases, "自訂詞", phrasesErr);
  resolveOne(excluded, "排除詞", excludedErr);
}

}  // namespace

Lexicon::Lexicon() {
  setMacroConverter([](const std::string& value) { return ConvertMacro(value); });
}

void Lexicon::loadLanguageModel(const char* path) {
  if (!path) return;
  McBopomofo::MemoryMappedFile file;
  bool opened = file.open(path);
  auto database = [&] {
    return opened ? std::make_unique<McBopomofo::ParselessPhraseDB>(file.data(), file.length(), /*validate_pragma=*/true)
                  : nullptr;
  };
  McBopomofoLM::loadLanguageModel(database());
  rows_ = database();
  file_ = std::move(file);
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
            double massRatio = myMass > 0.0 ? std::log10(myMass / bestMass) : -LatticeDecoder::kReadingCap;
            if (s <= kReadingFloorScore) penalty = std::min(penalty, kReadingMassWeight * massRatio);
            rare = s <= kReadingFloorScore && raw <= -LatticeDecoder::kReadingCap && massRatio <= kRareMassRatio &&
                   std::string_view("的得地").find(utf8) == std::string_view::npos;
          }
        }
      }
      bySyllable[r].emplace_back(utf8, ReadingPrior{std::min(0.0, penalty), rare});
    }
  }

  for (const auto& [syllable, entries] : bySyllable) {
    double maxPen = -std::numeric_limits<double>::infinity();
    for (const auto& [word, priorEntry] : entries) maxPen = std::max(maxPen, priorEntry.penalty);
    double shift = maxPen < 0.0 ? -maxPen : 0.0;
    for (const auto& [word, priorEntry] : entries) {
      double norm = std::min(0.0, priorEntry.penalty + shift);
      if (norm < -1e-4 || priorEntry.rare) readingPriors_.emplace(syllable + '\t' + word, ReadingPrior{norm, priorEntry.rare});
    }
  }
  releasePages();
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
  if (reading.empty() || value.empty() || reading[0] == '_' || (!japanese_ && reading.find(kSeparator) != std::string::npos)) {
    return {};
  }
  ensureReadingPriors();
  thread_local std::string key;
  key.clear();
  key.append(reading);
  key.push_back('\t');
  key.append(value);
  auto it = readingPriors_.find(key);
  return it != readingPriors_.end() ? it->second : ReadingPrior{};
}

void Lexicon::loadUserPhrases(const std::string& path, const std::string& excludedPath, Romanization romanization) {
  auto inZhuyin = [&](const std::string& text) {
    if (romanization == Romanization::kNone) return text;
    std::istringstream lines(text);
    std::string zhuyin;
    for (std::string line; std::getline(lines, line);) {
      std::istringstream columns(line);
      std::string word, reading;
      std::string grid = columns >> word >> reading && word[0] != '#' && IsRomanized(reading)
                             ? Reading::ToGridReading(romanization, reading)
                             : "";
      if (grid.empty()) {
        zhuyin += line + '\n';
        continue;
      }
      constexpr size_t kMaxUserReadings = 1024;
      for (const std::string& alternative : ExpandAlternatives(grid)) {
        std::vector<std::string> readings{""};
        std::istringstream syllables(alternative);
        for (std::string syllable; std::getline(syllables, syllable, kSeparator);) {
          std::vector<std::string> toned;
          if (!syllable.empty() && syllable.back() == LatticeDecoder::kAnyTone) {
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
  std::pair<int, std::string> phrasesInferErr{0, ""}, excludedInferErr{0, ""};
  if (!japanese_) {
    std::string_view lexiconContent = file_.data() ? std::string_view(file_.data(), file_.length()) : std::string_view();
    ResolveWordOnlyFiles(phrases, excluded, lexiconContent, pages_, phrasesInferErr, excludedInferErr);
  }
  std::string phrasesText = inZhuyin(phrases), excludedText = inZhuyin(excluded);
  userPhrases_.close();
  excludedPhrases_.close();
  userPhrasesText_ = std::move(phrasesText);
  McBopomofoLM::loadUserPhrases(userPhrasesText_.data(), userPhrasesText_.size());
  excludedPhrasesText_ = std::move(excludedText);
  McBopomofoLM::loadExcludedPhrases(excludedPhrasesText_.data(), excludedPhrasesText_.size());
  if (!japanese_) {
    auto earlier = [](const std::pair<int, std::string>& a, const std::pair<int, std::string>& b) {
      if (a.first == 0) return b;
      if (b.first == 0) return a;
      return a.first <= b.first ? a : b;
    };
    auto pErr = earlier(phrasesInferErr, FirstBadLine(phrases, "自訂詞", romanization));
    if (!pErr.second.empty()) {
      userPhrasesProblem_ = pErr.second;
    } else {
      userPhrasesProblem_ = earlier(excludedInferErr, FirstBadLine(excluded, "排除詞", romanization)).second;
    }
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

void Lexicon::loadEmoji(const std::string& path) {
  emojiGroups_.clear();
  emojiByReading_.clear();
  std::istringstream lines(ReadUserFile(path));
  std::string line;
  while (std::getline(lines, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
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
  auto list = [&unigrams](const std::vector<std::string>& values) {
    for (size_t i = 0; i < values.size(); i++) unigrams.emplace_back(values[i], -1e-4 * static_cast<double>(i));
    return unigrams;
  };
  if (key == kEmojiGroups || key == kEmojiGroupsAlone) {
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
  for (Unigram& unigram : unigrams) {
    if (!japanese_ && IsOutsideBig5Character(unigram.value()) && !isUserPhrase(key, unigram.value())) {
      unigram = Unigram(unigram.value(), unigram.score() - kOutsideBig5Penalty, unigram.rawValue());
    }
  }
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
    std::string hiragana, katakana;
    for (size_t at = 0; at < key.size();) {
      char32_t c = NextCodePoint(key, at);
      if (c == U'-') continue;
      for (std::string* form : {&hiragana, &katakana}) {
        char32_t kana = form == &katakana && c >= U'ぁ' && c <= U'ゖ' ? c + 0x60 : c;
        *form += {static_cast<char>(0xe0 | kana >> 12), static_cast<char>(0x80 | (kana >> 6 & 0x3f)),
                  static_cast<char>(0x80 | (kana & 0x3f))};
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

}  // namespace ProjectKey
