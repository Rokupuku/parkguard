"""C++ RoiPolicy::classify 와 같은 기준으로 주차면 안팎을 가른다."""

from __future__ import annotations

import math

import numpy as np

CAR_IN_SPOT_IOA = 0.35
CAR_OUTSIDE_IOA = 0.20
ENFORCEMENT_MIN_IOA = 0.50
IGNORE_IOA = 0.50


def _polygons(zones: list[dict], sx: float, sy: float) -> list[tuple[str, np.ndarray]]:
    scaled = []
    for zone in zones:
        points = np.array([[x * sx, y * sy] for x, y in zone["polygon"]], dtype=np.int32)
        if len(points) >= 3:
            scaled.append((str(zone["id"]), points))
    return scaled


def _mask(shape, polygons: list[np.ndarray]) -> np.ndarray:
    import cv2

    height, width = shape
    mask = np.zeros((height, width), dtype=np.uint8)
    if polygons:
        cv2.fillPoly(mask, polygons, 255)
    return mask


def _box_ioa(mask: np.ndarray, box) -> float:
    height, width = mask.shape
    x1, y1, x2, y2 = box
    area = max(0.0, x2 - x1) * max(0.0, y2 - y1)
    if area <= 0:
        return 0.0
    left = int(np.clip(round(x1), 0, width))
    right = int(np.clip(round(x2), 0, width))
    top = int(np.clip(round(y1), 0, height))
    bottom = int(np.clip(round(y2), 0, height))
    if right <= left or bottom <= top:
        return 0.0
    return float(np.count_nonzero(mask[top:bottom, left:right])) / area


def _covers(mask: np.ndarray, x: float, y: float) -> bool:
    height, width = mask.shape
    if width <= 0 or height <= 0:
        return False
    xi = min(width - 1, max(0, math.floor(x)))
    yi = min(height - 1, max(0, math.floor(y)))
    return bool(mask[yi, xi])


class RoiPolicy:
    def __init__(self, document: dict, frame_width: int, frame_height: int):
        image_w, image_h = document["image_size"]
        sx = frame_width / image_w if image_w else 1.0
        sy = frame_height / image_h if image_h else 1.0
        shape = (frame_height, frame_width)
        self.parking = _mask(shape, [points for _, points in _polygons(document["parking_spots"], sx, sy)])
        self.enforcement = [
            (zone_id, _mask(shape, [points]))
            for zone_id, points in _polygons(document["enforcement_zones"] + document["restricted_zones"], sx, sy)
        ]
        self.ignored = [
            _mask(shape, [points]) for _, points in _polygons(document["ignored_zones"], sx, sy)
        ]
        self.frame_width = frame_width
        self.frame_height = frame_height

    def classify(self, box, confidence: float, conf_threshold: float, edge_margin: float) -> tuple[str, str]:
        x1, y1, x2, y2 = box
        if x2 <= x1 or y2 <= y1:
            return "invalid_box", ""
        factor = self.frame_width / 1920.0
        if confidence < conf_threshold or min(x2 - x1, y2 - y1) < 18.0 * factor:
            return "low_quality", ""
        margin = edge_margin * factor
        if x1 <= margin or y1 <= margin or x2 >= self.frame_width - margin or y2 >= self.frame_height - margin:
            return "frame_edge", ""

        foot_x, foot_y = (x1 + x2) / 2, y2
        for mask in self.ignored:
            if _covers(mask, foot_x, foot_y) or _box_ioa(mask, box) >= IGNORE_IOA:
                return "ignored", ""

        scope = ""
        any_foot = False
        for zone_id, mask in self.enforcement:
            if not _covers(mask, foot_x, foot_y):
                continue
            any_foot = True
            if not scope and _box_ioa(mask, box) >= ENFORCEMENT_MIN_IOA:
                scope = zone_id
        if not any_foot:
            return "outside_scope", ""
        if not scope:
            return "scope_boundary", ""

        overlap = _box_ioa(self.parking, box)
        if overlap >= CAR_IN_SPOT_IOA:
            return "parked", ""
        if overlap > CAR_OUTSIDE_IOA:
            return "boundary_uncertain", ""
        return "candidate", scope
