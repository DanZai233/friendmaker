#include "hotspot_dns.h"

namespace {
constexpr size_t kHeaderSize = 12;
constexpr size_t kRecordSize = 16;

size_t endOfQuestion(const uint8_t *packet, size_t size) {
  size_t pos = kHeaderSize;
  while (pos < size) {
    const uint8_t label = packet[pos++];
    if (!label) return pos + 4 <= size ? pos + 4 : 0;
    if (label > 63 || pos + label >= size || pos + label - kHeaderSize > 254) return 0;
    pos += label;
  }
  return 0;
}
}

bool HotspotDns::begin(IPAddress address) {
  stop();
  address_ = address;
  // Bind to the hotspot address so home Wi-Fi clients keep their normal DNS.
  listening_ = udp_.begin(address, 53) == 1;
  return listening_;
}

void HotspotDns::stop() {
  if (listening_) udp_.stop();
  listening_ = false;
}

void HotspotDns::poll() {
  if (!listening_) return;
  const int size = udp_.parsePacket();
  if (!size) return;
  uint8_t packet[512 + kRecordSize];
  if (size < int(kHeaderSize) || size > 512 || udp_.read(packet, size) != size) {
    udp_.flush();
    return;
  }
  if ((packet[2] & 0xf8) != 0 || packet[4] != 0 || packet[5] != 1) return;

  size_t end = endOfQuestion(packet, size);
  if (!end) return;
  const uint8_t *fields = packet + end - 4;
  const bool addressQuestion = fields[0] == 0 && (fields[1] == 1 || fields[1] == 255) &&
      fields[2] == 0 && fields[3] == 1;

  packet[2] = 0x84 | (packet[2] & 1);  // Authoritative answer and the request's RD flag.
  packet[3] = 0;
  memset(packet + 6, 0, 6);
  if (addressQuestion) {
    packet[7] = 1;
    const uint8_t record[] = {
      0xc0, kHeaderSize, 0, 1, 0, 1, 0, 0, 0, 5, 0, 4,
      address_[0], address_[1], address_[2], address_[3],
    };
    memcpy(packet + end, record, sizeof(record));
    end += sizeof(record);
  }

  if (udp_.beginPacket(udp_.remoteIP(), udp_.remotePort())) {
    udp_.write(packet, end);
    udp_.endPacket();
  }
}
