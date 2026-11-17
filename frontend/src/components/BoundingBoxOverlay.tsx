import { useEffect, useRef, type RefObject } from "react";
import type { Detection } from "../types";
import { containRect, mapFramePoint } from "../lib/frameMapping";
import { statusColor, statusLabel } from "../lib/status";

interface Props {
  stageRef: RefObject<HTMLDivElement>;
  detections: Detection[];
  frameWidth: number;
  frameHeight: number;
  contentWidth: number;
  contentHeight: number;
}

export default function BoundingBoxOverlay({
  stageRef,
  detections,
  frameWidth,
  frameHeight,
  contentWidth,
  contentHeight
}: Props) {
  const canvasRef = useRef<HTMLCanvasElement>(null);

  useEffect(() => {
    const stage = stageRef.current;
    const canvas = canvasRef.current;
    if (!stage || !canvas) return;

    const draw = () => {
      const cssW = stage.clientWidth;
      const cssH = stage.clientHeight;
      const ctx = canvas.getContext("2d");
      if (!ctx || cssW <= 0 || cssH <= 0 || frameWidth <= 0 || frameHeight <= 0) return;
      const dpr = window.devicePixelRatio || 1;
      canvas.width = Math.max(1, Math.round(cssW * dpr));
      canvas.height = Math.max(1, Math.round(cssH * dpr));
      canvas.style.width = `${cssW}px`;
      canvas.style.height = `${cssH}px`;
      ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
      ctx.clearRect(0, 0, cssW, cssH);

      const fit = containRect(cssW, cssH, contentWidth, contentHeight);
      detections.forEach((detection) => {
        const [x1, y1, x2, y2] = detection.bbox;
        if (x2 <= x1 || y2 <= y1) return;
        const start = mapFramePoint(x1, y1, frameWidth, frameHeight, fit);
        const end = mapFramePoint(x2, y2, frameWidth, frameHeight, fit);
        const color = statusColor[detection.status];
        ctx.strokeStyle = color;
        ctx.lineWidth = 2;
        ctx.strokeRect(start.x, start.y, end.x - start.x, end.y - start.y);

        const text = `#${detection.trackId} ${statusLabel[detection.status]} ${detection.observedSeconds.toFixed(1)}s`;
        ctx.font = "700 12px 'IBM Plex Mono', sans-serif";
        const labelWidth = ctx.measureText(text).width + 8;
        const labelHeight = 18;
        const above = start.y - labelHeight - 2;
        const labelY = above < 2 ? start.y + 2 : above;
        ctx.fillStyle = color;
        ctx.fillRect(start.x, labelY, labelWidth, labelHeight);
        ctx.fillStyle = "#0b1220";
        ctx.fillText(text, start.x + 4, labelY + 13);
      });
    };

    draw();
    const observer = new ResizeObserver(draw);
    observer.observe(stage);
    window.addEventListener("resize", draw);
    return () => {
      observer.disconnect();
      window.removeEventListener("resize", draw);
    };
  }, [stageRef, detections, frameWidth, frameHeight, contentWidth, contentHeight]);

  return <canvas ref={canvasRef} data-overlay="monitoring" />;
}
