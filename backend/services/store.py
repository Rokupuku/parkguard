"""브라우저와 C++ 엔진이 공유하는 저장소. 로컬은 backend/data/state.json, Vercel은 /tmp다."""

from __future__ import annotations

import json
import threading
import time
from pathlib import Path

from services.paths import runtime_dir, state_file

_lock = threading.Lock()
_STATE = state_file()
_RUNTIME = runtime_dir()

_stats = {
    "detections": 0,
    "watching": 0,
    "alertsToday": 0,
    "pending": 0,
    "cameraOnline": 3,
    "cameraTotal": 4,
}
_seen: set[int] = set()
_day = ""
_save_clock = 0.0
_live: dict | None = None
_live_at = 0.0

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

_alerts: list[dict] = []

_settings = {
    "confThreshold": 0.4,
    "dwellSeconds": 10,
    "edgeMarginPx": 2,
    "backend": "opencv",
    "streamUrl": "",
}


def _example_roi() -> dict:
    path = Path(__file__).resolve().parents[2] / "configs" / "roi.example.json"
    if path.is_file():
        document = json.loads(path.read_text(encoding="utf-8"))
        for key in ("parking_spots", "restricted_zones", "enforcement_zones", "ignored_zones"):
            document.setdefault(key, [])
        document["reviewed"] = False
        return document
    return {
        "image_size": [1280, 720],
        "reviewed": False,
        "parking_spots": [],
        "restricted_zones": [],
        "enforcement_zones": [
            {"id": "E1", "type": "enforcement", "polygon": [[0, 0], [1280, 0], [1280, 720], [0, 720]]}
        ],
        "ignored_zones": [],
    }


_roi = {"B": _example_roi()}

_base_tracks = [
    {"trackId": 15, "className": "car", "confidence": 0.942, "bbox": [120, 200, 300, 350], "status": "watching", "reason": "candidate", "observedSeconds": 8.5},
    {"trackId": 22, "className": "truck", "confidence": 0.971, "bbox": [400, 210, 620, 390], "status": "alert", "reason": "candidate", "observedSeconds": 12.4},
    {"trackId": 31, "className": "bus", "confidence": 0.887, "bbox": [700, 180, 950, 420], "status": "normal", "reason": "parked", "observedSeconds": 0},
]
_tick = 0


def _today() -> str:
    stamp = time.localtime()
    return f"{stamp.tm_year}-{stamp.tm_yday}"


def _is_today(value) -> bool:
    try:
        stamp = time.localtime(float(value))
    except (TypeError, ValueError, OSError):
        return False
    return _today() == f"{stamp.tm_year}-{stamp.tm_yday}"


def _refresh_counts():
    online = sum(1 for loc in _locations for cam in loc["cameras"] if cam["online"])
    total = sum(len(loc["cameras"]) for loc in _locations)
    _stats["alertsToday"] = sum(1 for item in _alerts if _is_today(item.get("videoTime")))
    _stats["pending"] = sum(1 for item in _alerts if item.get("status") == "pending")
    _stats["cameraOnline"] = online
    _stats["cameraTotal"] = total


def _write_runtime():
    try:
        _RUNTIME.mkdir(parents=True, exist_ok=True)
    except OSError:
        return
    document = {
        "confThreshold": _settings["confThreshold"],
        "dwellSeconds": _settings["dwellSeconds"],
        "edgeMarginPx": _settings["edgeMarginPx"],
        "backend": _settings["backend"],
        "streamUrl": _settings.get("streamUrl", ""),
        "locationId": "B",
        "roiFile": "runtime/roi_B.json",
        "roiReviewed": bool(_roi.get("B", {}).get("reviewed")),
    }
    try:
        (_RUNTIME / "engine.json").write_text(json.dumps(document, ensure_ascii=False, indent=2), encoding="utf-8")
        if "B" in _roi:
            (_RUNTIME / "roi_B.json").write_text(json.dumps(_roi["B"], ensure_ascii=False), encoding="utf-8")
    except OSError:
        return


def _save():
    try:
        _STATE.parent.mkdir(parents=True, exist_ok=True)
    except OSError:
        return
    payload = {
        "day": _day,
        "seen": sorted(_seen),
        "detections": _stats["detections"],
        "alerts": _alerts,
        "settings": _settings,
        "roi": _roi,
    }
    try:
        temporary = _STATE.with_suffix(".tmp")
        temporary.write_text(json.dumps(payload, ensure_ascii=False), encoding="utf-8")
        temporary.replace(_STATE)
    except OSError:
        return
    _write_runtime()


def _load():
    global _day
    if not _STATE.is_file():
        _day = _today()
        _refresh_counts()
        _write_runtime()
        return
    try:
        payload = json.loads(_STATE.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError):
        _day = _today()
        _refresh_counts()
        return
    _day = str(payload.get("day") or _today())
    _stats["detections"] = int(payload.get("detections") or 0)
    _seen.update(int(item) for item in payload.get("seen") or [])
    if _day != _today():
        _day = _today()
        _seen.clear()
        _stats["detections"] = 0
    if isinstance(payload.get("alerts"), list):
        _alerts[:] = [item for item in payload["alerts"] if isinstance(item, dict)]
    if isinstance(payload.get("settings"), dict):
        _settings.update(payload["settings"])
        _settings.setdefault("streamUrl", "")
    saved_roi = payload.get("roi")
    if isinstance(saved_roi, dict):
        for key, document in saved_roi.items():
            if isinstance(document, dict) and "image_size" in document:
                _roi[key] = _copy_roi(document)
    _refresh_counts()
    _write_runtime()


def dashboard():
    with _lock:
        _refresh_counts()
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
        stored = dict(event)
        stored.setdefault("evidenceUrl", "")
        _alerts.insert(0, stored)
        _refresh_counts()
        _save()
        return "ok"


def settings():
    with _lock:
        return dict(_settings)


def update_settings(value: dict):
    with _lock:
        _settings.update(value)
        _save()
        return dict(_settings)


def roi(location_id: str):
    with _lock:
        found = _roi.get(location_id)
        return None if found is None else _copy_roi(found)


def update_roi(location_id: str, document: dict):
    with _lock:
        _roi[location_id] = _copy_roi(document)
        _save()
        return _copy_roi(_roi[location_id])


def mark_reviewed(location_id: str):
    with _lock:
        if location_id not in _roi:
            return None
        _roi[location_id]["reviewed"] = True
        _roi[location_id] = _copy_roi(_roi[location_id])
        _save()
        return _copy_roi(_roi[location_id])


def note_tracks(track_ids: list[int], watching: int):
    global _day, _save_clock
    with _lock:
        if _day != _today():
            _day = _today()
            _seen.clear()
            _stats["detections"] = 0
        for track_id in track_ids:
            if track_id not in _seen:
                _seen.add(track_id)
                _stats["detections"] += 1
        _stats["watching"] = watching
        now = time.time()
        if now - _save_clock >= 2:
            _save_clock = now
            _save()


def publish_frame(frame: dict):
    global _live, _live_at
    with _lock:
        _live = {
            "frameWidth": frame["frameWidth"],
            "frameHeight": frame["frameHeight"],
            "detections": [dict(item) for item in frame["detections"]],
        }
        _live_at = time.time()


def next_frame():
    global _tick
    with _lock:
        if _live is not None and time.time() - _live_at < 2.5:
            return {
                "frameWidth": _live["frameWidth"],
                "frameHeight": _live["frameHeight"],
                "detections": [dict(item) for item in _live["detections"]],
            }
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
        "reviewed": bool(document.get("reviewed")),
        "parking_spots": [_copy_zone(zone) for zone in document["parking_spots"]],
        "restricted_zones": [_copy_zone(zone) for zone in document.get("restricted_zones") or []],
        "enforcement_zones": [_copy_zone(zone) for zone in document["enforcement_zones"]],
        "ignored_zones": [_copy_zone(zone) for zone in document.get("ignored_zones") or []],
    }


def _copy_zone(zone: dict):
    return {"id": zone["id"], "type": zone["type"], "polygon": [list(point) for point in zone["polygon"]]}


_load()
