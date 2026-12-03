import type { RoiFile } from "../types";
import { USE_MOCK } from "./config";
import { ApiError, fetchJson } from "./http";
import { readRoi, writeRoi } from "./mockData";
import { normalizeRoi } from "../lib/roiValidate";

export function getLocationRoi(locationId: string): Promise<RoiFile> {
  if (USE_MOCK) {
    const found = readRoi(locationId);
    if (!found) return Promise.reject(new ApiError(404, "장소의 ROI를 찾을 수 없습니다."));
    return Promise.resolve(normalizeRoi(found));
  }
  return fetchJson<unknown>(`/api/locations/${encodeURIComponent(locationId)}/roi`).then((body) => normalizeRoi(body));
}

export function putLocationRoi(locationId: string, roi: RoiFile): Promise<RoiFile> {
  const payload = { ...roi, reviewed: false };
  if (USE_MOCK) return Promise.resolve(writeRoi(locationId, payload));
  return fetchJson<unknown>(`/api/locations/${encodeURIComponent(locationId)}/roi`, {
    method: "PUT",
    body: JSON.stringify(payload)
  }).then((body) => normalizeRoi(body));
}

export function reviewLocationRoi(locationId: string): Promise<RoiFile> {
  if (USE_MOCK) {
    const found = readRoi(locationId);
    if (!found) return Promise.reject(new ApiError(404, "장소의 ROI를 찾을 수 없습니다."));
    const reviewed = { ...found, reviewed: true };
    return Promise.resolve(writeRoi(locationId, reviewed));
  }
  return fetchJson<unknown>(`/api/locations/${encodeURIComponent(locationId)}/roi/review`, {
    method: "POST"
  }).then((body) => normalizeRoi(body));
}
