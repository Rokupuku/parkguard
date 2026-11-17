import type { LocationInfo } from "../types";
import { USE_MOCK } from "./config";
import { fetchJson } from "./http";
import { readLocations } from "./mockData";

export function getLocations(): Promise<LocationInfo[]> {
  if (USE_MOCK) return Promise.resolve(readLocations());
  return fetchJson<LocationInfo[]>("/api/locations");
}
