import assert from "node:assert/strict";
import test from "node:test";
import type { ResponsePacket } from "multicast-dns";
import { getOfflineDevices } from "../src/web/offlineDiscovery.js";

test("offline discovery matches ESP32-S3 service records to private IPv4 addresses", () => {
  const service = "_friendmaker-s3._tcp.local";
  const instance = `Nitendon S3 abc123.${service}`;
  const hostname = "nitendon-s3-abc123.local";
  const packet: Pick<ResponsePacket, "answers" | "additionals"> = {
    answers: [
      { name: service, type: "PTR", ttl: 120, data: instance },
    ],
    additionals: [
      { name: instance, type: "SRV", ttl: 120, data: { target: hostname.toUpperCase(), port: 80 } },
      { name: instance, type: "TXT", ttl: 120, data: [Buffer.from("model=friendmaker-s3"), Buffer.from("api=1")] },
      { name: "other.local", type: "A", ttl: 120, data: "192.168.4.2" },
      { name: hostname, type: "A", ttl: 0, data: "192.168.4.3" },
      { name: hostname, type: "A", ttl: 120, data: "192.168.4.1" },
      { name: hostname, type: "A", ttl: 120, data: "203.0.113.2" },
    ],
  };
  assert.deepEqual(getOfflineDevices(packet), [{ name: "Nitendon S3 abc123", hostname, address: "192.168.4.1" }]);
  packet.additionals = packet.additionals?.filter((record) => record.type !== "TXT");
  assert.deepEqual(getOfflineDevices(packet), []);
});
