export interface FitRect {
  x: number;
  y: number;
  width: number;
  height: number;
  scale: number;
}

/** object-fit: contain 과 같은 맞춤. 영상 픽셀과 화면 픽셀이 달라도 비율을 유지한다. */
export function containRect(containerW: number, containerH: number, contentW: number, contentH: number): FitRect {
  if (containerW <= 0 || containerH <= 0 || contentW <= 0 || contentH <= 0) {
    return { x: 0, y: 0, width: Math.max(0, containerW), height: Math.max(0, containerH), scale: 1 };
  }
  const scale = Math.min(containerW / contentW, containerH / contentH);
  const width = contentW * scale;
  const height = contentH * scale;
  return {
    x: (containerW - width) / 2,
    y: (containerH - height) / 2,
    width,
    height,
    scale
  };
}

export function mapFramePoint(x: number, y: number, frameW: number, frameH: number, fit: FitRect) {
  return {
    x: fit.x + (x / frameW) * fit.width,
    y: fit.y + (y / frameH) * fit.height
  };
}

/** C++ buildZones()와 같이 종횡비 차이가 0.01을 넘으면 불일치로 본다. */
export function aspectMismatch(aW: number, aH: number, bW: number, bH: number, tolerance = 0.01) {
  if (aW <= 0 || aH <= 0 || bW <= 0 || bH <= 0) return false;
  return Math.abs(aW / aH - bW / bH) > tolerance;
}
