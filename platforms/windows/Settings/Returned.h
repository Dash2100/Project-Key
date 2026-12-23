// A string for the settings window's CLR, which frees the UTF-8 buffer with CoTaskMemFree.
#pragma once
#include <windows.h>
#include <objbase.h>
#include <cstring>
#include <string>

// Null for an empty one.
inline char* Returned(const std::string& text) {
  if (text.empty()) return nullptr;
  auto* result = static_cast<char*>(CoTaskMemAlloc(text.size() + 1));
  if (result) std::memcpy(result, text.c_str(), text.size() + 1);
  return result;
}
