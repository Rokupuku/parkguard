"""브라우저가 보낸 영상 프레임을 탐지하고, 차량 ID와 정차 시간을 이어 붙인다."""

from __future__ import annotations

import math
import threading
import time
import uuid
from pathlib import Path

import cv2
import numpy as np

from services.roi_policy import RoiPolicy
from services.store import add_alert, note_tracks, publish_frame, roi, settings
from services.yolo import detect_bgr

_lock = threading.Lock()
_tracks: list[dict] = []
_next_id = 1
_last_time: float | None = None
_EVIDENCE = Path(__file__).resolve().parents[2] / "outputs" / "evidence"


def reset_tracks():
    global _tracks, _next_id, _last_time
    _tracks = []
    _next_id = 1
    _last_time = None


def _iou(a, b) -> float:
    xx1, yy1 = max(a[0], b[0]), max(a[1], b[1])
    xx2, yy2 = min(a[2], b[2]), min(a[3], b[3])
    inter = max(0.0, xx2 - xx1) * max(0.0, yy2 - yy1)
    if inter <= 0:
        return 0.0
    area_a = max(0.0, a[2] - a[0]) * max(0.0, a[3] - a[1])
    area_b = max(0.0, b[2] - b[0]) * max(0.0, b[3] - b[1])
    union = area_a + area_b - inter
    return inter / union if union > 0 else 0.0


def _center(box):
    return (box[0] + box[2]) / 2, (box[1] + box[3]) / 2


def _apply_zone(track: dict, det: dict, video_time: float, policy: RoiPolicy | None, conf_threshold: float, edge_margin: float):
    box = det["bbox"]
    track["bbox"] = box
    track["confidence"] = det["score"]
    track["missed"] = 0
    if track["className"] != "car" or policy is None:
        track["reason"] = "moving"
        track["observed"] = 0.0
        track["dwelling"] = False
        track["zone_id"] = ""
        track["anchor"] = _center(box)
        track["still_since"] = video_time
        return

    reason, zone = policy.classify(box, float(det["score"]), conf_threshold, edge_margin)
    if reason != "candidate":
        track["reason"] = reason
        track["observed"] = 0.0
        track["dwelling"] = False
        track["zone_id"] = ""
        track["anchor"] = _center(box)
        track["still_since"] = video_time
        return

    center = _center(box)
    diagonal = math.hypot(box[2] - box[0], box[3] - box[1])
    moved = math.hypot(center[0] - track["anchor"][0], center[1] - track["anchor"][1]) > max(2.0, 0.06 * diagonal)
    if not track.get("dwelling") or moved or track.get("zone_id") != zone:
        track["anchor"] = center
        track["still_since"] = video_time
        track["dwelling"] = True
        track["zone_id"] = zone
    track["reason"] = "candidate"
    track["observed"] = max(0.0, video_time - track["still_since"])


def _save_evidence(image: np.ndarray, box, event_id: str) -> str:
    _EVIDENCE.mkdir(parents=True, exist_ok=True)
    shot = image.copy()
    x1, y1, x2, y2 = [int(round(float(value))) for value in box]
    cv2.rectangle(shot, (x1, y1), (x2, y2), (68, 68, 239), 2)
    cv2.imwrite(str(_EVIDENCE / f"{event_id}.jpg"), shot)
    return f"/evidence/{event_id}.jpg"


def _record_alert(track: dict, image: np.ndarray, observed: float):
    event_id = "evt-" + uuid.uuid4().hex[:8]
    evidence = _save_evidence(image, track["bbox"], event_id)
    add_alert({
        "eventId": event_id,
        "locationId": "B",
        "zoneId": track.get("zone_id") or "enforcement",
        "zoneType": "enforcement",
        "trackId": track["trackId"],
        "className": track["className"],
        "dwellSeconds": observed,
        "videoTime": time.time(),
        "bbox": [round(float(value), 1) for value in track["bbox"]],
        "status": "pending",
        "label": "주차면 밖 정차",
        "evidenceUrl": evidence,
    })
    track["alerted"] = True


def analyze_jpeg(data: bytes, video_time: float, reset: bool) -> dict:
    if not data:
        raise ValueError("빈 프레임입니다.")
    image = cv2.imdecode(np.frombuffer(data, dtype=np.uint8), cv2.IMREAD_COLOR)
    if image is None:
        raise ValueError("프레임 이미지를 읽지 못했습니다.")
    return analyze_image(image, video_time, reset)


def analyze_image(image: np.ndarray, video_time: float, reset: bool) -> dict:
    global _next_id, _last_time
    if image is None or image.size == 0:
        raise ValueError("빈 프레임입니다.")
    options = settings()
    conf = float(options.get("confThreshold", 0.4))
    dwell_limit = float(options.get("dwellSeconds", 10))
    edge_margin = float(options.get("edgeMarginPx", 2))
    found = detect_bgr(image, min(0.95, max(0.1, conf)))
    height, width = image.shape[:2]
    min_side = 18.0 * (width / 1920.0)
    found = [item for item in found if item["bbox"][2] - item["bbox"][0] >= min_side and item["bbox"][3] - item["bbox"][1] >= min_side]
    document = roi("B")
    policy = RoiPolicy(document, width, height) if document else None

    with _lock:
        if reset or _last_time is None or video_time + 0.05 < _last_time or video_time - _last_time > 1.5:
            reset_tracks()
        pairs: list[tuple[float, int, int]] = []
        for ti, track in enumerate(_tracks):
            for di, det in enumerate(found):
                if track["className"] != det["className"]:
                    continue
                score = _iou(track["bbox"], det["bbox"])
                if score >= 0.3:
                    pairs.append((score, ti, di))
        pairs.sort(reverse=True)
        used_t, used_d = set(), set()
        matched: list[tuple[int, int]] = []
        for score, ti, di in pairs:
            if ti in used_t or di in used_d:
                continue
            used_t.add(ti)
            used_d.add(di)
            matched.append((ti, di))

        alive = []
        for ti, di in matched:
            track = _tracks[ti]
            det = found[di]
            _apply_zone(track, det, video_time, policy, conf, edge_margin)
            alive.append(track)

        for di, det in enumerate(found):
            if di in used_d:
                continue
            track = {
                "trackId": _next_id,
                "className": det["className"],
                "confidence": det["score"],
                "bbox": det["bbox"],
                "anchor": _center(det["bbox"]),
                "still_since": video_time,
                "observed": 0.0,
                "zone_id": "",
                "dwelling": False,
                "missed": 0,
            }
            _apply_zone(track, det, video_time, policy, conf, edge_margin)
            alive.append(track)
            _next_id += 1

        for ti, track in enumerate(_tracks):
            if ti in used_t:
                continue
            track["missed"] += 1
            if track["missed"] <= 2:
                alive.append(track)

        _tracks[:] = alive
        _last_time = video_time
        detections = []
        for track in _tracks:
            if track["missed"]:
                continue
            observed = round(track["observed"], 1)
            reason = track.get("reason", "moving")
            if reason == "candidate" and observed >= dwell_limit:
                status = "alert"
                if not track.get("alerted"):
                    _record_alert(track, image, observed)
            elif reason == "candidate":
                status = "watching"
            else:
                status = "normal"
                observed = 0.0
            x1, y1, x2, y2 = track["bbox"]
            detections.append({
                "trackId": track["trackId"],
                "className": track["className"],
                "confidence": round(float(track["confidence"]), 3),
                "bbox": [round(x1, 1), round(y1, 1), round(x2, 1), round(y2, 1)],
                "status": status,
                "reason": reason,
                "observedSeconds": observed,
            })
        note_tracks(
            [item["trackId"] for item in detections if item["className"] == "car"],
            sum(1 for item in detections if item["status"] == "watching"),
        )
        publish_frame({"frameWidth": int(width), "frameHeight": int(height), "detections": detections})

    return {"frameWidth": int(width), "frameHeight": int(height), "detections": detections}
