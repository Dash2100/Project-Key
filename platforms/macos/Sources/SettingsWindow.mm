#include <pwd.h>
#include <unistd.h>
#import "SettingsWindow.h"

#import <ApplicationServices/ApplicationServices.h>
#import <Carbon/Carbon.h>

#include "common/PhraseHeader.h"
#include "common/Settings.h"

NSString *const PKProofPreviewKey = @"ProofPreview";
NSString *const PKChoosingProofKey = @"ChoosingProof";
NSString *const PKAbbreviatedKey = @"Abbreviated";
NSString *const PKOmitTonesKey = @"OmitTones";
NSString *const PKFuzzySoundsKey = @"FuzzySounds";
NSString *const PKEmojiListKey = @"EmojiList";
NSString *const PKEmojiKeyCodeKey = @"EmojiKeyCode";
NSString *const PKEmojiModifiersKey = @"EmojiModifiers";
NSString *const PKAssociatedPhrasesKey = @"AssociatedPhrases";
NSString *const PKRememberChoicesKey = @"RememberChoices";
NSString *const PKEnglishModeKey = @"EnglishMode";
NSString *const PKShiftToggleKey = @"ShiftToggle";
NSString *const PKShiftSideKey = @"ShiftSide";
NSString *const PKFullWidthToggleKey = @"FullWidthToggle";
NSString *const PKModePerAppKey = @"ModePerApp";
NSString *const PKShowModeOnFocusKey = @"ShowModeOnFocus";
NSString *const PKShowWidthFillKey = @"ShowWidthFill";
NSString *const PKShowModeBadgeKey = @"ShowModeBadge";
NSString *const PKCapsLockToggleKey = @"CapsLockToggle";
NSString *const PKJapaneseKey = @"Japanese";
NSString *const PKEnglishToZhuyinKey = @"EnglishToZhuyin";
NSString *const PKZhuyinToEnglishKey = @"ZhuyinToEnglish";
NSString *const PKTabInterceptKey = @"TabIntercept";
NSString *const PKTraditionalChineseKey = @"TraditionalChinese";
NSString *const PKSimplifiedKey = @"Simplified";
NSString *const PKSimplifiedToggleKey = @"SimplifiedToggle";
NSString *const PKSimplifiedKeyCodeKey = @"SimplifiedKeyCode";
NSString *const PKSimplifiedModifiersKey = @"SimplifiedModifiers";
NSString *const PKSimplifiedKeyboardLayoutKey = @"SimplifiedKeyboardLayout";
NSString *const PKDictationKey = @"Dictation";
NSString *const PKMicrophoneKey = @"Microphone";
NSString *const PKDictationKeyCodeKey = @"DictationKeyCode";
NSString *const PKDictationModifiersKey = @"DictationModifiers";
NSString *const PKSpeechModelKey = @"SpeechModel";
NSString *const PKCheckForUpdatesKey = @"CheckForUpdates";
NSString *const PKCandidatePositionKey = @"CandidatePosition";
NSString *const PKNextDoubtfulKey = @"NextDoubtful";
NSString *const PKSelectionKeysKey = @"SelectionKeys";
NSString *const PKCustomSelectionKeysKey = @"CustomSelectionKeys";
NSString *const PKKeypadPicksKey = @"KeypadPicks";
NSString *const PKWheelScrollKey = @"WheelScroll";
NSString *const PKSpaceActionKey = @"SpaceAction";
NSString *const PKReturnActionKey = @"ReturnAction";
NSString *const PKAddWordCursorKey = @"AddWordCursor";
NSString *const PKGridColumnsKey = @"GridColumns";
NSString *const PKRowWidthKey = @"RowWidth";
NSString *const PKTypingStatsKey = @"TypingStats";
NSString *const PKSwitchLifeKey = @"SwitchLife";
NSString *const PKTypingCandidatesKey = @"TypingCandidates";
NSString *const PKDigitPicksKey = @"DigitPicks";
NSString *const PKJucheKey = @"Juche";
NSString *const PKEnglishPhraseFirstKey = @"EnglishPhraseFirst";
NSString *const PKTabSwitchesModeKey = @"TabSwitchesMode";
NSString *const PKMixedInputKey = @"MixedInput";
NSString *const PKCjkSpacingKey = @"CjkSpacing";
NSString *const PKControlPunctuationKey = @"ControlPunctuation";
NSString *const PKHalfWidthPunctuationKey = @"HalfWidthPunctuation";
NSString *const PKCompositionLimitKey = @"CompositionLimit";
NSString *const PKShuangpinKeysKey = @"ShuangpinKeys";
NSString *const PKBoBanKey = @"BoBan";
NSString *const PKVerticalKey = @"Vertical";
NSString *const PKInputWindowKey = @"InputWindow";
NSString *const PKKeyboardLayoutKey = @"KeyboardLayout";
NSString *const PKInputMethodBundleID = @"org.projectkey.inputmethod.ProjectKey";
NSString *const PKSettingsAppBundleID = @"org.projectkey.Settings";
NSString *const PKClearChoicesNotification = @"org.projectkey.inputmethod.ProjectKey.ClearChoices";
NSString *const PKReloadModelsNotification = @"org.projectkey.inputmethod.ProjectKey.ReloadModels";
NSString *const PKSyncTabInterceptNotification = @"org.projectkey.inputmethod.ProjectKey.SyncTabIntercept";
NSString *const PKQueryTabPermissionNotification = @"org.projectkey.inputmethod.ProjectKey.QueryTabPermission";
NSString *const PKRequestTabPermissionNotification = @"org.projectkey.inputmethod.ProjectKey.RequestTabPermission";
NSString *const PKTabPermissionStatusNotification = @"org.projectkey.inputmethod.ProjectKey.TabPermissionStatus";
NSString *const PKQueryMicrophonesNotification = @"org.projectkey.inputmethod.ProjectKey.QueryMicrophones";
NSString *const PKMicrophonesNotification = @"org.projectkey.inputmethod.ProjectKey.Microphones";
NSString *const PKOpenSettingsNotification = @"org.projectkey.inputmethod.ProjectKey.OpenSettings";
NSString *const PKOpenWelcomeNotification = @"org.projectkey.inputmethod.ProjectKey.OpenWelcome";

// The settings app is the bundled process that is not the input method; the tests have no bundle.
static BOOL InSettingsApp(void) {
  NSString *identifier = NSBundle.mainBundle.bundleIdentifier;
  return identifier && ![identifier isEqualToString:PKInputMethodBundleID];
}

static NSString *const PKSettingsDomain = @"org.projectkey.SharedSettings";

NSUserDefaults *PKDefaults(void) {
  static NSUserDefaults *defaults;
  static dispatch_once_t once;
  dispatch_once(&once, ^{
    if (!NSBundle.mainBundle.bundleIdentifier) {
      defaults = NSUserDefaults.standardUserDefaults;
      return;
    }
    defaults = [[NSUserDefaults alloc] initWithSuiteName:PKSettingsDomain];
    // Only the input method can read its previous container's defaults.
    if (!InSettingsApp() && ![defaults boolForKey:@"MigratedInputMethodDefaults"]) {
      NSDictionary *old = [NSUserDefaults.standardUserDefaults persistentDomainForName:PKInputMethodBundleID];
      NSDictionary *existing = [defaults persistentDomainForName:PKSettingsDomain];
      for (NSString *key in old) {
        if (!existing[key]) [defaults setObject:old[key] forKey:key];
      }
      [defaults setBool:YES forKey:@"MigratedInputMethodDefaults"];
    }
  });
  return defaults;
}

NSBundle *PKInputMethodBundle(void) {
  if (!InSettingsApp()) return NSBundle.mainBundle;
  // When launched from ProjectKey.app/Contents/Helpers/Project Key 設定.app, use the enclosing bundle.
  NSURL *parent = NSBundle.mainBundle.bundleURL.URLByDeletingLastPathComponent;
  if ([parent.lastPathComponent isEqualToString:@"Helpers"]) {
    NSURL *contents = parent.URLByDeletingLastPathComponent;
    if ([contents.lastPathComponent isEqualToString:@"Contents"]) {
      NSBundle *enclosing = [NSBundle bundleWithURL:contents.URLByDeletingLastPathComponent];
      if ([enclosing.bundleIdentifier isEqualToString:PKInputMethodBundleID]) return enclosing;
    }
  }
  // Where install.sh, package.sh and the Homebrew cask put it.
  NSString *installed = [PKAccountHome() stringByAppendingPathComponent:@"Library/Input Methods/ProjectKey.app"];
  if (NSBundle *bundle = [NSBundle bundleWithPath:installed]) return bundle;
  return [NSBundle bundleWithPath:@"/Library/Input Methods/ProjectKey.app"];
}

NSString *PKAccountHome(void) {
  struct passwd entry, *result = nullptr;
  char buffer[16384];
  if (getpwuid_r(getuid(), &entry, buffer, sizeof(buffer), &result) == 0 && result) return @(entry.pw_dir);
  return NSHomeDirectory();
}

NSURL *PKSupportDirectory(void) {
  if (const char *overrideDir = getenv("PROJECTKEY_DATA_DIR"); overrideDir && overrideDir[0] != '\0') {
    return [NSURL fileURLWithPath:@(overrideDir) isDirectory:YES];
  }
  NSURL *support = [NSURL fileURLWithPath:[PKAccountHome() stringByAppendingPathComponent:@"Library/Application Support"] isDirectory:YES];
  return [support URLByAppendingPathComponent:@"ProjectKey" isDirectory:YES];
}

// Opens one of the user's word files in their text editor, made first with `header` when missing;
// the next composition after a save reads it. The tests have no bundle and must not touch the user's files.
static void EditUserFile(NSString *name, NSString *header) {
  if (!NSBundle.mainBundle.bundleIdentifier) return;
  NSString *path = [PKSupportDirectory() URLByAppendingPathComponent:name].path;
  NSFileManager *files = NSFileManager.defaultManager;
  if (![files fileExistsAtPath:path]) {
    [files createDirectoryAtPath:path.stringByDeletingLastPathComponent withIntermediateDirectories:YES attributes:nil error:nil];
    NSError *error = nil;
    if (![header writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:&error]) {
      NSLog(@"Project Key: cannot create %@: %@", path, error);
      return;
    }
  } else {
    ProjectKey::MigratePhraseHeader(path.fileSystemRepresentation, header.UTF8String);
  }
  [NSWorkspace.sharedWorkspace openURL:[NSURL fileURLWithPath:path]];
}

void PKEditUserPhrases(void) {
  EditUserFile(@"phrases.txt", @"# 自訂詞彙\n# 每行寫一個詞，輸入法會自動推算讀音。若讀音不符，可在詞後加一個空格，再寫注音或拼音。\n# 以下三種寫法擇一。使用範例時，請移除行首的 # 和空格。\n# 小鍵\n# 小鍵 ㄒㄧㄠˇ-ㄐㄧㄢˋ\n# 小鍵 xiao3-jian4\n#\n# 用 - 連接音節，中間不留空格。\n# 注音一聲不標，其他聲調標在音節後，輕聲也放在最後（如 ㄉㄜ˙）。\n# 拼音依目前選用的方案書寫，聲調用 1 到 5 表示，5 為輕聲，省略數字則不限聲調。\n# 以 # 開頭的行會略過。存檔後，下次打字時生效。\n");
}

void PKEditExcludedPhrases(void) {
  EditUserFile(@"exclude-phrases.txt", @"# 排除詞\n# 每行寫一個不想在候選列表看到的詞，輸入法會自動推算讀音。\n# 若要指定讀音，請在詞後加一個空格，再寫注音或拼音。\n# 以下三種寫法擇一。使用範例時，請移除行首的 # 和空格。\n# 小鍵\n# 小鍵 ㄒㄧㄠˇ-ㄐㄧㄢˋ\n# 小鍵 xiao3-jian4\n#\n# 用 - 連接音節，中間不留空格。\n# 注音一聲不標，其他聲調標在音節後，輕聲也放在最後（如 ㄉㄜ˙）。\n# 拼音依目前選用的方案書寫，聲調用 1 到 5 表示，5 為輕聲，省略數字則不限聲調。\n# 選字時按 ⌦ 也能將候選詞加入排除詞清單。\n# 以 # 開頭的行會略過。存檔後，下次打字時生效。\n");
}

void PKEditJapanesePhrases(void) {
  EditUserFile(@"japanese-phrases.txt", @"# 每行一個日文詞：詞、空白、平假名讀音\n# 讀音的假名以 - 連接，中間不留空白\n# 例：漢字 か-ん-じ\n# 存檔後，下一次打字就會用到；# 開頭的行不會讀入\n");
}

void PKEditJapaneseExcludedPhrases(void) {
  EditUserFile(@"japanese-exclude-phrases.txt", @"# 每行一個不要出現的日文詞：詞、空白、讀音，格式同日文自訂詞\n# 選字時按 ⌦ 也會加到這裡\n# 存檔後，下一次打字就會用到；# 開頭的行不會讀入\n");
}

void PKShowDataFolder(void) {
  if (!NSBundle.mainBundle.bundleIdentifier) return;
  NSURL *folder = PKSupportDirectory();
  [NSFileManager.defaultManager createDirectoryAtURL:folder withIntermediateDirectories:YES attributes:nil error:nil];
  [NSWorkspace.sharedWorkspace openURL:folder];
}

void PKRestoreSettings(void) {
  NSUserDefaults *defaults = PKDefaults();
  for (NSString *key in [defaults persistentDomainForName:PKSettingsDomain]) {
    if (![key isEqualToString:@"MigratedInputMethodDefaults"]) [defaults removeObjectForKey:key];
  }
}

NSString *PKSelectionKeysError(NSString *keys) {
  std::string error = ProjectKey::SelectionKeysError(keys.UTF8String);
  return error.empty() ? nil : @(error.c_str());
}

BOOL PKRemoveUserWords(void) {
  if (!NSBundle.mainBundle.bundleIdentifier) return YES;  // the tests must not touch the user's files
  BOOL removed = YES;
  for (NSString *name in @[ @"phrases.txt", @"exclude-phrases.txt", @"japanese-phrases.txt", @"japanese-exclude-phrases.txt", @"typing-stats.txt" ]) {
    NSURL *file = [PKSupportDirectory() URLByAppendingPathComponent:name];
    NSError *error = nil;
    if (![NSFileManager.defaultManager removeItemAtURL:file error:&error] && !(error.domain == NSCocoaErrorDomain && error.code == NSFileNoSuchFileError)) {
      NSLog(@"Project Key: cannot remove %@: %@", file.path, error);
      removed = NO;
    }
  }
  return removed;
}

static void PostDistributedNotification(NSString *name) {
  [NSDistributedNotificationCenter.defaultCenter postNotificationName:name object:nil userInfo:nil deliverImmediately:YES];
}

static void OpenSystemSettingsPane(NSString *urlString) {
  NSURL *url = [NSURL URLWithString:urlString];
  if (url) [NSWorkspace.sharedWorkspace openURL:url];
}

BOOL PKIsRunningInSettingsApp(void) {
  return InSettingsApp();
}

BOOL PKIsInputMethodRunning(void) {
  if (!InSettingsApp()) return NSBundle.mainBundle.bundleIdentifier != nil;
  return [NSRunningApplication runningApplicationsWithBundleIdentifier:PKInputMethodBundleID].count > 0;
}

BOOL PKAccessibilityGranted(void) {
  return AXIsProcessTrusted();
}

NSURL *PKInputMethodBundleURL(void) {
  return PKInputMethodBundle().bundleURL;
}

void PKRequestTabPermissions(void) {
  if (InSettingsApp()) {
    if (PKIsInputMethodRunning()) {
      PostDistributedNotification(PKRequestTabPermissionNotification);
    } else {
      PKOpenAccessibilitySettings();
    }
    return;
  }
  NSDictionary *options = @{(__bridge id)kAXTrustedCheckOptionPrompt : @YES};
  AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)options);
  PostDistributedNotification(PKSyncTabInterceptNotification);
}

void PKNotifyTabInterceptChanged(void) {
  PostDistributedNotification(PKSyncTabInterceptNotification);
}

void PKQueryTabPermissions(void) {
  PostDistributedNotification(PKQueryTabPermissionNotification);
}

void PKOpenAccessibilitySettings(void) {
  OpenSystemSettingsPane(@"x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility");
}

void PKRevealInputMethodInFinder(void) {
  NSURL *bundleURL = PKInputMethodBundleURL();
  if (!bundleURL) return;
  [NSWorkspace.sharedWorkspace activateFileViewerSelectingURLs:@[ bundleURL ]];
}

static NSURL *SettingsAppURL(void) {
  NSFileManager *files = NSFileManager.defaultManager;
  NSString *installed = [PKAccountHome() stringByAppendingPathComponent:@"Applications/Project Key 設定.app"];
  if ([files fileExistsAtPath:installed]) return [NSURL fileURLWithPath:installed isDirectory:YES];
  NSURL *helper = [NSBundle.mainBundle.bundleURL URLByAppendingPathComponent:@"Contents/Helpers/Project Key 設定.app" isDirectory:YES];
  if (helper && [files fileExistsAtPath:helper.path]) return helper;
  return nil;
}

void PKLaunchSettingsApp(BOOL welcome) {
  if (!NSBundle.mainBundle.bundleIdentifier) return;  // unit tests run without a bundle
  NSArray<NSRunningApplication *> *running = [NSRunningApplication runningApplicationsWithBundleIdentifier:PKSettingsAppBundleID];
  if (running.count > 0) {
    PostDistributedNotification(welcome ? PKOpenWelcomeNotification : PKOpenSettingsNotification);
    if (NSURL *url = running.firstObject.bundleURL ?: SettingsAppURL()) {
      NSWorkspaceOpenConfiguration *config = [NSWorkspaceOpenConfiguration configuration];
      config.activates = YES;
      [NSWorkspace.sharedWorkspace openApplicationAtURL:url configuration:config completionHandler:nil];
    }
    return;
  }
  NSURL *url = SettingsAppURL();
  if (!url) return;
  NSWorkspaceOpenConfiguration *config = [NSWorkspaceOpenConfiguration configuration];
  config.activates = YES;
  if (welcome) config.arguments = @[ @"--welcome" ];
  [NSWorkspace.sharedWorkspace openApplicationAtURL:url configuration:config completionHandler:nil];
}

@implementation PKSettingsWindow

+ (void)registerDefaults {
  // The engine's defaults (Settings::DefaultValue), except the settings whose absence means unset.
  NSMutableDictionary *defaults = [NSMutableDictionary dictionary];
  for (int i = 0; i < static_cast<int>(ProjectKey::Setting::kCount); ++i) {
    auto setting = static_cast<ProjectKey::Setting>(i);
    switch (setting) {
      case ProjectKey::Setting::kProofPreviewLastOn:   // Controller::toggleProof
      case ProjectKey::Setting::kChoosingProofLastOn:
      case ProjectKey::Setting::kCustomThemeColor:     // 自訂 is a + until a color is picked
      case ProjectKey::Setting::kCustomBadgeColor:
        continue;
      default:
        defaults[@(ProjectKey::Settings::Name(setting))] = @(ProjectKey::Settings::DefaultValue(setting));
    }
  }
  [defaults addEntriesFromDictionary:@{
    PKCandidatePositionKey : @1,  // before the cursor, as the system Zhuyin input does
    PKEmojiKeyCodeKey : @(kVK_ANSI_Grave),
    PKEmojiModifiersKey : @(NSEventModifierFlagShift),
    PKTabInterceptKey : @NO,
    PKSimplifiedKeyCodeKey : @(kVK_ANSI_F),
    PKSimplifiedModifiersKey : @(NSEventModifierFlagControl | NSEventModifierFlagShift),
    PKDictationKeyCodeKey : @(kVK_RightOption),
    PKDictationModifiersKey : @0,
    PKCandidateSizeKey : @0,
  }];
  [PKDefaults() registerDefaults:defaults];
}

@end
