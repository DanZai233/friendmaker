import type { ImageSource } from "../image/loadImage.js";
import { getUnsupportedBrushShapeMessageForProfile } from "../brushBehavior.js";
import { createBrushGrid, gridCellBounds, isGridCellInBounds } from "../brushGrid.js";
import { pixelizeImage } from "../image/pixelize.js";
import { renderPreviewToBuffer } from "../image/renderPreview.js";
import {
  generateScanlinePlan,
  type PathStrategy,
  type RecenterStats,
  type RecenterStrategy,
} from "../path/scanline.js";
import { serializeCommands } from "../protocol/serializer.js";
import type { DrawCommand } from "../protocol/commands.js";
import type { S3DrawingSpeed } from "../protocol/s3Timing.js";
import type { CanvasBounds, DrawingMask, DrawingProfile, PixelMap, ResumePlan } from "../types.js";
import { buildDrawingPlayback } from "./drawingPlayback.js";
import { buildDrawingDraft } from "../image/drawingEdits.js";
import { createDrawingMaskCoverageMap } from "../image/drawingMask.js";

export interface DrawPlanPathStats {
  lineRunCount: number;
  dragCount: number;
  dotCount: number;
  maxMoveSteps: number;
  longMoveOver50: number;
  longMoveOver100: number;
  longMoveOver200: number;
  recenterCount: number;
  recenterSavedMs: number;
  recenterMacroMs: number;
  recenterThresholdSteps: number;
  recenterCandidates: number;
}

export interface DrawPlan {
  commands: string[];
  resumePlan: ResumePlan;
  pixelMap: PixelMap;
  usedColorIndexes: number[];
  paletteHexes: string[];
  totalPixels: number;
  estimatedRuntimeMs: number;
  previewPng: Buffer;
  imageBounds: CanvasBounds | null;
  pathStats: DrawPlanPathStats;
  playback: ReturnType<typeof buildDrawingPlayback>;
  drawingDraft: ReturnType<typeof buildDrawingDraft>;
}

export async function generateDrawPlan(
  imageSource: ImageSource,
  profile: DrawingProfile,
  previewScale = 12,
  options?: {
    imageScalePercent?: number;
    imageOffsetXPercent?: number;
    imageOffsetYPercent?: number;
    removeBackground?: boolean;
    drawingMask?: DrawingMask | null;
    pathStrategy?: PathStrategy;
    recenterStrategy?: RecenterStrategy;
    continuousStroke?: boolean;
    drawingSpeed?: S3DrawingSpeed;
    edits?: unknown;
  },
): Promise<DrawPlan> {
  const unsupportedBrushShapeMessage = getUnsupportedBrushShapeMessageForProfile(profile);

  if (unsupportedBrushShapeMessage) {
    throw new Error(unsupportedBrushShapeMessage);
  }

  const { pixelMap, usedColorIndexes } = await pixelizeImage(imageSource, profile, options);
  const previewPng = await renderPreviewToBuffer(pixelMap, profile, previewScale);
  const scanlinePlan = generateScanlinePlan(
    pixelMap,
    profile,
    options?.pathStrategy,
    options?.recenterStrategy,
    options?.continuousStroke,
  );
  const drawCommands = scanlinePlan.commands;
  const imageBounds = calculateCanvasBounds(pixelMap, profile);
  const pathStats = calculatePathStats(drawCommands, scanlinePlan.recenterStats);
  const playback = buildDrawingPlayback(drawCommands, profile, scanlinePlan.resumePlan, options?.drawingSpeed);
  const paletteHexes = Array.from(
    pixelMap
      .flatMap((row) =>
        row
          .filter((pixel) => pixel.alpha > 0 && pixel.colorIndex >= 0)
          .map((pixel) => [pixel.colorIndex, pixel.colorHex] as const),
      )
      .reduce((map, [colorIndex, colorHex]) => map.set(colorIndex, colorHex), new Map<number, string>())
      .entries(),
  )
    .sort((a, b) => a[0] - b[0])
    .map(([, colorHex]) => colorHex);

  return {
    commands: serializeCommands(drawCommands),
    resumePlan: scanlinePlan.resumePlan,
    pixelMap,
    usedColorIndexes,
    paletteHexes,
    totalPixels: countDrawablePixels(pixelMap),
    estimatedRuntimeMs: playback.durations.reduce((total, duration) => total + duration, 0),
    previewPng,
    imageBounds,
    pathStats,
    playback,
    drawingDraft: buildDrawingDraft(
      pixelMap,
      profile,
      createDrawingMaskCoverageMap(options?.drawingMask ?? null, createBrushGrid(profile)),
    ),
  };
}

function countDrawablePixels(pixelMap: PixelMap): number {
  return pixelMap.reduce(
    (total, row) => total + row.filter((pixel) => pixel.alpha > 0 && pixel.colorIndex >= 0).length,
    0,
  );
}

export function calculateCanvasBounds(pixelMap: PixelMap, profile: DrawingProfile): CanvasBounds | null {
  const grid = createBrushGrid(profile);
  let minX = Number.POSITIVE_INFINITY;
  let minY = Number.POSITIVE_INFINITY;
  let maxX = -1;
  let maxY = -1;

  for (const row of pixelMap) {
    for (const pixel of row) {
      if (pixel.alpha <= 0 || pixel.colorIndex < 0) {
        continue;
      }

      if (!isGridCellInBounds(grid, pixel)) {
        continue;
      }

      const bounds = gridCellBounds(grid, pixel);

      minX = Math.min(minX, bounds.x);
      minY = Math.min(minY, bounds.y);
      maxX = Math.max(maxX, bounds.maxX);
      maxY = Math.max(maxY, bounds.maxY);
    }
  }

  if (maxX < minX || maxY < minY) {
    return null;
  }

  return {
    x: minX,
    y: minY,
    width: maxX - minX + 1,
    height: maxY - minY + 1,
    maxX,
    maxY,
  };
}

export function calculatePathStats(
  commands: DrawCommand[],
  recenterStats?: RecenterStats,
): DrawPlanPathStats {
  let lineRunCount = 0;
  let dragCount = 0;
  let dotCount = 0;
  let maxMoveSteps = 0;
  let longMoveOver50 = 0;
  let longMoveOver100 = 0;
  let longMoveOver200 = 0;

  for (const command of commands) {
    if (command.type === "line") {
      lineRunCount += 1;
      continue;
    }
    if (command.type === "drag") dragCount += 1;
    if (command.type === "draw") dotCount += 1;

    if (command.type !== "move") {
      continue;
    }

    const steps = Math.abs(command.dx) + Math.abs(command.dy);
    maxMoveSteps = Math.max(maxMoveSteps, steps);

    if (steps > 50) {
      longMoveOver50 += 1;
    }

    if (steps > 100) {
      longMoveOver100 += 1;
    }

    if (steps > 200) {
      longMoveOver200 += 1;
    }
  }

  return {
    lineRunCount,
    dragCount,
    dotCount,
    maxMoveSteps,
    longMoveOver50,
    longMoveOver100,
    longMoveOver200,
    recenterCount: recenterStats?.recenterCount ?? 0,
    recenterSavedMs: recenterStats?.recenterSavedMs ?? 0,
    recenterMacroMs: recenterStats?.recenterMacroMs ?? 0,
    recenterThresholdSteps: recenterStats?.recenterThresholdSteps ?? 0,
    recenterCandidates: recenterStats?.recenterCandidates ?? 0,
  };
}
