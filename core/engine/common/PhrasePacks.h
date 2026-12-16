// Optional themed Chinese phrase packs bundled under core/data/packs/.
// Every pack is off by default so domain or slang vocabulary never pollutes everyday writing;
// enabling a pack overlays its phrases in Lexicon (and PinyinIndex) below user phrases and
// subject to excluded phrases.
#pragma once

#include <cstddef>
#include <cstdint>

#include "common/Settings.h"

namespace ProjectKey {

struct PhrasePack {
  Setting setting;
  const char* key;          // Settings::Name(setting), also the config/registry/UserDefaults key
  const char* file;         // filename under <bundled>/packs/
  const char* title;        // UI label
  const char* description;  // UI subtitle
  uint32_t bit;             // unique bit for Environment::loadedPackMask
};

inline constexpr PhrasePack kPhrasePacks[] = {
    {Setting::kPackMeme, "PackMeme", "meme.txt", "迷因與網路用語", "流行語、實況與社群常用詞", 1u << 0},
    {Setting::kPackTech, "PackTech", "tech.txt", "資訊與 AI", "程式開發、科技與 AI 術語", 1u << 1},
    {Setting::kPackAcg, "PackAcg", "acg.txt", "動漫與遊戲", "常見作品、角色與圈內用語", 1u << 2},
    {Setting::kPackTaiwan, "PackTaiwan", "taiwan.txt", "台灣生活與專名", "在地日常縮寫、機構與生活用語", 1u << 3},
    {Setting::kPackMedical, "PackMedical", "medical.txt", "醫學與藥品", "醫療、症狀與常見藥品名詞", 1u << 4},
    {Setting::kPackLegal, "PackLegal", "legal.txt", "法律與法規", "法律條文、訴訟與法學用語", 1u << 5},
};

inline constexpr size_t kPhrasePackCount = sizeof(kPhrasePacks) / sizeof(kPhrasePacks[0]);

inline uint32_t EnabledPhrasePacksMask(const Settings& settings) {
  uint32_t mask = 0;
  for (const PhrasePack& pack : kPhrasePacks) {
    if (settings.flag(pack.setting)) mask |= pack.bit;
  }
  return mask;
}

}  // namespace ProjectKey
