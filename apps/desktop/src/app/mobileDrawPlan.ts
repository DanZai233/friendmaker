import { createBrushGrid, gridCellBounds } from "../brushGrid.js";
import { DEFAULT_OFFICIAL_PALETTE, DEFAULT_PALETTE, DEFAULT_PROFILE } from "../config/defaultProfile.js";
import { pixelizeRaster } from "../image/pixelizeRaster.js";
import { removeBorderBackground } from "../image/removeBackground.js";
import { estimateRuntimeMs, generateScanlinePlan } from "../path/scanline.js";
import { serializeCommands } from "../protocol/serializer.js";
import type { BrushSize, ColorMode, DrawingProfile, RasterData } from "../types.js";

export const CANVAS_SIZE = DEFAULT_PROFILE.canvasWidth;

export function generateDrawing(
  pixels: Uint8ClampedArray,
  options: { mode: ColorMode; colors: number; brushSize: BrushSize; removeBackground: boolean },
) {
  const profile: DrawingProfile = {
    ...DEFAULT_PROFILE,
    colorMode: options.mode,
    colorCount: options.mode === "mono" ? 2 : options.colors,
    brushSize: options.brushSize,
    palette: options.mode === "official"
      ? DEFAULT_OFFICIAL_PALETTE
      : DEFAULT_PALETTE.slice(0, options.mode === "mono" ? 2 : options.colors),
  };
  const raster: RasterData = { width: CANVAS_SIZE, height: CANVAS_SIZE, channels: 4, data: pixels };
  if (pixels.length !== raster.width * raster.height * raster.channels) {
    throw new Error("图片尺寸无效。");
  }

  const { pixelMap } = pixelizeRaster(options.removeBackground ? removeBorderBackground(raster) : raster, profile);
  const grid = createBrushGrid(profile);
  const preview = pixelMap.flatMap((row) => row
    .filter((pixel) => pixel.alpha > 0 && pixel.colorIndex >= 0 &&
      (profile.colorMode !== "mono" || pixel.colorIndex === profile.startColorIndex))
    .map((pixel) => ({ ...gridCellBounds(grid, pixel), color: pixel.colorHex })));
  if (!preview.length) {
    throw new Error("没有可绘制的像素。可关闭去背景，或换一种配色。");
  }
  const { commands } = generateScanlinePlan(pixelMap, profile);
  return {
    script: serializeCommands(commands).join("\n") + "\n",
    commands: commands.length,
    colorCount: new Set(preview.map((cell) => cell.color)).size,
    estimatedRuntimeMs: estimateRuntimeMs(commands, profile),
    preview,
  };
}
