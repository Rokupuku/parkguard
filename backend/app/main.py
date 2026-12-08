import html
import os
import sys
import threading
import traceback
from contextlib import asynccontextmanager
from pathlib import Path

_BACKEND = Path(__file__).resolve().parent.parent
if str(_BACKEND) not in sys.path:
    sys.path.insert(0, str(_BACKEND))

from fastapi import FastAPI, HTTPException
from fastapi.middleware.cors import CORSMiddleware
from fastapi.responses import FileResponse, HTMLResponse, Response

_boot_error = ""
try:
    from routes.alerts import router as alerts_router
    from routes.dashboard import router as dashboard_router
    from routes.locations import router as locations_router
    from routes.monitoring import router as monitoring_router
    from routes.settings import router as settings_router
    from services.paths import evidence_dir, repo_root
    from services.source_worker import source_loop
except Exception:
    alerts_router = dashboard_router = locations_router = settings_router = monitoring_router = None
    evidence_dir = repo_root = source_loop = None
    _boot_error = traceback.format_exc()


@asynccontextmanager
async def lifespan(_app: FastAPI):
    # Vercel 요청은 화면과 업로드된 프레임만 처리한다. 상시 영상 스레드는 로컬에서만 켠다.
    if _boot_error or source_loop is None or os.environ.get("VERCEL") or os.environ.get("VERCEL_ENV"):
        yield
        return
    stop = threading.Event()
    worker = None
    try:
        if evidence_dir is not None:
            evidence_dir()
        worker = threading.Thread(target=source_loop, args=(stop,), daemon=True, name="parkguard-source")
        worker.start()
    except Exception:
        worker = None
    try:
        yield
    finally:
        stop.set()
        if worker is not None:
            worker.join(timeout=0.4)


app = FastAPI(title="PARKGUARD API", version="0.1.0", lifespan=None if _boot_error else lifespan)
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_methods=["*"],
    allow_headers=["*"],
)
if _boot_error:
    @app.api_route("/{full_path:path}", methods=["GET", "POST", "PUT", "DELETE", "HEAD"])
    def startup_failed(full_path: str = ""):
        return HTMLResponse(f"<pre>{html.escape(_boot_error)}</pre>", status_code=200)
else:
    app.include_router(dashboard_router)
    app.include_router(locations_router)
    app.include_router(alerts_router)
    app.include_router(settings_router)
    app.include_router(monitoring_router)


@app.get("/evidence/{name}", include_in_schema=False)
def evidence_file(name: str):
    if _boot_error or evidence_dir is None:
        raise HTTPException(status_code=503, detail="서버를 시작하지 못했습니다.")
    if "/" in name or "\\" in name or ".." in name or not name.endswith(".jpg"):
        raise HTTPException(status_code=404, detail="증거 이미지가 없습니다.")
    path = evidence_dir() / name
    if not path.is_file():
        raise HTTPException(status_code=404, detail="증거 이미지가 없습니다.")
    return FileResponse(path, media_type="image/jpeg")


_MEDIA = {
    ".html": "text/html; charset=utf-8",
    ".js": "text/javascript; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".png": "image/png",
    ".svg": "image/svg+xml",
    ".json": "application/json",
    ".ico": "image/x-icon",
    ".woff2": "font/woff2",
}


def _dist_dir() -> Path | None:
    if repo_root is None:
        return None
    try:
        dist = repo_root() / "frontend" / "dist"
    except Exception:
        return None
    return dist if dist.is_dir() else None


@app.get("/{full_path:path}", include_in_schema=False)
def spa(full_path: str):
    """화면 파일을 함수 안에서 직접 돌려준다."""
    if full_path.startswith(("api/", "ws/", "evidence/")) or full_path in {"alert", "api", "ws", "evidence"}:
        raise HTTPException(status_code=404, detail="없는 경로입니다.")
    dist = _dist_dir()
    if dist is None:
        return HTMLResponse("<p>PARKGUARD 서버는 실행 중입니다. 화면 빌드를 찾지 못했습니다.</p>")
    root = dist.resolve()
    candidate = (dist / full_path).resolve() if full_path else dist / "index.html"
    try:
        if candidate.is_file() and (candidate == root or root in candidate.parents):
            return Response(content=candidate.read_bytes(), media_type=_MEDIA.get(candidate.suffix.lower(), "application/octet-stream"))
        index = dist / "index.html"
        if index.is_file():
            return HTMLResponse(index.read_text(encoding="utf-8"))
    except Exception as exc:
        return HTMLResponse(f"<pre>{html.escape(str(exc))}</pre>")
    return HTMLResponse("<p>화면 파일이 없습니다.</p>")
