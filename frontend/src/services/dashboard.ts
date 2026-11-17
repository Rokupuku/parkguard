import type { DashboardStats } from "../types";
import { USE_MOCK } from "./config";
import { fetchJson } from "./http";
import { readStats } from "./mockData";

export function getDashboard(): Promise<DashboardStats> {
  if (USE_MOCK) return Promise.resolve(readStats());
  return fetchJson<DashboardStats>("/api/dashboard");
}
