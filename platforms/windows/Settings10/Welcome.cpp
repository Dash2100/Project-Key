// The window after installing (install.ps1 opens it with --welcome), as WelcomeWindow.xaml: adds
// Project Key as a keyboard, waits for the user to switch to it, and offers a box to try it in.
#include "App.h"
#include "Releases.h"

#include <msctf.h>

#include "TextService/Globals.h"

namespace ProjectKey::Settings10 {

namespace {

// Globals.h's kClsid and kProfile under Chinese (Taiwan), as the user's language list names it.
constexpr wchar_t kTip[] = L"0404:{A11BBC41-85CF-449F-96B0-F1C5DBDB2213}{570A6239-8C24-43D1-A2E9-C7C45C7512DA}";

constexpr wchar_t kMarkup[] = LR"(
<StackPanel VerticalAlignment="Top" Padding="24,4,24,24" Spacing="24">
  <Grid ColumnSpacing="12">
    <Grid.ColumnDefinitions>
      <ColumnDefinition Width="Auto" />
      <ColumnDefinition Width="*" />
      <ColumnDefinition Width="Auto" />
    </Grid.ColumnDefinitions>
    <!-- The input switcher's icon, as build.ps1 draws it: ㄅ at 0.62 of the size, 4% low, corners a fifth. -->
    <Border Width="48" Height="48" CornerRadius="9.6" Background="#14806F">
      <TextBlock Margin="0,2,0,0" HorizontalAlignment="Center" VerticalAlignment="Center" FontFamily="Microsoft JhengHei UI"
                 FontSize="29.76" FontWeight="Bold" Foreground="White" Text="ㄅ" />
    </Border>
    <TextBlock Grid.Column="1" VerticalAlignment="Center" Style="{StaticResource SubtitleTextBlockStyle}" Text="Project Key" />
    <ComboBox x:Name="InterfacePicker" Grid.Column="2" VerticalAlignment="Center" />
  </Grid>
  <Grid ColumnSpacing="14" RowSpacing="20">
    <Grid.ColumnDefinitions>
      <ColumnDefinition Width="Auto" />
      <ColumnDefinition Width="*" />
      <ColumnDefinition Width="Auto" />
    </Grid.ColumnDefinitions>
    <Grid.RowDefinitions>
      <RowDefinition Height="Auto" />
      <RowDefinition Height="Auto" />
      <RowDefinition Height="Auto" />
      <RowDefinition Height="Auto" />
    </Grid.RowDefinitions>
    <FontIcon x:Name="AddMark" FontSize="20" VerticalAlignment="Center" />
    <StackPanel Grid.Column="1" VerticalAlignment="Center">
      <TextBlock x:Name="AddHeader" />
      <TextBlock x:Name="AddError" Style="{StaticResource Error}" Visibility="Collapsed" />
    </StackPanel>
    <Button x:Name="Add" Grid.Column="2" Style="{StaticResource Accent}" />
    <TextBlock x:Name="Added" Grid.Column="2" VerticalAlignment="Center" Style="{StaticResource Secondary}" />

    <FontIcon x:Name="SwitchMark" Grid.Row="1" FontSize="20" VerticalAlignment="Center" />
    <TextBlock x:Name="SwitchHeader" Grid.Row="1" Grid.Column="1" VerticalAlignment="Center" />
    <StackPanel x:Name="Shortcut" Grid.Row="1" Grid.Column="2" Orientation="Horizontal" Spacing="4">
      <Border Style="{StaticResource Keycap}"><TextBlock FontSize="12" HorizontalAlignment="Center" Text="Win" /></Border>
      <Border Style="{StaticResource Keycap}"><TextBlock FontSize="12" HorizontalAlignment="Center" Text="Space" /></Border>
    </StackPanel>
    <TextBlock x:Name="InUse" Grid.Row="1" Grid.Column="2" VerticalAlignment="Center" Style="{StaticResource Secondary}" />

    <FontIcon x:Name="TryMark" Grid.Row="2" FontSize="20" VerticalAlignment="Center" />
    <TextBlock x:Name="TryHeader" Grid.Row="2" Grid.Column="1" VerticalAlignment="Center" />
    <StackPanel x:Name="TryArea" Grid.Row="3" Grid.Column="1" Grid.ColumnSpan="2" Spacing="10">
      <StackPanel Orientation="Horizontal" Spacing="14">
        <StackPanel Orientation="Horizontal" Spacing="6">
          <Border Style="{StaticResource Keycap}"><TextBlock FontSize="12" Text="Space" /></Border>
          <TextBlock x:Name="ChooseHint" VerticalAlignment="Center" Style="{StaticResource Caption}" />
        </StackPanel>
        <StackPanel Orientation="Horizontal" Spacing="6">
          <Border Style="{StaticResource Keycap}"><TextBlock FontSize="12" Text="Enter" /></Border>
          <TextBlock x:Name="CommitHint" VerticalAlignment="Center" Style="{StaticResource Caption}" />
        </StackPanel>
        <StackPanel Orientation="Horizontal" Spacing="6">
          <Border Style="{StaticResource Keycap}"><TextBlock FontSize="12" Text="Shift" /></Border>
          <TextBlock x:Name="ShiftHint" VerticalAlignment="Center" Style="{StaticResource Caption}" />
        </StackPanel>
      </StackPanel>
      <TextBox x:Name="Try" Height="76" AcceptsReturn="True" FontSize="15" TextWrapping="Wrap" />
    </StackPanel>
  </Grid>
  <!-- The newest 選字模型 is downloaded. -->
  <Grid ColumnSpacing="14">
    <Grid.ColumnDefinitions>
      <ColumnDefinition Width="*" />
      <ColumnDefinition Width="Auto" />
    </Grid.ColumnDefinitions>
    <TextBlock x:Name="ModelsHeader" VerticalAlignment="Center" />
    <ContentControl x:Name="Models" Grid.Column="1" VerticalAlignment="Center" />
  </Grid>
  <Grid>
    <HyperlinkButton x:Name="Settings" Padding="0" />
    <Button x:Name="Done" HorizontalAlignment="Right" MinWidth="96" />
  </Grid>
</StackPanel>)";

class WelcomeWindow : public XamlWindow {
 public:
  WelcomeWindow() : XamlWindow(L"ProjectKeyWelcome10", kMarkup, 560) {
    BindLanguagePicker(*this, Find<ComboBox>(L"InterfacePicker"));
    Localize([this] {
      SetTitle(L"Project Key");
      Find<TextBlock>(L"AddHeader").Text(Tr("加入鍵盤"));
      Find<Button>(L"Add").Content(box_value(Tr("加入")));
      Find<TextBlock>(L"Added").Text(Tr("已加入"));
      Find<TextBlock>(L"SwitchHeader").Text(Tr("切換到 Project Key"));
      Find<TextBlock>(L"InUse").Text(Tr("使用中"));
      Find<TextBlock>(L"TryHeader").Text(Tr("試打"));
      Find<TextBlock>(L"ChooseHint").Text(Tr("選字"));
      Find<TextBlock>(L"CommitHint").Text(Tr("送出"));
      Find<TextBlock>(L"ShiftHint").Text(Tr("單按切換語言"));
      Find<TextBlock>(L"ModelsHeader").Text(Tr("選字模型"));
      Find<HyperlinkButton>(L"Settings").Content(box_value(Tr("設定…")));
      Find<Button>(L"Done").Content(box_value(Tr("完成")));
      if (Find<TextBlock>(L"AddError").Visibility() == Visibility::Visible) Find<TextBlock>(L"AddError").Text(Tr(kAddFailed));
    });
    check_hresult(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(profiles_.put())));
    Find<Button>(L"Add").Click([this](auto&&, auto&&) {
      if (!AddKeyboard()) {
        auto error = Find<TextBlock>(L"AddError");
        error.Text(Tr(kAddFailed));
        error.Visibility(Visibility::Visible);
      }
      Refresh();
    });
    Find<TextBox>(L"Try").TextChanged([this](auto&&, auto&&) { Refresh(); });
    Find<HyperlinkButton>(L"Settings").Click([](auto&&, auto&&) { OpenSettings(); });
    Find<Button>(L"Done").Click([this](auto&&, auto&&) { Close(); });
    // Neither the language list nor the keyboard in use says when it changes.
    poll_.Interval(std::chrono::milliseconds(500));
    poll_.Tick([this](auto&&, auto&&) { Refresh(); });
    poll_.Start();
    Refresh();
    CheckForReleases(ModelsRow(*this, Find<ContentControl>(L"Models")), true);
  }

 private:
  // Whether this window types with Project Key now.
  bool IsInUse() {
    TF_INPUTPROCESSORPROFILE profile{};
    return SUCCEEDED(profiles_->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &profile)) && profile.clsid == kClsid;
  }

  // 0 add it, 1 switch to it, 2 try it, 3 done.
  void Refresh() {
    if (closed()) {
      poll_.Stop();
      return;
    }
    bool added = IsAdded(), tried = !Find<TextBox>(L"Try").Text().empty();
    int now = !added ? 0 : !tried && !IsInUse() ? 1 : !tried ? 2 : 3;
    if (now == step_) return;
    step_ = now;
    auto visible = [](bool shown) { return shown ? Visibility::Visible : Visibility::Collapsed; };
    Find<Button>(L"Add").Visibility(visible(step_ == 0));
    Find<TextBlock>(L"Added").Visibility(visible(step_ > 0));
    Find<StackPanel>(L"Shortcut").Visibility(visible(step_ <= 1));
    Find<TextBlock>(L"InUse").Visibility(visible(step_ > 1));
    Find<TextBlock>(L"SwitchHeader").Opacity(step_ >= 1 ? 1 : 0.5);
    Mark(Find<FontIcon>(L"AddMark"), 0);
    Mark(Find<FontIcon>(L"SwitchMark"), 1);
    Mark(Find<FontIcon>(L"TryMark"), 2);
    auto tryBox = Find<TextBox>(L"Try");
    Find<StackPanel>(L"TryArea").Opacity(step_ >= 2 ? 1 : 0.5);
    tryBox.IsEnabled(step_ >= 1);
    Find<Button>(L"Done").Style(step_ == 3 ? StyleNamed(L"Accent") : nullptr);
    if (step_ == 2) tryBox.Focus(FocusState::Programmatic);  // the switch landed: type here next
  }

  // Done, the step to do now, or not yet.
  void Mark(FontIcon icon, int row) {
    icon.Glyph(step_ > row ? L"\xEC61" : step_ == row ? L"\xECCB" : L"\xECCA");  // CompletedSolid, RadioBtnOn, RadioBtnOff
    icon.Style(StyleNamed(step_ > row ? L"SuccessIcon" : step_ == row ? L"AccentIcon" : L"QuietIcon"));
  }

  com_ptr<ITfInputProcessorProfileMgr> profiles_;
  DispatcherTimer poll_;
  int step_ = -1;
};

}  // namespace

bool IsAdded() {
  HKEY languages;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\International\\User Profile", 0, KEY_READ, &languages) != ERROR_SUCCESS) return false;
  bool added = false;
  wchar_t language[LOCALE_NAME_MAX_LENGTH];
  for (DWORD i = 0; !added; i++) {
    DWORD length = LOCALE_NAME_MAX_LENGTH;
    if (RegEnumKeyExW(languages, i, language, &length, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
    // Its keyboards are value names; RegGetValue finds one regardless of case.
    added = RegGetValueW(languages, language, kTip, RRF_RT_ANY, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
  }
  RegCloseKey(languages);
  return added;
}

bool AddKeyboard() {
  using Install = BOOL(WINAPI*)(LPCWSTR, DWORD);
  HMODULE input = LoadLibraryExW(L"input.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  auto install = input ? reinterpret_cast<Install>(GetProcAddress(input, "InstallLayoutOrTip")) : nullptr;
  bool added = install && install(kTip, 0);
  if (input) FreeLibrary(input);
  return added;
}

void OpenWelcome() { (new WelcomeWindow)->Show(); }

}  // namespace ProjectKey::Settings10
