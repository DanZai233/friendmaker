function adjacent(index, width, size) {
  const x = index % width;
  const result = [];
  if (x > 0) result.push(index - 1);
  if (x < width - 1) result.push(index + 1);
  if (index >= width) result.push(index - width);
  if (index + width < size) result.push(index + width);
  return result;
}

function regionAt(cells, width, start, seen = new Set(), locked = new Set()) {
  if (locked.has(start)) return [];
  const color = cells[start];
  const region = [start];
  seen.add(start);
  for (const index of region) {
    for (const neighbor of adjacent(index, width, cells.length)) {
      if (seen.has(neighbor) || locked.has(neighbor) || cells[neighbor] !== color) continue;
      region.push(neighbor);
      seen.add(neighbor);
    }
  }
  return region;
}

function countColors(cells) {
  const counts = new Map();
  for (const color of cells) {
    if (color) counts.set(color, (counts.get(color) ?? 0) + 1);
  }
  return [...counts].sort((a, b) => a[1] - b[1] || a[0].localeCompare(b[0]));
}

function rgb(color) {
  const value = Number.parseInt(color.slice(1), 16);
  return [value >> 16, (value >> 8) & 255, value & 255];
}

export function findNeighborReplacements(cells, width, source, locked = new Set()) {
  const visited = new Set();
  const changes = [];
  const sourceRgb = rgb(source);
  for (const [index, color] of cells.entries()) {
    if (color !== source || visited.has(index)) continue;
    const region = regionAt(cells, width, index, visited, locked);
    const border = new Map();
    for (const cell of region) {
      for (const neighbor of adjacent(cell, width, cells.length)) {
        const color = cells[neighbor];
        if (!color || color === source || locked.has(neighbor)) continue;
        border.set(color, (border.get(color) ?? 0) + 1);
      }
    }
    const distance = (color) => rgb(color).reduce((sum, channel, i) => sum + (channel - sourceRgb[i]) ** 2, 0);
    const best = [...border].sort((a, b) => b[1] - a[1] || distance(a[0]) - distance(b[0]))[0]?.[0];
    if (best) for (const cell of region) changes.push([cell, best]);
  }
  return changes;
}

export function showDrawingEditor(draft, onApply, translate = (text) => text) {
  const { width, height, locked: lockedCells, mode, paintColors } = draft;
  const cells = [...draft.cells];
  const locked = new Set(lockedCells);
  const dialog = document.createElement("dialog");
  dialog.className = "drawing-editor";
  dialog.innerHTML = `
    <header><h2>编辑图纸</h2><button type="button" data-cancel>取消</button></header>
    <div class="editor-layout">
      <div class="editor-workspace">
        <div class="editor-tools">
          <button type="button" data-tool="pencil" aria-pressed="true">画笔</button>
          <button type="button" data-tool="eraser" aria-pressed="false">橡皮</button>
          <button type="button" data-tool="picker" aria-pressed="false">吸色</button>
          <button type="button" data-tool="fill" aria-pressed="false">填色</button>
          <button type="button" data-tool="pan" aria-pressed="false">平移</button>
        </div>
        <div class="editor-tools">
          <button type="button" data-undo>撤销</button><button type="button" data-redo>重做</button>
          <label>缩放 <select data-zoom><option value="1">1×</option><option value="2">2×</option><option value="4">4×</option></select></label>
          <label>当前画笔 <input type="color" data-color></label>
          <label data-palette-label>游戏色盘 <select data-palette></select></label>
        </div>
        <div class="editor-viewport"><canvas aria-label="图纸像素编辑画布"></canvas></div>
      </div>
      <aside>
        <h3>图纸用色</h3>
        <p class="editor-note">按用量从少到多排列。点击颜色即可定位，也可用作画笔。</p>
        <label><input type="checkbox" data-rare> 只看少量色</label>
        <label><input type="checkbox" data-highlight checked> 高亮选中色</label>
        <div class="editor-colors" data-colors></div>
        <div class="editor-replace">
          <label>替换选中色 <select data-replacement></select></label>
          <button type="button" data-replace>替换全部同色</button>
          <button type="button" data-neighbor>按各处邻近颜色替换</button>
        </div>
      </aside>
    </div>
    <footer><p data-message role="status"></p><button type="button" data-apply>应用并生成脚本</button></footer>`;
  const find = (selector) => dialog.querySelector(selector);
  const canvas = find("canvas");
  const viewport = find(".editor-viewport");
  const picker = find("[data-color]");
  const palette = find("[data-palette]");
  const colorList = find("[data-colors]");
  const replacement = find("[data-replacement]");
  const undo = find("[data-undo]");
  const redo = find("[data-redo]");
  const highlight = find("[data-highlight]");
  const rare = find("[data-rare]");
  const apply = find("[data-apply]");
  const message = find("[data-message]");
  const layout = find(".editor-layout");
  const tools = [...dialog.querySelectorAll("[data-tool]")];
  const history = [];
  const future = [];
  let tool = "pencil";
  let selected = countColors(cells)[0]?.[0] ?? null;
  let color = selected ?? paintColors[0] ?? "#000000";
  let transaction;
  let lastCell;
  let lastPointer;
  let frame;
  let applying = false;

  canvas.width = width;
  canvas.height = height;
  const context = canvas.getContext("2d");
  const image = context.createImageData(width, height);
  const rgbCache = new Map();
  const brushColor = (value) => {
    color = value;
    picker.value = color;
    if (mode === "official") palette.value = color;
  };

  function renderCanvas() {
    const showHighlight = highlight.checked && selected && cells.includes(selected);
    for (const [index, value] of cells.entries()) {
      const offset = index * 4;
      if (!value) {
        image.data[offset + 3] = 0;
        continue;
      }
      if (!rgbCache.has(value)) rgbCache.set(value, rgb(value));
      const [r, g, b] = rgbCache.get(value);
      const marked = showHighlight && value === selected;
      image.data[offset] = marked ? 255 : r;
      image.data[offset + 1] = marked ? 72 : g;
      image.data[offset + 2] = marked ? 26 : b;
      image.data[offset + 3] = showHighlight && !marked ? 85 : 255;
    }
    context.putImageData(image, 0, 0);
  }

  function renderPalette() {
    const entries = countColors(cells);
    const total = entries.reduce((sum, [, count]) => sum + count, 0);
    const rareLimit = Math.max(3, Math.floor(total * 0.005));
    const shown = rare.checked ? entries.filter(([, count]) => count <= rareLimit) : entries;
    colorList.replaceChildren();
    if (!shown.length) colorList.textContent = translate("没有符合条件的颜色。");
    for (const [value, count] of shown) {
      const button = document.createElement("button");
      const swatch = document.createElement("span");
      swatch.className = "editor-swatch";
      swatch.style.backgroundColor = value;
      button.type = "button";
      button.setAttribute("aria-pressed", String(value === selected));
      button.append(swatch, `${value.toUpperCase()} · ${count} ${translate("格")}`);
      button.onclick = () => {
        selected = value;
        brushColor(value);
        renderPalette();
        renderCanvas();
        colorList.querySelector('[aria-pressed="true"]')?.focus({ preventScroll: true });
      };
      colorList.append(button);
    }
    const previous = replacement.value;
    replacement.replaceChildren(new Option(translate("透明"), ""));
    for (const [value] of entries) {
      if (value !== selected) replacement.add(new Option(value.toUpperCase(), value));
    }
    if (color !== selected && !entries.some(([value]) => value === color)) {
      replacement.add(new Option(color.toUpperCase(), color));
    }
    if (Array.from(replacement.options).some((option) => option.value === previous)) replacement.value = previous;
    const exists = entries.some(([value]) => value === selected);
    find("[data-replace]").disabled = !exists;
    find("[data-neighbor]").disabled = !exists;
    undo.disabled = !history.length;
    redo.disabled = !future.length;
  }

  function setCell(index, value) {
    if (locked.has(index) || cells[index] === value) return;
    if (!transaction.has(index)) transaction.set(index, cells[index]);
    cells[index] = value;
  }

  function finish() {
    if (!transaction) return;
    const changes = [...transaction].filter(([index, previous]) => cells[index] !== previous)
      .map(([index, previous]) => [index, previous, cells[index]]);
    transaction = undefined;
    if (changes.length) {
      history.push(changes);
      if (history.length > 35) history.shift();
      future.length = 0;
    }
    renderPalette();
    renderCanvas();
  }

  function drawSegment(from, to, value) {
    let x = from % width;
    let y = Math.floor(from / width);
    const endX = to % width;
    const endY = Math.floor(to / width);
    const dx = Math.abs(endX - x);
    const dy = -Math.abs(endY - y);
    let error = dx + dy;
    for (;;) {
      setCell(y * width + x, value);
      if (x === endX && y === endY) break;
      const doubled = error * 2;
      if (doubled >= dy) { error += dy; x += Math.sign(endX - x); }
      if (doubled <= dx) { error += dx; y += Math.sign(endY - y); }
    }
  }

  function cellAt(event) {
    const rect = canvas.getBoundingClientRect();
    const x = Math.floor((event.clientX - rect.left) * width / rect.width);
    const y = Math.floor((event.clientY - rect.top) * height / rect.height);
    return y >= 0 && y < height && x >= 0 && x < width ? y * width + x : null;
  }

  function selectTool(value) {
    tool = value;
    for (const button of tools) button.setAttribute("aria-pressed", String(button.dataset.tool === tool));
  }

  canvas.onpointerdown = (event) => {
    if (event.button !== 0 || applying || transaction || lastPointer) return;
    const index = cellAt(event);
    if (index === null) return;
    if (tool === "pan") {
      canvas.setPointerCapture(event.pointerId);
      lastPointer = event;
      return;
    }
    if (tool === "picker") {
      selected = cells[index];
      if (selected) brushColor(selected);
      selectTool(selected ? "pencil" : "eraser");
      renderPalette();
      renderCanvas();
      return;
    }
    transaction = new Map();
    if (tool === "fill") {
      for (const cell of regionAt(cells, width, index, new Set(), locked)) setCell(cell, color);
      finish();
      return;
    }
    canvas.setPointerCapture(event.pointerId);
    lastCell = index;
    setCell(index, tool === "eraser" ? null : color);
    renderCanvas();
  };

  canvas.onpointermove = (event) => {
    if (!canvas.hasPointerCapture(event.pointerId)) return;
    if (lastPointer) {
      viewport.scrollLeft -= event.clientX - lastPointer.clientX;
      viewport.scrollTop -= event.clientY - lastPointer.clientY;
      lastPointer = event;
      return;
    }
    const index = cellAt(event);
    if (!transaction || index === null || index === lastCell) return;
    drawSegment(lastCell, index, tool === "eraser" ? null : color);
    lastCell = index;
    cancelAnimationFrame(frame);
    frame = requestAnimationFrame(renderCanvas);
  };
  canvas.onlostpointercapture = () => { lastPointer = undefined; finish(); };

  function revise(source, destination, valueIndex) {
    if (applying) return;
    const change = source.pop();
    if (!change) return;
    for (const row of change) cells[row[0]] = row[valueIndex];
    destination.push(change);
    renderPalette();
    renderCanvas();
  }
  undo.onclick = () => revise(history, future, 1);
  redo.onclick = () => revise(future, history, 2);
  for (const button of tools) button.onclick = () => selectTool(button.dataset.tool);
  highlight.onchange = renderCanvas;
  rare.onchange = renderPalette;
  find("[data-zoom]").onchange = (event) => { canvas.style.width = `${100 * Number(event.target.value)}%`; };
  picker.onchange = (event) => {
    brushColor(event.target.value);
    renderPalette();
  };
  picker.disabled = mode !== "palette";
  find("[data-palette-label]").hidden = mode !== "official";
  for (const value of paintColors) palette.add(new Option(value.toUpperCase(), value));
  palette.onchange = () => {
    brushColor(palette.value);
    renderPalette();
  };
  brushColor(color);
  find("[data-replace]").onclick = () => {
    transaction = new Map();
    for (const [index, value] of cells.entries()) {
      if (value === selected) setCell(index, replacement.value || null);
    }
    finish();
  };
  find("[data-neighbor]").onclick = () => {
    const changes = findNeighborReplacements(cells, width, selected, locked);
    transaction = new Map();
    for (const [index, value] of changes) setCell(index, value);
    finish();
    message.textContent = changes.length ? "" : translate("这些色块没有相邻的有色格子。");
  };
  find("[data-cancel]").onclick = () => dialog.close();
  dialog.onkeydown = (event) => {
    if (!(event.metaKey || event.ctrlKey) || event.key.toLowerCase() !== "z") return;
    event.preventDefault();
    if (event.shiftKey) redo.click();
    else undo.click();
  };
  dialog.oncancel = (event) => { if (applying) event.preventDefault(); };
  dialog.onclose = () => {
    cancelAnimationFrame(frame);
    dialog.remove();
  };
  apply.onclick = async () => {
    if (applying) return;
    applying = true;
    layout.inert = true;
    apply.disabled = true;
    find("[data-cancel]").disabled = true;
    message.textContent = translate("正在生成脚本…");
    try {
      const edits = cells.flatMap((value, index) => value === draft.cells[index] ? [] : [[index, value]]);
      await onApply(edits);
      dialog.close();
    } catch (error) {
      message.textContent = error.message;
    } finally {
      applying = false;
      layout.inert = false;
      apply.disabled = false;
      find("[data-cancel]").disabled = false;
    }
  };
  document.body.append(dialog);
  dialog.showModal();
  renderPalette();
  renderCanvas();
}
