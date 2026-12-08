#pragma once

#include <USBHID.h>
#include "gamepad_input.h"
#include "../controller_transport.h"

class UsbController final : public ControllerTransport, public USBHIDDevice {
 public:
  using Check = bool (*)();
  UsbController(Check canStartInput, Check canContinueInput, Check isPaused);
  void begin() override;
  void setNative(bool enabled) { native_ = enabled; }
  bool native() const { return native_; }
  void service();
  bool apply(const GamepadInput &input);
  bool mounted() const;
  bool neutral();
  bool pressButtons(uint32_t buttonsMask, uint16_t holdMs, uint16_t settleMs) override;
  bool moveDirection(int x, int y, uint16_t holdMs, uint16_t settleMs) override;
  bool dragStroke(const char *directions, uint16_t holdMs, uint16_t settleMs) override;
  bool resetConnection(bool) override { return false; }
  bool clearStoredPeer() override { return false; }
  void printStatus(Print &output) const override;
  const char *name() const override { return "switch2-usb"; }
  uint16_t _onGetDescriptor(uint8_t *buffer) override;

 private:
  USBHID hid_;
  bool native_ = false;
  Check canStartInput_;
  Check canContinueInput_;
  Check isPaused_;
  bool send(const uint8_t *report);
  bool hold(const GamepadInput &input, uint16_t holdMs, uint16_t settleMs);
  bool waitForInput(uint16_t duration);
};
