export type ZoneType = "inside_line" | "outside_line" | "enforcement" | "ignore";
export type VehicleStatus = "normal" | "watching" | "alert";
export type AlertStatus = "pending" | "sent" | "failed";
export type InferenceBackend = "opencv" | "openvino" | "cuda";
export type ZoneTarget = "parking_spots" | "restricted_zones" | "enforcement_zones" | "ignored_zones";

export type Polygon = [number, number][];

export interface RoiZone {
  id: string;
  type: ZoneType;
  polygon: Polygon;
}

export interface RoiFile {
  image_size: [number, number];
  reviewed: boolean;
  parking_spots: RoiZone[];
  restricted_zones: RoiZone[];
  enforcement_zones: RoiZone[];
  ignored_zones: RoiZone[];
}

export interface Detection {
  trackId: number;
  className: string;
  confidence: number;
  bbox: [number, number, number, number];
  status: VehicleStatus;
  reason: string;
  observedSeconds: number;
}

export interface MonitoringFrame {
  frameWidth: number;
  frameHeight: number;
  detections: Detection[];
}

export interface AlertEvent {
  eventId: string;
  locationId: string;
  zoneId: string;
  zoneType: string;
  trackId: number;
  className: string;
  dwellSeconds: number;
  videoTime: number;
  bbox: [number, number, number, number];
  status: AlertStatus;
  label?: string;
  evidenceUrl?: string;
}

export interface DashboardStats {
  detections: number;
  watching: number;
  alertsToday: number;
  pending: number;
  cameraOnline: number;
  cameraTotal: number;
}

export interface CameraStatus {
  id: string;
  online: boolean;
}

export interface LocationInfo {
  id: string;
  name: string;
  cameras: CameraStatus[];
}

export interface Settings {
  confThreshold: number;
  dwellSeconds: number;
  edgeMarginPx: number;
  backend: InferenceBackend;
  streamUrl: string;
}
