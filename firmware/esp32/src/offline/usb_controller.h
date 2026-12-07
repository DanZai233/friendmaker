#pragma once

#include <USBHID.h>
#include "../controller_transport.h"

class UsbController final : public ControllerTransport, public USBHIDDevice {
 public:
  using Check = bool (*)();
  UsbController(Check canStartInput, Check canContinueInput);
  void begin() override;
  bool mounted() const;
  bool neutral();
  bool pressButtons(uint32_t buttonsMask, uint16_t holdMs, uint16_t settleMs) override;
  bool moveDirection(int x, int y, uint16_t holdMs, uint16_t settleMs) override;
  bool resetConnection(bool) override { return false; }
  bool clearStoredPeer() override { return false; }
  void printStatus(Print &output) const override;
  const char *name() const override { return "switch2-usb"; }
  uint16_t _onGetDescriptor(uint8_t *buffer) override;

 private:
  USBHID hid_;
  Check canStartInput_;
  Check canContinueInput_;
  bool send(const uint8_t *report);
  bool hold(const uint8_t *report, uint16_t holdMs, uint16_t settleMs);
};
