#pragma once

#include <WiFiUdp.h>

class HotspotDns {
 public:
  bool begin(IPAddress address);
  void stop();
  void poll();

 private:
  WiFiUDP udp_;
  IPAddress address_;
  bool listening_ = false;
};
