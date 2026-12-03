import threading
from contextlib import asynccontextmanager
from pathlib import Path

from fastapi import FastAPI
from fastapi.middleware.cors import CORSMiddleware
from fastapi.staticfiles import StaticFiles

from routes.alerts import router as alerts_router
from routes.dashboard import router as dashboard_router
from routes.locations import router as locations_router
from routes.monitoring import router as monitoring_router
from routes.settings import router as settings_router
from services.source_worker import source_loop

_EVIDENCE = Path(__file__).resolve().parents[2] / "outputs" / "evidence"
_EVIDENCE.mkdir(parents=True, exist_ok=True)


@asynccontextmanager
async def lifespan(_app: FastAPI):
    _EVIDENCE.mkdir(parents=True, exist_ok=True)
    stop = threading.Event()
    worker = threading.Thread(target=source_loop, args=(stop,), daemon=True, name="parkguard-source")
    worker.start()
    yield
    stop.set()
    worker.join(timeout=2)


app = FastAPI(title="PARKGUARD API", version="0.1.0", lifespan=lifespan)
app.add_middleware(
    CORSMiddleware,
    allow_origins=["*"],
    allow_methods=["*"],
    allow_headers=["*"],
)
app.include_router(dashboard_router)
app.include_router(locations_router)
app.include_router(alerts_router)
app.include_router(settings_router)
app.include_router(monitoring_router)
app.mount("/evidence", StaticFiles(directory=str(_EVIDENCE)), name="evidence")
