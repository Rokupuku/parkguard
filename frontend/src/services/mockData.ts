import type { AlertEvent, DashboardStats, Detection, LocationInfo, RoiFile, Settings } from "../types";

export const initialStats: DashboardStats = {
  detections: 128,
  watching: 7,
  alertsToday: 12,
  pending: 2,
  cameraOnline: 3,
  cameraTotal: 4
};

export const initialLocations: LocationInfo[] = [
  {
    id: "B",
    name: "지혜관과 복지관 사이",
    cameras: [
      { id: "CAM-B-01", online: true },
      { id: "CAM-B-02", online: true },
      { id: "CAM-B-03", online: true },
      { id: "CAM-B-04", online: false }
    ]
  }
];

export const initialAlerts: AlertEvent[] = [
  {
    eventId: "evt-1001",
    locationId: "B",
    zoneId: "E1",
    zoneType: "outside_line",
    trackId: 15,
    className: "car",
    dwellSeconds: 12.4,
    videoTime: Date.now() / 1000 - 180,
    bbox: [120, 200, 300, 350],
    status: "sent",
    label: "주차구역 밖 장기 정차 의심"
  },
  {
    eventId: "evt-1002",
    locationId: "B",
    zoneId: "E2",
    zoneType: "outside_line",
    trackId: 22,
    className: "truck",
    dwellSeconds: 10.8,
    videoTime: Date.now() / 1000 - 900,
    bbox: [400, 210, 620, 390],
    status: "pending",
    label: "주차구역 밖 장기 정차 의심"
  }
];

export const initialDetections: Detection[] = [
  { trackId: 15, className: "car", confidence: 0.942, bbox: [120, 200, 300, 350], status: "watching", reason: "candidate", observedSeconds: 8.5 },
  { trackId: 22, className: "truck", confidence: 0.971, bbox: [400, 210, 620, 390], status: "alert", reason: "candidate", observedSeconds: 12.4 },
  { trackId: 31, className: "bus", confidence: 0.887, bbox: [700, 180, 950, 420], status: "normal", reason: "parked", observedSeconds: 0 }
];

export const mockFrameSize = { frameWidth: 1920, frameHeight: 1080 };

export const initialSettings: Settings = {
  confThreshold: 0.4,
  dwellSeconds: 10,
  edgeMarginPx: 2,
  backend: "opencv"
};

export const initialServerRoi: RoiFile = {
  image_size: [1280, 720],
  reviewed: false,
  parking_spots: [],
  restricted_zones: [],
  enforcement_zones: [
    { id: "E1", type: "enforcement", polygon: [[0, 0], [1280, 0], [1280, 720], [0, 720]] }
  ],
  ignored_zones: []
};

let stats = structuredClone(initialStats);
let alerts = structuredClone(initialAlerts);
let settings = structuredClone(initialSettings);
const roiByLocation = new Map<string, RoiFile>([["B", structuredClone(initialServerRoi)]]);

export function readStats() {
  return structuredClone(stats);
}

export function readLocations() {
  return structuredClone(initialLocations);
}

export function readAlerts() {
  return structuredClone(alerts);
}

export function readAlert(eventId: string) {
  const found = alerts.find((item) => item.eventId === eventId);
  return found ? structuredClone(found) : null;
}

export function readSettings() {
  return structuredClone(settings);
}

export function writeSettings(next: Settings) {
  settings = structuredClone(next);
  return readSettings();
}

export function readRoi(locationId: string) {
  const found = roiByLocation.get(locationId);
  return found ? structuredClone(found) : null;
}

export function writeRoi(locationId: string, roi: RoiFile) {
  const stored = structuredClone({ ...roi, reviewed: false });
  roiByLocation.set(locationId, stored);
  return structuredClone(stored);
}
