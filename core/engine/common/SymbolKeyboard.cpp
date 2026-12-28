#include "common/SymbolKeyboard.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include <utility>

#include "common/Client.h"

namespace ProjectKey {

namespace {

constexpr std::array<SymbolSlotInfo, kSymbolSlotCount> kSlots = {{
    // Row 0 (13 printable keys)
    {'`', "`", 41, 0, 0},
    {'1', "1", 2, 0, 1},
    {'2', "2", 3, 0, 2},
    {'3', "3", 4, 0, 3},
    {'4', "4", 5, 0, 4},
    {'5', "5", 6, 0, 5},
    {'6', "6", 7, 0, 6},
    {'7', "7", 8, 0, 7},
    {'8', "8", 9, 0, 8},
    {'9', "9", 10, 0, 9},
    {'0', "0", 11, 0, 10},
    {'-', "-", 12, 0, 11},
    {'=', "=", 13, 0, 12},
    // Row 1 (13 printable keys)
    {'q', "Q", 16, 1, 0},
    {'w', "W", 17, 1, 1},
    {'e', "E", 18, 1, 2},
    {'r', "R", 19, 1, 3},
    {'t', "T", 20, 1, 4},
    {'y', "Y", 21, 1, 5},
    {'u', "U", 22, 1, 6},
    {'i', "I", 23, 1, 7},
    {'o', "O", 24, 1, 8},
    {'p', "P", 25, 1, 9},
    {'[', "[", 26, 1, 10},
    {']', "]", 27, 1, 11},
    {'\\', "\\", 43, 1, 12},
    // Row 2 (11 printable keys)
    {'a', "A", 30, 2, 0},
    {'s', "S", 31, 2, 1},
    {'d', "D", 32, 2, 2},
    {'f', "F", 33, 2, 3},
    {'g', "G", 34, 2, 4},
    {'h', "H", 35, 2, 5},
    {'j', "J", 36, 2, 6},
    {'k', "K", 37, 2, 7},
    {'l', "L", 38, 2, 8},
    {';', ";", 39, 2, 9},
    {'\'', "'", 40, 2, 10},
    // Row 3 (10 printable keys)
    {'z', "Z", 44, 3, 0},
    {'x', "X", 45, 3, 1},
    {'c', "C", 46, 3, 2},
    {'v', "V", 47, 3, 3},
    {'b', "B", 48, 3, 4},
    {'n', "N", 49, 3, 5},
    {'m', "M", 50, 3, 6},
    {',', ",", 51, 3, 7},
    {'.', ".", 52, 3, 8},
    {'/', "/", 53, 3, 9},
}};

struct RowSpec {
  int startSlot;
  int slotCount;
  // Center X in quarter-key units for each printable slot (total row width = 60 units).
  float firstCenter;
};

// Row 0: 13 slots of width 4 starting at x=0 -> centers 2, 6, 10, ...
// Row 1: Tab (6) + 12 slots (4) + '\' (6) -> centers 8, 12, ..., 52, 57
// Row 2: Caps (7) + 11 slots (4) + Enter (9) -> centers 9, 13, ..., 49
// Row 3: Shift (9) + 10 slots (4) + Shift (11) -> centers 11, 15, ..., 47
constexpr RowSpec kRows[4] = {
    {0, 13, 2.0f},
    {13, 13, 8.0f},
    {26, 11, 9.0f},
    {37, 10, 11.0f},
};

float SlotCenterX(int slot) {
  const auto& info = kSlots[slot];
  if (info.row == 1 && info.col == 12) return 57.0f;  // '\' is 6 units wide at [54..60]
  return kRows[info.row].firstCenter + static_cast<float>(info.col) * 4.0f;
}

std::string_view TrimRight(std::string_view s) {
  while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}

std::string_view TrimBoth(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  return TrimRight(s);
}

SymbolTable MakeDefaultSymbolTable() {
  SymbolTable table;
  table.pages = {
      SymbolPage{
          "一般",
          {{
              // Row 0: ` 1 2 3 4 5 6 7 8 9 0 - =
              "`", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "=",
              // Row 1: Q W E R T Y U I O P [ ] (backslash)
              "《", "》", "〈", "〉", "“", "”", "【", "】", "（", "）", "〔", "〕", "\\",
              // Row 2: A S D F G H J K L ; '
              "※", "*", "○", "●", "「", "」", "『", "』", "：", "；", "、",
              // Row 3: Z X C V B N M , . /
              "！", "？", "…", "⋯", "—", "｛", "｝", "，", "。", "/",
          }},
      },
      SymbolPage{
          "數學",
          {{
              // Row 0
              "≦", "≧", "<", ">", "∈", "∉", "∃", "°", "℃", "℉", "±", "-", "=",
              // Row 1
              "√", "∞", "∩", "∪", "∂", "∀", "∇", "Δ", "×", "÷", "+", "≠", "≒",
              // Row 2
              "μ", "α", "β", "γ", "δ", "Ω", "∵", "∴", "Σ", "π", "Φ",
              // Row 3
              "∫", "∬", "∭", "§", "ρ", "∧", "∨", "λ", "′", "″",
          }},
      },
      SymbolPage{
          "特殊",
          {{
              // Row 0
              "﹏", "┌", "┬", "┐", "¿", "¡", "☑", "☒", "✓", "✗", "©", "®", "™",
              // Row 1
              "├", "┼", "┤", "↔", "↕", "↖", "↗", "↙", "↘", "←", "→", "↑", "↓",
              // Row 2
              "└", "┴", "┘", "♬", "◎", "♀", "♂", "★", "■", "●", "▲",
              // Row 3
              "₩", "¥", "£", "€", "☺", "☹", "♥", "♦", "♠", "♣",
          }},
      },
  };
  return table;
}

}  // namespace

const std::array<SymbolSlotInfo, kSymbolSlotCount>& SymbolSlots() {
  return kSlots;
}

int SymbolSlotFromPhysicalKey(uint8_t physicalKey) {
  if (!physicalKey) return -1;
  for (int i = 0; i < kSymbolSlotCount; ++i) {
    if (kSlots[i].physicalKey == physicalKey) return i;
  }
  return -1;
}

int SymbolSlotFromChar(char c) {
  unsigned char uc = static_cast<unsigned char>(c);
  if (uc >= 'A' && uc <= 'Z') c = static_cast<char>(uc - 'A' + 'a');
  switch (c) {
    case '~': c = '`'; break;
    case '!': c = '1'; break;
    case '@': c = '2'; break;
    case '#': c = '3'; break;
    case '$': c = '4'; break;
    case '%': c = '5'; break;
    case '^': c = '6'; break;
    case '&': c = '7'; break;
    case '*': c = '8'; break;
    case '(': c = '9'; break;
    case ')': c = '0'; break;
    case '_': c = '-'; break;
    case '+': c = '='; break;
    case '{': c = '['; break;
    case '}': c = ']'; break;
    case '|': c = '\\'; break;
    case ':': c = ';'; break;
    case '"': c = '\''; break;
    case '<': c = ','; break;
    case '>': c = '.'; break;
    case '?': c = '/'; break;
    default: break;
  }
  for (int i = 0; i < kSymbolSlotCount; ++i) {
    if (kSlots[i].keyName == c) return i;
  }
  return -1;
}

int SymbolSlotFromEvent(const KeyEvent& event) {
  if (event.numpad) return -1;
  if (int byScan = SymbolSlotFromPhysicalKey(event.physicalKey); byScan >= 0) return byScan;
  if (event.digitKey >= '1' && event.digitKey <= '9') {
    if (int byDigit = SymbolSlotFromChar(event.digitKey); byDigit >= 0) return byDigit;
  }
  if (event.characters.size() == 1) return SymbolSlotFromChar(event.characters[0]);
  return -1;
}

int MoveSymbolSlot(int slot, Key direction) {
  slot = std::clamp(slot, 0, kSymbolSlotCount - 1);
  const auto& info = kSlots[slot];
  const auto& row = kRows[info.row];
  switch (direction) {
    case Key::kLeft:
      return info.col > 0 ? slot - 1 : row.startSlot + row.slotCount - 1;
    case Key::kRight:
      return info.col + 1 < row.slotCount ? slot + 1 : row.startSlot;
    case Key::kUp:
    case Key::kDown: {
      int targetRow = (info.row + (direction == Key::kUp ? 3 : 1)) % 4;
      float targetX = SlotCenterX(slot);
      int bestSlot = kRows[targetRow].startSlot;
      float bestDist = 1e9f;
      for (int i = 0; i < kRows[targetRow].slotCount; ++i) {
        int candidate = kRows[targetRow].startSlot + i;
        float dist = std::fabs(SlotCenterX(candidate) - targetX);
        if (dist < bestDist) {
          bestDist = dist;
          bestSlot = candidate;
        }
      }
      return bestSlot;
    }
    default:
      return slot;
  }
}

const SymbolTable& DefaultSymbolTable() {
  static const SymbolTable kDefault = MakeDefaultSymbolTable();
  return kDefault;
}

std::string DefaultSymbolTableTemplate() {
  std::ostringstream out;
  out << "# Project Key 鍵盤式符號表\n"
      << "# 以 [分頁名稱] 開始新頁面，順序即為 Tab 切換順序（最多 16 頁）。\n"
      << "# 每行格式為「按鍵 符號」（以空白分隔，鍵名不分大小寫）。\n"
      << "# 支援主鍵區 47 鍵：主數字列 ` 1–0 - =、字母列 Q–P [ ] \\、A–L ; '、Z–M , . /。\n"
      << "# 以 # 開頭的行會略過；存檔後下次按 ` 開啟即生效。\n"
      << "# 刪除本檔或在設定中按「還原預設」可恢復內建符號表。\n";
  for (const SymbolPage& page : DefaultSymbolTable().pages) {
    out << "\n[" << page.name << "]\n";
    for (int i = 0; i < kSymbolSlotCount; ++i) {
      if (!page.symbols[i].empty()) {
        out << kSlots[i].keyName << ' ' << page.symbols[i] << '\n';
      }
    }
  }
  return out.str();
}

SymbolTable ParseSymbolTable(std::string_view text) {
  if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
  SymbolTable table;
  auto recordProblem = [&](int lineNo, std::string msg) {
    if (table.problem.empty()) {
      table.problem = "鍵盤符號表第 " + std::to_string(lineNo) + " 行" + std::move(msg);
    }
  };

  size_t pos = 0;
  int lineNo = 0;
  bool skippingOverflowPage = false;
  while (pos <= text.size()) {
    size_t nl = text.find('\n', pos);
    std::string_view raw = nl == std::string_view::npos ? text.substr(pos) : text.substr(pos, nl - pos);
    pos = nl == std::string_view::npos ? text.size() + 1 : nl + 1;
    ++lineNo;

    std::string_view line = TrimBoth(raw);
    if (line.empty() || line.front() == '#') continue;

    if (line.front() == '[' && line.size() >= 2 && line.back() == ']' &&
        line.find_first_of(" \t") != 1) {
      // Distinguish a section header "[數學]" from a key mapping "[ ]" or "[ 〔".
      // A key mapping for '[' always has whitespace right after '[' (i.e. line[1] == ' ' or '\t').
      std::string_view name = TrimBoth(line.substr(1, line.size() - 2));
      if (name.empty()) {
        recordProblem(lineNo, "分頁名稱不可為空");
        skippingOverflowPage = true;
        continue;
      }
      if (name.size() > kMaxSymbolPageNameBytes) {
        recordProblem(lineNo, "分頁名稱過長");
        name = name.substr(0, kMaxSymbolPageNameBytes);
        while (!name.empty() && (static_cast<unsigned char>(name.back()) & 0xC0) == 0x80) name.remove_suffix(1);
        if (name.empty()) {
          skippingOverflowPage = true;
          continue;
        }
      }
      if (table.pages.size() >= kMaxSymbolPages) {
        recordProblem(lineNo, "超過 " + std::to_string(kMaxSymbolPages) + " 頁上限，後續頁面已略過");
        skippingOverflowPage = true;
        continue;
      }
      skippingOverflowPage = false;
      table.pages.push_back(SymbolPage{std::string(name), {}});
      continue;
    }

    if (skippingOverflowPage) continue;
    if (table.pages.empty()) {
      recordProblem(lineNo, "請先使用 [分頁名稱] 建立分頁");
      continue;
    }

    size_t sep = line.find_first_of(" \t");
    if (sep == std::string_view::npos) {
      recordProblem(lineNo, "格式應為「按鍵 符號」");
      continue;
    }
    std::string_view keyPart = line.substr(0, sep);
    std::string_view valPart = line.substr(sep);
    while (!valPart.empty() && (valPart.front() == ' ' || valPart.front() == '\t')) valPart.remove_prefix(1);
    valPart = TrimRight(valPart);
    if (keyPart.size() != 1) {
      recordProblem(lineNo, "無法辨識按鍵「" + std::string(keyPart) + "」");
      continue;
    }
    int slot = SymbolSlotFromChar(keyPart[0]);
    if (slot < 0) {
      recordProblem(lineNo, "無法辨識按鍵「" + std::string(keyPart) + "」");
      continue;
    }
    if (valPart.empty()) {
      recordProblem(lineNo, "缺少符號內容");
      continue;
    }
    if (valPart.size() > kMaxSymbolValueBytes) {
      recordProblem(lineNo, "符號內容過長");
      continue;
    }
    table.pages.back().symbols[slot] = std::string(valPart);
  }

  if (table.pages.empty()) {
    table.pages = DefaultSymbolTable().pages;
  }
  return table;
}

SymbolKeyboardLayout BuildSymbolKeyboardLayout(const SymbolKeyboardView& view,
                                               const std::function<float(const std::string&)>& measureTab) {
  using namespace SymbolMetrics;
  SymbolKeyboardLayout layout;

  // Top bar: close (rightmost), pin (left of close), tabs (left-aligned within remaining space).
  const float topY = kPadTop + (kTopBarHeight - kTabHeight) / 2.0f;
  const float closeX = kWidth - kPadX - kActionButtonSize;
  layout.closeRect = {closeX, topY, kActionButtonSize, kTabHeight};
  const float pinX = closeX - kActionButtonGap - kPinButtonWidth;
  layout.pinRect = {pinX, topY, kPinButtonWidth, kTabHeight};

  const float tabsRightLimit = pinX - 8.0f;
  float tabX = kPadX;
  for (int i = 0; i < static_cast<int>(view.tabs.size()); ++i) {
    float textW = measureTab ? measureTab(view.tabs[i]) : static_cast<float>(view.tabs[i].size()) * 7.0f;
    float w = std::max(kTabMinWidth, textW + 2.0f * kTabPadX);
    if (tabX + w > tabsRightLimit) break;
    layout.tabs.push_back(SymbolTabItem{i, {tabX, topY, w, kTabHeight}, view.tabs[i]});
    tabX += w + kTabGap;
  }

  // 4 staggered ANSI keyboard rows, each summing to 60 quarter-key units.
  struct CapDef {
    SymbolKeyItem::Kind kind;
    int slot;
    int units;
    const char* label;
  };
  const std::array<std::vector<CapDef>, 4> rows = {{
      // Row 0: 13*4 + 8 = 60
      {
          {SymbolKeyItem::Kind::kSlot, 0, 4, "`"},  {SymbolKeyItem::Kind::kSlot, 1, 4, "1"},
          {SymbolKeyItem::Kind::kSlot, 2, 4, "2"},  {SymbolKeyItem::Kind::kSlot, 3, 4, "3"},
          {SymbolKeyItem::Kind::kSlot, 4, 4, "4"},  {SymbolKeyItem::Kind::kSlot, 5, 4, "5"},
          {SymbolKeyItem::Kind::kSlot, 6, 4, "6"},  {SymbolKeyItem::Kind::kSlot, 7, 4, "7"},
          {SymbolKeyItem::Kind::kSlot, 8, 4, "8"},  {SymbolKeyItem::Kind::kSlot, 9, 4, "9"},
          {SymbolKeyItem::Kind::kSlot, 10, 4, "0"}, {SymbolKeyItem::Kind::kSlot, 11, 4, "-"},
          {SymbolKeyItem::Kind::kSlot, 12, 4, "="}, {SymbolKeyItem::Kind::kBackspace, -1, 8, "←"},
      },
      // Row 1: 6 + 12*4 + 6 = 60
      {
          {SymbolKeyItem::Kind::kTab, -1, 6, "Tab"},  {SymbolKeyItem::Kind::kSlot, 13, 4, "Q"},
          {SymbolKeyItem::Kind::kSlot, 14, 4, "W"},   {SymbolKeyItem::Kind::kSlot, 15, 4, "E"},
          {SymbolKeyItem::Kind::kSlot, 16, 4, "R"},   {SymbolKeyItem::Kind::kSlot, 17, 4, "T"},
          {SymbolKeyItem::Kind::kSlot, 18, 4, "Y"},   {SymbolKeyItem::Kind::kSlot, 19, 4, "U"},
          {SymbolKeyItem::Kind::kSlot, 20, 4, "I"},   {SymbolKeyItem::Kind::kSlot, 21, 4, "O"},
          {SymbolKeyItem::Kind::kSlot, 22, 4, "P"},   {SymbolKeyItem::Kind::kSlot, 23, 4, "["},
          {SymbolKeyItem::Kind::kSlot, 24, 4, "]"},   {SymbolKeyItem::Kind::kSlot, 25, 6, "\\"},
      },
      // Row 2: 7 + 11*4 + 9 = 60
      {
          {SymbolKeyItem::Kind::kCaps, -1, 7, "Caps"}, {SymbolKeyItem::Kind::kSlot, 26, 4, "A"},
          {SymbolKeyItem::Kind::kSlot, 27, 4, "S"},    {SymbolKeyItem::Kind::kSlot, 28, 4, "D"},
          {SymbolKeyItem::Kind::kSlot, 29, 4, "F"},    {SymbolKeyItem::Kind::kSlot, 30, 4, "G"},
          {SymbolKeyItem::Kind::kSlot, 31, 4, "H"},    {SymbolKeyItem::Kind::kSlot, 32, 4, "J"},
          {SymbolKeyItem::Kind::kSlot, 33, 4, "K"},    {SymbolKeyItem::Kind::kSlot, 34, 4, "L"},
          {SymbolKeyItem::Kind::kSlot, 35, 4, ";"},    {SymbolKeyItem::Kind::kSlot, 36, 4, "'"},
          {SymbolKeyItem::Kind::kEnter, -1, 9, "Enter"},
      },
      // Row 3: 9 + 10*4 + 11 = 60
      {
          {SymbolKeyItem::Kind::kShiftLeft, -1, 9, "Shift"}, {SymbolKeyItem::Kind::kSlot, 37, 4, "Z"},
          {SymbolKeyItem::Kind::kSlot, 38, 4, "X"},          {SymbolKeyItem::Kind::kSlot, 39, 4, "C"},
          {SymbolKeyItem::Kind::kSlot, 40, 4, "V"},          {SymbolKeyItem::Kind::kSlot, 41, 4, "B"},
          {SymbolKeyItem::Kind::kSlot, 42, 4, "N"},          {SymbolKeyItem::Kind::kSlot, 43, 4, "M"},
          {SymbolKeyItem::Kind::kSlot, 44, 4, ","},          {SymbolKeyItem::Kind::kSlot, 45, 4, "."},
          {SymbolKeyItem::Kind::kSlot, 46, 4, "/"},          {SymbolKeyItem::Kind::kShiftRight, -1, 11, "Shift"},
      },
  }};

  const float availW = kWidth - 2.0f * kPadX;
  float y = kPadTop + kTopBarHeight + kTopBarGap;
  layout.keys.reserve(53);
  for (const auto& row : rows) {
    const float gaps = static_cast<float>(row.size() - 1) * kKeyGap;
    const float unitW = (availW - gaps) / 60.0f;
    float x = kPadX;
    for (size_t i = 0; i < row.size(); ++i) {
      const auto& def = row[i];
      float w = (i + 1 == row.size()) ? (kPadX + availW - x) : (unitW * static_cast<float>(def.units));
      layout.keys.push_back(SymbolKeyItem{def.kind, def.slot, {x, y, w, kKeyHeight}, def.label});
      x += w + kKeyGap;
    }
    y += kKeyHeight + kRowGap;
  }
  return layout;
}

Metrics::PanelHit HitSymbolKeyboard(const SymbolKeyboardLayout& layout, float x, float y) {
  using Hit = Metrics::PanelHit;
  if (layout.closeRect.contains(x, y)) return {Hit::kSymbolClose, 0, 0};
  if (layout.pinRect.contains(x, y)) return {Hit::kSymbolPin, 0, 0};
  for (const auto& tab : layout.tabs) {
    if (tab.rect.contains(x, y)) return {Hit::kSymbolTab, 0, tab.index};
  }
  for (const auto& key : layout.keys) {
    if (!key.rect.contains(x, y)) continue;
    switch (key.kind) {
      case SymbolKeyItem::Kind::kSlot: return {Hit::kSymbolKey, 0, key.slot};
      case SymbolKeyItem::Kind::kTab: return {Hit::kSymbolActionTab, 0, 0};
      case SymbolKeyItem::Kind::kEnter: return {Hit::kSymbolActionEnter, 0, 0};
      case SymbolKeyItem::Kind::kBackspace: return {Hit::kSymbolClose, 0, 0};
      case SymbolKeyItem::Kind::kCaps:
      case SymbolKeyItem::Kind::kShiftLeft:
      case SymbolKeyItem::Kind::kShiftRight:
        return {};
    }
  }
  return {};
}

}  // namespace ProjectKey
