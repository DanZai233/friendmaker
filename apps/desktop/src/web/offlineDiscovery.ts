import { isIPv4 } from "node:net";
import createMdns, { type ResponsePacket } from "multicast-dns";

const serviceName = "_friendmaker-s3._tcp.local";
const browseDurationMs = 2500;
const hostnamePattern = /^nitendon-s3-([a-f0-9]{6})\.local$/;

interface OfflineDevice {
  name: string;
  hostname: string;
  address: string;
}

export function isPrivateDeviceAddress(value: unknown): value is string {
  if (typeof value !== "string" || !isIPv4(value)) return false;
  const [first, second = 0] = value.split(".").map(Number);
  return first === 10 || (first === 172 && second >= 16 && second <= 31) ||
    (first === 192 && second === 168);
}

function normalizeDnsName(name: string): string {
  return name.toLowerCase().replace(/\.$/, "");
}

export function getOfflineDevices(packet: Pick<ResponsePacket, "answers" | "additionals">): OfflineDevice[] {
  const records = [...(packet.answers ?? []), ...(packet.additionals ?? [])]
    .filter((record) => record.type !== "OPT" && (record.ttl ?? 0) > 0);
  const devices: OfflineDevice[] = [];
  for (const pointer of records) {
    if (pointer.type !== "PTR" || normalizeDnsName(pointer.name) !== serviceName) continue;
    const instance = normalizeDnsName(pointer.data);
    if (!instance.endsWith(`.${serviceName}`)) continue;

    const service = records.find((record) =>
      record.type === "SRV" && normalizeDnsName(record.name) === instance && record.data.port === 80);
    if (service?.type !== "SRV") continue;
    const hostname = normalizeDnsName(service.data.target);
    const deviceId = hostname.match(hostnamePattern)?.[1];
    if (!deviceId) continue;

    const txt = records.find((record) => record.type === "TXT" && normalizeDnsName(record.name) === instance);
    if (txt?.type !== "TXT" || !Array.isArray(txt.data)) continue;
    const attributes = txt.data.map((attribute) => attribute.toString());
    if (!attributes.includes("model=friendmaker-s3") || !attributes.includes("api=1")) continue;

    for (const record of records) {
      if (record.type === "A" && normalizeDnsName(record.name) === hostname && isPrivateDeviceAddress(record.data)) {
        devices.push({ name: `Nitendon S3 ${deviceId}`, hostname, address: record.data });
      }
    }
  }
  return devices;
}

let activeSearch: Promise<OfflineDevice[]> | undefined;

export function discoverOfflineDevices(): Promise<OfflineDevice[]> {
  activeSearch ??= new Promise<OfflineDevice[]>((resolve, reject) => {
    const mdns = createMdns();
    const devices = new Map<string, OfflineDevice>();
    let finished = false;

    const finish = (error?: unknown): void => {
      if (finished) return;
      finished = true;
      clearTimeout(timeout);
      clearTimeout(retry);
      mdns.destroy();
      if (error) reject(error);
      else resolve([...devices.values()].sort((first, second) =>
        first.hostname.localeCompare(second.hostname) || first.address.localeCompare(second.address)));
    };

    const query = () => mdns.query([{ name: serviceName, type: "PTR" }], finishOnError);
    const finishOnError = (error: Error | null) => { if (error) finish(error); };
    const timeout = setTimeout(finish, browseDurationMs);
    const retry = setTimeout(query, 1000);
    mdns.on("error", finish);
    mdns.on("response", (packet) => {
      for (const device of getOfflineDevices(packet)) {
        devices.set(`${device.hostname}/${device.address}`, device);
      }
    });
    query();
  }).finally(() => {
    activeSearch = undefined;
  });
  return activeSearch;
}
