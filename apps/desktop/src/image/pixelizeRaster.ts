import { createBrushGrid } from "../brushGrid.js";
import type { DrawingProfile, PixelMap, PixelizationResult, RasterData, RgbColor } from "../types.js";
import { colorDistanceSquared, parseHexColor } from "../utils/colors.js";
import { isDrawingMaskCellEnabled, type DrawingMaskCoverageMap } from "./drawingMask.js";
import { quantizePixels } from "./quantize.js";
import { applyDrawingEdits } from "./drawingEdits.js";

interface PixelColorUsage {
  colorIndex: number;
  colorHex: string;
  rgb: RgbColor;
  count: number;
}

function collapsePixelMapForBrush(
  pixelMap: PixelizationResult["pixelMap"],
  profile: DrawingProfile,
  drawingMaskCoverageMap: DrawingMaskCoverageMap | null,
): PixelizationResult["pixelMap"] {
  const grid = createBrushGrid(profile);
  const collapsed: PixelizationResult["pixelMap"] = [];

  for (let logicalY = 0; logicalY < grid.gridHeight; logicalY += 1) {
    const row = [];
    const originY = grid.originY + logicalY * grid.brushSize;

    for (let logicalX = 0; logicalX < grid.gridWidth; logicalX += 1) {
      if (!isDrawingMaskCellEnabled(drawingMaskCoverageMap, { x: logicalX, y: logicalY })) {
        row.push({
          x: logicalX,
          y: logicalY,
          colorIndex: -1,
          colorHex: "#ffffff",
          alpha: 0,
        });
        continue;
      }

      const originX = grid.originX + logicalX * grid.brushSize;
      const colorCounts = new Map<
        number,
        {
          count: number;
          colorHex: string;
        }
      >();

      let fallbackPixel:
        | {
            colorIndex: number;
            colorHex: string;
          }
        | null = null;

      for (let dy = 0; dy < grid.brushSize; dy += 1) {
        const y = originY + dy;

        if (y >= pixelMap.length) {
          break;
        }

        const sourceRow = pixelMap[y];

        if (!sourceRow) {
          continue;
        }

        for (let dx = 0; dx < grid.brushSize; dx += 1) {
          const x = originX + dx;

          if (x >= sourceRow.length) {
            break;
          }

          const pixel = sourceRow[x];

          if (!pixel || pixel.alpha <= 0 || pixel.colorIndex < 0) {
            continue;
          }

          if (!fallbackPixel) {
            fallbackPixel = {
              colorIndex: pixel.colorIndex,
              colorHex: pixel.colorHex,
            };
          }

          const existing = colorCounts.get(pixel.colorIndex);

          if (existing) {
            existing.count += 1;
          } else {
            colorCounts.set(pixel.colorIndex, {
              count: 1,
              colorHex: pixel.colorHex,
            });
          }
        }
      }

      if (colorCounts.size === 0) {
        row.push({
          x: logicalX,
          y: logicalY,
          colorIndex: -1,
          colorHex: "#ffffff",
          alpha: 0,
        });
        continue;
      }

      let selectedColorIndex = fallbackPixel?.colorIndex ?? 0;
      let selectedColorHex = fallbackPixel?.colorHex ?? "#000000";
      let selectedCount = -1;

      for (const [colorIndex, info] of colorCounts.entries()) {
        if (info.count > selectedCount) {
          selectedColorIndex = colorIndex;
          selectedColorHex = info.colorHex;
          selectedCount = info.count;
        }
      }

      row.push({
        x: logicalX,
        y: logicalY,
        colorIndex: selectedColorIndex,
        colorHex: selectedColorHex,
        alpha: 255,
      });
    }

    collapsed.push(row);
  }

  return collapsed;
}

function findNearestPixelColorUsage(
  rgb: RgbColor,
  usages: PixelColorUsage[],
): PixelColorUsage | undefined {
  let nearestUsage = usages[0];
  let nearestDistance = Number.POSITIVE_INFINITY;

  for (const usage of usages) {
    const distance = colorDistanceSquared(rgb, usage.rgb);

    if (distance < nearestDistance) {
      nearestDistance = distance;
      nearestUsage = usage;
    }
  }

  return nearestUsage;
}

function limitPixelMapColors(pixelMap: PixelMap, colorCount: number): PixelMap {
  if (colorCount <= 0) {
    return pixelMap;
  }

  const colorUsageByIndex = new Map<number, PixelColorUsage>();

  for (const row of pixelMap) {
    for (const pixel of row) {
      if (pixel.alpha <= 0 || pixel.colorIndex < 0) {
        continue;
      }

      const existing = colorUsageByIndex.get(pixel.colorIndex);

      if (existing) {
        existing.count += 1;
        continue;
      }

      colorUsageByIndex.set(pixel.colorIndex, {
        colorIndex: pixel.colorIndex,
        colorHex: pixel.colorHex,
        rgb: parseHexColor(pixel.colorHex),
        count: 1,
      });
    }
  }

  const usages = Array.from(colorUsageByIndex.values())
    .sort((left, right) => right.count - left.count || left.colorIndex - right.colorIndex);
  const selectedUsages: PixelColorUsage[] = [];
  const minimumDistanceSquared = colorCount <= 9 ? 24 ** 2 : 0;
  const remaining = usages.map((usage) => ({ usage, distance: Number.POSITIVE_INFINITY }));

  while (remaining.length && selectedUsages.length < colorCount) {
    // A small high-contrast feature can contribute more than another shade of a large fill.
    let best = 0;
    let bestScore = -1;
    for (const [index, entry] of remaining.entries()) {
      if (entry.distance <= minimumDistanceSquared) continue;
      const score = Math.sqrt(entry.usage.count) * entry.distance;
      if (score > bestScore) {
        best = index;
        bestScore = score;
      }
    }
    if (bestScore < 0) break;
    const selected = remaining[best]!.usage;
    remaining.splice(best, 1);
    selectedUsages.push(selected);
    for (const entry of remaining) {
      entry.distance = Math.min(entry.distance, colorDistanceSquared(entry.usage.rgb, selected.rgb));
    }
  }

  const replacements = new Map(remaining.map(({ usage }) => [
    usage.colorIndex, findNearestPixelColorUsage(usage.rgb, selectedUsages),
  ]));
  if (!replacements.size) return pixelMap;

  return pixelMap.map((row) =>
    row.map((pixel) => {
      if (pixel.alpha <= 0) return pixel;
      const nearestUsage = replacements.get(pixel.colorIndex);

      if (!nearestUsage) {
        return pixel;
      }

      return {
        ...pixel,
        colorIndex: nearestUsage.colorIndex,
        colorHex: nearestUsage.colorHex,
      };
    }),
  );
}

export function pixelizeRaster(
  image: RasterData,
  profile: DrawingProfile,
  drawingMaskCoverageMap: DrawingMaskCoverageMap | null = null,
  edits?: unknown,
): PixelizationResult {
  const fullPixelMap = quantizePixels(image, {
    colorMode: profile.colorMode,
    colorCount: profile.colorCount,
    monoThreshold: profile.monoThreshold,
    palette: profile.palette,
  });
  const collapsedPixelMap = collapsePixelMapForBrush(fullPixelMap, profile, drawingMaskCoverageMap);
  const pixelMap =
    profile.colorMode === "mono"
      ? collapsedPixelMap
      : limitPixelMapColors(collapsedPixelMap, profile.colorCount);
  applyDrawingEdits(pixelMap, profile, drawingMaskCoverageMap, edits);

  const usedColorIndexes = Array.from(
    new Set(
      pixelMap.flatMap((row) =>
        row.filter((pixel) => pixel.alpha > 0 && pixel.colorIndex >= 0).map((pixel) => pixel.colorIndex),
      ),
    ),
  ).sort((a, b) => a - b);

  return {
    pixelMap,
    usedColorIndexes,
  };
}
