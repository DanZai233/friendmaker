const directions = { L: [-1, 0], R: [1, 0], U: [0, -1], D: [0, 1] };

export function* drawingFrames(commands, playback) {
  const { width, height, brushSetupEnd, durations } = playback;
  const colors = new Map(playback.colors);
  const centerX = Math.floor(width / 2);
  const centerY = Math.floor(height / 2);
  let x = centerX;
  let y = centerY;
  let color = "#000000";
  let recentering = false;
  let stage = "设置笔刷";
  const frame = (duration, paint = false) => ({ x, y, color, stage, duration, paint });

  for (const [index, line] of commands.entries()) {
    const duration = durations[index];
    if (index < brushSetupEnd) {
      yield frame(duration);
      continue;
    }
    if (colors.get(index)) color = colors.get(index);
    const [op, first, second, stride] = line.split(" ");

    if (op === "PC" || op === "BC" || op === "C") {
      stage = op === "C" ? "换色" : "配置色盘";
    } else if (op === "P") {
      stage = "点画";
      yield frame(duration, true);
      continue;
    } else if (op === "DRAG") {
      stage = "按住画笔";
      const stepDuration = duration / (first.length + 1);
      yield frame(stepDuration, true);
      for (const key of first) {
        const [dx, dy] = directions[key];
        x += dx;
        y += dy;
        yield frame(stepDuration, true);
      }
      continue;
    } else if (op === "M" || op === "L") {
      stage = op === "M" ? "移动光标" : "绘制线段";
      const dx = Number(first);
      const dy = Number(second);
      const steps = Math.abs(dx) + Math.abs(dy);
      const spacing = Number(stride) > 1 && steps % Number(stride) === 0 ? Number(stride) : 1;
      const stepDuration = duration / Math.max(1, steps + (op === "L" ? 1 : 0));
      if (op === "L") yield frame(stepDuration, true);
      for (let step = 1; step <= steps; step += 1) {
        if (step <= Math.abs(dx)) x += Math.sign(dx);
        else y += Math.sign(dy);
        yield frame(stepDuration, op === "L" && step % spacing === 0);
      }
      continue;
    } else if (op === "H") {
      stage = "移动光标";
      x = 0;
      y = 0;
    } else if (op === "STICK") {
      stage = "重新定位";
      recentering = true;
      if (first === "-1") x = 0;
      if (second === "-1") y = 0;
    } else if (op === "BTN" && first === "A" && recentering) {
      x = centerX;
      y = centerY;
      recentering = false;
    }
    yield frame(duration);
  }
}

export function showDrawingPlayback(commands, playback, translate = (text) => text) {
  const dialog = document.createElement("dialog");
  dialog.className = "drawing-playback";
  dialog.innerHTML = `
    <header><h2>绘画模拟</h2><form method="dialog"><button>关闭</button></form></header>
    <div class="playback-canvas">
      <canvas aria-label="模拟绘画画布"></canvas>
      <span class="playback-cursor" aria-hidden="true"></span>
    </div>
    <div class="playback-controls">
      <button type="button" data-play>暂停</button>
      <button type="button" data-restart>重播</button>
      <label>倍速 <select><option value="1">1×</option><option value="10">10×</option>
        <option value="30" selected>30×</option><option value="60">60×</option>
        <option value="120">120×</option><option value="300">300×</option></select></label>
    </div>
    <progress value="0" max="1" aria-label="模拟进度"></progress>
    <p><span data-stage></span> <span data-time></span></p>`;

  const canvas = dialog.querySelector("canvas");
  const cursor = dialog.querySelector(".playback-cursor");
  const play = dialog.querySelector("[data-play]");
  const restart = dialog.querySelector("[data-restart]");
  const speed = dialog.querySelector("select");
  const progress = dialog.querySelector("progress");
  const stage = dialog.querySelector("[data-stage]");
  const time = dialog.querySelector("[data-time]");
  const { width, height, brushSize, durations } = playback;
  dialog.querySelector(".playback-canvas").style.width = `min(100%, ${width * 2}px, ${width / height * 60}vh)`;
  const total = durations.reduce((sum, duration) => sum + duration, 0);
  canvas.width = width;
  canvas.height = height;
  const context = canvas.getContext("2d");
  const halfBrush = Math.floor(brushSize / 2);
  let frames;
  let next;
  let frameTime;
  let elapsed;
  let lastTick;
  let requestId = 0;
  let running = false;

  function formatTime(ms) {
    const seconds = Math.floor(ms / 1000);
    return `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, "0")}`;
  }

  function setRunning(value) {
    running = value;
    play.textContent = translate(value ? "暂停" : "播放");
    cancelAnimationFrame(requestId);
    if (running) {
      lastTick = performance.now();
      requestId = requestAnimationFrame(tick);
    }
  }

  function tick(now) {
    elapsed = Math.min(total, elapsed + (now - lastTick) * Number(speed.value));
    lastTick = now;
    let current;
    while (!next.done && frameTime <= elapsed + 0.001) {
      const frame = next.value;
      if (frame.paint) {
        context.fillStyle = frame.color;
        context.fillRect(frame.x - halfBrush, frame.y - halfBrush, brushSize, brushSize);
      }
      current = frame;
      next = frames.next();
      frameTime += next.value?.duration ?? 0;
    }
    if (current) {
      stage.textContent = translate(current.stage);
      cursor.style.left = `${(current.x + 0.5) / width * 100}%`;
      cursor.style.top = `${(current.y + 0.5) / height * 100}%`;
    }
    progress.value = total ? elapsed / total : 1;
    time.textContent = `${formatTime(elapsed)} / ${formatTime(total)}`;
    if (next.done) {
      setRunning(false);
      stage.textContent = translate("已完成");
      cursor.hidden = true;
    } else if (running) {
      requestId = requestAnimationFrame(tick);
    }
  }

  function start() {
    context.clearRect(0, 0, width, height);
    cursor.hidden = false;
    cursor.style.left = "50%";
    cursor.style.top = "50%";
    frames = drawingFrames(commands, playback);
    next = frames.next();
    frameTime = next.value?.duration ?? 0;
    elapsed = 0;
    progress.value = 0;
    stage.textContent = translate("设置笔刷");
    time.textContent = `0:00 / ${formatTime(total)}`;
    setRunning(true);
  }

  play.onclick = () => next.done ? start() : setRunning(!running);
  restart.onclick = start;
  dialog.onclose = () => {
    cancelAnimationFrame(requestId);
    dialog.remove();
  };
  document.body.append(dialog);
  dialog.showModal();
  start();
}
