#pragma once

#include <fcitx-utils/key.h>

namespace ProjectKey {

// Some frontends send repeated presses without the Repeat flag. Hold the key
// even when the speech model is unavailable so the badge only opens once.
class DictationShortcut {
 public:
  enum class Action { Pass, Press, Release, Consume };

  Action update(fcitx::Key binding, fcitx::Key raw, fcitx::Key key, bool release) {
    binding = binding.normalize();
    if (upper(raw.sym()) != upper(binding.sym())) return Action::Pass;
    if (release) {
      if (!held_) return Action::Pass;
      held_ = false;
      return Action::Release;
    }
    if (held_) return Action::Consume;  // the modifiers may have been released first
    if (binding.states() && !key.check(binding)) return Action::Pass;
    if (raw.states().test(fcitx::KeyState::Repeat)) return Action::Consume;
    held_ = true;
    return Action::Press;
  }

  void reset() { held_ = false; }

 private:
  static fcitx::KeySym upper(fcitx::KeySym sym) {
    return sym >= FcitxKey_a && sym <= FcitxKey_z ? static_cast<fcitx::KeySym>(sym - FcitxKey_a + FcitxKey_A) : sym;
  }
  bool held_ = false;
};

}  // namespace ProjectKey
