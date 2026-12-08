import type { buildDrawingPlayback } from "../../app/drawingPlayback.js";

type Playback = ReturnType<typeof buildDrawingPlayback>;

export function drawingFrames(commands: string[], playback: Playback): Generator<{
  x: number;
  y: number;
  color: string;
  stage: string;
  duration: number;
  paint: boolean;
}>;

export function showDrawingPlayback(commands: string[], playback: Playback, translate?: (text: string) => string): void;
