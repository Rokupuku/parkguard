from fastapi import APIRouter, HTTPException

from services.roi_check import normalize_roi, validate_roi
from services.store import known_location, locations, mark_reviewed, roi, update_roi

router = APIRouter(prefix="/api")


@router.get("/locations")
def get_locations():
    return locations()


@router.get("/locations/{location_id}/roi")
def get_roi(location_id: str):
    if not known_location(location_id):
        raise HTTPException(status_code=404, detail="장소의 ROI를 찾을 수 없습니다.")
    found = roi(location_id)
    if found is None:
        raise HTTPException(status_code=404, detail="장소의 ROI를 찾을 수 없습니다.")
    return found


@router.put("/locations/{location_id}/roi")
def put_roi(location_id: str, body: dict):
    if not known_location(location_id):
        raise HTTPException(status_code=404, detail="장소의 ROI를 찾을 수 없습니다.")
    try:
        document = normalize_roi(body)
    except ValueError as exc:
        raise HTTPException(status_code=400, detail=str(exc)) from exc
    errors = validate_roi(document)
    if errors:
        raise HTTPException(status_code=400, detail=errors[0])
    return update_roi(location_id, document)


@router.post("/locations/{location_id}/roi/review")
def review_roi(location_id: str):
    if not known_location(location_id):
        raise HTTPException(status_code=404, detail="장소의 ROI를 찾을 수 없습니다.")
    found = roi(location_id)
    if found is None:
        raise HTTPException(status_code=404, detail="장소의 ROI를 찾을 수 없습니다.")
    errors = validate_roi(found)
    if errors:
        raise HTTPException(status_code=400, detail=errors[0])
    stored = mark_reviewed(location_id)
    if stored is None:
        raise HTTPException(status_code=404, detail="장소의 ROI를 찾을 수 없습니다.")
    return stored
