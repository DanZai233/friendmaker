import { spawn } from "node:child_process";
import { existsSync } from "node:fs";
import { mkdtemp, readFile, rm } from "node:fs/promises";
import { tmpdir } from "node:os";
import path from "node:path";
import { SerialPort } from "serialport";
import { listPortInfos } from "../serial/listPorts.js";

export const s3FlashFiles = {
  application: "firmware.bin",
  partitionTable: "partitions.bin",
  bootloader: "bootloader.bin",
  bootSelection: "boot_app0.bin",
};

type FlashMode = "update" | "install";
type FlashState = "idle" | "running" | "succeeded" | "failed";

export async function listS3UsbPorts() {
  const ports = await listPortInfos();
  return [...new Map(ports.filter((port) =>
    /^\/dev\/(?:cu|tty)\.(?:usb|wchusb|SLAB_USB|FTDI)/iu.test(port.path),
  ).map((port) => [port.path, port])).values()];
}

export class S3FirmwareFlasher {
  private status: FlashState = "idle";
  private stage = "";
  private port = "";
  private error = "";
  private lines: string[] = [];
  private reading = false;
  private readonly esptool: string;
  private readonly imageRoot: string;

  constructor(resourceRoot: string) {
    this.esptool = path.join(resourceRoot, "flasher", "esptool");
    this.imageRoot = path.join(resourceRoot, "firmware");
  }

  get busy() { return this.status === "running"; }
  get available() {
    return existsSync(this.esptool) && Object.values(s3FlashFiles)
      .every((file) => existsSync(path.join(this.imageRoot, file)));
  }

  snapshot() {
    return { status: this.status, stage: this.stage, port: this.port, error: this.error, lines: this.lines };
  }

  async start(port: unknown, mode: unknown, confirmInstall: unknown) {
    if (this.busy || this.reading) throw new Error("USB 串口正在使用，请等待当前操作完成。");
    if (!this.available) throw new Error("当前安装包缺少 S3 固件或刷写工具。");
    if (typeof port !== "string" || !port) throw new Error("请选择开发板的 USB 串口。");
    if (mode !== "update" && mode !== "install") throw new Error("请选择刷写方式。");
    if (mode === "install" && confirmInstall !== true) throw new Error("请确认首次刷入会替换设备的启动布局。");
    this.status = "running";
    this.stage = "正在检查 USB 串口";
    this.port = port;
    this.error = "";
    this.lines = [];
    void this.run(port, mode);
    return this.snapshot();
  }

  async readSetupKey(port: unknown): Promise<string> {
    if (this.busy || this.reading) throw new Error("USB 串口正在使用，请稍后重试。");
    if (typeof port !== "string" || !port) throw new Error("请选择开发板的 USB 串口。");
    this.reading = true;
    try {
      if (!(await listS3UsbPorts()).some((device) => device.path === port)) {
        throw new Error("所选 USB 串口已断开。");
      }
      const reader = new SerialPort({ path: port, baudRate: 115200, autoOpen: false });
      return await new Promise((resolve, reject) => {
        let done = false;
        let output = "";
        const finish = (error?: Error, key?: string) => {
          if (done) return;
          done = true;
          clearTimeout(timer);
          const settle = () => error ? reject(error) : resolve(key!);
          if (reader.isOpen) reader.close(settle);
          else settle();
        };
        const timer = setTimeout(() => finish(new Error("未读到设备密钥。请重试，并在提示后短按 RST / EN。")), 12_000);
        reader.on("error", finish);
        reader.on("data", (bytes: Buffer) => {
          output = (output + bytes.toString()).slice(-2048);
          const key = output.match(/Device key and hotspot password: ([A-Za-z0-9_-]{8,32})\r?\n/u)?.[1];
          if (key) finish(undefined, key);
        });
        reader.open((error) => {
          if (error) finish(error);
          else if (done) reader.close(() => {});
        });
      });
    } finally {
      this.reading = false;
    }
  }

  private runTool(port: string, args: string[], baud = 115200): Promise<string> {
    const command = ["--chip", "esp32s3", "--port", port, "--baud", String(baud), ...args];
    this.lines.push(`$ esptool ${command.join(" ")}`);
    return new Promise((resolve, reject) => {
      const child = spawn(this.esptool, command, { env: { ...process.env, NO_COLOR: "1" } });
      const timer = setTimeout(() => child.kill("SIGKILL"), 120_000);
      let output = "";
      let pending = "";
      const append = (chunk: Buffer) => {
        output = (output + chunk.toString()).slice(-40_000);
        const lines = (pending + chunk.toString()).split(/[\r\n]+/u);
        pending = lines.pop() ?? "";
        for (const line of lines) if (line.trim()) this.lines.push(line.trim());
        if (this.lines.length > 240) this.lines.splice(0, this.lines.length - 240);
      };
      child.stdout.on("data", append);
      child.stderr.on("data", append);
      child.once("error", reject);
      child.once("close", (code, signal) => {
        clearTimeout(timer);
        if (pending.trim()) this.lines.push(pending.trim());
        if (code === 0) {
          resolve(output);
          return;
        }
        const failure = output.split(/[\r\n]+/u).reverse()
          .find((line) => /fatal error|error:|failed|could not/iu.test(line));
        reject(new Error(signal ? "刷写工具运行超时。" : failure?.trim() || `刷写工具退出，代码 ${code}。`));
      });
    });
  }

  private async run(port: string, mode: FlashMode) {
    let temporary: string | undefined;
    try {
      if (!(await listS3UsbPorts()).some((device) => device.path === port)) {
        throw new Error("所选 USB 串口已断开。请重新连接并刷新。");
      }
      this.stage = "正在识别 ESP32-S3 和闪存";
      const chip = await this.runTool(port, ["flash-id"]);
      if (!/Detected flash size:\s*16\s*MB\b/iu.test(chip)) {
        throw new Error("未识别到 16 MB 闪存。此固件用于 ESP32-S3 N16R8。");
      }

      const image = (file: keyof typeof s3FlashFiles) => path.join(this.imageRoot, s3FlashFiles[file]);
      const args = ["write-flash"];
      if (mode === "update") {
        this.stage = "正在检查分区布局";
        temporary = await mkdtemp(path.join(tmpdir(), "friendmaker-s3-"));
        const table = path.join(temporary, "partitions.bin");
        const expected = await readFile(image("partitionTable"));
        await this.runTool(port, ["read-flash", "0x8000", String(expected.length), table]);
        if (!expected.equals(await readFile(table))) {
          throw new Error("板子上的分区布局与此固件不同，已停止。新板请使用「首次刷入」。");
        }
      } else {
        args.push("0x0", image("bootloader"), "0x8000", image("partitionTable"), "0xe000", image("bootSelection"));
      }
      args.push("0x10000", image("application"));
      this.stage = mode === "update" ? "正在更新应用分区" : "正在刷入 S3 固件";
      await this.runTool(port, args, 460800);
      this.status = "succeeded";
      this.stage = "刷写完成，开发板正在重启";
    } catch (error) {
      this.status = "failed";
      this.error = error instanceof Error ? error.message : String(error);
      this.stage = "刷写失败";
    } finally {
      if (temporary) await rm(temporary, { recursive: true, force: true }).catch(() => undefined);
    }
  }
}
