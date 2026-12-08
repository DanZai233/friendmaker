import { buildAutomaticBrushSetupCommands } from "../brushBehavior.js";
import { getCommandDurationsMs } from "../path/scanline.js";
import type { DrawCommand } from "../protocol/commands.js";
import type { S3DrawingSpeed } from "../protocol/s3Timing.js";
import type { DrawingProfile, ResumePlan } from "../types.js";

export function buildDrawingPlayback(
  commands: DrawCommand[],
  profile: DrawingProfile,
  resumePlan: ResumePlan,
  drawingSpeed?: S3DrawingSpeed,
) {
  return {
    width: profile.canvasWidth,
    height: profile.canvasHeight,
    brushSize: profile.brushSize,
    brushSetupEnd: 1 + buildAutomaticBrushSetupCommands(profile).length,
    durations: getCommandDurationsMs(commands, profile, drawingSpeed),
    colors: resumePlan.segments.map(({ bodyStartCommandIndex, colorHex }) =>
      [bodyStartCommandIndex, colorHex] as const),
  };
}
