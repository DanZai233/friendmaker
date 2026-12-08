export type S3DrawingSpeed = "script" | "fast" | "turbo";

export const S3_SPEED_TIMING = {
  fast: { buttonPressMs: 40, inputDelayMs: 30, paletteDirectionMs: 110 },
  turbo: { buttonPressMs: 30, inputDelayMs: 20, paletteDirectionMs: 80 },
} as const;

export function isS3DrawingSpeed(value: unknown): value is S3DrawingSpeed {
  return value === "script" || value === "fast" || value === "turbo";
}
