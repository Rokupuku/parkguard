from fastapi import FastAPI
from fastapi.middleware.cors import CORSMiddleware

from routes.alerts import router as alerts_router
from routes.dashboard import router as dashboard_router
from routes.locations import router as locations_router
from routes.monitoring import router as monitoring_router
from routes.settings import router as settings_router

app = FastAPI(title="PARKGUARD API", version="0.1.0")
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
