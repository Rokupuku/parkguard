import type { AlertEvent } from "../types";
import { USE_MOCK } from "./config";
import { ApiError, fetchJson } from "./http";
import { readAlert, readAlerts } from "./mockData";

export function getAlerts(): Promise<AlertEvent[]> {
  if (USE_MOCK) return Promise.resolve(readAlerts());
  return fetchJson<AlertEvent[]>("/api/alerts");
}

export function getAlert(eventId: string): Promise<AlertEvent> {
  if (USE_MOCK) {
    const found = readAlert(eventId);
    if (!found) return Promise.reject(new ApiError(404, "단속 이벤트를 찾을 수 없습니다."));
    return Promise.resolve(found);
  }
  return fetchJson<AlertEvent>(`/api/alerts/${encodeURIComponent(eventId)}`);
}
