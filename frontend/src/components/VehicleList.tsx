import { Camera } from "lucide-react";
import type { Detection } from "../types";
import { statusLabel } from "../lib/status";

export default function VehicleList({ detections }: { detections: Detection[] }) {
  return (
    <div className="vehicle-list">
      {detections.length === 0 && <p className="empty-small">감지된 차량이 없습니다.</p>}
      {detections.map((detection) => (
        <div className="vehicle-item" key={detection.trackId}>
          <div className={`vehicle-symbol ${detection.status}`}><Camera size={17} /></div>
          <div className="vehicle-info">
            <b>차량 #{detection.trackId}</b>
            <small>{detection.className} · 신뢰도 {(detection.confidence * 100).toFixed(1)}%</small>
            <small>사유: {detection.reason}</small>
          </div>
          <div className="vehicle-state">
            <span className={`status-dot ${detection.status}`} />
            <b>{statusLabel[detection.status]}</b>
            <small>{detection.observedSeconds.toFixed(1)}초</small>
          </div>
        </div>
      ))}
    </div>
  );
}
