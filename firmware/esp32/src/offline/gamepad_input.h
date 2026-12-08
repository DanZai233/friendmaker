#pragma once

#include <stddef.h>
#include <stdint.h>

struct GamepadInput {
  uint32_t buttons = 0;
  uint8_t axes[4] = {128, 128, 128, 128};
  // Native report units. Accelerometer in 1/4096 g, gyro in ~0.07°/s per count.
  int16_t accel[3] = {};
  int16_t gyro[3] = {};
};

constexpr size_t kGamepadFrameSize = 21;
constexpr uint32_t kGamepadButtonMask = (1u << 21) - 1;
constexpr uint32_t kGamepadLeaseMs = 500;

inline bool readGamepadFrame(const uint8_t *frame, size_t size, GamepadInput &input) {
  if (size != kGamepadFrameSize || frame[0] != 1) return false;
  uint32_t buttons = 0;
  for (unsigned i = 0; i < 4; ++i) buttons |= uint32_t(frame[i + 1]) << (8 * i);
  if (buttons & ~kGamepadButtonMask) return false;
  input.buttons = buttons;
  for (unsigned i = 0; i < 4; ++i) input.axes[i] = frame[i + 5];
  for (unsigned i = 0; i < 3; ++i) {
    input.accel[i] = int16_t(uint16_t(frame[9 + 2 * i]) | (uint16_t(frame[10 + 2 * i]) << 8));
    input.gyro[i] = int16_t(uint16_t(frame[15 + 2 * i]) | (uint16_t(frame[16 + 2 * i]) << 8));
  }
  return true;
}
