#pragma once

#include <Arduino.h>
#include "../controller.h"
#include "gamepad_input.h"

namespace Runner {
enum class State { Ready, Running, Paused, Stopping, Done, Stopped, Failed, Testing };
struct Status {
  State state;
  unsigned completed;
  unsigned total;
  const char *message;
  String drawingName;
  uint64_t elapsedMs;
};
void begin(bool native = false);
bool nativeGamepad();
bool manualActive();
bool setManualInput(uint32_t session, const GamepadInput &input);
void releaseManualInput(uint32_t session);
bool online();
bool busy();
Status status();
const char *stateName(State state);
bool start(const String &path, DrawingSpeed speed);
bool test(const String &button);
bool pause();
bool resume();
bool stop();
}
