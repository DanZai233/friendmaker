import assert from "node:assert/strict";
import test from "node:test";
import { CANVAS_SIZE, generateDrawing } from "../src/app/mobileDrawPlan.js";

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
