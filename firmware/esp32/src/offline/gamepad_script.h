#pragma once

#include <Arduino.h>

const char kGamepadScript[] PROGMEM = R"PADJS("use strict";

const byId = (id) => document.getElementById(id);
const clamp = (value, min, max) => Math.max(min, Math.min(max, value));
const stage = byId("stage");
const landscape = matchMedia("(orientation: landscape)");
const definitions = [
  ["a","A",0,85,40,46,"face"], ["b","B",1,79,55,46,"face"],
  ["x","X",2,79,25,46,"face"], ["y","Y",3,73,40,46,"face"],
  ["l","L",4,17,16,54,"shoulder"], ["r","R",5,83,16,54,"shoulder"],
  ["zl","ZL",6,6,16,54,"shoulder"], ["zr","ZR",7,94,16,54,"shoulder"],
  ["plus","＋",8,59,13,41,"system"], ["minus","－",9,41,13,41,"system"],
  ["home","HOME",10,59,34,43,"system"], ["capture","▣",11,41,34,43,"system"],
  ["l3","L3",12,30,36,39,"system"], ["r3","R3",13,68,82,39,"system"],
  ["up","↑",14,24,60,40,""], ["down","↓",15,24,84,40,""],
  ["left","←",16,17,72,40,""], ["right","→",17,31,72,40,""],
  ["c","C",18,50,56,40,"system"], ["gl","GL",19,41,78,40,"system"],
  ["gr","GR",20,59,78,40,"system"],
  ["ls","LS",null,16,38,88,"stick"], ["rs","RS",null,83,79,88,"stick"],
].map(([id, label, bit, x, y, size, style]) => ({id,label,bit,x,y,size,style}));

const portrait = {
  l:[27,10], zl:[10,10], r:[73,10], zr:[90,10], minus:[42,10], plus:[58,10],
  home:[58,41], capture:[42,41], l3:[41,27], r3:[89,64],
  ls:[22,28], rs:[70,73], c:[50,52], gl:[40,90], gr:[60,90],
  a:[88,27], b:[74,36], x:[74,18], y:[60,27],
  up:[25,56], down:[25,76], left:[13,66], right:[37,66],
};
const controls = new Map();
const pointers = new Map();
const keyButtons = new Map();
const axes = [128,128,128,128];
const motion = new Int16Array(6);
const bias = [0,0,0];
const joinMask = (1 << 4) | (1 << 5);
let orientation = landscape.matches ? "landscape" : "portrait";
let layout = readLayout();
let selected = "a";
let editing = false;
let link = null;
let authenticated = false;
let native = false;
let connected = false;
let wantConnection = false;
let retryTimer;
let retryDelay = 500;
let joinTimer;
let motionEnabled = false;
let motionAt = 0;
let lastMotionFrame = 0;
let calibration = null;
let motionWatch;
let deviceKey = sessionStorage.getItem("deviceKey") || "";

function defaultLayout() {
  return Object.fromEntries(definitions.map(({id,x,y,size}) => {
    if (orientation === "portrait") [x,y] = portrait[id];
    return [id,{x,y,size,visible:true}];
  }));
}

function readLayout() {
  const result = defaultLayout();
  try {
    const saved = JSON.parse(localStorage.getItem("fm-gamepad-" + orientation));
    for (const [id, item] of Object.entries(result)) {
      const value = saved?.[id];
      if (!value) continue;
      if (Number.isFinite(value.x)) item.x = clamp(value.x,0,100);
      if (Number.isFinite(value.y)) item.y = clamp(value.y,0,100);
      if (Number.isFinite(value.size)) item.size = clamp(value.size,38,150);
      item.visible = value.visible !== false;
    }
  } catch {}
  return result;
}

function saveLayout() {
  try { localStorage.setItem("fm-gamepad-" + orientation, JSON.stringify(layout)); }
  catch { byId("status").textContent = "浏览器没有保存布局，当前页面仍可使用。"; }
}

function drawLayout() {
  const area = stage.getBoundingClientRect();
  for (const [id, button] of controls) {
    const item = layout[id];
    const shoulder = button.classList.contains("shoulder");
    const width = shoulder ? item.size * 1.12 : item.size;
    const height = shoulder ? item.size * .84 : item.size;
    button.style.width = width + "px";
    button.style.height = height + "px";
    button.style.left = clamp(item.x * area.width / 100, width / 2, area.width - width / 2) + "px";
    button.style.top = clamp(item.y * area.height / 100, height / 2, area.height - height / 2) + "px";
    button.hidden = !editing && (!item.visible || (button.dataset.extra === "true" && !native));
    button.classList.toggle("dim", !item.visible);
    button.classList.toggle("selected", editing && selected === id);
    button.disabled = !editing && (!connected || (button.dataset.extra === "true" && !native));
  }
  byId("control").value = selected;
  const item = layout[selected];
  byId("left").value = Math.round(item.x);
  byId("top").value = Math.round(item.y);
  byId("size").value = item.size;
  byId("visible").checked = item.visible;
  byId("join").disabled = !connected || editing || joinTimer !== undefined;
}

function buttonMask() {
  let mask = joinTimer === undefined ? 0 : joinMask;
  for (const item of [...pointers.values(), ...keyButtons.values()]) {
    if (item.bit != null) mask |= 1 << item.bit;
  }
  return mask;
}

function sendFrame() {
  if (!authenticated || link?.readyState !== WebSocket.OPEN || link.bufferedAmount > 384) return;
  const message = new DataView(new ArrayBuffer(21));
  message.setUint8(0, 1);
  message.setUint32(1, editing ? 0 : buttonMask(), true);
  for (let i = 0; i < 4; ++i) message.setUint8(5 + i, editing ? 128 : axes[i]);
  if (motionEnabled && !editing && performance.now() - motionAt < 250) {
    for (let i = 0; i < 6; ++i) message.setInt16(9 + 2 * i, motion[i], true);
  }
  link.send(message.buffer);
}

function renderPresses() {
  const held = new Set([...pointers.values(),...keyButtons.values()].map((item) => item.id));
  if (joinTimer !== undefined) { held.add("l"); held.add("r"); }
  for (const [id, button] of controls) button.classList.toggle("is-down", !editing && held.has(id));
}

function centerStick(id) {
  const start = id === "ls" ? 0 : 2;
  axes[start] = axes[start + 1] = 128;
  controls.get(id).firstElementChild.style.transform = "";
}

function clearInput() {
  clearTimeout(joinTimer);
  joinTimer = undefined;
  pointers.clear();
  keyButtons.clear();
  centerStick("ls");
  centerStick("rs");
  motion.fill(0);
  motionAt = 0;
  lastMotionFrame = 0;
  byId("join").disabled = !connected || editing;
  renderPresses();
  sendFrame();
}

byId("join").onclick = () => {
  if (!connected || editing || joinTimer !== undefined) return;
  joinTimer = setTimeout(() => {
    joinTimer = undefined;
    renderPresses();
    drawLayout();
    sendFrame();
    byId("pair-note").textContent = "已发送 L + R。请在 Switch 2 确认手柄已加入。";
  }, 280);
  renderPresses();
  drawLayout();
  sendFrame();
};

function applyPointer(event, item) {
  if (editing) {
    const rect = stage.getBoundingClientRect();
    const control = controls.get(item.id).getBoundingClientRect();
    const px = clamp(event.clientX - rect.left - item.offsetX, control.width/2, rect.width - control.width/2);
    const py = clamp(event.clientY - rect.top - item.offsetY, control.height/2, rect.height - control.height/2);
    layout[item.id].x = Math.round(px / rect.width * 1000) / 10;
    layout[item.id].y = Math.round(py / rect.height * 1000) / 10;
    drawLayout();
    return;
  }
  if (item.bit != null) return;
  const radius = layout[item.id].size * .32;
  const deltaX = (event.clientX - item.x) / radius;
  const deltaY = (event.clientY - item.y) / radius;
  const length = Math.hypot(deltaX, deltaY);
  const amplitude = clamp((length - .10) / .90, 0, 1);
  const x = length ? deltaX / length * amplitude : 0;
  const y = length ? deltaY / length * amplitude : 0;
  const start = item.id === "ls" ? 0 : 2;
  axes[start] = clamp(Math.round(128 + x * 128), 0, 255);
  axes[start+1] = clamp(Math.round(128 + y * 128), 0, 255);
  controls.get(item.id).firstElementChild.style.transform = `translate(${x*radius}px,${y*radius}px)`;
  sendFrame();
}

for (const definition of definitions) {
  const {id,label,bit,style} = definition;
  const button = document.createElement("button");
  button.type = "button";
  button.className = "pad-control " + style;
  button.dataset.extra = String(bit >= 18);
  button.setAttribute("aria-label", ({
    capture:"截图",ls:"左摇杆",rs:"右摇杆",l3:"按下左摇杆",r3:"按下右摇杆",
    up:"方向上",down:"方向下",left:"方向左",right:"方向右",
  })[id] || label);
  const target = style === "stick" ? button.appendChild(document.createElement("span")) : button;
  if (target !== button) target.className = "knob";
  target.textContent = label;
  byId("control").add(new Option(button.getAttribute("aria-label"),id));
  controls.set(id,button);
  stage.append(button);
  button.onpointerdown = (event) => {
    if (event.button !== 0 || button.disabled || pointers.has(event.pointerId) ||
        [...pointers.values()].some((item) => item.id === id)) return;
    event.preventDefault();
    const area = button.getBoundingClientRect();
    const x = area.left + area.width/2;
    const y = area.top + area.height/2;
    pointers.set(event.pointerId,{id,bit,x,y,offsetX:event.clientX-x,offsetY:event.clientY-y});
    button.setPointerCapture(event.pointerId);
    if (editing) { selected = id; drawLayout(); }
    else { applyPointer(event,pointers.get(event.pointerId)); renderPresses(); sendFrame(); }
  };
  button.onpointermove = (event) => {
    const item = pointers.get(event.pointerId);
    if (item?.id === id) applyPointer(event,item);
  };
  const release = (event) => {
    const item = pointers.get(event.pointerId);
    if (item?.id !== id) return;
    pointers.delete(event.pointerId);
    if (editing) saveLayout();
    else {
      if (bit == null) centerStick(id);
      renderPresses();
      sendFrame();
    }
  };
  button.onpointerup = button.onpointercancel = button.onlostpointercapture = release;
  button.onkeydown = (event) => {
    if (editing || bit == null || !["Enter"," "].includes(event.key)) return;
    event.preventDefault();
    if (event.repeat) return;
    keyButtons.set(id,{id,bit});
    renderPresses();
    sendFrame();
  };
  const releaseKey = () => { if (keyButtons.delete(id)) { renderPresses(); sendFrame(); } };
  button.onkeyup = releaseKey;
  button.onblur = releaseKey;
  button.onclick = () => { if (editing) { selected = id; drawLayout(); } };
}

function setEditing(value) {
  clearInput();
  editing = value;
  stage.dataset.editing = String(value);
  byId("edit-tools").hidden = !value;
  byId("edit").textContent = value ? "结束编辑" : "编辑布局";
  drawLayout();
}
byId("edit").onclick = () => setEditing(!editing);
byId("finished").onclick = () => { setEditing(false); byId("edit").focus(); };
byId("control").onchange = () => { selected = byId("control").value; drawLayout(); };
for (const [id,field,min,max] of [["left","x",0,100],["top","y",0,100],["size","size",38,150]]) {
  byId(id).onchange = () => { layout[selected][field] = clamp(Number(byId(id).value),min,max); saveLayout(); drawLayout(); };
}
byId("visible").onchange = () => { layout[selected].visible = byId("visible").checked; saveLayout(); drawLayout(); };
byId("reset").onclick = () => { layout = defaultLayout(); saveLayout(); drawLayout(); };
landscape.addEventListener("change", () => {
  clearInput();
  orientation = landscape.matches ? "landscape" : "portrait";
  layout = readLayout();
  drawLayout();
});
new ResizeObserver(drawLayout).observe(stage);

function disableMotion() {
  motionEnabled = false;
  motion.fill(0);
  calibration = null;
  window.removeEventListener("devicemotion", receiveMotion);
  clearTimeout(motionWatch);
  byId("motion").textContent = "开启手机体感";
  byId("calibrate").disabled = true;
}
function receiveMotion(event) {
  const rotate = event.rotationRate;
  if (!rotate || ![rotate.beta,rotate.gamma,rotate.alpha].some(Number.isFinite)) return;
  const accel = event.accelerationIncludingGravity || {};
  let rx = rotate.beta || 0, ry = rotate.gamma || 0, rz = rotate.alpha || 0;
  let ax = accel.x || 0, ay = accel.y || 0, az = accel.z || 0;
  const angle = (screen.orientation?.angle ?? Number(window.orientation ?? 0)) * Math.PI / 180;
  const cosine = Math.cos(angle), sine = Math.sin(angle);
  [rx,ry] = [rx*cosine + ry*sine, ry*cosine - rx*sine];
  [ax,ay] = [ax*cosine + ay*sine, ay*cosine - ax*sine];
  const rate = [rx,ry,rz];
  if (calibration) {
    calibration.count++;
    for (let i = 0; i < 3; ++i) calibration.sum[i] += rate[i];
    if (calibration.count >= 24) {
      for (let i = 0; i < 3; ++i) bias[i] = calibration.sum[i] / calibration.count;
      calibration = null;
      byId("motion-status").textContent = "校准完成";
    }
  } else if (!motionAt) byId("motion-status").textContent = "正在读取手机运动数据";
  const sensitivity = Number(byId("sensitivity").value);
  [ax,ay,az].forEach((sample, i) => { motion[i] = clamp(Math.round(sample * (4096/9.80665)), -32768,32767); });
  rate.forEach((sample, i) => {
    motion[i+3] = calibration ? 0 : clamp(Math.round((sample - bias[i]) * 14.3 * sensitivity), -32768,32767);
  });
  motionAt = performance.now();
  if (motionAt - lastMotionFrame >= 1000 / 60) {
    lastMotionFrame = motionAt;
    sendFrame();
  }
}
byId("motion").onclick = async () => {
  if (motionEnabled) { disableMotion(); byId("motion-status").textContent = "手机体感已关闭"; sendFrame(); return; }
  if (!isSecureContext || typeof DeviceMotionEvent === "undefined") {
    byId("motion-status").textContent = "这个页面无法读取运动传感器。请打开已受信任的 HTTPS 手柄页。";
    return;
  }
  try {
    if (DeviceMotionEvent.requestPermission && await DeviceMotionEvent.requestPermission() !== "granted") {
      throw new Error("浏览器未授予运动传感器权限。");
    }
    if (!connected || !native) return;
    motionEnabled = true;
    motionAt = 0;
    byId("motion").textContent = "关闭手机体感";
    byId("calibrate").disabled = false;
    byId("motion-status").textContent = "等待读取手机运动数据…";
    window.addEventListener("devicemotion",receiveMotion);
    motionWatch = setTimeout(() => {
      if (!motionAt) byId("motion-status").textContent = "未收到手机运动数据，请检查浏览器传感器权限。";
    },2500);
  } catch (error) { byId("motion-status").textContent = error.message; }
};
byId("calibrate").onclick = () => {
  calibration = {count:0,sum:[0,0,0]};
  byId("motion-status").textContent = "请把手机放稳，正在采集零点…";
};

function setStatus(message) {
  connected = message.status === "ready";
  if (message.native !== undefined) native = message.native;
  byId("status").textContent = ({
    ready:"已连接，可以操作",usb:"已连到 S3，等待 Switch 2 USB 手柄",busy:"绘画或另一部手机正在使用手柄",
    denied:"设备密钥不正确",offline:"已断开",connecting:"正在连接…",reconnecting:"连接中断，正在尝试重新连接…",
  })[message.status] || message.status;
  byId("pair-tools").hidden = !connected;
  byId("disconnect").hidden = !wantConnection;
  byId("motion").disabled = !connected || !native;
  byId("mode").disabled = !authenticated || message.status === "busy";
  byId("mode").textContent = native ? "切回兼容手柄（重启）" : "试用 Switch 2 Pro 模式（重启）";
  if (!connected && !motionEnabled) byId("calibrate").disabled = true;
  byId("capability").textContent = native
    ? "Switch 2 Pro 实验模式 · 可发送 C、GL、GR 和原生运动报告"
    : "兼容手柄 · 支持基础按键与双摇杆";
  drawLayout();
}

function closeConnection() {
  clearInput();
  disableMotion();
  authenticated = false;
  const active = link;
  link = null;
  active?.close();
  byId("login").hidden = false;
  byId("disconnect").hidden = true;
  setStatus({status:"offline"});
}

function disconnect() {
  wantConnection = false;
  clearTimeout(retryTimer);
  retryTimer = undefined;
  closeConnection();
}

function reconnect() {
  if (!wantConnection || document.hidden || link || retryTimer !== undefined) return;
  setStatus({status:"reconnecting"});
  retryTimer = setTimeout(() => {
    retryTimer = undefined;
    connect();
  }, retryDelay);
  retryDelay = Math.min(retryDelay * 2, 5000);
}

function connect() {
  if (link || !deviceKey || !wantConnection || document.hidden) return;
  const protocol = location.protocol === "https:" ? "wss:" : "ws:";
  const active = new WebSocket(protocol + "//" + location.host + "/input");
  link = active;
  setStatus({status:"connecting"});
  active.onopen = () => { if (link === active) active.send(deviceKey); };
  const connectionLost = () => {
    if (link !== active) return;
    closeConnection();
    reconnect();
  };
  active.onerror = active.onclose = connectionLost;
  active.onmessage = (event) => {
    if (link !== active) return;
    const value = JSON.parse(event.data);
    if (value.status === "denied") {
      sessionStorage.removeItem("deviceKey");
      disconnect();
      setStatus(value);
      byId("key").focus();
      return;
    }
    if (!authenticated) {
      authenticated = true;
      retryDelay = 500;
      sessionStorage.setItem("deviceKey",deviceKey);
      byId("login").hidden = true;
      byId("disconnect").hidden = false;
    }
    if (value.status !== "ready" && connected) { clearInput(); disableMotion(); }
    setStatus(value);
  };
}
byId("login").onsubmit = (event) => {
  event.preventDefault();
  deviceKey = byId("key").value.trim();
  wantConnection = true;
  retryDelay = 500;
  connect();
};
byId("disconnect").onclick = disconnect;
byId("mode").onclick = async () => {
  const question = "S3 会重启并重新连接 Switch。现在切换 USB 手柄模式？";
  if (!confirm(window.FriendMakerI18n?.translateText(question) ?? question)) return;
  byId("mode").disabled = true;
  try {
    const res = await fetch("/mode", {
      method:"POST", headers:{"X-FriendMaker-Key":deviceKey}, body:native ? "compat" : "pro",
    });
    if (!res.ok) throw new Error("切换失败，请先结束绘画或其它输入会话。");
    disconnect();
    byId("status").textContent = "S3 正在重启。重新连接后请确认 Switch 识别到手柄。";
  } catch (error) { byId("status").textContent = error.message; byId("mode").disabled = false; }
};
const i18n = window.FriendMakerI18n;
function updateLanguageLinks() {
  const query = "?lang=" + (i18n?.language || "zh-CN");
  byId("back").href = "http://" + location.hostname + "/" + query;
  byId("https").href = "https://" + location.hostname + "/gamepad" + query;
}
updateLanguageLinks();
i18n?.onLanguageChanged(updateLanguageLinks);
byId("https").hidden = location.protocol === "https:";
byId("trust").hidden = location.protocol === "https:";
byId("full").hidden = !document.documentElement.requestFullscreen;
byId("full").onclick = () => (
  document.fullscreenElement ? document.exitFullscreen() : document.documentElement.requestFullscreen()
).catch(() => { byId("status").textContent = "浏览器没有允许全屏。"; });
document.addEventListener("visibilitychange",() => {
  if (document.hidden) closeConnection();
  else reconnect();
});
window.addEventListener("pagehide",closeConnection);
window.addEventListener("pageshow",reconnect);
window.addEventListener("blur",clearInput);
setInterval(() => { if (!document.hidden) sendFrame(); },100);
drawLayout();
if (deviceKey) { byId("key").value = deviceKey; wantConnection = true; connect(); }
)PADJS";
