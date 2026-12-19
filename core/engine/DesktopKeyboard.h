#pragma once
#include "OnScreenKeyboard.h"

namespace ProjectKey {

// Logical coordinates shared by painting and hit testing on Windows and Linux.
struct DesktopKeyboard {
  static constexpr int width = 656, height = 286;
  struct Cell {
    int x, y, w, h;
    OskKey key;
  };
  OskPage base = OskPage::kZhuyin, page = base;
  bool shifted = false;
  std::vector<Cell> cells;

  void open(bool romanized) {
    base = page = romanized ? OskPage::kPinyin : OskPage::kZhuyin;
    shifted = false;
    layout();
  }

  void layout() {
    auto rows = OskMainRows(page, shifted);
    rows.push_back(OskBottomRow(page, false));
    cells.clear();
    int y = 34;
    for (auto& row : rows) {
      float total = 0, used = 0;
      for (auto& key : row) total += key.weight;
      int x = 8;
      for (auto& key : row) {
        used += key.weight;
        int next = 8 + static_cast<int>(645 * used / total);
        cells.push_back({x, y, next - x - 5, 44, key});
        x = next;
      }
      y += 50;
    }
  }

  std::optional<OskTapResult> tap(int x, int y) {
    for (const auto& cell : cells) {
      if (x < cell.x || x >= cell.x + cell.w || y < cell.y || y >= cell.y + cell.h) continue;
      switch (cell.key.action) {
        case OskKeyAction::kToggleEnglish: page = page == OskPage::kEnglish ? base : OskPage::kEnglish; shifted = false; break;
        case OskKeyAction::kToggleSymbols: page = page == OskPage::kSymbols ? base : OskPage::kSymbols; shifted = false; break;
        case OskKeyAction::kToggleShift: shifted = !shifted; break;
        default: return OskTapForKey(cell.key, page, shifted);
      }
      break;
    }
    layout();
    return std::nullopt;
  }
};

}  // namespace ProjectKey
