import assert from "node:assert/strict";
import test from "node:test";
import { CANVAS_SIZE, generateDrawing } from "../src/app/mobileDrawPlan.js";
import { drawingFrames } from "../src/web/static/drawingPlayback.js";
import { findNeighborReplacements } from "../src/web/static/drawingEditor.js";

function sample() {
  const rgba = new Uint8ClampedArray(CANVAS_SIZE * CANVAS_SIZE * 4);
  for (let y = 120; y < 136; y++) {
    for (let x = 120; x < 136; x++) {
      rgba.set(x < 128 ? [0, 0, 0, 255] : [210, 30, 20, 255], (y * CANVAS_SIZE + x) * 4);
    }
  }
  return rgba;
}

test("mobile raster generation produces offline scripts and a centered preview in every color mode", () => {
  for (const mode of ["mono", "official", "palette"] as const) {
    const result = generateDrawing(sample(), { mode, colors: 8, brushSize: 3, removeBackground: false });
    assert.match(result.script, /^CFG INPUT \d+ \d+ \d+\n/);
    assert.match(result.script, /\nE\n$/);
    assert.ok(result.estimatedRuntimeMs > 0);
    assert.ok(result.preview.length);
    assert.ok(result.preview.every((cell) => cell.x >= 117 && cell.x < 139 && cell.width === 3));
    assert.equal(result.colorCount, mode === "mono" ? 1 : 2);
  }
});

test("mobile raster generation rejects an image with no drawable pixels", () => {
  const rgba = new Uint8ClampedArray(CANVAS_SIZE * CANVAS_SIZE * 4);
  assert.throws(() => generateDrawing(rgba, {
    mode: "mono",
    colors: 2,
    brushSize: 3,
    removeBackground: false,
  }), /没有可绘制的像素/);
});

test("continuous strokes turn inside connected areas and replay the same colors as the still preview", () => {
  const options = { mode: "official", colors: 8, brushSize: 3, removeBackground: false } as const;
  const normal = generateDrawing(sample(), options);
  const continuous = generateDrawing(sample(), { ...options, continuousStroke: true });
  const strokes = continuous.scriptLines.filter((line) => line.startsWith("DRAG "));
  assert.ok(strokes.some((line) => /[LR]/u.test(line.slice(5)) && /[UD]/u.test(line.slice(5))));
  assert.ok(strokes.every((line) => /^DRAG [LRUD]{1,60}$/u.test(line)));
  assert.ok(continuous.estimatedRuntimeMs < normal.estimatedRuntimeMs);

  const expected = new Map<number, string>();
  for (const { x, y, width, height, color } of continuous.preview) {
    for (let row = y; row < y + height; row += 1) {
      for (let column = x; column < x + width; column += 1) {
        expected.set(row * CANVAS_SIZE + column, color);
      }
    }
  }

  for (const plan of [normal, continuous]) {
    const replayed = new Map<number, string>();
    let duration = 0;
    for (const frame of drawingFrames(plan.scriptLines, plan.playback)) {
      duration += frame.duration;
      if (!frame.paint) continue;
      for (let row = frame.y - 1; row <= frame.y + 1; row += 1) {
        for (let column = frame.x - 1; column <= frame.x + 1; column += 1) {
          replayed.set(row * CANVAS_SIZE + column, frame.color);
        }
      }
    }
    assert.deepEqual(replayed, expected);
    assert.ok(Math.abs(duration - plan.estimatedRuntimeMs) < 1);
  }
});

test("S3 speed changes preserve setup and palette timing while shortening the drawing playback", () => {
  const options = { mode: "official", colors: 8, brushSize: 3, removeBackground: false, continuousStroke: true } as const;
  const stable = generateDrawing(sample(), options);
  const fast = generateDrawing(sample(), { ...options, drawingSpeed: "fast" });
  const turbo = generateDrawing(sample(), { ...options, drawingSpeed: "turbo" });
  assert.equal(fast.script, stable.script);
  assert.equal(turbo.script, stable.script);
  assert.deepEqual(fast.playback.durations.slice(0, stable.playback.brushSetupEnd),
    stable.playback.durations.slice(0, stable.playback.brushSetupEnd));
  for (const [index, command] of stable.scriptLines.entries()) {
    if (/^(?:BC |C |BTN |W )/u.test(command)) {
      assert.equal(fast.playback.durations[index], stable.playback.durations[index], command);
      assert.equal(turbo.playback.durations[index], stable.playback.durations[index], command);
    }
  }
  assert.ok(fast.estimatedRuntimeMs < stable.estimatedRuntimeMs);
  assert.ok(turbo.estimatedRuntimeMs < fast.estimatedRuntimeMs);
  const dragIndex = stable.scriptLines.findIndex((line) => line.startsWith("DRAG "));
  assert.ok(dragIndex >= 0);
  const pulses = stable.scriptLines[dragIndex]!.slice(5).length + 1;
  assert.equal(stable.playback.durations[dragIndex], pulses * 110);
  assert.equal(fast.playback.durations[dragIndex], pulses * 70);
  assert.equal(turbo.playback.durations[dragIndex], pulses * 50);
});

test("S3 fast drawing leaves custom palette setup timing intact", () => {
  const options = { mode: "palette", colors: 8, brushSize: 3, removeBackground: false } as const;
  const stable = generateDrawing(sample(), options);
  const turbo = generateDrawing(sample(), { ...options, drawingSpeed: "turbo" });
  const indexes = stable.scriptLines.flatMap((command, index) => command.startsWith("PC ") ? [index] : []);
  assert.ok(indexes.length);
  for (const index of indexes) assert.equal(turbo.playback.durations[index], stable.playback.durations[index]);
});

test("low color counts merge similar fills while preserving small areas of contrasting color", () => {
  const rgba = new Uint8ClampedArray(CANVAS_SIZE * CANVAS_SIZE * 4);
  for (let x = 120; x < 138; x += 1) {
    rgba.set(x < 129 ? [255, 255, 255, 255] : [241, 239, 248, 255], (128 * CANVAS_SIZE + x) * 4);
  }
  rgba.set([0, 0, 0, 255], (128 * CANVAS_SIZE + 138) * 4);
  const result = generateDrawing(rgba, { mode: "official", colors: 4, brushSize: 1, removeBackground: false });
  assert.equal(result.colorCount, 2);
  assert.ok(result.preview.some((cell) => cell.x === 138 && cell.color === "#000000"));
  assert.ok(!result.preview.some((cell) => cell.x === 139));
});

test("separate specks of the same color can each take their own surrounding color", () => {
  const noise = "#aaaaaa";
  const pink = "#e29691";
  const black = "#000000";
  const cells = [
    pink, pink, null, black, black,
    pink, noise, null, noise, black,
    pink, pink, null, black, black,
    null, null, null, null, null,
    null, null, noise, null, null,
  ];
  assert.deepEqual(findNeighborReplacements(cells, 5, noise), [[6, pink], [8, black]]);
});

test("applied cell edits are retained in the draft and change the generated offline script", () => {
  const cells = sample();
  const options = { mode: "official", colors: 8, brushSize: 1, removeBackground: false } as const;
  const original = generateDrawing(cells, options);
  const deleted = 120 * CANVAS_SIZE + 120;
  const painted = 119 * CANVAS_SIZE + 119;
  const overwritten = 120 * CANVAS_SIZE + 128;
  const color = "#6527c2";
  const edited = generateDrawing(cells, { ...options, edits: [[deleted, null], [painted, color], [overwritten, color]] });
  assert.equal(original.drawingDraft.cells[deleted], "#000000");
  assert.equal(edited.drawingDraft.cells[deleted], null);
  assert.equal(edited.drawingDraft.cells[painted], color);
  assert.equal(edited.drawingDraft.cells[overwritten], color);
  assert.ok(edited.preview.some((cell) => cell.x === 119 && cell.y === 119 && cell.color === color));
  assert.ok(!edited.preview.some((cell) => cell.x === 120 && cell.y === 120));
  assert.ok(edited.scriptLines.some((line) => /^BC \d+ 3 1$/u.test(line)));
});
