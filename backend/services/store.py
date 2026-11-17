"""브라우저와 C++ 엔진이 공유하는 프로세스 메모리 저장소. 재시작 시 초기화된다."""

from __future__ import annotations

import threading
import time

_lock = threading.Lock()

_stats = {
    "detections": 128,
    "watching": 7,
    "alertsToday": 12,
    "pending": 2,
    "cameraOnline": 3,
    "cameraTotal": 4,
}

_locations = [
    {
        "id": "B",
        "name": "지혜관과 복지관 사이",
        "cameras": [
            {"id": "CAM-B-01", "online": True},
            {"id": "CAM-B-02", "online": True},
            {"id": "CAM-B-03", "online": True},
            {"id": "CAM-B-04", "online": False},
        ],
    }
]

_alerts = [
    {
        "eventId": "evt-1001",
        "locationId": "B",
        "zoneId": "E1",
        "zoneType": "outside_line",
        "trackId": 15,
        "className": "car",
        "dwellSeconds": 12.4,
        "videoTime": time.time() - 180,
        "bbox": [120, 200, 300, 350],
        "status": "sent",
        "label": "주차구역 밖 장기 정차 의심",
    },
    {
        "eventId": "evt-1002",
        "locationId": "B",
        "zoneId": "E2",
        "zoneType": "outside_line",
        "trackId": 22,
        "className": "truck",
        "dwellSeconds": 10.8,
        "videoTime": time.time() - 900,
        "bbox": [400, 210, 620, 390],
        "status": "pending",
        "label": "주차구역 밖 장기 정차 의심",
    },
]

_settings = {
    "confThreshold": 0.4,
    "dwellSeconds": 10,
    "edgeMarginPx": 2,
    "backend": "opencv",
}

_roi = {
    "B": {
        "image_size": [1280, 720],
        "reviewed": False,
        "parking_spots": [],
        "restricted_zones": [],
        "enforcement_zones": [
            {"id": "E1", "type": "enforcement", "polygon": [[0, 0], [1280, 0], [1280, 720], [0, 720]]}
        ],
        "ignored_zones": [],
    }
}

_base_tracks = [
    {"trackId": 15, "className": "car", "confidence": 0.942, "bbox": [120, 200, 300, 350], "status": "watching", "reason": "candidate", "observedSeconds": 8.5},
    {"trackId": 22, "className": "truck", "confidence": 0.971, "bbox": [400, 210, 620, 390], "status": "alert", "reason": "candidate", "observedSeconds": 12.4},
    {"trackId": 31, "className": "bus", "confidence": 0.887, "bbox": [700, 180, 950, 420], "status": "normal", "reason": "parked", "observedSeconds": 0},
]
_tick = 0


def dashboard():
    with _lock:
        return dict(_stats)


def locations():
    return _locations


def known_location(location_id: str) -> bool:
    return any(item["id"] == location_id for item in _locations)


def alerts():
    with _lock:
        return [dict(item) for item in _alerts]


def alert(event_id: str):
    with _lock:
        for item in _alerts:
            if item["eventId"] == event_id:
                return dict(item)
    return None


def add_alert(event: dict) -> str:
    with _lock:
        if any(item["eventId"] == event["eventId"] for item in _alerts):
            return "duplicate"
        _alerts.insert(0, event)
        _stats["alertsToday"] += 1
        if event.get("status") == "pending":
            _stats["pending"] += 1
        return "ok"


def settings():
    with _lock:
        return dict(_settings)


def update_settings(value: dict):
    with _lock:
        _settings.update(value)
        return dict(_settings)


def roi(location_id: str):
    with _lock:
        found = _roi.get(location_id)
        return None if found is None else _copy_roi(found)


def update_roi(location_id: str, document: dict):
    with _lock:
        _roi[location_id] = _copy_roi(document)
        return _copy_roi(_roi[location_id])


def next_frame():
    global _tick
    with _lock:
        _tick += 1
        detections = []
        for track in _base_tracks:
            item = dict(track)
            item["bbox"] = list(track["bbox"])
            if item["status"] != "normal":
                item["observedSeconds"] = round(item["observedSeconds"] + _tick * 0.5, 1)
            detections.append(item)
        return {"frameWidth": 1920, "frameHeight": 1080, "detections": detections}


def _copy_roi(document: dict):
    return {
        "image_size": list(document["image_size"]),
        "reviewed": False,
        "parking_spots": [_copy_zone(zone) for zone in document["parking_spots"]],
        "restricted_zones": [_copy_zone(zone) for zone in document["restricted_zones"]],
        "enforcement_zones": [_copy_zone(zone) for zone in document["enforcement_zones"]],
        "ignored_zones": [_copy_zone(zone) for zone in document["ignored_zones"]],
    }


def _copy_zone(zone: dict):
    return {"id": zone["id"], "type": zone["type"], "polygon": [list(point) for point in zone["polygon"]]}
