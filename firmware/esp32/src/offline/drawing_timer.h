#pragma once

#include <stdint.h>

class DrawingTimer {
 public:
  void reset() {
    active_ = false;
    countedMs_ = 0;
  }

  void resume(uint64_t now) {
    if (active_) return;
    startedAtMs_ = now;
    active_ = true;
  }

  void pause(uint64_t now) {
    countedMs_ = elapsed(now);
    active_ = false;
  }

  uint64_t elapsed(uint64_t now) const {
    return countedMs_ + (active_ ? now - startedAtMs_ : 0);
  }

 private:
  uint64_t countedMs_ = 0;
  uint64_t startedAtMs_ = 0;
  bool active_ = false;
};
