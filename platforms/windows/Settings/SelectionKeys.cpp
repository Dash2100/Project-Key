// 自訂選字鍵's check and the search for the settings window: the engine's own (common/Settings.h,
// common/SettingsSearch.h). The CLR frees the returned UTF-8 buffers with CoTaskMemFree.
#include <windows.h>
#include <objbase.h>
#include <cstring>
#include "common/Settings.h"
#include "common/SettingsSearch.h"

static char* Returned(const std::string& text) {
  if (text.empty()) return nullptr;
  auto* result = static_cast<char*>(CoTaskMemAlloc(text.size() + 1));
  if (result) std::memcpy(result, text.c_str(), text.size() + 1);
  return result;
}

// What is wrong with the keys, in UTF-8; null when they can pick.
extern "C" __declspec(dllexport) char* SelectionKeysError(const char* keys) noexcept {
  return Returned(ProjectKey::SelectionKeysError(keys));
}

// The found settings' line numbers, best first and separated by commas; null for none.
extern "C" __declspec(dllexport) char* FindSettings(const char* query, const char* settings) noexcept {
  std::string lines;
  for (size_t line : ProjectKey::FindSettings(query, settings)) lines += (lines.empty() ? "" : ",") + std::to_string(line);
  return Returned(lines);
}
