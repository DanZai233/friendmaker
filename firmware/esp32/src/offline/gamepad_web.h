#pragma once

#include <Arduino.h>
#include <IPAddress.h>

namespace GamepadWeb {
void begin(const String &key);
// Start HTTPS for the current station address and the fallback hotspot.
void serviceTls(IPAddress address);
void updateKey(const String &key);
int takeModeRequest();
}
