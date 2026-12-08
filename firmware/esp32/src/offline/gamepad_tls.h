#pragma once

#include <Arduino.h>
#include <IPAddress.h>

namespace GamepadTls {
bool prepare(IPAddress address);
const String &ca();
const String &certificate();
const String &privateKey();
}
