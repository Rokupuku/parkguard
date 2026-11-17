"""roi.cpp buildZones() 중 영상 프레임 없이 확인할 수 있는 검사."""

from __future__ import annotations

EXPECTED = {
    "parking_spots": "inside_line",
    "restricted_zones": "outside_line",
    "enforcement_zones": "enforcement",
    "ignored_zones": "ignore",
}


def _cross(o, a, b):
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])


def _on_seg(a, b, p):
    return min(a[0], b[0]) - 1e-9 <= p[0] <= max(a[0], b[0]) + 1e-9 and min(a[1], b[1]) - 1e-9 <= p[1] <= max(a[1], b[1]) + 1e-9


def _segments_intersect(a, b, c, d):
    d1, d2, d3, d4 = _cross(a, b, c), _cross(a, b, d), _cross(c, d, a), _cross(c, d, b)
    if ((d1 > 0 and d2 < 0) or (d1 < 0 and d2 > 0)) and ((d3 > 0 and d4 < 0) or (d3 < 0 and d4 > 0)):
        return True
    if d1 == 0 and _on_seg(a, b, c):
        return True
    if d2 == 0 and _on_seg(a, b, d):
        return True
    if d3 == 0 and _on_seg(c, d, a):
        return True
    if d4 == 0 and _on_seg(c, d, b):
        return True
    return False


def drop_closing_point(points):
    if len(points) > 3:
        first, last = points[0], points[-1]
        if (first[0] - last[0]) ** 2 + (first[1] - last[1]) ** 2 < 64:
            return points[:-1], True
    return points, False


def is_simple_polygon(points):
    n = len(points)
    if n < 3:
        return False
    area = 0
    for i in range(n):
        a, b = points[i], points[(i + 1) % n]
        area += a[0] * b[1] - b[0] * a[1]
    if abs(area) < 1e-9:
        return False
    for i in range(n):
        for j in range(i + 1, n):
            if j == i + 1 or (i == 0 and j == n - 1):
                continue
            if _segments_intersect(points[i], points[(i + 1) % n], points[j], points[(j + 1) % n]):
                return False
    return True


def _as_point(value):
    if not isinstance(value, (list, tuple)) or len(value) < 2:
        raise ValueError("polygon 좌표는 [x, y] 여야 합니다.")
    return [float(value[0]), float(value[1])]


def normalize_roi(raw: dict) -> dict:
    if not isinstance(raw, dict):
        raise ValueError("ROI JSON 객체가 필요합니다.")
    size = raw.get("image_size") or [0, 0]
    if not isinstance(size, (list, tuple)) or len(size) != 2:
        raise ValueError("ROI에 image_size=[원본너비,원본높이]가 필요합니다.")
    document = {
        "image_size": [int(size[0]), int(size[1])],
        "reviewed": False,
        "parking_spots": [],
        "restricted_zones": [],
        "enforcement_zones": [],
        "ignored_zones": [],
    }
    for key, fallback in EXPECTED.items():
        zones = raw.get(key) or []
        if not isinstance(zones, list):
            raise ValueError(f"{key}는 배열이어야 합니다.")
        normalized = []
        for zone in zones:
            if not isinstance(zone, dict):
                raise ValueError("구역 형식이 올바르지 않습니다.")
            polygon = [_as_point(point) for point in zone.get("polygon") or []]
            normalized.append({
                "id": str(zone.get("id") or "").strip(),
                "type": str(zone.get("type") or fallback),
                "polygon": polygon,
            })
        document[key] = normalized
    return document


def validate_roi(document: dict) -> list[str]:
    errors = []
    width, height = document["image_size"]
    if width <= 0 or height <= 0:
        return ["ROI에 image_size=[원본너비,원본높이]가 필요합니다."]
    seen = set()
    for key, expected in EXPECTED.items():
        for zone in document[key]:
            zone_id = zone["id"]
            if not zone_id:
                errors.append("ROI ID가 비어 있습니다.")
                continue
            if zone_id in seen:
                errors.append(f"중복 ROI ID: {zone_id}")
            seen.add(zone_id)
            if zone["type"] != expected:
                errors.append(f"구역 {zone_id}의 type이 배열과 다릅니다. 기대값 {expected}, 실제 {zone['type']}")
            polygon, _ = drop_closing_point(zone["polygon"])
            if not is_simple_polygon(polygon):
                errors.append(f"유효하지 않은 ROI 폴리곤(점 순서/교차): {zone_id}")
            if any(p[0] < 0 or p[1] < 0 or p[0] > width or p[1] > height for p in polygon):
                errors.append(f"ROI 범위 초과: {zone_id}")
    enforcement = document["enforcement_zones"] or document["restricted_zones"]
    if not enforcement:
        errors.append("단속 대상 enforcement_zones가 없습니다. draw_roi로 설정하세요.")
    return errors
