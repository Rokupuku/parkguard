from fastapi import APIRouter, HTTPException

from services.store import add_alert, alert, alerts

router = APIRouter()


@router.get("/api/alerts")
def get_alerts():
    return alerts()


@router.get("/api/alerts/{event_id}")
def get_alert(event_id: str):
    found = alert(event_id)
    if found is None:
        raise HTTPException(status_code=404, detail="단속 이벤트를 찾을 수 없습니다.")
    return found


def _number(payload: dict, *keys: str):
    for key in keys:
        if key in payload and payload[key] is not None:
            return payload[key]
    raise HTTPException(status_code=400, detail=f"필수 항목이 없습니다: {keys[0]}")


@router.post("/alert")
def ingest_alert(payload: dict):
    """C++ AlertClient가 보내는 snake_case 이벤트를 받아 화면용 기록으로 바꿉니다."""
    bbox = payload.get("bbox")
    if not isinstance(bbox, list) or len(bbox) != 4:
        raise HTTPException(status_code=400, detail="bbox는 [x1, y1, x2, y2] 여야 합니다.")
    event = {
        "eventId": str(_number(payload, "event_id", "eventId")),
        "locationId": str(_number(payload, "location_id", "locationId")),
        "zoneId": str(_number(payload, "zone_id", "zoneId")),
        "zoneType": str(_number(payload, "zone_type", "zoneType")),
        "trackId": int(_number(payload, "track_id", "trackId")),
        "className": str(_number(payload, "class_name", "className")),
        "dwellSeconds": float(_number(payload, "dwell_seconds", "dwellSeconds")),
        "videoTime": float(_number(payload, "video_time", "videoTime")),
        "bbox": [float(value) for value in bbox],
        "status": "sent",
        "label": str(payload.get("label") or "주차구역 밖 장기 정차 의심"),
    }
    result = add_alert(event)
    return {"status": result}
