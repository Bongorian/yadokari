#pragma once
#include <stdint.h>
namespace groove {
// One budget per explicit START. A flapping link must not restart the
// radio indefinitely, extend the transfer window or retain an old upload.
class StationRecovery {
  uint64_t deadline_ = 0, retry_at_ = 0;
  unsigned attempts_ = 0;

public:
  enum class Action { Ready, Waiting, Disconnect, Retry, Failed };
  void start(uint64_t now) {
    attempts_ = 0;
    started(now);
  }
  void started(uint64_t now) {
    deadline_ = now + 45000000;
    retry_at_ = 0;
  }
  Action poll(uint64_t now, bool active, bool bound) {
    if (retry_at_) {
      if (now < retry_at_) {
        return Action::Waiting;
      }
      return Action::Retry;
    }
    if (active && bound) {
      return Action::Ready;
    }
    if (active && now < deadline_) {
      return Action::Waiting;
    }
    if (attempts_ >= 2) {
      return Action::Failed;
    }
    retry_at_ = now + (2000000u << attempts_++);
    return Action::Disconnect;
  }
};
} // namespace groove
