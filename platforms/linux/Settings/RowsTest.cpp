// GTK and Qt share page placement and the rules for disabling incompatible controls.
#undef NDEBUG
#include <cassert>
#include <map>
#include <string>
#include "Rows.h"

using namespace ProjectKey::SettingsRows;

int main() {
  std::map<std::string, std::string> config = {
      {"TraditionalChinese", "True"}, {"Japanese", "關閉"}, {"KeyboardLayout", "大千"}, {"SimplifiedKeyboardLayout", "與繁體相同"}};
  std::map<std::string, const Row*> rows;
  std::map<std::string, std::string> pages;
  for (const Group& group : Groups()) {
    for (const Row& row : group.rows) {
      if (!*row.key) continue;
      assert(rows.emplace(row.key, &row).second);
      pages[row.key] = group.title;
    }
  }
  auto enabled = [&](const char* key) {
    return RowEnabled(*rows.at(key), [&](const std::string& name) { return config[name]; });
  };
  assert(pages.at("ShiftToggle") == "快捷鍵" && pages.at("EnglishMode") == "輸入方式");
  assert(pages.at("CandidatePosition") == "選字" && pages.at("TypingCandidates") == "候選視窗");
  assert(!enabled("TraditionalChinese") && !enabled("ShiftToggle") && !enabled("CapsLockToggle"));
  config["Japanese"] = "羅馬字";
  assert(enabled("TraditionalChinese") && enabled("ShiftToggle") && !enabled("CapsLockToggle"));
  config["TraditionalChinese"] = "False";
  assert(!enabled("ShiftToggle") && !enabled("BoBan"));
  config["EnglishMode"] = "True";
  assert(enabled("ShiftToggle") && enabled("CapsLockToggle"));
  config["TraditionalChinese"] = "True";
  config["Japanese"] = "關閉";
  config["SimplifiedToggle"] = "True";
  assert(!enabled("SimplifiedKey"));
  config["Simplified"] = "True";
  assert(enabled("SimplifiedKey"));

  config["OmitTones"] = "True";
  config["Abbreviated"] = "True";
  assert(!enabled("OmitTones"));
  config["Abbreviated"] = "False";
  assert(enabled("OmitTones") && config["OmitTones"] == "True");
  config["BoBan"] = "True";
  for (auto key : {"CandidatePosition", "SpaceAction", "ReturnAction", "OmitTones", "Abbreviated", "TypingCandidates",
                   "KeypadPicks", "NextDoubtful", "AssociatedPhrases"}) {
    assert(!enabled(key));
  }
  config["SimplifiedKeyboardLayout"] = "漢語拼音";
  assert(enabled("BoBan") && enabled("Abbreviated") && enabled("TypingCandidates") && !enabled("OmitTones"));
  config["KeyboardLayout"] = "微軟雙拼";
  assert(!enabled("BoBan") && enabled("ReturnAction"));
  config["InputWindow"] = "True";
  assert(!enabled("ProofPreview") && !enabled("ChoosingProof"));
  config["Vertical"] = "直式";
  assert(!enabled("RowWidth"));
  assert(!enabled("KeypadPicks"));
  config["TypingCandidates"] = "True";
  assert(enabled("KeypadPicks"));
}
