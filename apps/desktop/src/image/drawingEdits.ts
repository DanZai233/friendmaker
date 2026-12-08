import { createBrushGrid } from "../brushGrid.js";
import type { DrawingProfile, PixelMap } from "../types.js";
import { isDrawingMaskCellEnabled, type DrawingMaskCoverageMap } from "./drawingMask.js";

export type DrawingEdit = [offset: number, color: string | null];

export function buildDrawingDraft(
  pixelMap: PixelMap,
  profile: DrawingProfile,
  mask: DrawingMaskCoverageMap | null,
) {
  const { gridWidth: width, gridHeight: height } = createBrushGrid(profile);
  const cells = pixelMap.flatMap((row) => row.map((pixel) => {
    if (pixel.alpha <= 0 || pixel.colorIndex < 0) return null;
    if (profile.colorMode === "mono" && pixel.colorIndex !== profile.startColorIndex) return null;
    return pixel.colorHex.toLowerCase();
  }));
  const locked = mask
    ? cells.flatMap((_, offset) => isDrawingMaskCellEnabled(mask, {
      x: offset % width, y: Math.floor(offset / width),
    }) ? [] : [offset])
    : [];
  return {
    width,
    height,
    cells,
    locked,
    mode: profile.colorMode,
    paintColors: profile.colorMode === "mono"
      ? [profile.palette[profile.startColorIndex] ?? "#000000"]
      : profile.colorMode === "official" ? profile.palette : [],
  };
}

export function applyDrawingEdits(
  pixelMap: PixelMap,
  profile: DrawingProfile,
  mask: DrawingMaskCoverageMap | null,
  input: unknown,
): void {
  if (input === undefined) return;
  const { gridWidth: width, gridHeight: height } = createBrushGrid(profile);
  if (!Array.isArray(input) || input.length > width * height) {
    throw new Error("图纸编辑数据超出画布范围。");
  }
  const indexes = new Map<string, number>();
  let nextColorIndex = 0;
  if (profile.colorMode === "mono") {
    const color = profile.palette[profile.startColorIndex] ?? "#000000";
    indexes.set(color.toLowerCase(), profile.startColorIndex);
  } else if (profile.colorMode === "official") {
    profile.palette.forEach((color, index) => indexes.set(color.toLowerCase(), index));
  } else {
    for (const pixel of pixelMap.flat()) {
      if (pixel.alpha <= 0 || pixel.colorIndex < 0) continue;
      indexes.set(pixel.colorHex.toLowerCase(), pixel.colorIndex);
      nextColorIndex = Math.max(nextColorIndex, pixel.colorIndex + 1);
    }
  }

  for (const edit of input) {
    if (!Array.isArray(edit) || edit.length !== 2) throw new Error("图纸编辑格式无效。");
    const [offset, value] = edit as [unknown, unknown];
    if (typeof offset !== "number" || !Number.isInteger(offset) || offset < 0 || offset >= width * height) {
      throw new Error("图纸编辑位置超出画布范围。");
    }
    const x = offset % width;
    const y = Math.floor(offset / width);
    if (!isDrawingMaskCellEnabled(mask, { x, y })) continue;
    const pixel = pixelMap[y]?.[x];
    if (!pixel) throw new Error("图纸网格不完整。");
    if (value === null) {
      pixel.alpha = 0;
      pixel.colorIndex = -1;
      continue;
    }
    if (typeof value !== "string" || !/^#[0-9a-f]{6}$/iu.test(value)) {
      throw new Error("图纸颜色无效。");
    }
    const color = value.toLowerCase();
    let index = indexes.get(color);
    if (index === undefined) {
      if (profile.colorMode !== "palette") throw new Error("请使用当前绘制模式支持的颜色。");
      index = nextColorIndex++;
      indexes.set(color, index);
    }
    pixel.alpha = 255;
    pixel.colorIndex = index;
    pixel.colorHex = color;
  }
  if (profile.colorMode === "palette" &&
      new Set(pixelMap.flat().filter((pixel) => pixel.alpha > 0).map((pixel) => pixel.colorIndex)).size > 128) {
    throw new Error("自定义图纸最多支持 128 种颜色。");
  }
}
