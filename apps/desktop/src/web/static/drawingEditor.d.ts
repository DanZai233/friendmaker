import type { buildDrawingDraft, DrawingEdit } from "../../image/drawingEdits.js";

export function findNeighborReplacements(
  cells: (string | null)[],
  width: number,
  source: string,
  locked?: Set<number>,
): DrawingEdit[];

export function showDrawingEditor(
  draft: ReturnType<typeof buildDrawingDraft>,
  onApply: (edits: DrawingEdit[]) => void | Promise<void>,
  translate?: (text: string) => string,
): void;
