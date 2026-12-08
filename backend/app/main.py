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
from fastapi.responses import FileResponse, HTMLResponse
from fastapi.staticfiles import StaticFiles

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
    evidence_dir()
    stop = threading.Event()
    worker = threading.Thread(target=source_loop, args=(stop,), daemon=True, name="parkguard-source")
    worker.start()
    yield
    stop.set()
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


def _attach_frontend() -> None:
    """Vercel에서는 빌드된 화면을 같은 주소에서 제공하고, API 경로는 그대로 둔다."""
    if _boot_error or not (os.environ.get("VERCEL") or os.environ.get("VERCEL_ENV")):
        return
    dist = repo_root() / "frontend" / "dist"
    if not dist.is_dir():
        return
    attach = getattr(app, "frontend", None)
    if callable(attach):
        try:
            attach("/", directory=str(dist), fallback="index.html")
            return
        except Exception:
            pass
    assets = dist / "assets"
    if assets.is_dir():
        app.mount("/assets", StaticFiles(directory=str(assets)), name="assets")

    @app.get("/{full_path:path}", include_in_schema=False)
    def spa(full_path: str):
        if full_path.startswith(("api/", "ws/", "evidence/")) or full_path in {"alert", "api", "ws", "evidence"}:
            raise HTTPException(status_code=404, detail="없는 경로입니다.")
        root = dist.resolve()
        candidate = (dist / full_path).resolve() if full_path else root
        if full_path and candidate.is_file() and (candidate == root or root in candidate.parents):
            return FileResponse(candidate)
        index = dist / "index.html"
        if index.is_file():
            return FileResponse(index)
        raise HTTPException(status_code=404, detail="화면 빌드가 없습니다.")


_attach_frontend()
