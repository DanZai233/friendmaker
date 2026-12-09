#pragma once

#include <Arduino.h>

const char kWebPage[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Friend Maker · S3</title>
<link rel="stylesheet" href="/drawing-editor.css">
<style>
:root{font:16px/1.55 system-ui,sans-serif;color:#1a2c25;background:#eaf0eb;--ink:#1a2c25;--muted:#52675c;--line:#c5d3cb;--green:#145641}
*{box-sizing:border-box}body{margin:0}main{max-width:47rem;margin:auto;padding:clamp(1rem,4vw,2.5rem)}
header{display:flex;justify-content:space-between;align-items:center;flex-wrap:wrap;gap:.5rem;margin-bottom:1.2rem}
h1,h2,p{margin:0}h1{font-size:clamp(1.55rem,5vw,2.1rem);letter-spacing:-.035em}h2{font-size:1.04rem}
section,details{background:#f9fcf9;border:1px solid var(--line);border-radius:1rem;padding:1rem;margin-bottom:.85rem}
.row{display:flex;flex-wrap:wrap;align-items:center;gap:.55rem;margin-top:.65rem}.row>*{min-width:0}
button,input,select,textarea{font:inherit;border:1px solid var(--line);border-radius:.55rem;padding:.44rem .68rem;color:var(--ink);background:#fff}
input,select{max-width:100%}select{flex:1;min-width:9rem}button{cursor:pointer;min-height:44px}button:disabled,input:disabled{opacity:.45;cursor:default}
.primary{background:var(--green);color:white;border-color:var(--green)}.danger{color:#9b392f}
.small{font-size:.86rem;color:var(--muted)}.status{display:flex;justify-content:space-between;gap:.5rem;flex-wrap:wrap}
#usb{font-size:.88rem;border:1px solid var(--line);border-radius:2rem;padding:.2rem .65rem}
progress{display:block;width:100%;height:.8rem;accent-color:var(--green);margin:.6rem 0}
.storage-details{margin:.65rem 0;overflow-wrap:anywhere}
.storage-details progress{margin:.25rem 0}
.s3-cleanup{width:min(32rem,calc(100% - 2rem));max-height:90vh;padding:1rem;border:1px solid var(--line);border-radius:1rem;background:#f9fcf9;color:var(--ink)}
.s3-cleanup::backdrop{background:#18241d99}
.s3-cleanup p{margin:.55rem 0;overflow-wrap:anywhere}
.cleanup-files{max-height:42vh;overflow:auto;border-block:1px solid var(--line)}
.cleanup-files label{display:grid;grid-template-columns:auto minmax(0,1fr) auto;align-items:center;gap:.55rem;padding:.55rem .25rem;overflow-wrap:anywhere;cursor:pointer}
.cleanup-files input{width:1.1rem;height:1.1rem;accent-color:var(--green)}
.cleanup-actions{display:flex;justify-content:flex-end;gap:.5rem;flex-wrap:wrap}
summary{cursor:pointer;font-weight:600;padding:.32rem 0}#feedback{margin:.6rem 0;overflow-wrap:anywhere;color:#9b392f}
.drawing-method{margin:.65rem 0 0;padding:.65rem .8rem}
.fields{display:grid;grid-template-columns:repeat(auto-fit,minmax(8rem,1fr));gap:.65rem;margin:.55rem 0}
.field{display:grid;gap:.22rem;min-width:0}.field select,.field input:not([type=checkbox]){width:100%}
.full{grid-column:1 / -1}.field textarea{resize:vertical;width:100%;min-height:7rem;font-family:ui-monospace,monospace}
.result{margin:.8rem 0 0}.result canvas{width:min(100%,16rem);height:auto;display:block;border:1px solid var(--line);border-radius:.4rem;image-rendering:pixelated;
background:repeating-conic-gradient(#edf1ee 0% 25%,#fff 0% 50%) 50% / 18px 18px}
.method-feedback{margin:.45rem 0 0;overflow-wrap:anywhere}
.drawing-playback{width:min(34rem,calc(100% - 2rem));max-height:95vh;padding:1rem;border:1px solid var(--line);border-radius:1rem;background:#f9fcf9;color:var(--ink)}
.drawing-playback::backdrop{background:#18241d99}.drawing-playback header{margin-bottom:.4rem}
.playback-controls{display:flex;flex-wrap:wrap;align-items:center;gap:.5rem}.playback-controls select{min-width:0}
.playback-canvas{position:relative;max-width:100%;margin:.75rem auto}
.playback-canvas canvas{display:block;width:100%;height:auto;image-rendering:pixelated;background:#fff}
.playback-cursor{position:absolute;width:9px;height:9px;border-radius:50%;border:1px solid #222;box-shadow:0 0 0 1px #fff;transform:translate(-50%,-50%);pointer-events:none}
:focus-visible{outline:2px solid var(--green);outline-offset:3px}
#active{overflow-wrap:anywhere}
[hidden]{display:none!important}
</style>
</head>
<body><main>
<header><h1>Friend Maker <span class="small">ESP32-S3</span></h1><span id="usb">等待连接</span><a id="gamepad" href="/gamepad">虚拟手柄</a><select data-language-select aria-label="界面语言"><option value="zh-CN" lang="zh-CN" data-i18n-ignore>简体中文</option><option value="en" lang="en">English</option></select></header>
<section id="login">
  <form id="key-form">
    <label for="key">设备密钥</label>
    <div class="row"><input id="key" type="password" required autocomplete="off" minlength="8" maxlength="32" pattern="[A-Za-z0-9_\-]{8,32}"><button class="primary">连接</button></div>
    <p class="small">密钥显示在 UART 串口日志中，也是配网热点密码。</p>
  </form>
</section>
<p id="feedback" role="status" aria-live="polite"></p>
<div id="panel" hidden>
  <section>
    <div class="status"><h2 id="active">未选择图纸</h2><span id="mode" class="small"></span></div>
    <progress id="progress" value="0" max="1" aria-label="绘画进度"></progress>
    <p id="count" class="small"></p>
    <p id="drawing-metrics" class="small" hidden></p>
    <div class="row">
      <button class="primary" id="start" data-op="start">开始</button><button id="pause" data-op="pause">暂停</button>
      <button id="resume" data-op="resume">继续</button><button class="danger" id="stop" data-op="stop">停止</button>
    </div>
    <label class="row" for="drawing-speed">USB 绘画速度
      <select id="drawing-speed">
        <option value="script">跟随图纸（默认）</option>
        <option value="fast">有线快速 · 40 / 30 ms</option>
        <option value="turbo">极速试验 · 30 / 20 ms</option>
      </select>
    </label>
    <p class="small">速度档位用于画布操作。换色使用原时序。</p>
    <p class="small">请先在 Switch 2 打开绘画画布，将光标置于图纸要求的起点。BOOT 短按开始、暂停或继续，长按 3 秒停止。</p>
  </section>
  <section>
    <h2>图纸</h2>
    <div class="storage-details" id="storage-details" hidden>
      <div class="status"><strong>板内空间</strong><span id="storage-free"></span></div>
      <progress id="storage-progress" max="1" value="0" aria-label="板内空间使用量"></progress>
      <p class="small" id="storage-usage"></p>
    </div>
    <div class="row"><select id="jobs" aria-label="选择图纸"></select><button class="danger" id="delete">清理图纸</button></div>
    <details class="drawing-method" open>
      <summary>从图片生成</summary>
      <form id="from-image">
        <div class="fields">
          <label class="field full" for="image-file">选图片
            <input type="file" id="image-file" accept="image/png,image/jpeg,image/webp,.png,.jpg,.jpeg,.webp" required>
          </label>
          <label class="field" for="image-size">图案大小
            <select id="image-size">
              <option value="64">64 × 64</option><option value="128" selected>128 × 128</option>
              <option value="192">192 × 192</option><option value="256">256 × 256</option>
            </select>
          </label>
          <label class="field" for="image-brush">方块笔刷
            <select id="image-brush">
              <option value="1">1 像素</option><option value="3" selected>3 像素</option>
              <option value="7">7 像素</option><option value="13">13 像素</option>
              <option value="19">19 像素</option><option value="27">27 像素</option>
            </select>
          </label>
          <label class="field" for="image-mode">配色
            <select id="image-mode">
              <option value="mono">单色</option><option value="official" selected>游戏色盘</option>
              <option value="palette">自定义多色</option>
            </select>
          </label>
          <label class="field" for="image-colors" id="image-colors-field">颜色数量
            <select id="image-colors">
              <option value="4">最多 4 色</option><option value="6">最多 6 色</option><option value="8" selected>最多 8 色</option><option value="9">最多 9 色</option><option value="16">最多 16 色</option>
              <option value="32">最多 32 色</option><option value="64">最多 64 色</option><option value="84">最多 84 色</option>
            </select>
          </label>
          <label class="full"><input type="checkbox" id="image-continuous"> 连笔绘画（试用）</label>
          <label class="full"><input type="checkbox" id="image-background"> 尝试去掉边缘背景</label>
        </div>
        <button id="generate" type="submit">生成预览</button>
      </form>
      <div id="drawing-result" class="result" hidden>
        <canvas id="drawing-preview" role="img" aria-label="将要绘制的像素图预览"></canvas>
        <p class="small" id="drawing-stats"></p>
        <div class="row">
          <button id="edit-drawing" type="button">编辑图纸</button>
          <button id="play-drawing" type="button">绘画模拟</button>
          <button id="save-generated" class="primary" type="button">保存到 S3</button>
        </div>
      </div>
      <p id="draw-note" class="small method-feedback" role="status"></p>
    </details>
    <details class="drawing-method">
      <summary>粘贴脚本</summary>
      <form id="from-text">
        <div class="fields">
          <label class="field full" for="paste-name">图纸名称
            <input id="paste-name" maxlength="32" placeholder="可留空">
          </label>
          <label class="field full" for="paste-script">绘画脚本
            <textarea id="paste-script" rows="6" required spellcheck="false" autocorrect="off"
                      autocapitalize="off" aria-describedby="paste-note" placeholder="在这里粘贴 Friend Maker 指令"></textarea>
          </label>
        </div>
        <button id="save-pasted" class="primary" type="submit">保存到 S3</button>
      </form>
      <p id="paste-note" class="small method-feedback" role="status"></p>
    </details>
    <details class="drawing-method">
      <summary>上传 .txt 文件</summary>
      <form id="upload" class="row">
        <label for="file">图纸文件</label>
        <input type="file" accept=".txt,text/plain" name="script" id="file" required>
        <button id="send">保存到 S3</button>
      </form>
      <p id="file-note" class="small method-feedback" role="status"></p>
    </details>
  </section>
  <details>
    <summary>有线手柄测试</summary>
    <div class="row" id="tests">
      <button data-button="LR">L + R</button><button data-button="A">A</button>
      <button data-button="DUP" aria-label="上">↑</button><button data-button="DDOWN" aria-label="下">↓</button>
      <button data-button="DLEFT" aria-label="左">←</button><button data-button="DRIGHT" aria-label="右">→</button>
    </div>
  </details>
  <details>
    <summary>Wi-Fi 设置</summary>
    <p id="network" class="small"></p>
    <p id="network-host" class="small"></p>
    <label class="row" for="keep-hotspot">
      <input id="keep-hotspot" type="checkbox"> 家里有 Wi-Fi 时也开启 Nitendon S3 热点
    </label>
    <form id="wifi" class="row">
      <input name="ssid" required maxlength="32" placeholder="2.4 GHz Wi-Fi 名称" aria-label="Wi-Fi 名称">
      <input name="password" type="password" maxlength="63" placeholder="Wi-Fi 密码" aria-label="Wi-Fi 密码" autocomplete="new-password">
      <button>保存并连接</button>
    </form>
    <form id="device-key" class="row">
      <input name="key" type="password" minlength="8" maxlength="32" pattern="[A-Za-z0-9_\-]{8,32}" required
             placeholder="新设备密钥" aria-label="新设备密钥" autocomplete="new-password">
      <button>更新设备密钥和热点密码</button>
    </form>
  </details>
</div>
</main>
<script src="/locale.js"></script>
<script src="/drawing.js"></script>
<script>
const el = (id) => document.getElementById(id);
const {formatBytes, formatDrawingProgress, formatElapsed, formatJobLabel} = window.FriendMakerStatus;
const {capacityIssue, capacityMessage, showCleanup, uploadCapacityIssue} = window.FriendMakerCleanup;
const i18n = window.FriendMakerI18n;
function updateGamepadLink() {
  el("gamepad").href = "http://" + location.hostname + ":81/gamepad?lang=" + (i18n?.language || "zh-CN");
}
updateGamepadLink();
i18n?.onLanguageChanged(updateGamepadLink);
let key = sessionStorage.getItem("deviceKey") || "";
let working = false;
let polling = false;
let current;
let library;
let generating = false;
let generated = null;
const states = {ready:"待机",running:"绘制中",paused:"已暂停",stopping:"正在停止",done:"已完成",stopped:"已停止",failed:"执行失败",testing:"测试中"};
const errors = {
  "Incorrect device key.": "设备密钥不正确。",
  "Stop the current drawing first.": "请先停止当前绘画。",
  "USB controller disconnected.": "USB 有线手柄已断开。"
};
function feedback(message) { el("feedback").textContent = errors[message] || message; }

async function call(path, body) {
  const abort = new AbortController();
  const timeout = setTimeout(() => abort.abort(), body instanceof FormData ? 45000 : 5000);
  try {
    const res = await fetch("/api/" + path, {
      method: body === undefined ? "GET" : "POST",
      headers: {"X-FriendMaker-Key":key},
      body,
      cache:"no-store",
      signal: abort.signal
    });
    const result = await res.json();
    if (!res.ok) throw Object.assign(new Error(result.error || "设备请求失败"), {status:res.status, code:result.code});
    return result;
  } finally {
    clearTimeout(timeout);
  }
}
function render(status) {
  current = status;
  el("usb").textContent = status.usb ? "USB 已连接" : "USB 未连接";
  el("active").toggleAttribute("data-i18n-ignore", Boolean(status.selected));
  el("active").textContent = status.selected || "未选择图纸";
  el("mode").textContent = states[status.state] || status.state;
  el("progress").max = status.total || 1;
  el("progress").value = status.completed || 0;
  el("count").textContent = [formatDrawingProgress(status.completed, status.total),
    errors[status.message] || status.message].filter(Boolean).join(" · ");
  el("drawing-metrics").hidden = !status.drawingName;
  if (status.drawingName) {
    el("drawing-metrics").textContent = status.drawingName + " · 绘制用时 " + formatElapsed(status.elapsedMs);
  }
  el("network").textContent = status.ip ? "局域网地址 http://" + status.ip : "热点地址 http://192.168.4.1";
  el("network-host").textContent = status.hostname ? "本地设备名称 " + status.hostname : "";
  el("keep-hotspot").checked = status.keepHotspot === true;
  el("keep-hotspot").disabled = working;
  const busy = ["running","paused","stopping","testing"].includes(status.state);
  el("drawing-speed").value = status.drawingSpeed || "script";
  el("drawing-speed").disabled = working || busy;
  el("start").disabled = working || busy || !status.usb || !status.selected;
  el("pause").disabled = working || status.state !== "running";
  el("resume").disabled = working || status.state !== "paused";
  el("stop").disabled = working || !busy || status.state === "stopping";
  el("jobs").value = status.selected;
  el("jobs").disabled = working || busy || !status.storage;
  el("delete").disabled = el("jobs").disabled || !library?.jobs.length;
  el("file").disabled = el("jobs").disabled;
  el("send").disabled = el("jobs").disabled;
  el("save-generated").disabled = el("jobs").disabled || generating || !generated;
  el("save-pasted").disabled = el("jobs").disabled;
  for (const field of el("from-image").elements) field.disabled = generating;
  for (const button of el("tests").querySelectorAll("button")) button.disabled = working || busy || !status.usb;
  for (const id of ["wifi", "device-key"]) {
    for (const field of el(id).elements) field.disabled = working || busy;
  }
}
async function refresh(reloadLibrary = false) {
  const status = await call("status");
  if (reloadLibrary || status.libraryRevision !== library?.revision ||
      (status.selected && !Array.from(el("jobs").options).some((option) => option.value === status.selected))) {
    await list();
  }
  render(status);
  if (generated && !generating && !document.querySelector(".drawing-editor[open]") &&
      generated.options.drawingSpeed !== status.drawingSpeed) {
    const {title, pixels, options} = generated;
    const updated = {...options, drawingSpeed:status.drawingSpeed};
    presentDrawing(window.FriendMakerDrawing.generateDrawing(pixels, updated), title, pixels, updated);
  }
}
async function list() {
  library = await call("library");
  const options = library.jobs.map((job) => {
    const option = new Option(formatJobLabel(job), job.name);
    option.dataset.i18nIgnore = "";
    return option;
  });
  el("jobs").replaceChildren(new Option("选择图纸", ""), ...options);
  el("storage-details").hidden = !library.storage;
  if (library.storage) {
    const {totalBytes, usedBytes, freeBytes} = library.storage;
    el("storage-progress").max = totalBytes || 1;
    el("storage-progress").value = usedBytes;
    el("storage-free").textContent = "剩余 " + formatBytes(freeBytes);
    el("storage-usage").textContent = formatBytes(usedBytes) + " / " + formatBytes(totalBytes) +
      " · " + library.jobs.length + " / " + library.maxJobs + " 张";
  }
}
async function login() {
  await refresh(true);
  sessionStorage.setItem("deviceKey", key);
  el("panel").hidden = false;
  el("login").hidden = true;
}
async function act(action, params = {}, reload = false, note = "", report = feedback) {
  if (working) return;
  const data = params instanceof FormData ? params : new URLSearchParams(params);
  working = true;
  if (current) render(current);
  report("");
  try {
    await call(action, data);
    await refresh(reload);
    report(note);
  } catch (e) { report(e.message); }
  finally {
    working = false;
    if (current) render(current);
  }
}
el("key-form").onsubmit = async (event) => {
  event.preventDefault();
  key = el("key").value.trim();
  feedback("");
  try { await login(); } catch (e) { feedback(e.message); }
};
for (const button of document.querySelectorAll("[data-op]")) button.onclick = () => act(button.dataset.op);
el("drawing-speed").onchange = (event) => {
  act("speed", {speed:event.target.value}, false, "绘画速度已保存，下次开始时生效。");
};
for (const button of document.querySelectorAll("[data-button]")) button.onclick = () => act("test", {button:button.dataset.button});
el("jobs").onchange = () => {
  if (el("jobs").value) act("select", {name:el("jobs").value});
  else if (current) render(current);
};
el("delete").onclick = () => openCleanup();
function showNote(id, message) {
  el(id).textContent = errors[message] || message;
}

function safeScriptName(title) {
  let stem = title.replace(/[\\/"%\x00-\x1f]/g, "-").replace(/^\.+/, "").trim();
  const encoder = new TextEncoder();
  while (encoder.encode(stem).length > 30) stem = Array.from(stem).slice(0, -1).join("");
  return (stem || "绘画") + "-" + Date.now() + ".txt";
}

async function refreshAfterStorageChange() {
  try { await refresh(true); } catch (error) { feedback(error.message); }
}

async function sendDrawing({file, noteId, name}) {
  showNote(noteId, "正在上传…");
  const data = new FormData();
  data.set("script", file, name);
  await call("upload", data);
  showNote(noteId, "已保存并选中，可以按 BOOT 开始。");
  await refreshAfterStorageChange();
}

function openCleanup(pending, issue) {
  const options = pending ? {pendingSize:pending.file.size, issue} : undefined;
  showCleanup(() => library?.jobs ?? [], async (names) => {
    if (!current || el("jobs").disabled) throw new Error("请连接设备并停止当前绘画后再试。");
    working = true;
    render(current);
    feedback("");
    let deleted = 0;
    try {
      for (const name of names) {
        await call("delete", new URLSearchParams({name}));
        library.jobs = library.jobs.filter((job) => job.name !== name);
        deleted += 1;
      }
      if (pending) {
        await sendDrawing(pending);
      } else {
        feedback("已删除 " + deleted + " 张图纸。");
        await refreshAfterStorageChange();
      }
    } catch (error) {
      await refreshAfterStorageChange();
      const capacity = uploadCapacityIssue(error);
      const detail = capacity ? capacityMessage(capacity) + " 请再勾选要清理的图纸。" : errors[error.message] || error.message;
      if (pending) showNote(pending.noteId, detail);
      const failure = new Error(deleted ? "已删除 " + deleted + " 张。 " + detail : detail);
      throw Object.assign(failure, {code:capacity});
    } finally {
      working = false;
      render(current);
    }
  }, options);
}

async function saveToBoard(file, noteId, name) {
  if (!current || el("jobs").disabled) return;
  if (file.size > 2 * 1024 * 1024) return showNote(noteId, "图纸超过 2 MiB。");
  const pending = {file, noteId, name};
  const issue = capacityIssue(library, name, file.size);
  if (issue) {
    showNote(noteId, capacityMessage(issue));
    openCleanup(pending, issue);
    return;
  }
  working = true;
  render(current);
  try {
    await sendDrawing(pending);
  } catch (error) {
    const capacity = uploadCapacityIssue(error);
    showNote(noteId, capacity ? capacityMessage(capacity) : error.message);
    if (capacity) {
      await refreshAfterStorageChange();
      openCleanup(pending, capacity);
    }
  } finally {
    working = false;
    render(current);
  }
}

async function imagePixels(file, canvasSize, size) {
  const url = URL.createObjectURL(file);
  try {
    const image = new Image();
    await new Promise((resolve, reject) => {
      image.onload = resolve;
      image.onerror = () => reject(new Error("无法读取图片。请选择 PNG、JPEG 或 WebP。"));
      image.src = url;
    });
    const canvas = document.createElement("canvas");
    canvas.width = canvas.height = canvasSize;
    const context = canvas.getContext("2d", {willReadFrequently: true});
    if (!context) throw new Error("这个浏览器无法处理图片。");
    const scale = size / Math.max(image.naturalWidth, image.naturalHeight);
    const width = Math.max(1, Math.round(image.naturalWidth * scale));
    const height = Math.max(1, Math.round(image.naturalHeight * scale));
    context.imageSmoothingEnabled = false;
    context.drawImage(image, Math.floor((canvasSize - width) / 2), Math.floor((canvasSize - height) / 2), width, height);
    return context.getImageData(0, 0, canvasSize, canvasSize).data;
  } finally {
    URL.revokeObjectURL(url);
  }
}

function clearDrawingPreview() {
  generated = null;
  el("drawing-result").hidden = true;
  el("image-colors-field").hidden = el("image-mode").value === "mono";
  if (current) render(current);
}

function presentDrawing(plan, title, pixels, options) {
  const preview = el("drawing-preview");
  preview.width = window.FriendMakerDrawing.CANVAS_SIZE;
  preview.height = preview.width;
  const context = preview.getContext("2d");
  if (!context) throw new Error("无法显示像素图预览。");
  for (const cell of plan.preview) {
    context.fillStyle = cell.color;
    context.fillRect(cell.x, cell.y, cell.width, cell.height);
  }
  generated = {plan, title, pixels, options};
  const seconds = Math.max(1, Math.ceil(plan.estimatedRuntimeMs / 1000));
  const runtime = seconds < 60 ? seconds + " 秒" : Math.ceil(seconds / 60) + " 分钟";
  el("drawing-stats").textContent = plan.colorCount + " 色 · " + plan.strokes + " 笔 · " + plan.commands + " 条指令 · 预计 " + runtime;
  el("drawing-result").hidden = false;
  showNote("draw-note", "预览已生成，可以编辑、模拟或保存。");
}

el("from-image").onchange = clearDrawingPreview;
el("from-image").onsubmit = async (event) => {
  event.preventDefault();
  if (generating) return;
  const file = el("image-file").files[0];
  if (!file) return;
  if (file.size > 20 * 1024 * 1024) return showNote("draw-note", "请选择不超过 20 MiB 的图片。");
  if (!window.FriendMakerDrawing) return showNote("draw-note", "图片工具加载失败，请刷新网页后重试。");

  clearDrawingPreview();
  generating = true;
  render(current);
  showNote("draw-note", "正在生成预览…");
  try {
    const { CANVAS_SIZE, generateDrawing } = window.FriendMakerDrawing;
    const pixels = await imagePixels(file, CANVAS_SIZE, Number(el("image-size").value));
    const options = {
      mode: el("image-mode").value,
      colors: Number(el("image-colors").value),
      brushSize: Number(el("image-brush").value),
      removeBackground: el("image-background").checked,
      continuousStroke: el("image-continuous").checked,
      drawingSpeed: current?.drawingSpeed || "script",
    };
    presentDrawing(generateDrawing(pixels, options), file.name.replace(/\.[^.]+$/, ""), pixels, options);
  } catch (e) {
    showNote("draw-note", e.message);
  } finally {
    generating = false;
    render(current);
  }
};

el("save-generated").onclick = () => {
  if (!generated) return;
  const file = new Blob([generated.plan.script], {type: "text/plain"});
  saveToBoard(file, "draw-note", safeScriptName(generated.title));
};

el("play-drawing").onclick = () => {
  if (generated) window.FriendMakerPlayback.showDrawingPlayback(generated.plan.scriptLines, generated.plan.playback);
};

el("edit-drawing").onclick = () => {
  if (!generated) return;
  const {plan, pixels, options, title} = generated;
  window.FriendMakerEditor.showDrawingEditor(plan.drawingDraft, (changes) => {
    const edits = new Map(options.edits);
    for (const [offset, color] of changes) edits.set(offset, color);
    const updated = {...options, edits:[...edits], drawingSpeed:current?.drawingSpeed || "script"};
    presentDrawing(window.FriendMakerDrawing.generateDrawing(pixels, updated), title, pixels, updated);
  });
};

el("from-text").onsubmit = (event) => {
  event.preventDefault();
  const raw = el("paste-script").value;
  if (raw.length > 2 * 1024 * 1024) return showNote("paste-note", "图纸超过 2 MiB。");
  const script = raw.split(/\r\n?|\n/)
    .map((line) => line.trim().replace(/[ \t]+/g, " "))
    .filter((line) => line && !line.startsWith("#"))
    .join("\n");
  if (!script) return showNote("paste-note", "请先粘贴绘画指令。");
  saveToBoard(new Blob([script, "\n"], {type: "text/plain"}), "paste-note", safeScriptName(el("paste-name").value));
};

el("upload").onsubmit = (event) => {
  event.preventDefault();
  const file = el("file").files[0];
  if (file) saveToBoard(file, "file-note", file.name);
};
el("keep-hotspot").onchange = (event) => {
  const keep = event.target.checked;
  act("hotspot", {keep:keep ? "1" : "0"}, false,
    keep ? "已设置为保持 Nitendon S3 热点开启。" : "已设置为仅在离线时开启热点。");
};
el("wifi").onsubmit = (event) => {
  event.preventDefault();
  act("wifi", new URLSearchParams(new FormData(el("wifi"))), false, "已保存。新地址会显示在此处和 UART 串口日志中。");
};
el("device-key").onsubmit = async (event) => {
  event.preventDefault();
  if (working) return;
  const form = el("device-key");
  const data = new URLSearchParams(new FormData(form));
  working = true;
  render(current);
  feedback("");
  try {
    const result = await call("key", data);
    key = data.get("key");
    sessionStorage.setItem("deviceKey", key);
    form.reset();
    feedback(result.reconnect ? "已保存。请用新密码重新连接设备热点。" : "设备密钥和热点密码已更新。");
  } catch (e) { feedback(e.message); }
  finally {
    working = false;
    render(current);
  }
};
if (key) login().catch((e) => feedback(e.message));
setInterval(async () => {
  if (working || polling || el("panel").hidden) return;
  polling = true;
  try { await refresh(); }
  catch (e) {
    if (e.status === 401) {
      key = "";
      sessionStorage.removeItem("deviceKey");
      el("panel").hidden = true;
      el("login").hidden = false;
      feedback(e.message);
    } else {
      el("usb").textContent = "设备离线";
    }
  }
  finally { polling = false; }
}, 1500);
</script>
</body></html>)HTML";
