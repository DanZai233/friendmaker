#include "switch2_pro.h"

#include <Arduino.h>
#include <USB.h>
#include <USBHID.h>
#include <esp_mac.h>
#include <esp32-hal-tinyusb.h>
#include <math.h>
#include <tusb.h>

#include "switch2_pro_descriptors.h"

namespace {
constexpr uint8_t kCommonReport = 0x05;
constexpr uint8_t kNativeReport = 0x09;
uint8_t reportId = kNativeReport;
uint32_t counter = 0;
bool enabled = false;
bool imu = false;
bool streaming = false;
float orientation[] = {1, 0, 0, 0};  // w, x, y, z
uint32_t motionTime = 0;
uint8_t info[sizeof(switch2pro_device_info)];
uint8_t factory[64];
uint8_t grip[sizeof(switch2pro_charging_grip_data)];
char serialNumber[16];
uint8_t reply[96];
size_t replyRemaining = 0;
size_t replyOffset = 0;

class NativeHid : public USBHIDDevice {
 public:
  uint16_t _onGetDescriptor(uint8_t *buffer) override {
    memcpy(buffer, switch2pro_report_descriptor, sizeof(switch2pro_report_descriptor));
    return sizeof(switch2pro_report_descriptor);
  }
} nativeHid;

USBHID *hid = nullptr;

void littleEndian(uint8_t *out, uint32_t value, unsigned bytes) {
  for (unsigned i = 0; i < bytes; ++i) out[i] = uint8_t(value >> (8 * i));
}

uint32_t readUint32(const uint8_t *data) {
  return uint32_t(data[0]) | (uint32_t(data[1]) << 8) | (uint32_t(data[2]) << 16) | (uint32_t(data[3]) << 24);
}

void packStick(uint8_t *out, uint8_t x, uint8_t y) {
  const uint16_t horizontal = x == 255 ? 4095 : 16u * x;
  const uint16_t vertical = y ? 4096u - 16u * y : 4095u;
  littleEndian(out, uint32_t(horizontal) | (uint32_t(vertical) << 12), 3);
}

struct ButtonBit { uint8_t offset; uint8_t mask; };
constexpr ButtonBit nativeButtons[] = {
    {2,2},{2,1},{2,8},{2,4},{3,16},{2,16},{3,32},{2,32},{2,64},{3,64},
    {4,1},{4,2},{3,128},{2,128},{3,8},{3,1},{3,4},{3,2},{4,16},{4,8},{4,4},
};
constexpr ButtonBit commonButtons[] = {
    {4,8},{4,4},{4,2},{4,1},{6,64},{4,64},{6,128},{4,128},{5,2},{5,1},
    {5,16},{5,32},{5,8},{5,4},{6,2},{6,1},{6,8},{6,4},{5,64},{7,2},{7,1},
};

void packButtons(uint8_t *out, uint32_t buttons, const ButtonBit *table) {
  if ((buttons & 0xc000) == 0xc000) buttons &= ~0xc000u;
  if ((buttons & 0x30000) == 0x30000) buttons &= ~0x30000u;
  for (unsigned i = 0; i < 21; ++i) {
    if (buttons & (1u << i)) out[table[i].offset] |= table[i].mask;
  }
}

void resetMotion() {
  orientation[0] = 1;
  orientation[1] = orientation[2] = orientation[3] = 0;
  motionTime = 0;
}

void packMotion(uint8_t *out, const GamepadInput &input, uint32_t now) {
  const uint32_t elapsed = motionTime ? now - motionTime : 0;
  motionTime = now;
  const float step = min(elapsed, 25000u) * (0.000001f * DEG_TO_RAD / 14.3f) * .5f;
  const float x = input.gyro[0] * step, y = input.gyro[1] * step, z = input.gyro[2] * step;
  const float w0 = orientation[0], x0 = orientation[1], y0 = orientation[2], z0 = orientation[3];
  orientation[0] -= x0*x + y0*y + z0*z;
  orientation[1] += w0*x + y0*z - z0*y;
  orientation[2] += w0*y + z0*x - x0*z;
  orientation[3] += w0*z + x0*y - y0*x;
  float norm = 0;
  for (const float component : orientation) norm += component * component;
  norm = sqrtf(norm);
  for (float &component : orientation) component /= norm;
  unsigned largest = 0;
  for (unsigned i = 1; i < 4; ++i) {
    if (fabsf(orientation[i]) > fabsf(orientation[largest])) largest = i;
  }
  const float sign = orientation[largest] < 0 ? -1 : 1;
  uint32_t values[3];
  for (unsigned i = 0; i < 3; ++i) {
    const uint32_t scale = 1u << (26 - i);
    const float value = orientation[(largest + i + 1) % 4] * sign * .7071067812f + .5f;
    values[i] = min(scale - 1, uint32_t(max(0.0f, roundf(value * scale))));
  }
  littleEndian(out, ((min(elapsed / 1250u, 15u) & 15u) << 12) | ((now / 1250u) & 0x0fffu), 2);
  littleEndian(out + 2, 0x0c00, 2);
  out[4] = largest;
  littleEndian(out + 5, values[0], 4);
  littleEndian(out + 9, values[1], 4);
  littleEndian(out + 13, values[2], 3);
  for (unsigned i = 0; i < 3; ++i) {
    littleEndian(out + 16 + 4*i, uint32_t(int32_t(input.accel[i]) * 65536), 4);
  }
}

void overlay(uint8_t *out, uint32_t address, unsigned length, uint32_t base, const uint8_t *bytes, size_t count) {
  for (unsigned i = 0; i < length; ++i) {
    const uint32_t offset = address + i - base;
    if (offset < count) out[i] = bytes[offset];
  }
}

size_t handleCommand(const uint8_t *request, size_t size) {
  if (size < 8) return 0;
  memset(reply, 0, sizeof(reply));
  const auto cmd = request[0], sub = request[3];
  const uint8_t value = size > 8 ? request[8] : 0;
  reply[0] = cmd;
  reply[1] = 1;
  reply[2] = request[2];
  reply[3] = sub;
  reply[5] = 0xf8;
  uint8_t *out = reply + 8;
  size_t length = 0;
  if (cmd == 2 && (sub == 1 || sub == 4) && size >= 16) {
    const unsigned count = min(unsigned(value), 80u);
    const uint32_t address = readUint32(request + 12);
    out[0] = count;
    littleEndian(out + 4, address, 4);
    memset(out + 8, 0xff, count);
    overlay(out + 8, address, count, 0x13000, factory, sizeof(factory));
    overlay(out + 8, address, count, 0x13040, switch2pro_flash_13040, sizeof(switch2pro_flash_13040));
    overlay(out + 8, address, count, 0x13080, switch2pro_flash_13080, sizeof(switch2pro_flash_13080));
    overlay(out + 8, address, count, 0x130c0, switch2pro_flash_130c0, sizeof(switch2pro_flash_130c0));
    overlay(out + 8, address, count, 0x13100, switch2pro_flash_13100, sizeof(switch2pro_flash_13100));
    length = 8 + count;
  } else if (cmd == 3 && (sub == 0x0d || sub == 3 || sub == 0x0f)) {
    if (sub == 0x0d || sub == 3) streaming = true;
    out[0] = sub == 0x0f ? 5 : 1;
    length = 4;
  } else if (cmd == 3 && sub == 0x0a) {
    if (value == kCommonReport || value == kNativeReport) reportId = value;
    streaming = true;
  } else if (cmd == 8 && (sub == 1 || sub == 3)) {
    length = min(sizeof(grip), size_t(sub == 1 ? 36 : 68));
    memcpy(out, grip, length);
  } else if (cmd == 0x0b) {
    if (sub == 3) { out[0] = 0xa5; out[1] = 0x0e; }
    if (sub == 4) { out[0] = 0x34; out[2] = 0x83; }
    if (sub == 6) out[0] = 0x11;
    length = 4;
  } else if (cmd == 0x0c && sub == 1) {
    if (value & 1) out[4] = 7;
    if (value & 2) out[5] = 7;
    if (value & 4) out[6] = 1;
    if (value & 0x80) out[7] = 1;
    if (value & 0x10) out[8] = 1;
    if (value & 0x20) out[9] = 3;
    length = 12;
  } else if (cmd == 0x0c && sub == 6) {
    out[4] = size > 12 ? request[12] : 0;
    length = 40;
  } else if (cmd == 0x0c && sub >= 2 && sub <= 5) {
    if (sub == 4) { imu = value != 0; resetMotion(); }
    length = 4;
  } else if (cmd == 0x10 && sub == 1) {
    out[0] = 2; out[1] = 1; out[2] = 4; out[3] = 2; out[4] = 12; out[9] = 2; out[10] = 3;
    length = 12;
  } else if (cmd == 0x15 && sub == 1) {
    out[0] = 1; out[1] = 4; out[2] = 1;
    memcpy(out + 3, info + 10, 6);
    length = 9;
  } else if (cmd == 0x07 && sub == 1) {
    length = 1;
  } else if ((cmd == 0x11 || cmd == 0x13) && sub == 1) {
    out[0] = 1;
    length = 4;
  } else if (cmd == 0x16 && sub == 1) {
    out[12] = 0x7c; out[13] = 6;
    length = 24;
  } else if (cmd == 0x0a && sub == 2) {
    out[0] = value;
    length = 4;
  }
  return length + 8;
}

uint16_t loadVendor(uint8_t *destination, uint8_t *interface) {
  const uint8_t descriptor[] = {TUD_VENDOR_DESCRIPTOR((*interface)++, 0, 2, 0x82, 64)};
  memcpy(destination, descriptor, sizeof(descriptor));
  return sizeof(descriptor);
}
}

extern "C" const uint8_t *__real_tud_descriptor_configuration_cb(uint8_t index);
extern "C" const uint8_t *__wrap_tud_descriptor_configuration_cb(uint8_t index) {
  return enabled ? switch2pro_configuration_descriptor : __real_tud_descriptor_configuration_cb(index);
}

extern "C" bool tinyusb_vendor_control_request_cb(uint8_t port, uint8_t stage, const tusb_control_request_t *request) {
  if (!enabled) return false;
  if (stage != CONTROL_STAGE_SETUP) return true;
  if (request->bmRequestType == 0xc0 && request->bRequest == 2) {
    return tud_control_xfer(port, request, info, sizeof(info));
  }
  if (request->bmRequestType == 0xc0 && request->bRequest == 3) {
    return tud_control_xfer(port, request, factory, sizeof(factory));
  }
  if (request->bmRequestType == 0x40 && request->bRequest == 4 && request->wLength == 0) {
    return tud_control_status(port, request);
  }
  return false;
}

void Switch2Pro::begin() {
  enabled = true;
  uint8_t mac[6] = {};
  esp_read_mac(mac, ESP_MAC_WIFI_STA);
  snprintf(serialNumber, sizeof(serialNumber), "FM%02X%02X%02X%02X%02X%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  memcpy(info, switch2pro_device_info, sizeof(info));
  for (unsigned i = 0; i < 6; ++i) info[10 + i] = mac[5 - i];
  memcpy(factory, switch2pro_factory_data, sizeof(switch2pro_factory_data));
  memcpy(factory + 2, serialNumber, strlen(serialNumber));
  memcpy(grip, switch2pro_charging_grip_data, sizeof(grip));
  USB.VID(0x057e);
  USB.PID(0x2069);
  USB.usbClass(0xef);
  USB.usbSubClass(2);
  USB.usbProtocol(1);
  USB.firmwareVersion(0x0201);
  USB.manufacturerName("Nintendo");
  USB.productName("Switch 2 Pro Controller");
  USB.serialNumber(serialNumber);
  static USBHID usbHid;
  hid = &usbHid;
  USBHID::addDevice(&nativeHid, sizeof(switch2pro_report_descriptor));
  usbHid.begin();
  tinyusb_add_string_descriptor("Config_0");
  tinyusb_add_string_descriptor("If_Hid");
  tinyusb_add_string_descriptor("Switch 2 Pro Controller");
  tinyusb_enable_interface(USB_INTERFACE_VENDOR, TUD_VENDOR_DESC_LEN, loadVendor);
  USB.begin();
}

void Switch2Pro::service() {
  if (!tud_mounted()) {
    streaming = false;
    imu = false;
    replyRemaining = 0;
    reportId = kNativeReport;
    resetMotion();
    return;
  }
  if (replyRemaining && tud_vendor_write_available()) {
    const size_t sent = tud_vendor_write(reply + replyOffset, replyRemaining);
    replyRemaining -= sent;
    replyOffset += sent;
    tud_vendor_write_flush();
  }
  if (!replyRemaining && tud_vendor_available()) {
    uint8_t request[64] = {};
    replyRemaining = handleCommand(request, tud_vendor_read(request, sizeof(request)));
    replyOffset = 0;
  }
}

bool Switch2Pro::ready() { return streaming; }

bool Switch2Pro::send(const GamepadInput &input) {
  if (!streaming || !hid) return false;
  const uint32_t now = micros();
  uint8_t bytes[63] = {};
  const bool hasMotion = input.accel[0] || input.accel[1] || input.accel[2] ||
      input.gyro[0] || input.gyro[1] || input.gyro[2];
  if (reportId == kCommonReport) {
    littleEndian(bytes, counter, 4);
    packButtons(bytes, input.buttons, commonButtons);
    packStick(bytes + 10, input.axes[0], input.axes[1]);
    packStick(bytes + 13, input.axes[2], input.axes[3]);
    littleEndian(bytes + 0x1f, 4000, 2);
    bytes[0x21] = 0x20;
    bytes[0x29] = 1;
    if (hasMotion) {
      littleEndian(bytes + 0x2a, now, 4);
      bytes[0x2e] = 1;
      for (unsigned i = 0; i < 3; ++i) {
        littleEndian(bytes + 0x30 + 2*i, input.accel[i], 2);
        littleEndian(bytes + 0x36 + 2*i, input.gyro[i], 2);
      }
    }
  } else {
    bytes[0] = uint8_t(counter);
    bytes[1] = 0x23;
    packButtons(bytes, input.buttons, nativeButtons);
    packStick(bytes + 5, input.axes[0], input.axes[1]);
    packStick(bytes + 8, input.axes[2], input.axes[3]);
    bytes[11] = 0x38;
    if (imu && hasMotion) {
      bytes[14] = 30;
      packMotion(bytes + 15, input, now);
    } else if (motionTime) {
      resetMotion();
    }
  }
  if (!hid->SendReport(reportId, bytes, sizeof(bytes), 20)) return false;
  ++counter;
  return true;
}
