#pragma once

#include "gamepad_input.h"

namespace Switch2Pro {
void begin();
void service();
bool ready();
bool send(const GamepadInput &input);
}
