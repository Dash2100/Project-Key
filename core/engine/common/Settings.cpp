#include "common/Settings.h"

#include "common/PanelMetrics.h"

namespace ProjectKey {

int Settings::DefaultValue(Setting setting) {
  switch (setting) {
    case Setting::kProofPreview:
    case Setting::kChoosingProof:
      return 1;  // 有可疑字時
    case Setting::kAppearance:
#ifdef _WIN32
      return 5;  // 自動, numbered after Windows' materials
#else
      return 3;  // 自動, as macOS registers it
#endif
    case Setting::kCapsLockToggle:
    case Setting::kAbbreviated:
    case Setting::kBoBan:
    case Setting::kOmitTones:
    case Setting::kFuzzySounds:
    case Setting::kCandidatePosition:
    case Setting::kGridColumns:
    case Setting::kRowWidth:
    case Setting::kKeyboardLayout:
    case Setting::kAssociatedPhrases:
    case Setting::kDictation:
    case Setting::kSimplified:
    case Setting::kSimplifiedToggle:
    case Setting::kTraditional:
    case Setting::kProofPreviewLastOn:
    case Setting::kChoosingProofLastOn:
    case Setting::kModePerApp:
    case Setting::kInputWindow:
    case Setting::kVertical:
    case Setting::kJapanese:
    case Setting::kSpeechModel:
    case Setting::kSpaceAction:
    case Setting::kReturnAction:
    case Setting::kEmojiList:
    case Setting::kStatsShape:
    case Setting::kStatsLegends:
    case Setting::kTypingStats:
    case Setting::kCompositionLimit:
    case Setting::kDigitPicks:
    case Setting::kJuche:
    case Setting::kEnglishPhraseFirst:
    case Setting::kAddWordCursor:
    case Setting::kShuangpinKeys:
    case Setting::kSelectionKeys:
    case Setting::kPackMeme:
    case Setting::kPackTech:
    case Setting::kPackAcg:
    case Setting::kPackTaiwan:
    case Setting::kPackMedical:
    case Setting::kPackLegal:
      return 0;
    case Setting::kControlPunctuation:
#ifdef __APPLE__
      return 0;  // Shift, as macOS' Zhuyin
#else
      return 1;  // Ctrl, as Microsoft 注音
#endif
    case Setting::kSwitchLife: return 50000000;
    case Setting::kSimplifiedKeyboardLayout:
      return -1;  // the same as 繁體中文's
    case Setting::kThemeColor:
      return 0;  // 青綠
    case Setting::kCustomThemeColor:
    case Setting::kCustomBadgeColor:
      return 0x14806f;
    case Setting::kBadgeColor:
      return Metrics::Colors::kFollowTheme;
    case Setting::kWheelScroll:
#ifdef _WIN32
      return 0;
#else
      return 1;
#endif
    default:
      return 1;  // every switch is on by default
  }
}

const char* Settings::Name(Setting setting) {
  switch (setting) {
    case Setting::kProofPreview: return "ProofPreview";
    case Setting::kChoosingProof: return "ChoosingProof";
    case Setting::kProofPreviewLastOn: return "ProofPreviewLastOn";
    case Setting::kChoosingProofLastOn: return "ChoosingProofLastOn";
    case Setting::kAbbreviated: return "Abbreviated";
    case Setting::kOmitTones: return "OmitTones";
    case Setting::kFuzzySounds: return "FuzzySounds";
    case Setting::kRememberChoices: return "RememberChoices";
    case Setting::kShiftToggle: return "ShiftToggle";
    case Setting::kFullWidthToggle: return "FullWidthToggle";
    case Setting::kCapsLockToggle: return "CapsLockToggle";
    case Setting::kEnglishToZhuyin: return "EnglishToZhuyin";
    case Setting::kZhuyinToEnglish: return "ZhuyinToEnglish";
    case Setting::kAppearance: return "Appearance";
    case Setting::kCandidatePosition: return "CandidatePosition";
    case Setting::kNextDoubtful: return "NextDoubtful";
    case Setting::kKeypadPicks: return "KeypadPicks";
    case Setting::kGridColumns: return "GridColumns";
    case Setting::kRowWidth: return "RowWidth";
    case Setting::kKeyboardLayout: return "KeyboardLayout";
    case Setting::kAssociatedPhrases: return "AssociatedPhrases";
    case Setting::kDictation: return "Dictation";
    case Setting::kSimplified: return "Simplified";
    case Setting::kSimplifiedToggle: return "SimplifiedToggle";
    case Setting::kCheckForUpdates: return "CheckForUpdates";
    case Setting::kTraditional: return "Traditional";
    case Setting::kSimplifiedKeyboardLayout: return "SimplifiedKeyboardLayout";
    case Setting::kThemeColor: return "ThemeColor";
    case Setting::kCustomThemeColor: return "CustomThemeColor";
    case Setting::kEnglishMode: return "EnglishMode";
    case Setting::kModePerApp: return "ModePerApp";
    case Setting::kShowModeOnFocus: return "ShowModeOnFocus";
    case Setting::kShowWidthFill: return "ShowWidthFill";
    case Setting::kInputWindow: return "InputWindow";
    case Setting::kBadgeColor: return "BadgeColor";
    case Setting::kCustomBadgeColor: return "CustomBadgeColor";
    case Setting::kVertical: return "Vertical";
    case Setting::kJapanese: return "Japanese";
    case Setting::kSpeechModel: return "SpeechModel";
    case Setting::kSpaceAction: return "SpaceAction";
    case Setting::kReturnAction: return "ReturnAction";
    case Setting::kEmojiList: return "EmojiList";
    case Setting::kWheelScroll: return "WheelScroll";
    case Setting::kCompositionLimit: return "CompositionLimit";
    case Setting::kStatsShape: return "StatsShape";
    case Setting::kStatsLegends: return "StatsLegends";
    case Setting::kTypingStats: return "TypingStats";
    case Setting::kSwitchLife: return "SwitchLife";
    case Setting::kDigitPicks: return "DigitPicks";
    case Setting::kEnglishPhraseFirst: return "EnglishPhraseFirst";
    case Setting::kControlPunctuation: return "ControlPunctuation";
    case Setting::kJuche: return "Juche";
    case Setting::kBoBan: return "BoBan";
    case Setting::kTypingCandidates: return "TypingCandidates";
    case Setting::kTraditionalChinese: return "TraditionalChinese";
    case Setting::kAddWordCursor: return "AddWordCursor";
    case Setting::kShuangpinKeys: return "ShuangpinKeys";
    case Setting::kSelectionKeys: return "SelectionKeys";
    case Setting::kShowModeBadge: return "ShowModeBadge";
    case Setting::kTabSwitchesMode: return "TabSwitchesMode";
    case Setting::kPackMeme: return "PackMeme";
    case Setting::kPackTech: return "PackTech";
    case Setting::kPackAcg: return "PackAcg";
    case Setting::kPackTaiwan: return "PackTaiwan";
    case Setting::kPackMedical: return "PackMedical";
    case Setting::kPackLegal: return "PackLegal";
    case Setting::kCount: break;
  }
  return "";
}

}  // namespace ProjectKey
