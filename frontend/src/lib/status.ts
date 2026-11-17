import type { VehicleStatus } from "../types";

export const statusLabel: Record<VehicleStatus, string> = {
  normal: "정상",
  watching: "감시 중",
  alert: "단속 발생"
};

export const statusColor: Record<VehicleStatus, string> = {
  normal: "#22c55e",
  watching: "#f59e0b",
  alert: "#ef4444"
};
