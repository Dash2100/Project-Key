#pragma once

namespace ProjectKey {

// TIS can leave ABC selected after another app releases Secure Event Input.
// Only follow a switch from Project Key under secure input, never ABC at startup.
class SecureInputRecovery {
 public:
  enum class Source { Other, ProjectKey, ABC };
  enum class Action { None, Show, Hide };

  bool watching() const { return phase_ != Phase::Idle; }

  Action update(Source source, bool secure, double now) {
    bool entered = previous_ == Source::ProjectKey && source == Source::ABC && secure;
    previous_ = source;
    if (entered) phase_ = Phase::Secure;
    if (!watching()) return Action::None;
    if (source != Source::ABC || (secure && phase_ == Phase::Showing)) {
      bool hide = phase_ == Phase::Showing;
      phase_ = Phase::Idle;
      return hide ? Action::Hide : Action::None;
    }
    if (secure) {
      phase_ = Phase::Secure;
    } else if (phase_ == Phase::Secure) {
      phase_ = Phase::Waiting;
      deadline_ = now + 3;
    } else if (phase_ == Phase::Waiting && now >= deadline_) {
      phase_ = Phase::Showing;
      deadline_ = now + 4.5;  // allow the badge to finish fading
      return Action::Show;
    } else if (phase_ == Phase::Showing && now >= deadline_) {
      phase_ = Phase::Idle;
    }
    return Action::None;
  }

 private:
  enum class Phase { Idle, Secure, Waiting, Showing };
  Source previous_ = Source::Other;
  Phase phase_ = Phase::Idle;
  double deadline_ = 0;
};

}  // namespace ProjectKey
