"""C++ Detector::detect 와 같은 YOLOv8 DFL 디코딩. 입력은 BGR 프레임이다."""

from __future__ import annotations

import math
import os
import re
import threading
from pathlib import Path

import cv2
import numpy as np
import onnxruntime as ort

CLASS_NAMES = ("car", "person")
REG_MAX = 16
NMS_IOU = 0.7

_lock = threading.Lock()
_session: ort.InferenceSession | None = None
_input_name = ""
_in_h = 480
_in_w = 640


def _model_file() -> Path:
    env = os.environ.get("PARKGUARD_MODEL")
    root = Path(__file__).resolve().parents[2]
    candidates = [Path(env)] if env else []
    candidates.append(root / "models" / "stage1_480x640.onnx")
    for path in candidates:
        if path.is_file():
            return path
    raise FileNotFoundError("models/stage1_480x640.onnx 파일이 없습니다. PARKGUARD_MODEL 로 경로를 지정할 수 있습니다.")


def _lround(value: float) -> int:
    return int(math.floor(value + 0.5)) if value >= 0 else int(math.ceil(value - 0.5))


def _load():
    global _session, _input_name, _in_h, _in_w
    if _session is not None:
        return
    path = _model_file()
    match = re.search(r"(\d+)x(\d+)", path.name)
    if match:
        _in_h, _in_w = int(match.group(1)), int(match.group(2))
    session = ort.InferenceSession(str(path), providers=["CPUExecutionProvider"])
    _input_name = session.get_inputs()[0].name
    _session = session


def _nms(boxes: np.ndarray, scores: np.ndarray, iou_thr: float) -> list[int]:
    if len(boxes) == 0:
        return []
    order = scores.argsort()[::-1]
    keep: list[int] = []
    while order.size:
        current = int(order[0])
        keep.append(current)
        if order.size == 1:
            break
        rest = order[1:]
        xx1 = np.maximum(boxes[current, 0], boxes[rest, 0])
        yy1 = np.maximum(boxes[current, 1], boxes[rest, 1])
        xx2 = np.minimum(boxes[current, 2], boxes[rest, 2])
        yy2 = np.minimum(boxes[current, 3], boxes[rest, 3])
        inter = np.maximum(0, xx2 - xx1) * np.maximum(0, yy2 - yy1)
        area_c = (boxes[current, 2] - boxes[current, 0]) * (boxes[current, 3] - boxes[current, 1])
        area_r = (boxes[rest, 2] - boxes[rest, 0]) * (boxes[rest, 3] - boxes[rest, 1])
        union = area_c + area_r - inter
        iou = np.divide(inter, union, out=np.zeros_like(inter), where=union > 0)
        order = rest[iou <= iou_thr]
    return keep


def _decode(output: np.ndarray, conf: float, frame_w: int, frame_h: int, left: int, top: int, ratio: float):
    tensor = output[0]
    channels, gh, gw = tensor.shape
    if channels != 4 * REG_MAX + len(CLASS_NAMES):
        return [], [], []
    plane = tensor.reshape(channels, gh * gw)
    class_logits = plane[4 * REG_MAX :]
    best = np.argmax(class_logits, axis=0)
    best_logit = class_logits[best, np.arange(class_logits.shape[1])]
    logit_thr = math.log(conf / (1.0 - conf))
    chosen = np.flatnonzero(best_logit >= logit_thr)
    if chosen.size == 0:
        return [], [], []

    reg = plane[: 4 * REG_MAX, chosen].reshape(4, REG_MAX, -1)
    peak = reg.max(axis=1, keepdims=True)
    exp = np.exp(reg - peak)
    dist = (exp * np.arange(REG_MAX, dtype=np.float32).reshape(1, REG_MAX, 1)).sum(axis=1) / exp.sum(axis=1)

    stride = _in_w / gw
    ys, xs = np.divmod(chosen, gw)
    ax = xs.astype(np.float32) + 0.5
    ay = ys.astype(np.float32) + 0.5
    x1 = (ax - dist[0]) * stride
    y1 = (ay - dist[1]) * stride
    x2 = (ax + dist[2]) * stride
    y2 = (ay + dist[3]) * stride
    x1 = np.clip((x1 - left) / ratio, 0, frame_w)
    x2 = np.clip((x2 - left) / ratio, 0, frame_w)
    y1 = np.clip((y1 - top) / ratio, 0, frame_h)
    y2 = np.clip((y2 - top) / ratio, 0, frame_h)
    valid = (x2 > x1) & (y2 > y1)
    scores = 1.0 / (1.0 + np.exp(-best_logit[chosen]))
    boxes = np.stack([x1, y1, x2, y2], axis=1)
    return boxes[valid], scores[valid], best[chosen][valid]


def detect_bgr(frame: np.ndarray, conf: float) -> list[dict]:
    with _lock:
        _load()
        session = _session
    if session is None:
        raise RuntimeError("탐지 모델을 불러오지 못했습니다.")
    height, width = frame.shape[:2]
    ratio = min(_in_h / height, _in_w / width)
    new_w, new_h = _lround(width * ratio), _lround(height * ratio)
    left = _lround((_in_w - new_w) / 2.0 - 0.1)
    top = _lround((_in_h - new_h) / 2.0 - 0.1)
    resized = frame if (new_w == width and new_h == height) else cv2.resize(frame, (new_w, new_h), interpolation=cv2.INTER_LINEAR)
    canvas = np.full((_in_h, _in_w, 3), 114, dtype=np.uint8)
    canvas[top : top + new_h, left : left + new_w] = resized
    blob = canvas[:, :, ::-1].astype(np.float32) / 255.0
    blob = np.transpose(blob, (2, 0, 1))[None]

    outputs = session.run(None, {_input_name: blob})
    grouped: dict[int, tuple[list, list]] = {0: ([], []), 1: ([], [])}
    for output in outputs:
        boxes, scores, classes = _decode(output, conf, width, height, left, top, ratio)
        for box, score, cls in zip(boxes, scores, classes):
            cls = int(cls)
            if cls not in grouped:
                continue
            grouped[cls][0].append(box)
            grouped[cls][1].append(float(score))

    found = []
    for cls, (box_list, score_list) in grouped.items():
        if not box_list:
            continue
        box_arr = np.asarray(box_list, dtype=np.float32)
        score_arr = np.asarray(score_list, dtype=np.float32)
        for index in _nms(box_arr, score_arr, NMS_IOU):
            x1, y1, x2, y2 = box_arr[index]
            found.append({
                "bbox": [float(x1), float(y1), float(x2), float(y2)],
                "score": float(score_arr[index]),
                "className": CLASS_NAMES[cls],
            })
    found.sort(key=lambda item: item["score"], reverse=True)
    return found[:300]
