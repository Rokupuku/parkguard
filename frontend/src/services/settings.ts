import type { Settings } from "../types";
import { USE_MOCK } from "./config";
import { fetchJson } from "./http";
import { readSettings, writeSettings } from "./mockData";

export function getSettings(): Promise<Settings> {
  if (USE_MOCK) return Promise.resolve(readSettings());
  return fetchJson<Settings>("/api/settings");
}

export function putSettings(settings: Settings): Promise<Settings> {
  if (USE_MOCK) return Promise.resolve(writeSettings(settings));
  return fetchJson<Settings>("/api/settings", {
    method: "PUT",
    body: JSON.stringify(settings)
  });
}
