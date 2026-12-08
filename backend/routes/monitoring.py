import asyncio

from fastapi import APIRouter, HTTPException, Request, WebSocket, WebSocketDisconnect

from services.frame_analysis import analyze_jpeg
from services.store import next_frame, note_tracks, publish_frame
from services.yolo import _model_file

router = APIRouter()


@router.websocket("/ws/monitoring")
async def monitoring(websocket: WebSocket):
    await websocket.accept()
    try:
        while True:
            await websocket.send_json(next_frame())
            await asyncio.sleep(0.5)
    except WebSocketDisconnect:
        return


@router.post("/api/monitoring/frame")
async def monitoring_frame(request: Request, time: float = 0, reset: bool = False):
    try:
        _model_file()
    except FileNotFoundError as exc:
        raise HTTPException(status_code=503, detail=str(exc)) from exc
    data = await request.body()
    if len(data) > 8_000_000:
        raise HTTPException(status_code=413, detail="프레임이 너무 큽니다.")
    try:
        return await asyncio.to_thread(analyze_jpeg, data, time, reset)
    except ValueError as exc:
        raise HTTPException(status_code=400, detail=str(exc)) from exc
    except Exception as exc:
        raise HTTPException(status_code=503, detail=f"프레임 분석에 실패했습니다. {exc}") from exc


@router.post("/api/engine/frame")
def engine_frame(payload: dict):
    """C++ 엔진이 프레임마다 보내는 추적 결과. 예시 스트림 대신 이 프레임을 중계한다."""
    width = payload.get("frameWidth")
    height = payload.get("frameHeight")
    detections = payload.get("detections")
    if not isinstance(width, (int, float)) or not isinstance(height, (int, float)) or not isinstance(detections, list):
        raise HTTPException(status_code=400, detail="frameWidth, frameHeight, detections가 필요합니다.")
    cleaned = []
    for item in detections:
        if not isinstance(item, dict):
            raise HTTPException(status_code=400, detail="탐지 항목 형식이 올바르지 않습니다.")
        bbox = item.get("bbox")
        if not isinstance(bbox, list) or len(bbox) != 4:
            raise HTTPException(status_code=400, detail="bbox는 [x1, y1, x2, y2] 여야 합니다.")
        cleaned.append({
            "trackId": int(item["trackId"]),
            "className": str(item["className"]),
            "confidence": float(item["confidence"]),
            "bbox": [float(value) for value in bbox],
            "status": str(item["status"]),
            "reason": str(item.get("reason") or ""),
            "observedSeconds": float(item.get("observedSeconds") or 0),
        })
    frame = {"frameWidth": int(width), "frameHeight": int(height), "detections": cleaned}
    note_tracks(
        [item["trackId"] for item in cleaned if item["className"] == "car"],
        sum(1 for item in cleaned if item["status"] == "watching"),
    )
    publish_frame(frame)
    return {"status": "ok"}
