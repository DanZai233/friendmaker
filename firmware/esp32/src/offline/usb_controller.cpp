#include "usb_controller.h"

#include <USB.h>
#include <tusb.h>
#include "switch2_pro.h"

namespace {
// HORIPAD S compatibility descriptor from Friend Maker PR #79 (Pegaiur).
constexpr uint8_t kReportDescriptor[] = {
    0x05,0x01, 0x09,0x05, 0xa1,0x01,
    0x15,0x00,0x25,0x01, 0x35,0x00,0x45,0x01,
    0x75,0x01,0x95,0x0e,
    0x05,0x09, 0x19,0x01,0x29,0x0e, 0x81,0x02,
    0x95,0x02, 0x81,0x01,
    0x05,0x01, 0x25,0x07, 0x46,0x3b,0x01,
    0x75,0x04, 0x95,0x01, 0x65,0x14, 0x09,0x39, 0x81,0x42,
    0x65,0x00, 0x95,0x01, 0x81,0x01,
    0x26,0xff,0x00, 0x46,0xff,0x00,
    0x09,0x30,0x09,0x31,0x09,0x32,0x09,0x35,
    0x75,0x08, 0x95,0x04, 0x81,0x02,
    0x75,0x08, 0x95,0x01, 0x81,0x01, 0xc0,
};
constexpr uint8_t kNeutral[] = {0, 0, 8, 128, 128, 128, 128, 0};

// Indexed by ControllerButton order, through RStick.
constexpr uint8_t kUsbButtonBits[] = {2, 1, 3, 0, 4, 5, 6, 7, 9, 8, 12, 13, 10, 11};

uint8_t axis(int value) {
  return value < 0 ? 0 : value > 0 ? 255 : 128;
}

uint8_t hat(uint32_t mask) {
  const bool up = mask & controllerButtonMask(ControllerButton::DpadUp);
  const bool down = mask & controllerButtonMask(ControllerButton::DpadDown);
  const bool left = mask & controllerButtonMask(ControllerButton::DpadLeft);
  const bool right = mask & controllerButtonMask(ControllerButton::DpadRight);
  if (up && !down) return left && !right ? 7 : right && !left ? 1 : 0;
  if (down && !up) return left && !right ? 5 : right && !left ? 3 : 4;
  if (left != right) return left ? 6 : 2;
  return 8;
}
}

UsbController::UsbController(Check canStartInput, Check canContinueInput, Check isPaused)
    : canStartInput_(canStartInput), canContinueInput_(canContinueInput), isPaused_(isPaused) {}

void UsbController::begin() {
  if (native_) {
    Switch2Pro::begin();
    return;
  }
  USB.VID(0x0f0d);
  USB.PID(0x00c1);
  USB.usbClass(0);
  USB.usbSubClass(0);
  USB.usbProtocol(0);
  USB.manufacturerName("HORI CO.,LTD.");
  USB.productName("HORIPAD S");
  USBHID::addDevice(this, sizeof(kReportDescriptor));
  hid_.begin();
  USB.begin();
}

uint16_t UsbController::_onGetDescriptor(uint8_t *buffer) {
  memcpy(buffer, kReportDescriptor, sizeof(kReportDescriptor));
  return sizeof(kReportDescriptor);
}

bool UsbController::mounted() const {
  return tud_mounted() && !tud_suspended() && (!native_ || Switch2Pro::ready());
}

void UsbController::printStatus(Print &output) const {
  output.printf("INFO transport=%s mounted=%s\n", native_ ? "switch2-pro" : "switch2-usb",
                mounted() ? "true" : "false");
}

bool UsbController::send(const uint8_t *report) {
  const uint32_t start = millis();
  while (mounted() && millis() - start < 100) {
    if (hid_.ready() && hid_.SendReport(0, report, sizeof(kNeutral), 40)) return true;
    delay(1);
  }
  return false;
}

void UsbController::service() {
  if (native_) Switch2Pro::service();
}

bool UsbController::neutral() {
  return apply(GamepadInput{});
}

bool UsbController::waitForInput(uint16_t duration) {
  const uint32_t start = millis();
  while (millis() - start < duration) {
    service();
    if (!canContinueInput_()) return false;
    delay(1);
  }
  return canContinueInput_();
}

bool UsbController::hold(const GamepadInput &input, uint16_t holdMs, uint16_t settleMs) {
  if (!canStartInput_() || !apply(input)) return false;
  const bool ok = waitForInput(holdMs);
  return neutral() && ok && waitForInput(settleMs);
}

bool UsbController::dragStroke(const char *directions, uint16_t holdMs, uint16_t settleMs) {
  GamepadInput pen;
  pen.buttons = controllerButtonMask(ControllerButton::A);
  const auto lowerPen = [&]() {
    return canStartInput_() && apply(pen) && waitForInput(holdMs);
  };
  bool ok = lowerPen();
  for (const char *step = directions; ok && *step; ++step) {
    if (isPaused_() && (!neutral() || !lowerPen())) {
      ok = false;
      break;
    }
    ControllerButton direction;
    switch (*step) {
      case 'L': direction = ControllerButton::DpadLeft; break;
      case 'R': direction = ControllerButton::DpadRight; break;
      case 'U': direction = ControllerButton::DpadUp; break;
      case 'D': direction = ControllerButton::DpadDown; break;
      default: ok = false; continue;
    }
    GamepadInput moving = pen;
    moving.buttons |= controllerButtonMask(direction);
    ok = apply(moving) && waitForInput(holdMs);
    if (ok && step[1]) ok = apply(pen) && waitForInput(settleMs);
  }
  return neutral() && ok && waitForInput(settleMs);
}

bool UsbController::apply(const GamepadInput &input) {
  if (native_) return Switch2Pro::send(input);
  const uint32_t buttonsMask = input.buttons;
  uint16_t usbMask = 0;
  for (uint8_t i = 0; i < sizeof(kUsbButtonBits); ++i) {
    if (buttonsMask & (1ul << i)) usbMask |= 1u << kUsbButtonBits[i];
  }
  const uint8_t report[] = {uint8_t(usbMask), uint8_t(usbMask >> 8),
                            hat(buttonsMask), input.axes[0], input.axes[1],
                            input.axes[2], input.axes[3], 0};
  return send(report);
}

bool UsbController::pressButtons(uint32_t buttonsMask, uint16_t holdMs, uint16_t settleMs) {
  GamepadInput input;
  input.buttons = buttonsMask;
  return hold(input, holdMs, settleMs);
}

bool UsbController::moveDirection(int x, int y, uint16_t holdMs, uint16_t settleMs) {
  GamepadInput input;
  input.axes[0] = axis(x);
  input.axes[1] = axis(y);
  return hold(input, holdMs, settleMs);
}
