// 自訂選字鍵's check for the settings window: the engine's own (common/Settings.h), so the window says
// what the engine takes. The CLR frees the returned UTF-8 buffer with CoTaskMemFree.
#include <windows.h>
#include <objbase.h>
#include <cstring>
#include "common/Settings.h"

// What is wrong with the keys, in UTF-8; null when they can pick.
extern "C" __declspec(dllexport) char* SelectionKeysError(const char* keys) noexcept {
  std::string error = ProjectKey::SelectionKeysError(keys);
  if (error.empty()) return nullptr;
  auto* result = static_cast<char*>(CoTaskMemAlloc(error.size() + 1));
  if (result) std::memcpy(result, error.c_str(), error.size() + 1);
  return result;
}
