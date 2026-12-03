from fastapi import APIRouter, HTTPException

from services.store import settings, update_settings

router = APIRouter(prefix="/api")
BACKENDS = {"opencv", "openvino", "cuda"}


@router.get("/settings")
def get_settings():
    return settings()


@router.put("/settings")
def put_settings(body: dict):
    try:
        conf = float(body["confThreshold"])
        dwell = float(body["dwellSeconds"])
        edge = float(body["edgeMarginPx"])
        backend = str(body["backend"])
        stream = str(body.get("streamUrl") or "").strip()
    except (KeyError, TypeError, ValueError) as exc:
        raise HTTPException(status_code=400, detail="설정 항목이 올바르지 않습니다.") from exc
    if not 0.1 <= conf <= 0.95 or not 1 <= dwell <= 600 or not 0 <= edge <= 100 or backend not in BACKENDS:
        raise HTTPException(status_code=400, detail="설정 값이 허용 범위를 벗어났습니다.")
    if len(stream) > 500 or any(char in stream for char in "\r\n"):
        raise HTTPException(status_code=400, detail="영상 주소 형식이 올바르지 않습니다.")
    return update_settings({
        "confThreshold": conf,
        "dwellSeconds": dwell,
        "edgeMarginPx": edge,
        "backend": backend,
        "streamUrl": stream,
    })
