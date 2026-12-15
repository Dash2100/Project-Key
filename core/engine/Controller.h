// The input method's key handling, shared by both platforms: the macOS
// PKInputController and the Windows engine server each feed it key events and
// carry out what it does to the app through Client.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <chrono>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Composer.h"
#include "Dictation.h"
#include "MixedWords.h"
#include "UserChoices.h"
#include "Client.h"
#include "Settings.h"

namespace ProjectKey {

// At startup: an install from before 台灣黑熊 keeps the Qwen3-ASR it downloaded, as does any whose 語音模型 is
// 台灣黑熊 without it, saved as chosen so the settings windows show it. downloaded(model): whether
// SpeechFolder(model) has a download.
inline void KeepQwen3ASR(Settings& settings, const std::function<bool(int)>& downloaded) {
  if (settings.get(Setting::kSpeechModel) == 0 && !downloaded(0) && downloaded(1)) settings.set(Setting::kSpeechModel, 1);
}

// The remembered choices, empty, with McBopomofo's capacity and 1.5-hour half-life;
// every platform starts from it and clears to it.
inline std::shared_ptr<McBopomofo::UserOverrideModel> NewUserModel() {
  return std::make_shared<McBopomofo::UserOverrideModel>(500, 5400.0);
}

enum class InputMode { kChinese, kEnglish, kJapanese };

class TypingStats;

// What every session shares: the models, settings and the 中/英 switch.
struct Environment {
  std::shared_ptr<Lexicon> lm;
  std::shared_ptr<const Bigram> bigram;
  std::shared_ptr<const CharModel> chars;
  std::shared_ptr<const SentenceModel> sentences;  // reranks whole sentences (Composer::setSentenceModel)
  unsigned models = 0;  // counts UseNewestModels loads; controllers make a new composer when it changes
  std::shared_ptr<McBopomofo::UserOverrideModel> userModel;  // replaced by value to clear it
  // What the user typed, learned while choices are remembered (Setting::kRememberChoices) and
  // saved to personalPath after a commit, at most every kPersonalSaveSeconds and when a controller
  // deactivates; with an empty path it lives in memory only.
  std::shared_ptr<PersonalModel> personal;
  std::string personalPath;
  bool personalDirty = false;  // learned since the last save
  std::chrono::steady_clock::time_point personalSaved;
  // Persistent user correction memory (choices.txt, mode 0600, 14-day half-life).
  std::shared_ptr<UserChoices> userChoices;
  std::string userChoicesPath;
  std::shared_ptr<TypingStats> typingStats;
  bool userChoicesDirty = false;
  std::chrono::steady_clock::time_point userChoicesSaved;
  // Separate selection memory for romanized/pinyin input (pinyin-choices.txt beside choices.txt),
  // lazily initialized when a romanized layout is used so Zhuyin and Pinyin never cross-contaminate.
  std::shared_ptr<McBopomofo::UserOverrideModel> pinyinUserModel;
  std::shared_ptr<UserChoices> pinyinUserChoices;
  std::string pinyinUserChoicesPath;
  bool pinyinUserChoicesDirty = false;
  std::chrono::steady_clock::time_point pinyinUserChoicesSaved;
  // Taiwan mixed English+Chinese words and official brand/technical casing.
  std::shared_ptr<MixedWords> mixedWords;
  // The user's own words (Lexicon::loadUserPhrases), edited by the user in any text editor and
  // read again by the next composition after the file changes; empty for none. The words the
  // user never wants offered are in exclude-phrases.txt beside it.
  std::string userPhrasesPath;
  // When the loaded files, phrases.txt and exclude-phrases.txt, were written and how long they were: a
  // write within one tick of a coarse clock (Windows') changes the length, if not the time.
  std::optional<std::pair<std::filesystem::file_time_type, std::uintmax_t>> userPhrasesStamp, excludedPhrasesStamp;
  std::optional<std::pair<std::filesystem::file_time_type, std::uintmax_t>> japanesePhrasesStamp, japaneseExcludedStamp;  // 日's
  uint64_t userPhrasesVersion = 0;  // changes with each load
  Romanization userPhrasesRomanization = Romanization::kNone;  // the layout's they were read in (Lexicon::loadUserPhrases)
  Settings* settings = nullptr;
  // Whether text (letters and spaces) is correctly spelled English.
  std::function<bool(const std::string&)> isEnglish;
  // Grid columns a candidate takes, 1 to kMaxGridColumns.
  std::function<int(const std::string&)> columnsSpannedBy;
  DictationState dictation;
  bool englishMode = false;  // one switch for all sessions, like a keyboard's own layout toggle
  // 日 (Setting::kJapanese): the lexicon is japanesePath's (japanese.txt beside the bundled models) and the
  // word pairs japanese-bigram.bin's beside it, read the first time the mode is switched to, so they cost
  // nothing until then.
  bool japaneseMode = false;
  // A lone Shift goes back to the mode typed in before this one, and Caps Lock from 英 to the other one last typed
  // in; Shift taps with no key or focus between go on through the others (shiftWalk: where the taps started, then
  // their first stop), like a system's recent input sources.
  InputMode typedIn = InputMode::kChinese, typedBefore = InputMode::kChinese;
  std::optional<std::pair<InputMode, InputMode>> shiftWalk;
  std::shared_ptr<Lexicon> japanese;
  std::shared_ptr<const Bigram> japaneseBigram;  // null without the file: words are then ranked alone
  std::string japanesePath;
  bool fullWidth = false;    // Shift+Space: letters, digits, symbols and spaces typed outside a composition are full-width
  bool capsLock = false;     // system Caps Lock state: distinguishes Ａ (uppercase) from ａ (lowercase) in English mode
  struct AppMode {
    InputMode language;
    bool fullWidth;
    bool traditional;
  };
  std::string modeApp;
  std::optional<bool> appTraditional;  // override the global script without writing settings on focus
  std::unordered_map<std::string, AppMode> appModes;
  // Traditional characters to Simplified ones, for Setting::kSimplified; null when the table is missing.
  std::shared_ptr<const std::unordered_map<char32_t, char32_t>> simplified;
  std::string tabKeycap = "Tab";  // the key the conversion previews end with
  std::string backspaceKeycap = "Backspace";  // the key that takes back the exclusion, named in the notice
  std::string deleteKeycap = "Delete";  // the key that excludes the selected candidate, as the proof row shows it
  std::string shiftTabKeycap = "Shift+Tab";  // the proof row's, while Tab offers English
  // macOS lets the app type a key the input method returns; TSF does not
  // deliver a key once its test phase handed it on, so there the input method types it.
  bool appTypesUnhandledKeys = false;
  // While a syllable is open, the Tab hint goes to Client::showHint and the panel keeps
  // the guess in its proof row.
  bool hintWindow = false;
  // The candidates stay open while typing (iOS): the syllable still open shows as its Zhuyin even
  // while choosing, and choosing starts at the first candidate.
  bool candidatesAlwaysOpen = false;
};

// Whether 繁體中文 is on: itself, or as the one left when 簡體中文 and 日文 are off too.
inline bool TraditionalOn(const Settings& settings) {
  return settings.flag(Setting::kTraditionalChinese) || (!settings.flag(Setting::kSimplified) && !settings.flag(Setting::kJapanese));
}

// Whether there is a 中 to switch to: 繁體中文 or 簡體中文 on.
inline bool ChineseOn(const Settings& settings) {
  return TraditionalOn(settings) || settings.flag(Setting::kSimplified);
}

// Whether 繁/簡 can be switched (Controller::toggleSimplified): both on.
inline bool SwitchesScript(const Settings& settings) {
  return settings.flag(Setting::kSimplified) && TraditionalOn(settings);
}

// Whether what goes to the app is in Simplified Chinese: 簡體中文 on and not switched to Traditional, or alone.
inline bool WritesSimplified(const Settings& settings) {
  return settings.flag(Setting::kSimplified) && (!settings.flag(Setting::kTraditional) || !TraditionalOn(settings));
}

inline bool WritesSimplified(const Environment& env) {
  if (env.appTraditional && SwitchesScript(*env.settings)) return !*env.appTraditional;
  return WritesSimplified(*env.settings);
}

// Traditional and Simplified share one mode. Shift can switch 中 and 日 without 英.
inline bool CanSwitchModes(const Settings& settings) {
  return settings.flag(Setting::kEnglishMode) || (ChineseOn(settings) && settings.flag(Setting::kJapanese));
}

inline bool SwitchesMode(const Settings& settings, Setting toggle) {
  return settings.flag(toggle) && (toggle == Setting::kShiftToggle ? CanSwitchModes(settings) : settings.flag(Setting::kEnglishMode));
}

// Whether 英文模式 is currently active: enabled in settings and switched to 英.
inline bool EnglishModeActive(const Environment& env) {
  return env.englishMode && env.settings && env.settings->flag(Setting::kEnglishMode);
}

// Whether 日 is what is typed: switched to, or with no 中 to be in, with its lexicon read, and not turned off since.
inline bool JapaneseModeActive(const Environment& env) {
  return env.japanese && !EnglishModeActive(env) && env.settings && env.settings->flag(Setting::kJapanese) &&
         (env.japaneseMode || !ChineseOn(*env.settings));
}

inline InputMode CurrentMode(const Environment& env) {
  return EnglishModeActive(env) ? InputMode::kEnglish : JapaneseModeActive(env) ? InputMode::kJapanese : InputMode::kChinese;
}

// The keyboard layout typed with: 簡體中文's own while Simplified is written, kKeyboardLayout otherwise.
inline int KeyboardLayoutInUse(const Environment& env) {
  const Settings& settings = *env.settings;
  int simplified = settings.get(Setting::kSimplifiedKeyboardLayout);
  return WritesSimplified(env) && simplified >= 0 ? simplified : settings.get(Setting::kKeyboardLayout);
}

// The romanization Setting::kKeyboardLayout names from 5 on; none for the Zhuyin layouts.
inline Romanization RomanizationOf(int keyboardLayout) {
  return keyboardLayout >= 5 && keyboardLayout <= 4 + kRomanizations ? static_cast<Romanization>(keyboardLayout - 4) : Romanization::kNone;
}

// Whether Caps Lock currently capitalizes English letters (on, and not repurposed as the 中/英 switch).
inline bool CapsLockCapitalizes(const Environment& env) {
  return env.capsLock && (!env.settings || !SwitchesMode(*env.settings, Setting::kCapsLockToggle));
}

// The badge's text: the language, optional width and, with 簡體中文 on, the script: ㄅ半, ａ半, Ａ全簡, ㄅ半繁, or
// 拼半 with a romanization. Ａ/ａ are full-width so every character is 3 bytes in UTF-8 and equally wide.
inline std::string ModeLabel(const Environment& env) {
  const char* chinese = RomanizationOf(KeyboardLayoutInUse(env)) == Romanization::kNone ? "ㄅ" : "拼";
  bool japanese = JapaneseModeActive(env);
  std::string label = EnglishModeActive(env) ? (CapsLockCapitalizes(env) ? "Ａ" : "ａ") : japanese ? "あ" : chinese;
  if (env.settings->flag(Setting::kFullWidthToggle) && env.settings->flag(Setting::kShowWidthFill)) {
    label += env.fullWidth ? "全" : "半";
  }
  if (env.settings->flag(Setting::kSimplified) && !japanese) label += WritesSimplified(env) ? "簡" : "繁";
  return label;
}

// Forgets what the user chose and typed, in memory and in the saved file.
void ClearChoices(Environment& env);
// Forgets only romanized/pinyin selection memory without affecting Zhuyin's.
void ClearPinyinChoices(Environment& env);
// pinyin-choices.txt, beside Environment::userChoicesPath.
std::string PinyinUserChoicesPath(const Environment& env);
// exclude-phrases.txt, beside Environment::userPhrasesPath.
std::string ExcludedPhrasesPath(const Environment& env);
// 日's own words and those it excludes, beside them too, with kana readings ("漢字 か-ん-じ").
std::string JapanesePhrasesPath(const Environment& env);
std::string JapaneseExcludedPath(const Environment& env);
// Loads Environment::userPhrasesPath into the lexicon when it was written since the last load,
// or was removed, and likewise 日's (JapanesePhrasesPath) into Environment::japanese once that is read.
void ReloadUserPhrases(Environment& env);

// The user's own words (phrases.txt), newest first, that the speech model is asked to spell as they do.
std::vector<std::string> DictationWords(const Environment& env);

// OpenCC's table of Traditional characters to Simplified ones (core/data/TSCharacters.txt), each to
// its first: one-to-one, and only where the UTF-16 length stays, so a composition's caret and
// ranges hold as they are. Null when the file cannot be read.
std::shared_ptr<const std::unordered_map<char32_t, char32_t>> LoadSimplified(const std::string& path);
std::string ToSimplified(const std::unordered_map<char32_t, char32_t>& table, const std::string& text);

// What the controller does to the app, its text in Simplified Chinese while Setting::kSimplified is
// on. The controller itself keeps to Traditional Chinese, which the dictionary and models are in.
class SimplifiedClient final : public Client {
 public:
  SimplifiedClient(const Environment& env, Client& app) : env_(env), app_(app) {}
  void insertText(const std::string& text) override { app_.insertText(convert(text)); }
  void setComposition(const Composition& composition) override;
  void showPanel(const PanelContent& content) override { app_.showPanel(convert(content)); }
  void hidePanel() override { app_.hidePanel(); }
  void showIndicator(const std::string& label) override { app_.showIndicator(label); }
  void beep() override { app_.beep(); }
  std::string textBeforeCaret() override { return app_.textBeforeCaret(); }
  bool knowsTextBeforeCaret() const override { return app_.knowsTextBeforeCaret(); }
  void showHint(const PanelContent& content) override { app_.showHint(convert(content)); }
  void hideHint() override { app_.hideHint(); }
  void showDictation(const DictationView& view) override { app_.showDictation(view); }
  bool dictate(DictationStep step) override { return app_.dictate(step); }

 private:
  bool on() const;
  std::string convert(const std::string& text) const;
  PanelContent convert(const PanelContent& content) const;
  const Environment& env_;
  Client& app_;
};

// Loads data.txt, bigram.bin and chars.bin from ModelsDirectory(bundled, downloaded) (Models.h)
// into env, at start and after the settings window downloads a release; controllers switch on
// their next composition. Then removes the downloaded releases it did not choose, except one still
// downloading. False, leaving env as it was, when that folder's data.txt cannot be loaded.
bool UseNewestModels(Environment& env, const std::string& bundled, const std::string& downloaded);

class Controller {
 public:
  // Without personal, it neither ranks by nor learns from Environment::personal (for an app
  // that could read what the user typed elsewhere back from the candidates).
  Controller(Environment& environment, Client& client, bool personal = true);

  // A key press; true when the input method takes it, false when the app should.
  bool handleKey(const KeyEvent& event);
  // Pure in-memory check of whether a plain or shifted Tab may be consumed right now
  // (used by macOS's CGEventTap to avoid IPC on unrelated Tabs).
  bool willHandleTab(bool shift) const;
  // Shift pressed or released: a press and release with no key in between switches 中/英.
  void handleShift(bool down);
  // Caps Lock pressed: switches 中/英 when Setting::kCapsLockToggle is on, or updates the A/a case indicator when off.
  void setCapsLock(bool on) { env_.capsLock = on; }
  void handleCapsLock(std::optional<bool> on = std::nullopt);
  // Another modifier (Control, Alt, Windows) pressed; it ends a lone Shift.
  void handleOtherModifier();
  // The dictation key (right Alt, or right Option on macOS) pressed or released, which the platform
  // takes while Setting::kDictation is on and its model is loaded; Client::dictate carries out
  // each step. Held for kDictationHold or longer, it records until released; a shorter tap
  // records nothing, and a second press within kDictationDoubleTap of it records hands-free until
  // the key is pressed again (within kDictationUndo of the start, that cancels). Another key or a
  // reset while the key is held drops the recording; hands-free goes on through them. Escape, once
  // nothing is being composed, cancels a recording or a transcription, twice for a hands-free
  // recording past kDictationConfirm.
  void dictationKey(bool down, std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
  // The dictation key while Setting::kDictation is on but its model is not loaded: still loading
  // (loading), or never downloaded.
  void dictationUnavailable(bool loading);
  // While recording, about 30 times a second: the microphone's RMS level (Microphone::level) for
  // the bars. Stops and transcribes at kDictationLimit.
  void dictationTick(float level, std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
  // What was said, cleaned of fillers: typed now, or once the composition being typed is committed.
  // Empty text shows that nothing was recognized.
  void insertDictation(const std::string& text);
  static constexpr std::chrono::milliseconds kDictationHold{250}, kDictationDoubleTap{400}, kDictationUndo{500},
      kDictationSilent{1500};
  static constexpr std::chrono::seconds kDictationConfirm{30}, kDictationCountdown{10};
  // The 中/英 button in the taskbar: commits and switches modes.
  void toggleMode();
  // Commits and switches between 中 and 日, for a front end whose English is a page of its own (iOS's
  // ABC); false, staying in 中, when 日 is off or its files are missing.
  bool setJapaneseMode(bool japanese);
  // Shift+Space, or the input menu: switches full-width.
  void toggleFullWidth();
  // The platform's shortcut, or the input menu: switches between 繁 and 簡 (Setting::kTraditional), the
  // composition too, or commits it first when the keyboard layout changes with the script; nothing while
  // 簡體中文 is off.
  void toggleSimplified();
  // Focus left the document: commit what is composed.
  void deactivate();
  // Dynamically enables or pauses personal learning/ranking (e.g. Secure Input or password manager).
  void setPersonalEnabled(bool enabled);
  bool personalEnabled() const { return personal_; }
  // App-aware decoding profile (chat apps vs formal writing).
  void setProfile(Composer::Profile profile);
  Composer::Profile profile() const { return profile_; }
  // The app this controller's fields are in (bundle ID, program name), for Setting::kModePerApp.
  void setApp(std::string app) { app_ = std::move(app); }
  // A field took focus: the optional badge shows the current mode without switching it; with Setting::kModePerApp,
  // that is the mode this app left, or 中 and half-width in an app not typed in before.
  void showMode();
  // The app ended the composition itself: forget it without committing.
  void reset();
  // Deferred reranking (Composer::setDeferredRerank), for a front end that can change the composition
  // after a key: once it has shown a key's result and refinePending() holds, it calls refine(), which
  // shows the composition again if the sentence model changed it. The next key refines first by itself.
  void setDeferredRerank(bool deferred);
  bool refinePending() const { return composer_->refinePending(); }
  void refine();

  bool isComposing() const { return !composer_->isEmpty(); }
  // A syllable is still being typed: Space gives it tone 1.
  bool isTypingSyllable() const { return composer_->hasPendingReading(); }
  // The syllable being typed, its Zhuyin without a tone; empty when none is.
  std::string typingReading() const { return composer_->pendingReading() + composer_->shownReading(); }
  bool englishMode() const { return EnglishModeActive(env_); }
  // The candidate window's last content, if shown; for tests.
  const std::optional<PanelContent>& panel() const { return panel_; }
  // While choosing, every candidate, and picking one by its index there: for a
  // touch screen grid that shows them all, past the rows the panel holds.
  const std::vector<std::string>& candidates() const { return candidates_; }
  void choose(int index);
  // A touch screen's pick: the candidate at that index, then the whole composition committed, with
  // the phrases that follow its last word offered as after Enter (Setting::kAssociatedPhrases).
  void chooseAndCommit(int index);
  // A click on the candidate window: the candidate at PanelContent::rows[row][index], picked
  // as the keypad's digits pick from the row shown while typing, or the chevron.
  void clickCandidate(int row, int index);
  void toggleGrid();
  // The wheel over the candidate window: that many rows on, or back when negative, stopping at the ends.
  // Whether the selection moved.
  bool scrollCandidates(int rows);

  static constexpr int kExpandedRows = 5;  // rows the expanded grid shows at once

 private:
  enum ProofMode { kProofAlways = 0, kProofWhenDoubtful = 1, kProofOff = 2 };

  void makeComposer();
  Setting proofKey() const;
  ProofMode proofMode() const;
  void toggleProof();
  bool proofVisible() const;

  void forgetEnglishRun();
  void clearTransientState();
  void trackEnglish(const KeyEvent& event);
  // What Tab makes of the end of the English run (englishRunOffer): its keys and the spaces after them,
  // as a composition in `mode` that shows `text`.
  struct RunOffer {
    InputMode mode;
    std::string keys;
    size_t spaces;
    std::string text;
  };
  std::optional<RunOffer> englishRunOffer();
  void showEnglishHint();
  void trackZhuyin(const KeyEvent& event);
  // The words typed before the English, and the English, for each reading of the keys.
  std::vector<std::pair<std::string, std::string>> englishTyped();
  std::optional<std::string> englishOf(const std::string& typed) const;
  std::optional<std::pair<InputMode, std::string>> compositionOffer();
  bool convertComposition();
  // 日 typed in romaji, with a Zhuyin layout: romaji typed in 英 or 中 is offered as 日.
  bool offersJapanese() const;
  // 日 typed in romaji, with a Zhuyin layout: Zhuyin syllables typed in it are offered as 中.
  bool keepsTones() const { return japanese_ == 1 && RomanizationOf(spec_.keyboardLayout) == Romanization::kNone; }
  // The kana romaji keys spell with nothing left open, or none.
  std::optional<std::string> romajiKana(const std::string& keys);
  // Whether the kana are words of 日's lexicon (read if it was not yet), each a reading of two kana or more,
  // or one kana right after one (は, を).
  bool japaneseWords(const std::string& kana);
  // The kana as 日's lexicon writes them.
  std::string japaneseText(const std::string& kana);
  // A composer of 中 on the layout, for what Tab would make of 日's keys while composer_ is 日's.
  Composer& mandarin();
  // 中's composer, made with the settings makeComposer last read.
  std::unique_ptr<Composer> makeMandarin() const;
  std::unique_ptr<Composer> mandarin_;
  // The composer spells syllables in a romanization: Space commits, Return sends the letters.
  bool boBan() const { return !japanese_ && !romanized() && env_.settings->flag(Setting::kBoBan); }
  bool romanized() const { return !japanese_ && RomanizationOf(spec_.keyboardLayout) != Romanization::kNone; }
  // 日: what a key adds to the spelling of a kana: a romaji letter (- for ー, ' after n), or the Zhuyin
  // symbol the layout has on the key; empty for a key that is neither.
  std::string kanaUnit(const KeyEvent& event, char key) const;
  // The letters or symbols still open stand in the composition as themselves, and turn into kana once
  // they spell one that no longer spelling begins with (chu waits for chuu); a doubled consonant is っ,
  // and n before another consonant ん.
  void typeKana(const std::string& unit);
  // Runs `unit` on into the open spelling: the kana it completes go to `kana`, what stays open in `open`.
  // False for a unit that spells no kana, which is left out.
  bool spellKana(std::vector<std::string>& open, std::string& kana, const std::string& unit) const;
  // The open spelling as the kana it spells so far (n: ん), or left as it is.
  void endRomaji();
  std::string kanaOf(const std::string& spelling) const;
  // The first `units` of romaji_ become `kana`, a reading each.
  void putKana(size_t units, const std::string& kana);
  // kana_ for Setting::kJapanese's `japanese`: McBopomofo's romaji table, the Zhuyin that writes each
  // spelling's sounds, or JIS かな's kana.
  void loadKana(int japanese);
  // Reads 日's lexicon the first time, and with `pairs` its word pairs; false without the lexicon.
  bool loadJapanese(bool pairs);
  // Switches to `mode`; 日 reads its lexicon the first time, and is 中 without it.
  void setMode(InputMode mode);
  // F6 to F10 while 日 composes: the composition shows as convertKana's text until Return sends it,
  // Escape goes back to the words, or any other key acts on them again.
  bool handleKanaForm(const KeyEvent& event);
  std::string convertKana(Key key) const;
  std::string kanaForm_;
  // The user's words for the composer's lexicon, 日's or Mandarin's.
  std::string phrasesPath() const { return japanese_ ? JapanesePhrasesPath(env_) : env_.userPhrasesPath; }
  std::string excludedPath() const { return japanese_ ? JapaneseExcludedPath(env_) : ExcludedPhrasesPath(env_); }
  std::vector<std::string> romaji_;
  std::map<std::string, std::string> kana_;  // a spelling, and the hiragana it types
  int kanaTable_ = 0;  // the kJapanese value kana_ is for
  int japanese_ = 0;  // Setting::kJapanese's value while composer_ is 日's (Environment::japanese alone); 0 otherwise
  bool convertEnglishRun();
  void switchMode(bool english);
  // A key, a modifier or a reset while the dictation key is held: what it recorded is dropped.
  void breakDictation();
  void startDictation(DictationState::Phase phase, std::chrono::steady_clock::time_point now);
  void transcribeDictation();
  void cancelDictation();
  // Escape while dictating: true when it was dictation's.
  bool escapeDictation(std::chrono::steady_clock::time_point now);
  void showDictation(std::chrono::steady_clock::time_point now);
  // Types what was said while a composition was being typed, once it is no longer.
  void flushDictation();
  std::string dictated_;
  bool handleKeyEvent(const KeyEvent& event);
  // The selected candidate is never offered again: it goes in exclude-phrases.txt.
  void excludeSelected();
  // Forgets persistent learned records for the selected candidate (Option+Backspace).
  void forgetSelectedLearned();
  // ` puts the list of symbols in the composition and chooses from it; a capital letter or a
  // symbol key then swaps it for that key's list (Ａ ａ Ⓐ for A), Escape and Backspace take it out again.
  // ~ opens the emoji groups the same way, and picking a group swaps them for its emoji.
  bool openSymbolList(const std::string& reading);
  // Takes an open symbol or emoji list, never picked from, back out of the composition.
  void dropSymbolList();
  std::string symbolReading_;  // while choosing from such a list, its reading
  std::string emojiGroups_;    // the groups' reading a group's emoji go back to: with ～ for ~, alone for a key of its own
  bool excludeConfirm_ = false;  // Delete was pressed once on the selected candidate
  std::string notice_;           // shown in the proof row until the next key, after a word was excluded
  std::string undoLine_;         // the line that Backspace takes out again, while notice_ is shown,
  std::string undoPath_;         // of this file: exclude-phrases.txt or phrases.txt
  void undoLastLine(const std::string& path, const std::string& line);
  // The selected candidate becomes one of the user's own words (phrases.txt), which win over the dictionary's.
  void promoteSelected();
  // Shift+Left and Shift+Right select syllables of the composition, and Enter then adds them as a word
  // of the user's own (phrases.txt) instead of committing.
  std::optional<size_t> selectAnchor_;
  bool addSelectedWord();
  // Types the full-width form of a printable ASCII character, when full-width is on.
  bool typeFullWidth(char c);
  // Forces 中 when 英文模式 is turned off in settings so neither typing nor the mode UI shows Ａ.
  void syncEnglishMode();

  bool handleComposing(const KeyEvent& event);
  bool handleChoosing(const KeyEvent& event);
  int rowOf(int index) const;
  int rowEnd(int row) const;
  int indexInRow(int row, int column) const;
  size_t defaultSegment() const;
  // Pinyin advances through unconfirmed words until the user explicitly moves the cursor.
  bool choosingPrefix() const;
  // The target shared by the typing row and the keys that open it.
  std::optional<size_t> openSegment() const;
  std::optional<size_t> segmentBeforeCursor() const;
  // Grid columns per row, as Setting::kGridColumns says.
  int columns() const;
  // Grid columns a candidate takes in a grid of `limit` columns.
  int span(const std::string& candidate, int limit) const;
  // How many of words, from the first, fit one grid row.
  size_t firstRowSize(const std::vector<std::string>& words) const;
  std::optional<size_t> doubtfulAfter(size_t start, bool backwards) const;
  bool keepPinnedRow(const Segment& segment) const;
  // The segment's candidates as the grid lists them, with its Zhuyin at *readingIndex (-1 for none).
  std::vector<std::string> choicesFor(const Segment& segment, int* readingIndex) const;
  // Choosing the word before the cursor (Setting::kCandidatePosition 1), whose shorter
  // candidates are the ones that end at the cursor.
  bool choosesFromEnd() const;
  // The segment being chosen: from activeStart_, up to activeEnd_.
  std::optional<Segment> activeSegment() const;
  // words packed into grid rows: where each row starts, and the column each word starts at.
  void pack(const std::vector<std::string>& words, std::vector<int>* rowStarts, std::vector<int>* columns) const;
  void startChoosingAt(size_t start, bool render = true, const std::string& promoted = {});
  // moveOn: then to the next doubtful segment, as Setting::kNextDoubtful says.
  void pick(int index, bool moveOn = true);
  void pickFromTypingRow(int index);  // typing goes on

  void commit();
  // 送出整句: the sentence as the proof row has it, guesses for syllables still shown as Zhuyin, as Tab sends it.
  void commitSentence();
  // Commits `text`, the composition as Enter or Tab sends it, then offers the phrases that commonly
  // follow its last word in a row of their own (Setting::kAssociatedPhrases).
  void commitWithAssociated(const std::string& text);
  // While that row shows: Shift with a digit, or a keypad digit as Setting::kKeypadPicks says, commits that
  // phrase, and Escape closes the row; true for those. Any other key closes the row and goes on (false).
  bool handleAssociated(const KeyEvent& event);
  void pickAssociated(int index);
  std::vector<std::string> associated_;  // the row's phrases, while it shows
  // Text the composition put in the document, for what the user typed (Environment::personal).
  void learn(const std::string& committed);
  void rememberCommitted(const std::string& text);
  void refresh();
  // A romanization's composition: the syllables as their letters, spaced apart, but the words
  // picked from the candidates and punctuation as they are; the proof row has the sentence.
  void spell(Composition& composition) const;
  void showPanel(PanelContent content);
  void hidePanel();

  TypingStats* stats();
  void insertText(const std::string& text);
  Environment& env_;
  bool personal_;
  Composer::Profile profile_ = Composer::Profile::kDefault;
  bool deferRerank_ = false;
  std::string app_;
  SimplifiedClient output_;
  Client& client_;  // output_
  std::unique_ptr<Composer> composer_;
  bool choosing_ = false;
  size_t activeStart_ = 0;  // start reading of the segment being chosen
  size_t activeEnd_ = SIZE_MAX;  // where it ends, when only its part before the cursor is chosen
  std::vector<std::string> candidates_;
  int readingIndex_ = -1;  // where the syllables' Zhuyin sits in candidates_; -1 for none
  int selection_ = 0;
  // Candidates packed into grid rows of columns() columns: where each row
  // starts, and the column each candidate starts at.
  std::vector<int> rowStarts_;
  std::vector<int> columns_;
  bool expanded_ = false;  // several rows shown; collapsed shows only the selection's row
  int firstRow_ = 0;       // first grid row on screen
  bool shiftAlone_ = false;
  bool cursorMoved_ = false;  // arrows moved the cursor since the last typed key
  bool typed_ = false;        // this key typed or deleted at the cursor
  std::optional<size_t> rowSegment_;  // the segment whose words the row shown while typing offers
  // First-row order frozen for the current segment while picking from it, so picking
  // candidate 2 slides the selection box to 2 instead of swapping 1 and 2.
  struct PinnedRow {
    size_t start = 0;
    size_t length = 0;
    int columns = 0;
    std::string reading;
    std::vector<std::string> words;
    std::string page;
  };
  std::optional<PinnedRow> pinnedRow_;
  std::string shown_;  // the composition as last shown, pending reading included
  struct ComposerSpec {
    bool personal = true;
    bool abbreviated = false;
    bool omitTones = false;
    bool fuzzy = false;
    bool rememberChoices = false;
    bool openWord = false;
    int keyboardLayout = 0;
    int japanese = 0;
    unsigned models = 0;
    uint64_t userPhrasesVersion = 0;
    bool operator==(const ComposerSpec&) const = default;
  } spec_;
  // What English mode let through since the last other key, so Tab
  // can turn Zhuyin typed in the wrong mode back into a composition.
  std::string englishRun_;
  bool englishHintReplaceable_ = false;
  bool englishHintJapanese_ = false;  // the hint is of 日, not 中
  // The keys behind the composition while it is only typed syllables, so
  // Tab can turn English typed in the wrong mode back into English, and a romanization's Return send them.
  // A whole alphabetic run can outlive the point where the phonetic parser stops accepting keys.
  struct RomanRun {
    std::string keys;
    std::vector<std::string> offers;
    bool literal = false;
    bool preferred = false;
    bool known = false;
    std::vector<std::string> befores;  // Zhuyin's: the words typed before each offer's letters, sent with it
    bool capital = false;  // Zhuyin's offer begins with the capital the app typed (Controller::capital_)
  } roman_;
  bool romanCandidate(int index) const;
  // Whether the offers are candidates of `segment`: 拼音's of the first word, Zhuyin's of the last, where the letters end.
  bool offersAt(const Segment& segment) const;
  // Zhuyin's offers before any syllable closes (email, its keys none): the row shown while typing has them alone.
  bool offersAlone() const;
  void updateRomanOffers();
  // Zhuyin's keys as English or a mixed word (cp then ㄓˊ: CP值), offered beside the Zhuyin's own words.
  void updateZhuyinOffers();
  // Sends a romanization's words beyond Setting::kCompositionLimit, as McBopomofo does when its buffer fills.
  void commitOverflow();
  // 拼音's Backspace right after choosing, with letters still to choose for: the word goes back to its
  // letters. False otherwise.
  bool undoChoice();
  // 拼音's Space in the numbered row, with words after the highlighted one: takes it and goes on to the
  // next. False when it is the last, which Space sends with the sentence.
  bool pickHighlighted();
  // Opens the candidates on the one after the guess, which the row shown while typing highlights.
  void startChoosingAtNext();
  bool digitsPick() const { return romanized() && env_.settings->flag(Setting::kDigitPicks); }
  void sendRoman(std::string word, bool learn = false);
  std::string zhuyinKeys_;
  bool zhuyinEdited_ = false;  // another key changed the composition apart from zhuyinKeys_
  char capital_ = 0;  // a capital the app typed right before zhuyinKeys_ (Shift+P, then "roject")
  uint32_t replacing_ = 0;     // UTF-16 units before the caret the next composition replaces
  // Text recently committed by this session, used as context when the app does not expose textBeforeCaret().
  std::string recentText_;
  // Text pushed out by kCompositionLimit before the sentence finishes; learned together on explicit commit.
  std::string pendingLearn_;
  std::optional<PanelContent> panel_;
};

// UTF-16 length of UTF-8 text.
uint32_t Utf16Length(const std::string& utf8);
// Bytes of UTF-8 text that hold its first `units` UTF-16 code units, for
// platforms that count in bytes (Fcitx5, Pango); all of it when it is shorter.
size_t Utf8Bytes(const std::string& utf8, uint32_t units);

}  // namespace ProjectKey
