from fastapi import APIRouter

from services.store import dashboard

router = APIRouter(prefix="/api")


@router.get("/dashboard")
def get_dashboard():
    return dashboard()
