using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.InteropServices;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;

namespace ProjectKey.Settings;

public sealed partial class MainWindow {
  // 自訂標點寬度, which 標點寬度's 自訂 shows: a toggle button for each mark, pressed for full-width. HalfWidthMarks has
  // a bit per mark.
  private void BindWidthMarks() {
    void ShowCustom() => HalfWidthMarksCard.Visibility = HalfWidthPunctuation.SelectedIndex == 2 ? Visibility.Visible : Visibility.Collapsed;
    HalfWidthPunctuation.SelectionChanged += (_, _) => ShowCustom();
    ShowCustom();

    string[][][] groups = WidthMarks()!.Split("\n\n").Select(group => group.Split('\n').Select(mark => mark.Split('\t')).ToArray()).ToArray();
    int half = Read("HalfWidthMarks", DefaultHalfWidthMarks());
    var show = new List<Action>();
    void Show() {
      foreach (Action each in show) each();
    }
    // The other marks stay as saved, maybe by another window.
    void Save(int bits, bool toHalf) {
      int saved = Read("HalfWidthMarks", DefaultHalfWidthMarks());
      half = toHalf ? saved | bits : saved & ~bits;
      Write("HalfWidthMarks", half);
      Show();
    }
    TextBlock AddNote(string source) {
      var note = new TextBlock { TextWrapping = TextWrapping.Wrap, Style = (Style)Application.Current.Resources["MarkNote"] };
      show.Add(() => note.Text = InterfaceLanguage.Text(source));
      HalfWidthMarks.Children.Add(note);
      return note;
    }

    int bit = 1;
    foreach (var (group, title) in groups.Zip(["標點", "符號"])) {
      int bits = (bit << group.Length) - bit;
      var name = new TextBlock { VerticalAlignment = VerticalAlignment.Center, Margin = new Thickness(0, 0, 8, 0),
                                 Style = (Style)Application.Current.Resources["BodyStrongTextBlockStyle"] };
      var line = new StackPanel { Orientation = Orientation.Horizontal, Children = { name } };
      show.Add(() => name.Text = InterfaceLanguage.Text(title));
      foreach (bool toHalf in new[] { false, true }) {
        var all = new HyperlinkButton();
        all.Click += (_, _) => Save(bits, toHalf);
        show.Add(() => {
          string label = InterfaceLanguage.Text(toHalf ? "全部半形" : "全部全形");
          all.Content = label;
          AutomationProperties.SetName(all, InterfaceLanguage.Text(title) + " " + label);
          all.IsEnabled = (half & bits) != (toHalf ? bits : 0);
        });
        line.Children.Add(all);
      }
      HalfWidthMarks.Children.Add(line);
      var boxes = new VariableSizedWrapGrid { Orientation = Orientation.Horizontal, ItemWidth = 52, ItemHeight = 52, Margin = new Thickness(0, 4, 0, 8) };
      foreach (string[] mark in group) {
        int own = bit;
        bit <<= 1;
        AddMark(boxes, mark, () => (half & own) != 0, () => Save(own, (half & own) == 0), show);
      }
      HalfWidthMarks.Children.Add(boxes);
    }
    AddNote("引號、書名號、頓號和刪節號沒有半形，一律是全形。");
    TextBlock control = AddNote("標點組合鍵是 Ctrl，所以 Shift+標點鍵仍直接打出半形的 < > ? : ! \"。");
    show.Add(() => control.Visibility = ControlPunctuation.SelectedIndex == 1 ? Visibility.Visible : Visibility.Collapsed);
    ControlPunctuation.SelectionChanged += (_, _) => Show();
    Show();
    languageRefresh.Add(Show);
    showDefaults.Add(() => {
      half = DefaultHalfWidthMarks();
      Show();
    });
  }

  private static void AddMark(VariableSizedWrapGrid boxes, string[] mark, Func<bool> isHalf, Action toggle, List<Action> show) {
    // （） are a button each, which switch together.
    for (int i = 0; i < mark[0].Length; i++) {
      int at = i;
      var button = new ToggleButton { Width = 44, Height = 44, Padding = new Thickness(0), FontSize = 20,
                                      HorizontalAlignment = HorizontalAlignment.Left, VerticalAlignment = VerticalAlignment.Top };
      button.Click += (_, _) => toggle();
      show.Add(() => {
        bool half = isHalf();
        button.IsChecked = !half;
        button.Content = mark[half ? 1 : 0][at].ToString();
        string name = InterfaceLanguage.Text(half ? "%s：半形" : "%s：全形").Replace("%s", InterfaceLanguage.Text(mark[2]));
        ToolTipService.SetToolTip(button, name);
        AutomationProperties.SetName(button, name);
      });
      boxes.Children.Add(button);
    }
  }

  // The engine's marks (Settings/SelectionKeys.cpp): a line each, 標點 and 符號 separated by an empty one.
  [DllImport("ProjectKeyStats.dll", ExactSpelling = true)]
  [DefaultDllImportSearchPaths(DllImportSearchPath.AssemblyDirectory)]
  [return: MarshalAs(UnmanagedType.LPUTF8Str)]
  private static extern string? WidthMarks();

  [DllImport("ProjectKeyStats.dll", ExactSpelling = true)]
  [DefaultDllImportSearchPaths(DllImportSearchPath.AssemblyDirectory)]
  private static extern int DefaultHalfWidthMarks();
}
