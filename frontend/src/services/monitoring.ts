import type { Detection, MonitoringFrame, VehicleStatus } from "../types";
import { API_BASE, WS_URL } from "./config";
import { ApiError } from "./http";
import { initialDetections, mockFrameSize } from "./mockData";

const statuses: VehicleStatus[] = ["normal", "watching", "alert"];

function isDetection(value: unknown): value is Detection {
  if (!value || typeof value !== "object") return false;
  const row = value as Partial<Detection>;
  return typeof row.trackId === "number"
    && typeof row.className === "string"
    && typeof row.confidence === "number"
    && Array.isArray(row.bbox) && row.bbox.length === 4
    && statuses.includes(row.status as VehicleStatus)
    && typeof row.reason === "string"
    && typeof row.observedSeconds === "number";
}

export async function detectVideoFrame(blob: Blob, time: number, reset: boolean): Promise<MonitoringFrame> {
  const params = new URLSearchParams({ time: String(time), reset: reset ? "true" : "false" });
  let response: Response;
  try {
    response = await fetch(`${API_BASE}/api/monitoring/frame?${params}`, {
      method: "POST",
      headers: { "Content-Type": "image/jpeg" },
      body: blob
    });
  } catch {
    throw new ApiError(0, "영상 프레임을 서버로 보내지 못했습니다.");
  }
  if (!response.ok) {
    let detail = "";
    try {
      const body = await response.json() as { detail?: unknown };
      if (typeof body.detail === "string") detail = body.detail;
    } catch {
      detail = "";
    }
    throw new ApiError(response.status, detail || `프레임 분석 오류: ${response.status}`);
  }
  return parseMonitoringMessage(await response.json(), { frameWidth: 0, frameHeight: 0, detections: [] });
}

export function monitoringSocketUrl(locationId: string) {
  const base = WS_URL || `${window.location.protocol === "https:" ? "wss:" : "ws:"}//${window.location.host}/ws/monitoring`;
  const url = new URL(base);
  url.searchParams.set("locationId", locationId);
  return url.toString();
}

export function createMockFrame(tick: number): MonitoringFrame {
  return {
    frameWidth: mockFrameSize.frameWidth,
    frameHeight: mockFrameSize.frameHeight,
    detections: initialDetections.map((detection) => ({
      ...detection,
      observedSeconds: detection.status === "normal"
        ? detection.observedSeconds
        : Math.round((detection.observedSeconds + tick * 0.5) * 10) / 10
    }))
  };
}

/** 프레임 묶음, 트랙 배열, 차량 한 대 메시지를 같은 화면 상태로 맞춘다. */
export function parseMonitoringMessage(data: unknown, previous: MonitoringFrame): MonitoringFrame {
  if (Array.isArray(data)) {
    if (!data.every(isDetection)) throw new Error("실시간 탐지 형식이 올바르지 않습니다.");
    return { ...previous, detections: data };
  }
  if (!data || typeof data !== "object") throw new Error("실시간 탐지 형식이 올바르지 않습니다.");
  const row = data as Record<string, unknown>;
  const frameWidth = typeof row.frameWidth === "number" ? row.frameWidth : previous.frameWidth;
  const frameHeight = typeof row.frameHeight === "number" ? row.frameHeight : previous.frameHeight;
  const list = row.detections ?? row.tracks;
  if (Array.isArray(list)) {
    if (!list.every(isDetection)) throw new Error("실시간 탐지 형식이 올바르지 않습니다.");
    return { frameWidth, frameHeight, detections: list };
  }
  if (isDetection(data)) return { frameWidth, frameHeight, detections: [data] };
  throw new Error("실시간 탐지 형식이 올바르지 않습니다.");
}
