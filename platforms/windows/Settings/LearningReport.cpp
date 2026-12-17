// 學習紀錄 for the settings window: the engine's own reading and writing of what it learned
// (core/engine/model/LearningRecords.h). The CLR frees the returned UTF-8 buffer with CoTaskMemFree.
#include <windows.h>
#include <objbase.h>
#include <cstring>
#include <sstream>
#include "model/LearningRecords.h"

namespace LearningRecords = ProjectKey::LearningRecords;

namespace {

std::vector<std::string> Lines(const char* text) {
  std::vector<std::string> lines;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) {
    if (!line.empty()) lines.push_back(line);
  }
  return lines;
}

}  // namespace

extern "C" __declspec(dllexport) char* LearningReport(const wchar_t* folder) noexcept {
  try {
    auto json = LearningRecords::Report(std::filesystem::path(folder));
    auto* result = static_cast<char*>(CoTaskMemAlloc(json.size() + 1));
    if (result) std::memcpy(result, json.c_str(), json.size() + 1);
    return result;
  } catch (...) {
    return nullptr;
  }
}

// One "pinyin<TAB>reading<TAB>word" line for each, pinyin 1 or 0; the files keep tabs and newlines out of them.
extern "C" __declspec(dllexport) int ForgetChoices(const wchar_t* folder, const char* lines) noexcept {
  try {
    std::vector<LearningRecords::Choice> choices;
    for (const std::string& line : Lines(lines)) {
      size_t first = line.find('\t'), second = line.find('\t', first + 1);
      if (first == std::string::npos || second == std::string::npos) return 0;
      LearningRecords::Choice choice;
      choice.pinyin = line.substr(0, first) == "1";
      choice.reading = line.substr(first + 1, second - first - 1);
      choice.word = line.substr(second + 1);
      choices.push_back(choice);
    }
    return LearningRecords::ForgetChoices(std::filesystem::path(folder), choices);
  } catch (...) {
    return 0;
  }
}

// One triple a line, as LearningReport gives them.
extern "C" __declspec(dllexport) int ForgetTyped(const wchar_t* folder, const char* lines) noexcept {
  try {
    return LearningRecords::ForgetTyped(std::filesystem::path(folder), Lines(lines));
  } catch (...) {
    return 0;
  }
}

extern "C" __declspec(dllexport) int ClearLearning(const wchar_t* folder) noexcept {
  try {
    return LearningRecords::Clear(std::filesystem::path(folder));
  } catch (...) {
    return 0;
  }
}
