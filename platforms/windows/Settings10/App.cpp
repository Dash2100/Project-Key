// ProjectKeySettings.exe for Windows 10: the setup window (--setup <unpacked release>, --uninstall),
// the welcome window (--welcome) or the settings window, as Settings\ProjectKeySettings.exe opens
// them on Windows 11.
#include "App.h"
#include "Xaml.h"

#include <shellapi.h>

using namespace ProjectKey::Settings10;

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  int count = 0;
  LPWSTR* arguments = CommandLineToArgvW(GetCommandLineW(), &count);
  std::vector<std::wstring> command(arguments + 1, arguments + count);
  LocalFree(arguments);
  auto has = [&](const wchar_t* flag) { return std::find(command.begin(), command.end(), flag) != command.end(); };
  auto setup = std::find(command.begin(), command.end(), L"--setup");
  std::optional<std::wstring> package;
  if (setup != command.end() && setup + 1 != command.end()) package = *(setup + 1);
  bool installing = package || has(L"--uninstall"), welcome = !installing && has(L"--welcome");

  // DesktopWindowXamlSource, which the windows are drawn in.
  if (ProjectKey::WindowsBuild() < 18362) {
    MessageBoxW(nullptr, L"Project Key 需要 Windows 10 1903 或更新版本。", installing ? L"Project Key 安裝程式" : L"Project Key", MB_OK | MB_ICONERROR);
    return 1;
  }
  // install.ps1 opens the welcome window after every install; it is for the first one.
  if (welcome && IsAdded()) return 0;
  // Opened again while open: bring the open window forward instead.
  if (!installing && !welcome && !has(L"--edit-phrases") && !has(L"--edit-excluded")) {
    if (HWND open = FindWindowW(kSettingsClass, nullptr)) {
      if (IsIconic(open)) ShowWindow(open, SW_RESTORE);
      SetForegroundWindow(open);
      return 0;
    }
  }
  winrt::init_apartment(winrt::apartment_type::single_threaded);
  auto xaml = Hosting::WindowsXamlManager::InitializeForCurrentThread();
  if (installing) OpenSetup(package);
  else if (welcome) OpenWelcome();
  else OpenSettings(has(L"--edit-phrases") ? L"phrases.txt" : has(L"--edit-excluded") ? L"exclude-phrases.txt" : nullptr);
  int code = RunWindows();
  xaml.Close();
  return code;
}
