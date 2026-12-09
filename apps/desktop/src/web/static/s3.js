import { showDrawingEditor } from "./drawingEditor.js";
import { showDrawingPlayback } from "./drawingPlayback.js";
import { formatBytes, formatDrawingProgress, formatElapsed, formatJobLabel } from "./s3Status.js";
import { capacityIssue, capacityMessage, showCleanup, uploadCapacityIssue } from "./s3Cleanup.js";

const el = (id) => document.getElementById(id);
const state = {
  image: null,
  imageName: "",
  plan: null,
  generation: 0,
  generating: false,
  session: null,
  connection: 0,
  connecting: false,
  device: null,
  jobs: [],
  library: null,
  controlling: false,
  polling: false,
  flasherReady: false,
  flashBusy: false,
  flashPolling: false,
  readingKey: false,
};
const runningStates = new Set(["running", "paused", "stopping", "testing"]);
const drawingSpeeds = new Set(["script", "fast", "turbo"]);
const actionButtons = [...document.querySelectorAll("[data-action]")];
const settings = el("convert");
const deviceNote = el("device-note");
const drawingNote = el("drawing-note");
const flashNote = el("flash-note");
const i18n = window.FriendMakerI18n;
document.documentElement.dataset.platform = window.friendMakerWindow?.platform ?? "browser";

function updateDeviceLinks() {
  if (!state.session) return;
  const query = `?lang=${i18n?.language ?? "zh-CN"}`;
  el("control-link").href = `http://${state.session.address}/${query}`;
  el("gamepad-link").href = `http://${state.session.address}:81/gamepad${query}`;
}
i18n?.onLanguageChanged(updateDeviceLinks);

async function request(url, body) {
  const response = await fetch(url, body === undefined ? undefined : {
    method: "POST",
    headers: { "content-type": "application/json" },
    body: JSON.stringify(body),
  });
  const payload = await response.json();
  if (!response.ok) throw Object.assign(new Error(payload.error || "操作失败，请重试。"), { code: payload.code });
  return payload;
}

function note(element, message, failed = false) {
  element.textContent = message;
  element.dataset.failed = String(failed);
}

function loadAddress() {
  try { return localStorage.getItem("friendmaker-s3-address") ?? ""; } catch { return ""; }
}

function saveAddress(address) {
  try { localStorage.setItem("friendmaker-s3-address", address); } catch {}
}

function isIdle() {
  return Boolean(state.device && !runningStates.has(state.device.state));
}

function drawingSpeed() {
  return drawingSpeeds.has(state.device?.drawingSpeed) ? state.device.drawingSpeed : "script";
}

function render() {
  const device = state.device;
  const connected = Boolean(state.session && device);
  el("device-badge").textContent = connected ? "已连接" : state.connecting ? "连接中" : "待连接";
  el("device-badge").dataset.ready = String(connected);
  el("connect").disabled = state.connecting || state.controlling;
  el("connect").textContent = connected ? "重新连接" : "连接 S3";
  el("device-controls").hidden = !connected;
  const canUpload = Boolean(isIdle() && device?.storage && !state.controlling);
  el("upload").disabled = !canUpload || !state.plan || state.generating;
  el("upload-paste").disabled = !canUpload || !el("pasted").value.trim();
  if (connected) {
    const phases = {
      ready: "待机", running: "绘画中", paused: "已暂停", stopping: "正在停止",
      stopped: "已停止", done: "绘画完成", testing: "手柄操作中", failed: "绘画失败",
    };
    el("drawing-status").textContent = phases[device.state] ?? "待机";
    el("usb-status").textContent = device.usb ? "USB 已连接 Switch 2" : "等待连接 Switch 2 的 USB / OTG";
    el("drawing-count").textContent = formatDrawingProgress(device.completed, device.total);
    el("drawing-progress").max = device.total || 1;
    el("drawing-progress").value = device.completed || 0;
    const hasTiming = typeof device.elapsedMs === "number" && Boolean(device.drawingName);
    el("drawing-metrics").hidden = !hasTiming;
    if (hasTiming) {
      el("drawing-job").textContent = `${isIdle() ? "上次绘画" : "当前绘画"} · ${device.drawingName}`;
      el("drawing-elapsed").textContent = `绘制用时 ${formatElapsed(device.elapsedMs)}`;
    }
    const storage = state.library?.storage;
    el("storage-details").hidden = !storage;
    el("cleanup").hidden = !state.jobs.length;
    el("cleanup").disabled = state.controlling || !isIdle();
    if (storage) {
      const { totalBytes, usedBytes, freeBytes } = storage;
      el("storage-progress").max = totalBytes || 1;
      el("storage-progress").value = usedBytes;
      el("storage-free").textContent = `剩余 ${formatBytes(freeBytes)}`;
      el("storage-usage").textContent = `${formatBytes(usedBytes)} / ${formatBytes(totalBytes)} · ${state.jobs.length} / ${state.library.maxJobs} 张`;
    }
    const speedSupported = drawingSpeeds.has(device.drawingSpeed);
    const canvasSpeed = device.speedScope === "canvas";
    const speedSelect = el("drawing-speed");
    el("speed-field").hidden = false;
    el("speed-note").textContent = canvasSpeed ? "速度档位用于画布操作。换色使用原时序。"
      : speedSupported ? "旧固件的快档也会加快换色。更新后可使用画布专用快档。"
      : "更新 S3 固件后可调整速度。";
    speedSelect.value = drawingSpeed();
    speedSelect.disabled = !speedSupported || state.controlling || !isIdle();
    for (const option of speedSelect.options) option.disabled = !canvasSpeed && option.value !== "script";
    updateDeviceLinks();
    const allowed = {
      start: isIdle() && device.usb && device.selected,
      pause: device.state === "running",
      resume: device.state === "paused",
      stop: device.state === "running" || device.state === "paused",
    };
    for (const button of actionButtons) button.disabled = state.controlling || !allowed[button.dataset.action];
    el("jobs").disabled = state.controlling || !isIdle() || !state.jobs.length;
  }
  el("generate").disabled = !state.image || state.generating;
  el("generate").textContent = state.generating ? "正在生成…" : "生成预览";
  for (const id of ["edit", "simulate", "copy", "download"]) {
    el(id).disabled = !state.plan || state.generating;
  }
}

async function discover() {
  const button = el("discover");
  if (button.disabled) return;
  button.disabled = true;
  note(el("discovery-note"), "正在搜索…");
  try {
    const { devices } = await request("/api/offline/discover", {});
    const picker = el("devices");
    picker.replaceChildren(new Option("选择设备", ""));
    for (const device of devices) picker.add(new Option(`${device.name} · ${device.address}`, device.address));
    picker.disabled = devices.length === 0;
    if (!el("address").value.trim() && devices.length === 1) el("address").value = devices[0].address;
    updateDevicePicker();
    note(el("discovery-note"), devices.length ? "" : "未找到设备，可手动填入 IP。");
  } catch (error) {
    note(el("discovery-note"), error.message, true);
  } finally {
    button.disabled = false;
  }
}

function updateDevicePicker() {
  const picker = el("devices");
  picker.value = el("address").value.trim();
  if (picker.selectedIndex < 0) picker.selectedIndex = 0;
}

function clearConnection() {
  state.connection += 1;
  state.connecting = false;
  state.session = null;
  state.device = null;
  state.jobs = [];
  state.library = null;
  note(deviceNote, "");
  render();
}

async function deviceRequest(session, action, params) {
  const { result } = await request("/api/s3/device", { ...session, action, ...params });
  return result;
}

function renderJobs() {
  const select = el("jobs");
  select.replaceChildren(new Option(state.jobs.length ? "选择图纸" : "没有图纸", ""));
  for (const job of state.jobs) {
    const option = new Option(formatJobLabel(job), job.name);
    option.dataset.i18nIgnore = "";
    select.add(option);
  }
  select.value = state.device?.selected || "";
  if (select.selectedIndex < 0) select.selectedIndex = 0;
}

async function refreshDevice(session, includeJobs = false) {
  const device = await deviceRequest(session, "status");
  if (state.session !== session) return;
  const oldSpeed = drawingSpeed();
  const selectionChanged = device.selected !== state.device?.selected;
  state.device = device;
  const hasLibrary = Number.isSafeInteger(device.libraryRevision);
  const libraryChanged = hasLibrary && device.libraryRevision !== state.library?.revision;
  if (includeJobs || libraryChanged || (device.selected && !state.jobs.some((job) => job.name === device.selected))) {
    const reply = await deviceRequest(session, hasLibrary ? "library" : "jobs");
    if (state.session !== session) return;
    state.library = hasLibrary ? reply : null;
    state.jobs = hasLibrary
      ? (Array.isArray(reply?.jobs) ? reply.jobs : [])
      : (Array.isArray(reply) ? reply.map((name) => ({ name })) : []);
    renderJobs();
  } else if (selectionChanged) renderJobs();
  render();
  if (oldSpeed !== drawingSpeed() && (state.plan || state.generating) &&
      !document.querySelector(".drawing-editor[open]")) void generate();
}

el("discover").onclick = discover;
el("devices").onchange = (event) => {
  if (!event.target.value) return;
  el("address").value = event.target.value;
  clearConnection();
  el("key").focus();
};
el("address").oninput = () => { updateDevicePicker(); clearConnection(); };
el("key").oninput = clearConnection;
el("connect-form").onsubmit = async (event) => {
  event.preventDefault();
  if (state.connecting || state.controlling) return;
  const session = { address: el("address").value.trim(), key: el("key").value.trim() };
  const attempt = ++state.connection;
  state.connecting = true;
  state.session = session;
  state.device = null;
  note(deviceNote, "正在连接…");
  render();
  try {
    await refreshDevice(session, true);
    if (state.connection !== attempt) return;
    saveAddress(session.address);
    note(deviceNote, "");
  } catch (error) {
    if (state.connection !== attempt) return;
    state.session = null;
    state.device = null;
    note(deviceNote, error.message, true);
  } finally {
    if (state.connection === attempt) state.connecting = false;
    render();
  }
};

async function operate(action, params) {
  const session = state.session;
  if (!session || state.controlling) return;
  state.controlling = true;
  render();
  try {
    await deviceRequest(session, action, params);
    await refreshDevice(session);
    if (state.session === session) note(deviceNote, "");
  } catch (error) {
    if (state.session === session) {
      note(deviceNote, error.message, true);
      renderJobs();
    }
  } finally {
    state.controlling = false;
    render();
  }
}
for (const button of actionButtons) button.onclick = () => operate(button.dataset.action);
el("jobs").onchange = () => {
  if (el("jobs").value) void operate("select", { name: el("jobs").value });
  else renderJobs();
};
el("drawing-speed").onchange = (event) => {
  if (drawingSpeeds.has(event.target.value)) void operate("speed", { speed: event.target.value });
};

setInterval(async () => {
  const session = state.session;
  if (!session || state.connecting || state.controlling || state.polling) return;
  state.polling = true;
  try {
    const wasOffline = !state.device;
    await refreshDevice(session, wasOffline);
    if (state.session === session && wasOffline) note(deviceNote, "");
  } catch (error) {
    if (state.session === session) {
      state.device = null;
      note(deviceNote, error.message, true);
      render();
    }
  } finally {
    state.polling = false;
  }
}, 1800);

function drawingSettings() {
  const value = (id) => Number(el(id).value);
  const mode = el("mode").value;
  return {
    size: 256,
    previewScale: 2,
    resizeMode: "contain",
    mode,
    colors: mode === "mono" ? 2 : value("colors"),
    brushSize: value("brush"),
    templateId: el("template").value,
    imageScalePercent: value("scale"),
    imageOffsetXPercent: value("offset-x"),
    imageOffsetYPercent: value("offset-y"),
    threshold: value("threshold"),
    removeBackground: el("background").checked,
  };
}

function clearPreview() {
  state.plan = null;
  el("preview").hidden = true;
  el("preview").removeAttribute("src");
  el("preview-placeholder").hidden = false;
  el("stats").hidden = true;
  render();
}

async function generate(edits) {
  if (!state.image || !settings.reportValidity()) return;
  const options = drawingSettings();
  const signature = JSON.stringify(options);
  const onCurrentGrid = state.plan?.signature === signature && state.plan.image === state.image;
  const appliedEdits = edits ?? (onCurrentGrid ? state.plan.edits : []);
  const generation = ++state.generation;
  const image = state.image;
  state.generating = true;
  note(drawingNote, "正在生成图纸…");
  render();
  try {
    const plan = await request("/api/generate", {
      ...options, imageDataUrl: image, continuousStroke: el("drag").checked, edits: appliedEdits,
      drawingSpeed: drawingSpeed(),
    });
    if (state.generation !== generation) return;
    state.plan = { ...plan, signature, edits: appliedEdits, image };
    el("preview").src = plan.previewDataUrl;
    el("preview").hidden = false;
    el("preview-placeholder").hidden = true;
    el("stats").hidden = false;
    const { lineRunCount, dragCount, dotCount } = plan.stats.pathStats;
    el("color-stat").textContent = String(plan.stats.usedColorIndexes.length);
    el("stroke-stat").textContent = String(lineRunCount + dragCount + dotCount);
    el("time-stat").textContent = plan.stats.estimatedRuntimeLabel;
    note(drawingNote, "");
  } catch (error) {
    if (state.generation === generation) note(drawingNote, error.message, true);
    if (edits) throw error;
  } finally {
    if (state.generation === generation) state.generating = false;
    render();
  }
}

el("image").onchange = async () => {
  const file = el("image").files?.[0];
  if (!file) return;
  const expected = ++state.generation;
  state.image = null;
  state.generating = false;
  clearPreview();
  if (file.size > 20 * 1024 * 1024) return note(drawingNote, "图片不能超过 20 MiB。", true);
  try {
    const url = await new Promise((resolve, reject) => {
      const reader = new FileReader();
      reader.onload = () => resolve(reader.result);
      reader.onerror = () => reject(new Error("无法读取图片。"));
      reader.readAsDataURL(file);
    });
    if (state.generation !== expected) return;
    state.image = url;
    state.imageName = file.name;
    await generate();
  } catch (error) {
    if (state.generation === expected) note(drawingNote, error.message, true);
  }
};

settings.onchange = (event) => {
  if (event.target.id === "image") return;
  el("colors-field").hidden = el("mode").value === "mono";
  el("threshold-field").hidden = el("mode").value !== "mono";
  const customCount = el("colors").querySelector("[data-custom]");
  customCount.disabled = el("mode").value !== "palette";
  if (customCount.selected && customCount.disabled) el("colors").value = "84";
  if (state.image && settings.checkValidity()) void generate();
};
settings.onsubmit = (event) => { event.preventDefault(); void generate(); };
el("colors").querySelector("[data-custom]").disabled = true;
el("edit").onclick = () => {
  const plan = state.plan;
  if (!plan) return;
  showDrawingEditor(plan.drawingDraft, async (changes) => {
    const edits = new Map(plan.edits);
    for (const [offset, color] of changes) edits.set(offset, color);
    await generate([...edits]);
  });
};
el("simulate").onclick = () => {
  if (state.plan) showDrawingPlayback(state.plan.commands, state.plan.playback);
};

function scriptName(title) {
  let safe = title.replace(/\.[a-z0-9]+$/iu, "").replace(/[\\/"%\x00-\x1f]/gu, "-")
    .trim().replace(/^\.+/u, "");
  while (new TextEncoder().encode(safe).length > 28) safe = Array.from(safe).slice(0, -1).join("");
  return `${safe || "drawing"}-${Date.now()}.txt`;
}
const currentScript = () => state.plan.commands.join("\n") + "\n";
el("copy").onclick = async () => {
  if (!state.plan) return;
  try {
    await navigator.clipboard.writeText(currentScript());
    note(drawingNote, "脚本已复制。");
  } catch {
    note(drawingNote, "无法访问剪贴板，可以下载脚本。", true);
  }
};
el("download").onclick = () => {
  if (!state.plan) return;
  const url = URL.createObjectURL(new Blob([currentScript()], { type: "text/plain;charset=utf-8" }));
  const link = document.createElement("a");
  link.href = url;
  link.download = scriptName(state.imageName);
  link.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
};

async function sendDrawing(session, pending) {
  note(drawingNote, "正在通过 Wi-Fi 上传…");
  const saved = await request("/api/offline/upload", {
    ...session, name: pending.name, script: pending.script,
  });
  note(drawingNote, `已保存 ${saved.name}。可以在左侧开始绘制，或短按 S3 的 BOOT 键。`);
  await refreshAfterStorageChange(session);
}

async function refreshAfterStorageChange(session) {
  if (session !== state.session) return;
  try { await refreshDevice(session, true); } catch (error) { note(deviceNote, error.message, true); }
}

function openCleanup(session, pending, issue) {
  const options = pending ? { pendingSize: pending.sizeBytes, issue } : undefined;
  showCleanup(() => session === state.session ? state.jobs : [], async (names) => {
    if (session !== state.session || state.controlling || !isIdle()) {
      throw new Error("请连接原来的 S3，并停止当前绘画后再试。");
    }
    state.controlling = true;
    render();
    let deleted = 0;
    try {
      for (const name of names) {
        await deviceRequest(session, "delete", { name });
        state.jobs = state.jobs.filter((job) => job.name !== name);
        deleted += 1;
      }
      if (pending) await sendDrawing(session, pending);
      else {
        await refreshAfterStorageChange(session);
        note(deviceNote, `已删除 ${deleted} 张图纸。`);
      }
    } catch (error) {
      await refreshAfterStorageChange(session);
      const capacity = uploadCapacityIssue(error);
      const detail = capacity ? `${capacityMessage(capacity)} 请再勾选要清理的图纸。` : error.message;
      if (pending) note(drawingNote, detail, true);
      throw Object.assign(new Error(deleted ? `已删除 ${deleted} 张。 ${detail}` : detail), { code: capacity });
    } finally {
      state.controlling = false;
      renderJobs();
      render();
    }
  }, options);
}

async function upload(script, title) {
  const session = state.session;
  if (!session || state.controlling || !isIdle()) return;
  const pending = { name: scriptName(title), script, sizeBytes: new TextEncoder().encode(script).length };
  if (pending.sizeBytes > 2 * 1024 * 1024) return note(drawingNote, "每张图纸最多 2 MiB。", true);
  const issue = capacityIssue(state.library, pending.name, pending.sizeBytes);
  if (issue) {
    note(drawingNote, capacityMessage(issue), true);
    openCleanup(session, pending, issue);
    return;
  }
  state.controlling = true;
  render();
  try {
    await sendDrawing(session, pending);
  } catch (error) {
    const capacity = uploadCapacityIssue(error);
    note(drawingNote, capacity ? capacityMessage(capacity) : error.message, true);
    if (capacity && session === state.session) {
      await refreshAfterStorageChange(session);
      openCleanup(session, pending, capacity);
    }
  } finally {
    state.controlling = false;
    render();
  }
}
el("cleanup").onclick = () => {
  if (state.session && isIdle()) openCleanup(state.session);
};
el("upload").onclick = () => { if (state.plan) void upload(currentScript(), state.imageName); };
el("pasted").oninput = render;
el("paste-form").onsubmit = (event) => {
  event.preventDefault();
  const script = el("pasted").value.split(/\r?\n/u).map((line) => line.trim().replace(/[ \t]+/gu, " "))
    .filter((line) => line && !line.startsWith("#")).join("\n");
  if (script) void upload(script + "\n", "粘贴图纸");
};

const flashForm = el("flash-form");
let lastFlashLog;
const flashMode = () => flashForm.querySelector('input[name="flash-mode"]:checked').value;
const labels = { idle: "待执行", running: "刷写中", succeeded: "已完成", failed: "失败" };

function renderFlashControls() {
  const installing = flashMode() === "install";
  el("confirm-field").hidden = !installing;
  const busy = state.flashBusy || state.readingKey;
  el("flash").disabled = busy || !state.flasherReady || !el("ports").value ||
    (installing && !el("confirm-install").checked);
  for (const control of flashForm.elements) {
    if (control.id !== "flash") control.disabled = busy;
  }
  el("read-key").disabled = busy || !el("ports").value;
}

function renderFlash(flash) {
  state.flashBusy = flash.status === "running";
  el("flash-state").textContent = labels[flash.status] ?? labels.idle;
  el("flash-state").dataset.ready = String(flash.status === "succeeded");
  el("flash-stage").textContent = flash.stage || "选择 USB 串口后开始刷写。";
  const log = el("flash-log");
  const nextLog = flash.lines.join("\n") || "等待刷写";
  if (lastFlashLog !== nextLog) {
    lastFlashLog = nextLog;
    log.textContent = nextLog;
    log.scrollTop = log.scrollHeight;
  }
  if (flash.error) note(flashNote, flash.error, true);
  else if (flash.status === "succeeded") note(flashNote, "现在可以把 USB / OTG 接回 Switch 2。");
  renderFlashControls();
}

async function refreshPorts() {
  if (state.flashBusy || state.readingKey) return;
  try {
    const { ports, flash, available } = await request("/api/s3/firmware");
    state.flasherReady = available;
    const select = el("ports");
    const previous = select.value;
    select.replaceChildren(new Option(ports.length ? "请选择 S3" : "未检测到 USB 串口", ""));
    for (const port of ports) select.add(new Option(port.label, port.path));
    select.value = ports.some((port) => port.path === previous) ? previous : ports.length === 1 ? ports[0].path : "";
    renderFlash(flash);
    if (!available) note(flashNote, "此版本未包含内置刷写工具或固件。", true);
  } catch (error) {
    note(flashNote, error.message, true);
  }
}
el("refresh-ports").onclick = refreshPorts;
el("read-key").onclick = async () => {
  if (el("read-key").disabled) return;
  const port = el("ports").value;
  state.readingKey = true;
  renderFlashControls();
  el("setup-key-row").hidden = true;
  el("setup-key").textContent = "";
  note(flashNote, "正在监听 UART，请短按开发板的 RST / EN 键。");
  try {
    const { key } = await request("/api/s3/firmware/key", { port });
    el("setup-key").textContent = key;
    el("setup-key-row").hidden = false;
    note(flashNote, "配网密钥读取成功。");
  } catch (error) {
    note(flashNote, error.message, true);
  } finally {
    state.readingKey = false;
    renderFlashControls();
  }
};
flashForm.onchange = renderFlashControls;
flashForm.onsubmit = async (event) => {
  event.preventDefault();
  if (el("flash").disabled) return;
  const body = { port: el("ports").value, mode: flashMode(), confirmed: el("confirm-install").checked };
  state.flashBusy = true;
  el("setup-key-row").hidden = true;
  el("setup-key").textContent = "";
  note(flashNote, "");
  renderFlashControls();
  try {
    const { flash } = await request("/api/s3/firmware/flash", body);
    renderFlash(flash);
  } catch (error) {
    state.flashBusy = false;
    note(flashNote, error.message, true);
    renderFlashControls();
  }
};
setInterval(async () => {
  if (!state.flashBusy || state.flashPolling) return;
  state.flashPolling = true;
  try {
    const { flash } = await request("/api/s3/firmware/status");
    renderFlash(flash);
  } catch (error) {
    note(flashNote, error.message, true);
  } finally {
    state.flashPolling = false;
  }
}, 700);

for (const tab of document.querySelectorAll("[data-view]")) {
  tab.onclick = () => {
    const view = tab.dataset.view;
    for (const other of document.querySelectorAll("[data-view]")) {
      if (other === tab) other.setAttribute("aria-current", "page");
      else other.removeAttribute("aria-current");
    }
    el("studio").hidden = view !== "studio";
    el("firmware").hidden = view !== "firmware";
    if (view === "firmware") void refreshPorts();
  };
}

el("address").value = loadAddress();
void discover();
request("/api/drawing-templates").then(({ templates }) => {
  for (const template of templates) {
    if (template.id !== "none") el("template").add(new Option(template.label, template.id));
  }
}).catch(() => {});
render();
