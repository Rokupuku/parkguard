import asyncio

from fastapi import APIRouter, WebSocket, WebSocketDisconnect

from services.store import next_frame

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
