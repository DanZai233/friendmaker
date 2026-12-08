import sharp from "sharp";

import type { DrawingMask, DrawingProfile, PixelizationResult } from "../types.js";
import { createBrushGrid } from "../brushGrid.js";
import type { RawImageData } from "../types.js";
import { loadImage, type ImageSource } from "./loadImage.js";
import {
  applyDrawingMask,
  createDrawingMaskCoverageMap,
} from "./drawingMask.js";
import { autoRemoveBackground } from "./removeBackground.js";
import { resizeImage } from "./resizeImage.js";
import { pixelizeRaster } from "./pixelizeRaster.js";

async function readRawImage(imageSource: ImageSource): Promise<RawImageData> {
  const { data, info } = await loadImage(imageSource)
    .raw()
    .toBuffer({ resolveWithObject: true });

  return {
    width: info.width,
    height: info.height,
    channels: info.channels,
    data,
  };
}

async function encodeRawImageAsPng(image: RawImageData): Promise<Buffer> {
  return sharp(image.data, {
    raw: {
      width: image.width,
      height: image.height,
      channels: image.channels as 1 | 2 | 3 | 4,
    },
  })
    .png()
    .toBuffer();
}

export async function pixelizeImage(
  imageSource: ImageSource,
  profile: DrawingProfile,
  options?: {
    imageScalePercent?: number;
    imageOffsetXPercent?: number;
    imageOffsetYPercent?: number;
    removeBackground?: boolean;
    drawingMask?: DrawingMask | null;
    edits?: unknown;
  },
): Promise<PixelizationResult> {
  const grid = createBrushGrid(profile);
  const resizeOptions = {
    width: profile.canvasWidth,
    height: profile.canvasHeight,
    resizeMode: profile.resizeMode,
    ...(options?.imageScalePercent !== undefined
      ? { scalePercent: options.imageScalePercent }
      : {}),
    ...(options?.imageOffsetXPercent !== undefined
      ? { offsetXPercent: options.imageOffsetXPercent }
      : {}),
    ...(options?.imageOffsetYPercent !== undefined
      ? { offsetYPercent: options.imageOffsetYPercent }
      : {}),
  };
  const resizeSource =
    options?.removeBackground === true
      ? await encodeRawImageAsPng(autoRemoveBackground(await readRawImage(imageSource)))
      : imageSource;
  const resizedImage = await resizeImage(resizeSource, resizeOptions);
  const maskedImage = applyDrawingMask(resizedImage, options?.drawingMask ?? null);
  const drawingMaskCoverageMap = createDrawingMaskCoverageMap(options?.drawingMask ?? null, grid);

  return pixelizeRaster(maskedImage, profile, drawingMaskCoverageMap, options?.edits);
}
