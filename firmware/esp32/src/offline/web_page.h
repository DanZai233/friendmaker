#pragma once

#include <Arduino.h>

const char kWebPage[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Friend Maker · S3</title>
<style>
:root{font:16px/1.55 system-ui,sans-serif;color:#1a2c25;background:#eaf0eb;--ink:#1a2c25;--muted:#52675c;--line:#c5d3cb;--green:#145641}
*{box-sizing:border-box}body{margin:0}main{max-width:47rem;margin:auto;padding:clamp(1rem,4vw,2.5rem)}
header{display:flex;justify-content:space-between;align-items:center;flex-wrap:wrap;gap:.5rem;margin-bottom:1.2rem}
h1,h2,p{margin:0}h1{font-size:clamp(1.55rem,5vw,2.1rem);letter-spacing:-.035em}h2{font-size:1.04rem}
section,details{background:#f9fcf9;border:1px solid var(--line);border-radius:1rem;padding:1rem;margin-bottom:.85rem}
.row{display:flex;flex-wrap:wrap;align-items:center;gap:.55rem;margin-top:.65rem}.row>*{min-width:0}
button,input,select{font:inherit;border:1px solid var(--line);border-radius:.55rem;padding:.44rem .68rem;color:var(--ink);background:#fff}
input,select{max-width:100%}select{flex:1;min-width:9rem}button{cursor:pointer}button:disabled,input:disabled{opacity:.45;cursor:default}
.primary{background:var(--green);color:white;border-color:var(--green)}.danger{color:#9b392f}
.small{font-size:.86rem;color:var(--muted)}.status{display:flex;justify-content:space-between;gap:.5rem;flex-wrap:wrap}
#usb{font-size:.88rem;border:1px solid var(--line);border-radius:2rem;padding:.2rem .65rem}
progress{display:block;width:100%;height:.8rem;accent-color:var(--green);margin:.6rem 0}
summary{cursor:pointer;font-weight:600}#feedback{margin:.6rem 0;overflow-wrap:anywhere;color:#9b392f}
[hidden]{display:none!important}
</style>
</head>
<body><main>
<header><h1>Friend Maker <span class="small">ESP32-S3</span></h1><span id="usb">等待连接</span></header>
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
    <div class="row">
      <button class="primary" id="start" data-op="start">开始</button><button id="pause" data-op="pause">暂停</button>
      <button id="resume" data-op="resume">继续</button><button class="danger" id="stop" data-op="stop">停止</button>
    </div>
    <p class="small">请先在 Switch 2 打开绘画画布，将光标置于图纸要求的起点。BOOT 短按开始、暂停或继续，长按 3 秒停止。</p>
  </section>
  <section>
    <h2>图纸</h2>
    <div class="row"><select id="jobs" aria-label="选择图纸"></select><button class="danger" id="delete">删除</button></div>
    <form id="upload" class="row"><input type="file" accept=".txt,text/plain" name="script" id="file" required aria-label="Friend Maker 脚本"><button id="send">上传并选中</button></form>
    <p class="small">支持 Friend Maker 导出的 .txt 脚本，单份最多 2 MiB。</p>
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
<script>
const el = (id) => document.getElementById(id);
let key = sessionStorage.getItem("deviceKey") || "";
let working = false;
let polling = false;
let current;
const states = {ready:"待机",running:"绘制中",paused:"已暂停",stopping:"正在停止",done:"已完成",stopped:"已停止",failed:"执行失败",testing:"测试中"};
const errors = {
  "Incorrect device key.": "设备密钥不正确。",
  "Stop the current drawing first.": "请先停止当前绘画。",
  "USB controller disconnected.": "USB 有线手柄已断开。"
};
function feedback(message) { el("feedback").textContent = errors[message] || message; }

async function call(path, body) {
  const res = await fetch("/api/" + path, {
    method: body === undefined ? "GET" : "POST",
    headers: {"X-FriendMaker-Key":key},
    body,
    cache:"no-store",
    signal: AbortSignal.timeout(body instanceof FormData ? 45000 : 5000)
  });
  const result = await res.json();
  if (!res.ok) throw Object.assign(new Error(result.error || "设备请求失败"), {status:res.status});
  return result;
}
function render(status) {
  current = status;
  el("usb").textContent = status.usb ? "USB 已连接" : "USB 未连接";
  el("active").textContent = status.selected || "未选择图纸";
  el("mode").textContent = states[status.state] || status.state;
  el("progress").max = status.total || 1;
  el("progress").value = status.completed || 0;
  el("count").textContent = (status.total ? status.completed + " / " + status.total + " 条指令  " : "") +
    (errors[status.message] || status.message);
  el("network").textContent = status.ip ? "局域网地址 http://" + status.ip : "当前使用配网热点";
  const busy = ["running","paused","stopping","testing"].includes(status.state);
  el("start").disabled = working || busy || !status.usb || !status.selected;
  el("pause").disabled = working || status.state !== "running";
  el("resume").disabled = working || status.state !== "paused";
  el("stop").disabled = working || !busy || status.state === "stopping";
  el("jobs").value = status.selected;
  el("jobs").disabled = working || busy || !status.storage;
  el("delete").disabled = el("jobs").disabled || !status.selected;
  el("file").disabled = el("jobs").disabled;
  el("send").disabled = el("jobs").disabled;
  for (const button of el("tests").querySelectorAll("button")) button.disabled = working || busy || !status.usb;
  for (const id of ["wifi", "device-key"]) {
    for (const field of el(id).elements) field.disabled = working || busy;
  }
}
async function refresh() {
  const status = await call("status");
  if (status.selected && !Array.from(el("jobs").options).some((option) => option.value === status.selected)) {
    await list();
  }
  render(status);
}
async function list() {
  const names = await call("jobs");
  const options = names.map((name) => new Option(name, name));
  el("jobs").replaceChildren(new Option("选择图纸", ""), ...options);
}
async function login() {
  await list();
  await refresh();
  sessionStorage.setItem("deviceKey", key);
  el("panel").hidden = false;
  el("login").hidden = true;
}
async function act(action, params = {}, reload = false, note = "") {
  if (working) return;
  const data = params instanceof FormData ? params : new URLSearchParams(params);
  working = true;
  if (current) render(current);
  feedback("");
  try {
    await call(action, data);
    if (reload) await list();
    await refresh();
    feedback(note);
  } catch (e) { feedback(e.message); }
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
for (const button of document.querySelectorAll("[data-button]")) button.onclick = () => act("test", {button:button.dataset.button});
el("jobs").onchange = () => {
  if (el("jobs").value) act("select", {name:el("jobs").value});
  else if (current) render(current);
};
el("delete").onclick = () => {
  if (current && current.selected && confirm("删除 " + current.selected + "？")) {
    act("delete", {name:current.selected}, true);
  }
};
el("upload").onsubmit = (event) => {
  event.preventDefault();
  const file = el("file").files[0];
  if (!file) return;
  if (file.size > 2 * 1024 * 1024) return feedback("图纸超过 2 MiB。");
  act("upload", new FormData(el("upload")), true);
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
