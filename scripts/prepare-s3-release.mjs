import { spawnSync } from "node:child_process";
import { createHash } from "node:crypto";
import { existsSync } from "node:fs";
import { chmod, cp, mkdir, mkdtemp, readFile, rename, rm } from "node:fs/promises";
import { homedir } from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const root = fileURLToPath(new URL("..", import.meta.url));
const release = path.join(root, "release");
const environment = "esp32s3_offline_switch2";
const toolVersion = "5.4.0";
const asset = `esptool-v${toolVersion}-macos-arm64.tar.gz`;
const expectedDigest = "ba332671130939e2e6db90c2784488f7e62a1459b0fe3c5ec66e9a366821de7a";
const cache = path.join(release, "cache");
const archive = process.env.S3_ESPTOOL_ARCHIVE || path.join(cache, asset);
const sourceArchive = path.join(cache, `esptool-v${toolVersion}-source.tar.gz`);
const core = process.env.PLATFORMIO_CORE_DIR || path.join(homedir(), ".platformio");
const firmware = path.join(root, "firmware", "esp32");
const destination = path.join(release, "s3-resources");

function run(command, args) {
  const result = spawnSync(command, args, { cwd: root, stdio: "inherit" });
  if (result.error) throw result.error;
  if (result.status !== 0) throw new Error(`${command} failed with status ${result.status}`);
}

if (process.platform !== "darwin" || process.arch !== "arm64") {
  throw new Error("The S3 installer is built on an Apple Silicon Mac.");
}
async function download(url, file) {
  if (existsSync(file)) return;
  await mkdir(path.dirname(file), { recursive: true });
  const partial = `${file}.partial`;
  try {
    run("curl", ["--fail", "--location", "--retry", "2", "--output", partial, url]);
    await rename(partial, file);
  } finally {
    await rm(partial, { force: true });
  }
}
if (!process.env.S3_ESPTOOL_ARCHIVE) {
  await download(`https://github.com/espressif/esptool/releases/download/v${toolVersion}/${asset}`, archive);
}
const digest = createHash("sha256").update(await readFile(archive)).digest("hex");
if (digest !== expectedDigest) throw new Error(`The esptool archive failed SHA-256 verification: ${archive}`);
await download(`https://codeload.github.com/espressif/esptool/tar.gz/refs/tags/v${toolVersion}`, sourceArchive);

run(process.env.PLATFORMIO_BIN || "pio", ["run", "-d", firmware, "-e", environment]);
await mkdir(release, { recursive: true });
const stage = await mkdtemp(path.join(release, "s3-stage-"));
try {
  const images = path.join(stage, "firmware");
  const flasher = path.join(stage, "flasher");
  await mkdir(images);
  await mkdir(flasher);
  const compiled = path.join(firmware, ".pio", "build", environment);
  for (const file of ["bootloader.bin", "partitions.bin", "firmware.bin"]) {
    await cp(path.join(compiled, file), path.join(images, file));
  }
  await cp(path.join(core, "packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"),
    path.join(images, "boot_app0.bin"));
  await chmod(path.join(images, "boot_app0.bin"), 0o644);
  run("tar", ["-xzf", archive, "-C", flasher, "--strip-components", "1",
    ...["esptool", "LICENSE", "README.md"].map((file) => `esptool-macos-arm64/${file}`)]);
  run(path.join(flasher, "esptool"), ["version"]);
  await cp(sourceArchive, path.join(flasher, path.basename(sourceArchive)));
  await rm(destination, { recursive: true, force: true });
  await rename(stage, destination);
} finally {
  await rm(stage, { recursive: true, force: true });
}
