import { app, BrowserWindow, dialog, ipcMain, shell } from "electron";
import { createHash } from "node:crypto";
import { existsSync } from "node:fs";
import { cp, mkdir, readFile, readdir, rm, stat, writeFile } from "node:fs/promises";
import path from "node:path";
import { fileURLToPath } from "node:url";

import { startWebServer, type WebServerHandle } from "../web/server.js";
import { isPrivateDeviceAddress } from "../web/offlineDiscovery.js";

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const repoRoot = path.resolve(__dirname, "..", "..", "..", "..", "..");
const isS3Edition = app.getName() === "Friend Maker S3";
const s3DataRoot = isS3Edition ? process.env.FRIENDMAKER_S3_DATA_ROOT?.trim() : undefined;

let mainWindow: BrowserWindow | null = null;
let webServer: WebServerHandle | null = null;
let s3Language: "en" | "zh-CN" | undefined;

function s3LanguageFile(): string {
  return path.join(s3DataRoot ?? app.getPath("userData"), "language");
}

function defaultS3Language(): "en" | "zh-CN" {
  return /^zh(?:-|$)/iu.test(app.getLocale()) ? "zh-CN" : "en";
}

function getWindowFromSender(event: Electron.IpcMainInvokeEvent): BrowserWindow | null {
  return BrowserWindow.fromWebContents(event.sender) ?? mainWindow;
}

function getStaticRoot(): string {
  return path.resolve(__dirname, "..", "web", "static");
}

function getPreloadPath(): string {
  return path.resolve(__dirname, "preload.js");
}

function getBundledFirmwareRoot(): string {
  if (app.isPackaged) {
    return path.join(process.resourcesPath, "firmware", "esp32");
  }

  return path.join(repoRoot, "firmware", "esp32");
}

function getAppIconPath(): string {
  if (app.isPackaged) {
    return path.join(process.resourcesPath, "icon.png");
  }

  return path.join(repoRoot, "build", "icon.png");
}

function getWindowsDriverRoot(): string {
  if (app.isPackaged) {
    return path.join(process.resourcesPath, "drivers", "windows");
  }

  return path.join(repoRoot, "drivers", "windows");
}

function getRecoverySessionsRoot(): string {
  if (s3DataRoot) return path.resolve(s3DataRoot, "recovery-sessions");
  return path.join(app.getPath("documents"), isS3Edition ? "FriendMaker-S3" : "FriendMaker", "recovery-sessions");
}

function hasWhitespace(value: string): boolean {
  return /\s/u.test(value);
}

function getPlatformIoSafeDataRoot(): string {
  if (s3DataRoot) return path.resolve(s3DataRoot, "firmware-tools");
  const homeRoot = path.join(app.getPath("home"), isS3Edition ? ".friend-maker-s3" : ".friend-maker");
  if (!hasWhitespace(homeRoot)) {
    return homeRoot;
  }

  const windowsPublicRoot = process.env.PUBLIC
    ? path.join(process.env.PUBLIC, "FriendMaker")
    : "";
  if (process.platform === "win32" && windowsPublicRoot && !hasWhitespace(windowsPublicRoot)) {
    return windowsPublicRoot;
  }

  return homeRoot;
}

async function hashDirectory(root: string, current = root, files: string[] = []): Promise<string[]> {
  const entries = await readdir(current, { withFileTypes: true });

  for (const entry of entries) {
    if (entry.name === ".pio") {
      continue;
    }

    const fullPath = path.join(current, entry.name);

    if (entry.isDirectory()) {
      await hashDirectory(root, fullPath, files);
      continue;
    }

    if (entry.isFile()) {
      files.push(path.relative(root, fullPath));
    }
  }

  return files;
}

async function getFirmwareSourceFingerprint(sourceRoot: string): Promise<string> {
  const hash = createHash("sha256");
  const files = (await hashDirectory(sourceRoot)).sort();

  for (const file of files) {
    const fullPath = path.join(sourceRoot, file);
    const info = await stat(fullPath);

    hash.update(file);
    hash.update("\0");
    hash.update(String(info.size));
    hash.update("\0");
    hash.update(await readFile(fullPath));
    hash.update("\0");
  }

  return hash.digest("hex");
}

async function ensureWritableFirmwareRoot(): Promise<string> {
  const dataRoot = getPlatformIoSafeDataRoot();
  const targetRoot = path.join(dataRoot, "firmware", "esp32");
  const markerPath = path.join(dataRoot, "firmware", ".friend-maker-version");
  const sourceRoot = getBundledFirmwareRoot();
  const expectedMarker = `${app.getVersion()}:${await getFirmwareSourceFingerprint(sourceRoot)}`;
  let marker = "";

  try {
    marker = (await readFile(markerPath, "utf8")).trim();
  } catch {
    marker = "";
  }

  if (marker === expectedMarker && existsSync(path.join(targetRoot, "platformio.ini"))) {
    return targetRoot;
  }

  await rm(targetRoot, { recursive: true, force: true });
  await mkdir(path.dirname(targetRoot), { recursive: true });
  await cp(sourceRoot, targetRoot, {
    recursive: true,
    filter: (source) => !source.includes(`${path.sep}.pio${path.sep}`),
  });
  await writeFile(markerPath, `${expectedMarker}\n`, "utf8");

  return targetRoot;
}

async function createMainWindow(): Promise<void> {
  const firmware = isS3Edition ? {
    s3ResourcesRoot: app.isPackaged
      ? path.join(process.resourcesPath, "s3")
      : path.join(repoRoot, "release", "s3-resources"),
  } : {
    firmwareRoot: await ensureWritableFirmwareRoot(),
    refreshFirmwareRoot: ensureWritableFirmwareRoot,
  };
  const appIcon = getAppIconPath();
  const isMac = process.platform === "darwin";

  if (isMac && existsSync(appIcon)) {
    app.dock?.setIcon(appIcon);
  }

  webServer = await startWebServer({
    host: "127.0.0.1",
    port: 0,
    staticRoot: getStaticRoot(),
    ...firmware,
    appDataRoot: getPlatformIoSafeDataRoot(),
    recoverySessionsRoot: getRecoverySessionsRoot(),
    windowsDriverRoot: getWindowsDriverRoot(),
  });

  mainWindow = new BrowserWindow({
    width: 1280,
    height: 860,
    minWidth: 980,
    minHeight: 720,
    title: isS3Edition ? "Friend Maker S3" : "Friend Maker",
    frame: isMac ? true : false,
    ...(isMac ? { titleBarStyle: "hiddenInset", trafficLightPosition: { x: 13, y: 12 } } : {}),
    backgroundColor: "#F7F1DF",
    roundedCorners: true,
    ...(existsSync(appIcon) ? { icon: appIcon } : {}),
    webPreferences: {
      preload: getPreloadPath(),
      contextIsolation: true,
      nodeIntegration: false,
      sandbox: false,
    },
  });

  mainWindow.on("closed", () => {
    mainWindow = null;
  });
  if (isS3Edition) {
    mainWindow.webContents.setWindowOpenHandler(({ url }) => {
      const target = new URL(url);
      if (target.protocol === "http:" && isPrivateDeviceAddress(target.hostname) &&
          !target.username && !target.password &&
          ((!target.port && target.pathname === "/") ||
           (target.port === "81" && target.pathname === "/gamepad"))) {
        void shell.openExternal(url).catch(() => undefined);
      }
      return { action: "deny" };
    });
    mainWindow.on("close", (event) => {
      if (webServer?.isS3Flashing()) {
        event.preventDefault();
        showS3FlashInProgress();
      }
    });
  }

  const url = new URL(webServer.url);
  if (isS3Edition) {
    const saved = await readFile(s3LanguageFile(), "utf8").catch(() => "");
    s3Language = saved === "en" || saved === "zh-CN" ? saved : defaultS3Language();
    url.searchParams.set("lang", s3Language);
  }
  await mainWindow.loadURL(url.href);
}

function showS3FlashInProgress(): void {
  if (!mainWindow) return;
  void dialog.showMessageBox(mainWindow, {
    message: s3Language === "en" ? "Updating S3 firmware" : "S3 正在刷写固件",
    detail: s3Language === "en" ? "Close Friend Maker S3 after flashing finishes." : "刷写完成后即可关闭 Friend Maker S3。",
  });
}

async function stopWebServer(): Promise<void> {
  const handle = webServer;
  webServer = null;
  await handle?.close().catch(() => undefined);
}

const hasLock = app.requestSingleInstanceLock();

if (!hasLock) {
  app.quit();
} else {
  ipcMain.handle("friend-maker-window:set-s3-language", async (event, language: unknown) => {
    if (!isS3Edition || event.sender !== mainWindow?.webContents || (language !== "en" && language !== "zh-CN")) return;
    s3Language = language;
    const destination = s3LanguageFile();
    await mkdir(path.dirname(destination), { recursive: true });
    await writeFile(destination, language, "utf8");
  });

  ipcMain.handle("friend-maker-window:minimize", (event) => {
    getWindowFromSender(event)?.minimize();
  });

  ipcMain.handle("friend-maker-window:toggle-maximize", (event) => {
    const window = getWindowFromSender(event);
    if (!window) {
      return false;
    }

    if (window.isMaximized()) {
      window.unmaximize();
      return false;
    }

    window.maximize();
    return true;
  });

  ipcMain.handle("friend-maker-window:close", (event) => {
    getWindowFromSender(event)?.close();
  });

  app.on("second-instance", () => {
    if (!mainWindow) {
      return;
    }

    if (mainWindow.isMinimized()) {
      mainWindow.restore();
    }

    mainWindow.focus();
  });

  app.on("before-quit", (event) => {
    if (webServer?.isS3Flashing()) {
      event.preventDefault();
      showS3FlashInProgress();
      return;
    }
    void stopWebServer();
  });

  app.whenReady()
    .then(createMainWindow)
    .catch((error: unknown) => {
      const message = error instanceof Error ? error.message : String(error);
      void dialog.showMessageBox({
        type: "error",
        title: isS3Edition && (s3Language ?? defaultS3Language()) === "en"
          ? "Friend Maker could not start" : "Friend Maker 启动失败",
        message,
      });
      app.quit();
    });

  app.on("window-all-closed", () => {
    void stopWebServer().finally(() => {
      if (process.platform !== "darwin") {
        app.quit();
      }
    });
  });

  app.on("activate", () => {
    if (BrowserWindow.getAllWindows().length === 0) {
      void createMainWindow();
    }
  });
}
