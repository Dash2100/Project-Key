#pragma once

#include "controller/Environment.h"

namespace ProjectKey {

// Both models rewrite their entire file. Coalesce rapid changes independently,
// but always flush on deactivation, explicit deletion and forgetting a choice.
template <class Model>
inline void SaveLearning(const std::shared_ptr<Model>& model, const std::string& path, bool& dirty,
                         std::chrono::steady_clock::time_point& saved, bool force,
                         std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now()) {
  if (!dirty || !model || path.empty()) return;
  if (!force && saved != std::chrono::steady_clock::time_point{} && now - saved < std::chrono::seconds(5)) return;
  saved = now;
  if (model->save(path)) dirty = false;
}

inline void SavePersonal(Environment& env, bool force) {
  SaveLearning(env.personal, env.personalPath, env.personalDirty, env.personalSaved, force);
}

inline void SaveUserChoices(Environment& env, bool force) {
  SaveLearning(env.userChoices, env.userChoicesPath, env.userChoicesDirty, env.userChoicesSaved, force);
  std::string pinyinPath = !env.pinyinUserChoicesPath.empty() ? env.pinyinUserChoicesPath : PinyinUserChoicesPath(env);
  SaveLearning(env.pinyinUserChoices, pinyinPath, env.pinyinUserChoicesDirty, env.pinyinUserChoicesSaved, force);
}

}  // namespace ProjectKey
