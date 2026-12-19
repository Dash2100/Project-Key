using System;
using System.Linq;
using System.Runtime.InteropServices;
using Microsoft.UI.Xaml;

namespace ProjectKey.Settings;

public partial class App : Application {
  private Window? window_;

  public App() {
    InitializeComponent();
  }

  [DllImport("user32.dll", CharSet = CharSet.Unicode)]
  private static extern IntPtr FindWindow(string? className, string title);

  [DllImport("user32.dll")]
  private static extern bool SetForegroundWindow(IntPtr hwnd);

  protected override void OnLaunched(LaunchActivatedEventArgs args) {
    // ProjectKeySetup.exe opens it with --setup and the unpacked release; Apps & Features with --uninstall.
    string[] command = Environment.GetCommandLineArgs();
    int setup = Array.IndexOf(command, "--setup");
    string? package = setup > 0 && setup + 1 < command.Length ? command[setup + 1] : null;
    if (package != null || command.Contains("--uninstall")) {
      window_ = new SetupWindow(package);
      window_.Activate();
      return;
    }
    // install.ps1 opens it after every install; it is for the first one.
    if (Environment.GetCommandLineArgs().Contains("--welcome")) {
      if (WelcomeWindow.IsAdded()) {
        Exit();
        return;
      }
      window_ = new WelcomeWindow();
      window_.Activate();
      return;
    }
    // Opened again while open: bring the open window forward instead.
    IntPtr open = FindWindow(null, "Project Key 設定");
    if (open != IntPtr.Zero && !command.Contains("--edit-phrases") && !command.Contains("--edit-excluded")) {
      SetForegroundWindow(open);
      Exit();
      return;
    }
    window_ = new MainWindow();
    window_.Activate();
  }
}
