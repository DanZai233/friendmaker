#pragma once

#include <Arduino.h>

const char kGamepadPage[] PROGMEM = R"PAD(<!doctype html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<title>虚拟手柄 · Friend Maker</title>
<style>
:root{color-scheme:dark;--bg:#11171c;--panel:#1b242c;--line:#455763;--text:#eff6f9;--muted:#b6c7ce;--accent:#78e9ca;font:16px/1.4 system-ui,sans-serif}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text)}
main{max-width:1080px;margin:auto;padding:max(12px,env(safe-area-inset-top)) max(12px,env(safe-area-inset-right)) max(14px,env(safe-area-inset-bottom)) max(12px,env(safe-area-inset-left))}
header,.row{display:flex;align-items:center;gap:.55rem;flex-wrap:wrap}header{justify-content:space-between;margin-bottom:.65rem}h1,h2,p{margin:0}h1{font-size:1.16rem}h2{font-size:1rem}
button,select,input{font:inherit;color:var(--text);background:#27343e;border:1px solid var(--line);border-radius:9px;min-height:42px;padding:.35rem .65rem}
input[type=checkbox]{min-height:auto;accent-color:var(--accent)}button{cursor:pointer}button:disabled{opacity:.55;cursor:default}
button.primary{background:var(--accent);color:#112c26;border-color:var(--accent);font-weight:700}a{color:var(--accent)}a:focus-visible,button:focus-visible,input:focus-visible,select:focus-visible{outline:3px solid var(--accent);outline-offset:3px}
#status,small{color:var(--muted)}#status{font-size:.86rem;margin:.2rem 0 .55rem}#motion-status{min-height:1.25em}#login,#edit-tools,details{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:.7rem;margin-bottom:.65rem}
#pair-tools{margin-bottom:.55rem}#pair-note{flex:1;min-width:11rem}
#stage{position:relative;height:clamp(310px,59vh,550px);border:1px solid var(--line);border-radius:19px;isolation:isolate;overflow:hidden;touch-action:none;user-select:none;-webkit-user-select:none;background:radial-gradient(ellipse at 50% 15%,#27343e 0,#1a232b 52%,#151e25 100%)}
#stage::before{content:"";position:absolute;inset:50% 16%;border-top:1px solid #42525d44;pointer-events:none}
.pad-control{position:absolute;display:grid;place-items:center;transform:translate(-50%,-50%);border-radius:50%;padding:0;border:1px solid #526572;background:#2b3a45;color:#f5fcff;font-weight:700;letter-spacing:.01em;touch-action:none;user-select:none;-webkit-user-select:none;-webkit-touch-callout:none}
.pad-control.shoulder{border-radius:13px;background:#34444f}.pad-control.face{background:#244c48;border-color:#5ca390;color:#d3fff3}.pad-control.system{font-size:.8rem}.pad-control.is-down{background:var(--accent);border-color:#c6fff0;color:#14372e}.pad-control.selected{outline:2px dashed var(--accent);outline-offset:2px}
.pad-control.stick{border:2px solid #526572;background:#162028}.knob{width:46%;height:46%;border-radius:50%;background:#48707a;border:1px solid #91bac1;pointer-events:none;display:grid;place-items:center;font-size:.78rem;font-weight:700}
[data-editing=true] .pad-control{cursor:grab}[data-editing=true] .pad-control:active{cursor:grabbing}
#edit-tools{margin-top:.65rem}#edit-tools input[type=number]{width:4.3rem}#edit-tools label{display:inline-flex;align-items:center;gap:.3rem}
details{margin-top:.65rem}summary{cursor:pointer;font-weight:650}details p{margin:.4rem 0}
[hidden]{display:none!important}.dim{opacity:.52}
@media(orientation:portrait){#stage{height:clamp(490px,70vh,675px)}}
@media(orientation:landscape) and (max-height:490px){#stage{height:clamp(260px,72vh,340px)}header{margin-bottom:.2rem}#status{margin-bottom:.25rem}}
</style>
</head>
<body><main>
<header><h1>虚拟手柄</h1><div class="row"><button id="edit" type="button">编辑布局</button><button id="full" type="button" hidden>全屏</button><button id="disconnect" type="button" hidden>断开</button><a id="back" href="/">返回绘画</a><select data-language-select aria-label="界面语言"><option value="zh-CN" lang="zh-CN" data-i18n-ignore>简体中文</option><option value="en" lang="en">English</option></select></div></header>
<p id="status" role="status" aria-live="polite">等待连接</p>
<form id="login" class="row">
  <label for="key">设备密钥</label>
  <input id="key" type="password" required minlength="8" maxlength="32" autocapitalize="off" autocomplete="off">
  <button class="primary">连接手柄</button>
</form>
<div id="pair-tools" class="row" hidden>
  <button id="join" class="primary" type="button" disabled>L + R 加入</button>
  <small id="pair-note">在 Switch 2 打开「手柄 → 更改握法／顺序」，再点 L + R 加入。</small>
</div>
<div id="stage" aria-label="触控手柄"></div>
<section id="edit-tools" hidden>
  <h2>布局编辑</h2>
  <p><small>拖动控件，或用位置和大小字段精确调整。横屏与竖屏分别保存。</small></p>
  <div class="row">
    <label for="control">控件</label><select id="control"></select>
    <label for="left">横向 %</label><input id="left" type="number" min="0" max="100">
    <label for="top">纵向 %</label><input id="top" type="number" min="0" max="100">
    <label for="size">大小 px</label><input id="size" type="number" min="38" max="150">
    <label for="visible"><input id="visible" type="checkbox">显示</label>
  </div>
  <div class="row"><button class="primary" id="finished" type="button">完成编辑</button><button id="reset" type="button">恢复默认布局</button></div>
</section>
<details>
  <summary>体感和手柄模式</summary>
  <p id="capability">连接后可查看当前手柄模式。</p>
  <div class="row">
    <button id="motion" type="button" disabled>开启手机体感</button>
    <button id="calibrate" type="button" disabled>校准陀螺仪</button>
    <label for="sensitivity">体感灵敏度</label><select id="sensitivity"><option value="0.5">低</option><option value="1" selected>正常</option><option value="1.5">高</option><option value="2">很高</option></select>
  </div>
  <p id="motion-status" role="status"><small>手机传感器需要浏览器信任的 HTTPS。</small></p>
  <div class="row"><a id="https" hidden>打开 HTTPS 手柄</a><a id="trust" href="/trust.cer" hidden>下载本机证书</a><button id="mode" type="button" disabled>切换 USB 模式</button></div>
</details>
</main><script src="/locale.js"></script><script src="/gamepad.js"></script></body></html>)PAD";
